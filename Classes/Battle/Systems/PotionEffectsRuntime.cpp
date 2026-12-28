/***************************************************************************
  文件名称：PotionEffectsRuntime.cpp
  功    能：实现管理药水在抽牌、回合结束和到期时的效果。
  调用关系：PotionSystem、TurnManager 引用本文件的实现，
            主要使用 ActionContext、DrawCardsAction、StatusActions 中的声明。
  说    明：对应 PotionEffectsRuntime.h 的接口，
            文件内辅助逻辑服务于管理药水在抽牌、回合结束和到期时的效果。
 ***************************************************************************/
#include "Battle/Systems/PotionEffectsRuntime.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace cts::battle::PotionEffectsRuntime {
namespace {

constexpr int kMaxPotionReplays = 32;

// nullopt 表示牌区或可信卡面损坏，false 表示正常但不符合零费选择。
/***************************************************************************
  函数名称：CanSetCostZero
  功    能：判断能否集合费用归零。
  输入参数：state：战斗状态；owner：玩家身份；id：卡牌实例编号；registry：供查找定义和规则的内容注册表。
  返 回 值：标志，未取得结果时为空。
  说    明：处理过程中调用 ChoiceSourceCard、registry.findCard。
 ***************************************************************************/
std::optional<bool> CanSetCostZero(const BattleState& state, PlayerId owner,
                                   CardInstanceId id,
                                   const ContentRegistry& registry) {
  const auto* card = ChoiceSourceCard(state, owner, id, CardZone::Hand);
  if (!card) return std::nullopt;
  const auto* definition = registry.findCard(card->definition);
  if (!definition || definition->id != card->definition ||
      (card->upgraded && !definition->upgraded))
    return std::nullopt;
  const auto& form = card->upgraded ? *definition->upgraded : definition->base;
  return !form.xCost && !form.unplayable && form.energyCost >= 0;
}

/***************************************************************************
  类型名称：SetHandCostZero
  功    能：封装集合手牌费用归零所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、规则、候选。
 ***************************************************************************/
class SetHandCostZero final : public GameAction {
 public:
  /***************************************************************************
    函数名称：SetHandCostZero
    功    能：初始化 SetHandCostZero 对象，接收持有者、最大数量、候选。
    输入参数：owner：玩家身份；max_count：最大数量；candidates：候选；
              registry：供查找定义和规则的内容注册表。
    返 回 值：无。
    说    明：由 SetHandCostZero 提供，使用当前实例的状态。
   ***************************************************************************/
  SetHandCostZero(PlayerId owner, std::uint8_t max_count,
                  std::vector<CardInstanceId> candidates,
                  const ContentRegistry& registry)
      : owner_(owner),
        rule_{TargetDomain::OwnHand, 1, max_count},
        candidates_(std::move(candidates)),
        registry_(registry) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进集合手牌费用归零的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；input：首次执行标记、选择结果或跳过标记。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、InvalidContinuation。
   ***************************************************************************/
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    if (!requested_) {
      if (!std::holds_alternative<std::monostate>(input))
        return InvalidContinuation();
      requested_ = true;
      return WaitForChoice{owner_, rule_, std::nullopt, std::move(candidates_)};
    }
    const auto* selection = std::get_if<ChoiceSelection>(&input);
    auto* player = state.findPlayer(owner_);
    if (!selection || selection->owner != owner_ ||
        selection->battle != state.stamp.battle ||
        selection->rule.domain != rule_.domain ||
        selection->rule.minCount != rule_.minCount ||
        selection->rule.maxCount != rule_.maxCount || !player ||
        !player->isAlive())
      return InvalidContinuation();
    std::vector<CardInstance*> chosen;
    for (const auto& value : selection->values) {
      const auto* id = std::get_if<CardInstanceId>(&value);
      if (!id || !CanSetCostZero(state, owner_, *id, registry_).value_or(false))
        return InvalidContinuation();
      const auto it =
          std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                       [id](const auto& card) { return card.id == *id; });
      if (it == state.cardInstances.end()) return InvalidContinuation();
      chosen.push_back(&*it);
    }
    // 不把药水选择写入出牌上下文。只冻结之前的卡面并修改本场实例。
    if (!card_detail::FreezeHistory(state, *player, registry_))
      return ActionFault{ActionFaultCode::StateInvariant};
    for (auto* card : chosen)
      card->costChanges.push_back(
          {CardChange::CostFree, ChangeDuration::Battle});
    return StepCompleted{};
  }

 private:
  /***************************************************************************
    函数名称：InvalidContinuation
    功    能：取得无效续执行。
    输入参数：无。
    返 回 值：内部故障及其原因。
    说    明：由 SetHandCostZero 提供，调用时无需实例。
   ***************************************************************************/
  static ActionFault InvalidContinuation() {
    return {ActionFaultCode::InvalidContinuation};
  }

  PlayerId owner_;
  TargetRule rule_;
  std::vector<CardInstanceId> candidates_;
  const ContentRegistry& registry_;
  bool requested_ = false;
};

/***************************************************************************
  类型名称：GrantPotionEffect
  功    能：封装赋予药水效果所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、效果、数值。
 ***************************************************************************/
class GrantPotionEffect final : public GameAction {
 public:
  /***************************************************************************
    函数名称：GrantPotionEffect
    功    能：初始化 GrantPotionEffect 对象，接收持有者、效果、数值。
    输入参数：owner：玩家身份；effect：当前效果；amount：本次数值变化量。
    返 回 值：无。
    说    明：由 GrantPotionEffect 提供，使用当前实例的状态。
   ***************************************************************************/
  GrantPotionEffect(PlayerId owner, PotionRuntimeEffect effect, int amount)
      : owner_(owner), effect_(effect), amount_(amount) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进赋予药水效果的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* player = state.findPlayer(owner_);
    if (!player) return Fault();
    if (!player->isAlive()) return StepCompleted{};
    switch (effect_) {
      case PotionRuntimeEffect::ReplayNextCard:
        if (player->potionNextCardReplays < 0 ||
            player->potionNextCardReplays > kMaxPotionReplays - amount_)
          return Fault();
        player->potionNextCardReplays += amount_;
        break;
      case PotionRuntimeEffect::ExtraDrawNextThreeTurns: {
        auto& draws = player->potionDrawAfterNormal;
        const auto extra = static_cast<std::uint32_t>(amount_);
        for (const auto count : draws)
          if (count > std::numeric_limits<std::uint32_t>::max() - extra)
            return Fault();
        for (auto& count : draws) count += extra;
        break;
      }
      case PotionRuntimeEffect::MultiplyBlock: {
        // 追加精确数值，避免普通获盾流程把双盾、敏捷等修正再应用一次。
        const auto added = static_cast<std::int64_t>(player->block) * amount_;
        if (player->block < 0 ||
            added > std::numeric_limits<int>::max() - player->block)
          return Fault();
        if (added > 0) {
          player->block += static_cast<int>(added);
          QueueCardTriggers(context, player->entity, CardTiming::GainedBlock);
        }
        break;
      }
      case PotionRuntimeEffect::RetainHand: {
        const auto rounds = static_cast<std::uint32_t>(amount_);
        if (player->potionRetainRounds >
            std::numeric_limits<std::uint32_t>::max() - rounds)
          return Fault();
        player->potionRetainRounds += rounds;
        break;
      }
      case PotionRuntimeEffect::GrowMaxHp:
        if (player->hp > player->maxHp ||
            player->maxHp > std::numeric_limits<int>::max() - amount_)
          return Fault();
        player->maxHp += amount_;
        player->hp += amount_;
        state.events.Record(HpHealedEvent{player->player, amount_});
        break;
      default:
        return ActionFault{ActionFaultCode::InvalidEffect};
    }
    return StepCompleted{};
  }

 private:
  /***************************************************************************
    函数名称：Fault
    功    能：构造内部故障导致的中断结果。
    输入参数：无。
    返 回 值：状态为 Interrupted 的分派结果。
    说    明：调用方据此停止正常结算。
   ***************************************************************************/
  static ActionFault Fault() { return {ActionFaultCode::StateInvariant}; }

  PlayerId owner_;
  PotionRuntimeEffect effect_;
  int amount_;
};

/***************************************************************************
  类型名称：PotionTurnAction
  功    能：封装药水回合所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、位于结束。
 ***************************************************************************/
class PotionTurnAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PotionTurnAction
    功    能：初始化 PotionTurnAction 对象，接收持有者、位于结束。
    输入参数：owner：玩家身份；at_end：是否位于结束。
    返 回 值：无。
    说    明：由 PotionTurnAction 提供，使用当前实例的状态。
   ***************************************************************************/
  PotionTurnAction(PlayerId owner, bool at_end)
      : owner_(owner), at_end_(at_end) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进药水回合的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* player = state.findPlayer(owner_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive()) return StepCompleted{};
    if (at_end_) {
      const auto ritual =
          StatusSystem::Stacks(state, player->entity, kRitualStatus);
      if (!ritual) return ActionFault{ActionFaultCode::StateInvariant};
      if (*ritual > 0)
        context.scheduleFollowUp(std::make_unique<ApplyStatusAction>(
            player->entity, player->entity, kStrengthStatus, *ritual));
    } else {
      auto& draws = player->potionDrawAfterNormal;
      const auto count = draws.front();
      draws = {draws[1], draws[2], 0};
      if (count > 0)
        context.scheduleFollowUp(
            std::make_unique<DrawCardsAction>(player->entity, count));
    }
    return StepCompleted{};
  }

 private:
  PlayerId owner_;
  bool at_end_;
};

}  // namespace

/***************************************************************************
  函数名称：Prepare
  功    能：准备战斗状态。
  输入参数：state：战斗状态；owner：玩家身份；definition：内容库中的定义；
            targets：按选择顺序提供的目标集合；registry：供查找定义和规则的内容注册表；
            action：待执行的行为。
  返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
  说    明：处理过程中调用 state.findPlayer、player->isAlive、CanSetCostZero。
 ***************************************************************************/
PlayCardResult Prepare(const BattleState& state, PlayerId owner,
                       const PotionDefinition& definition,
                       const std::vector<EntityId>& targets,
                       const ContentRegistry* registry,
                       std::unique_ptr<GameAction>& action) {
  action.reset();
  const auto effect = definition.runtimeEffect;
  const int amount = definition.runtimeAmount;
  if (effect == PotionRuntimeEffect::None ||
      effect == PotionRuntimeEffect::FillSlots)
    return amount == 0 ? PlayCardResult::Resolved
                       : PlayCardResult::InvalidContent;
  if (amount <= 0) return PlayCardResult::InvalidContent;
  const auto* player = state.findPlayer(owner);
  if (!player || !player->isAlive()) return PlayCardResult::InvalidTarget;

  switch (effect) {
    case PotionRuntimeEffect::SetHandCardCostZero: {
      if (!registry || amount > static_cast<int>(CardPiles::kMaxHandSize) ||
          !definition.effects.empty())
        return PlayCardResult::InvalidContent;
      if (!targets.empty()) return PlayCardResult::InvalidTarget;
      if (player->piles.hand.size() > CardPiles::kMaxHandSize)
        return PlayCardResult::InternalFault;
      std::vector<CardInstanceId> candidates;
      for (const auto id : player->piles.hand) {
        const auto valid = CanSetCostZero(state, owner, id, *registry);
        if (!valid) return PlayCardResult::InvalidContent;
        if (*valid) candidates.push_back(id);
      }
      if (candidates.empty()) return PlayCardResult::InvalidTarget;
      action = std::make_unique<SetHandCostZero>(
          owner, static_cast<std::uint8_t>(amount), std::move(candidates),
          *registry);
      return PlayCardResult::Resolved;
    }
    case PotionRuntimeEffect::MultiplyBlock:
      if (!targets.empty()) {
        if (targets.size() != 1) return PlayCardResult::InvalidTarget;
        const auto found = std::find_if(
            state.players.begin(), state.players.end(),
            [&](const auto& seat) { return seat.entity == targets.front(); });
        if (found == state.players.end() || !found->isAlive())
          return PlayCardResult::InvalidTarget;
        player = &*found;
      }
      if (player->block < 0) return PlayCardResult::InternalFault;
      if (static_cast<std::int64_t>(player->block) * amount >
          std::numeric_limits<int>::max() - player->block)
        return PlayCardResult::InvalidTarget;
      break;
    case PotionRuntimeEffect::ReplayNextCard:
      if (amount > kMaxPotionReplays) return PlayCardResult::InvalidContent;
      if (player->potionNextCardReplays > kMaxPotionReplays - amount)
        return PlayCardResult::InvalidTarget;
      break;
    case PotionRuntimeEffect::ExtraDrawNextThreeTurns:
      for (const auto count : player->potionDrawAfterNormal)
        if (count > std::numeric_limits<std::uint32_t>::max() -
                        static_cast<std::uint32_t>(amount))
          return PlayCardResult::InvalidTarget;
      break;
    case PotionRuntimeEffect::RetainHand:
      if (player->potionRetainRounds >
          std::numeric_limits<std::uint32_t>::max() -
              static_cast<std::uint32_t>(amount))
        return PlayCardResult::InvalidTarget;
      break;
    case PotionRuntimeEffect::Ritual: {
      const auto stacks =
          StatusSystem::Stacks(state, player->entity, kRitualStatus);
      if (!stacks) return PlayCardResult::InternalFault;
      if (*stacks > std::numeric_limits<std::int32_t>::max() - amount)
        return PlayCardResult::InvalidTarget;
      action = std::make_unique<ApplyStatusAction>(
          player->entity, player->entity, kRitualStatus, amount);
      return PlayCardResult::Resolved;
    }
    case PotionRuntimeEffect::GrowMaxHp:
      if (player->maxHp > std::numeric_limits<int>::max() - amount)
        return PlayCardResult::InvalidTarget;
      break;
    default:
      return PlayCardResult::InvalidContent;
  }
  action = std::make_unique<GrantPotionEffect>(player->player, effect, amount);
  return PlayCardResult::Resolved;
}

/***************************************************************************
  函数名称：AfterNormalDraw
  功    能：取得之后常规抽牌。
  输入参数：owner：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的管理药水在抽牌、回合结束和到期时的效果。
 ***************************************************************************/
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId owner) {
  return std::make_unique<PotionTurnAction>(owner, false);
}

/***************************************************************************
  函数名称：AtTurnEnd
  功    能：取得位于回合结束。
  输入参数：owner：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的管理药水在抽牌、回合结束和到期时的效果。
 ***************************************************************************/
std::unique_ptr<GameAction> AtTurnEnd(PlayerId owner) {
  return std::make_unique<PotionTurnAction>(owner, true);
}

/***************************************************************************
  函数名称：ExpireTurn
  功    能：到期回合。
  输入参数：player：玩家状态，通过引用传入。
  返 回 值：无。
  说    明：用于战斗规则中的管理药水在抽牌、回合结束和到期时的效果。
 ***************************************************************************/
void ExpireTurn(PlayerState& player) {
  player.potionNextCardReplays = 0;
  if (player.potionRetainRounds > 0) --player.potionRetainRounds;
}

}  // namespace cts::battle::PotionEffectsRuntime
