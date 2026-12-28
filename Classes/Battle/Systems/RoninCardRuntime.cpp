/***************************************************************************
  文件名称：RoninCardRuntime.cpp
  功    能：处理浪人的延迟伤害、专注损失及回合触发。
  调用关系：DamageResolver、RoninCardRuntimeTests、PlayerState 引用本文件的实现，
            主要使用 ActionContext、ChoiceActions、DamageAction 中的声明。
  说    明：延迟攻击保存原命中时的专注规则，轮末只结算已到期的记录。
 ***************************************************************************/
#include "Battle/Systems/RoninCardRuntime.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ChoiceActions.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace cts::battle::RoninCardRuntime {
namespace {

/***************************************************************************
  类型名称：FocusMode
  功    能：简写受击时的专注损失模式。
  说    明：用于区分保护、减层和清空。
 ***************************************************************************/
using FocusMode = EnemyAttackFocusLoss::Mode;

/***************************************************************************
  函数名称：FocusLossAtHit
  功    能：确定受击时的专注扣减方式。
  输入参数：state：战斗状态；player：玩家状态。
  返 回 值：敌人攻击专注损失。
  说    明：优先使用本轮保护，其次读取流转减层值，默认清空专注。
 ***************************************************************************/
EnemyAttackFocusLoss FocusLossAtHit(const BattleState& state,
                                    const PlayerState& player) {
  if (player.protectFocusRound && player.protectFocusRound == state.stamp.round)
    return {FocusMode::Protected, 0};
  if (player.ronin.flowLoss) return {FocusMode::Reduce, player.ronin.flowLoss};
  return {FocusMode::Clear, 0};
}

/***************************************************************************
  类型名称：SettleDeferredHits
  功    能：结算到期的敌方命中。
  说    明：按原记录恢复攻击和专注扣减规则。
 ***************************************************************************/
class SettleDeferredHits final : public GameAction {
 public:
  /***************************************************************************
    函数名称：SettleDeferredHits
    功    能：保存待结算的席位。
    输入参数：id：玩家身份。
    返 回 值：无。
    说    明：执行时按当前轮次筛选命中。
   ***************************************************************************/
  explicit SettleDeferredHits(PlayerId id) : id_(id) {}

  /***************************************************************************
    函数名称：advance
    功    能：处理到期的延迟命中。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：在回合结束结算阶段安排早于当前轮次记录的攻击。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* player = state.findPlayer(id_);
    if (!player || state.phase != BattlePhase::EndTurnSettlement)
      return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive()) return StepCompleted{};

    // 本轮效果产生的攻击不在本回合结束时到期。
    auto& pending = player->ronin.deferredHits;
    const auto firstFuture = std::find_if(
        pending.begin(), pending.end(),
        [&](const auto& hit) { return hit.hitRound >= state.stamp.round; });
    for (auto it = pending.begin(); it != firstFuture; ++it) {
      context.scheduleFollowUp(std::make_unique<DamageAction>(
          DamageRequest{it->source, player->entity, it->amount,
                        DamageKind::Attack, it->focusLoss}));
    }
    pending.erase(pending.begin(), firstFuture);
    return StepCompleted{};
  }

 private:
  PlayerId id_;
};

/***************************************************************************
  类型名称：ApplyFeint
  功    能：应用佯攻的卡牌变化。
  说    明：处理选中实例并恢复原选择上下文。
 ***************************************************************************/
class ApplyFeint final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ApplyFeint
    功    能：保存替换形态和此前的选择记录。
    输入参数：id：玩家身份；registry：供查找定义和规则的内容注册表；replacement：用于替换的条目；
              previous：上一。
    返 回 值：无。
    说    明：借用内容库，变牌后恢复此前的选择。
   ***************************************************************************/
  ApplyFeint(PlayerId id, const ContentRegistry& registry,
             CardGenerationEntry replacement,
             std::optional<CardSelectionRecord> previous)
      : id_(id),
        registry_(registry),
        replacement_(replacement),
        previous_(std::move(previous)) {}

  /***************************************************************************
    函数名称：advance
    功    能：应用佯攻变牌效果。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：按选中实例执行变牌，随后更新玩家记录。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    if (!CardMutationSystem::Transform(state, registry_, id_, {replacement_}))
      return ActionFault{ActionFaultCode::StateInvariant};
    auto* player = state.findPlayer(id_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    // 回合开始时的选择独立于卡牌的选择上下文。
    player->lastSelection = std::move(previous_);
    return StepCompleted{};
  }

 private:
  PlayerId id_;
  const ContentRegistry& registry_;
  CardGenerationEntry replacement_;
  std::optional<CardSelectionRecord> previous_;
};

/***************************************************************************
  类型名称：ChooseAttack
  功    能：为佯攻筛选攻击牌。
  说    明：检查当前手牌的定义和实例归属。
 ***************************************************************************/
class ChooseAttack final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ChooseAttack
    功    能：保存选牌席位及替换形态。
    输入参数：id：玩家身份；registry：供查找定义和规则的内容注册表；replacement：用于替换的条目。
    返 回 值：无。
    说    明：借用内容库，实际候选在执行时确定。
   ***************************************************************************/
  ChooseAttack(PlayerId id, const ContentRegistry& registry,
               CardGenerationEntry replacement)
      : id_(id), registry_(registry), replacement_(replacement) {}

  /***************************************************************************
    函数名称：advance
    功    能：筛选佯攻可用的攻击牌。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：核对实例归属和牌面，排除战斗专用及绑定牌。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    const auto* player = state.findPlayer(id_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive()) return StepCompleted{};

    std::vector<CardInstanceId> candidates;
    for (const auto id : player->piles.hand) {
      const auto it =
          std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                       [id](const auto& card) { return card.id == id; });
      if (it == state.cardInstances.end() || it->owner != id_)
        return ActionFault{ActionFaultCode::StateInvariant};
      const auto* definition = registry_.findCard(it->definition);
      if (!definition || definition->id != it->definition ||
          (it->upgraded && !definition->upgraded))
        return ActionFault{ActionFaultCode::StateInvariant};
      const auto& form =
          it->upgraded ? *definition->upgraded : definition->base;
      if (form.cardClass == CardClass::Attack && !form.battleOnly &&
          !definition->base.deckBound && !form.deckBound)
        candidates.push_back(id);
    }
    if (candidates.empty()) return StepCompleted{};
    context.scheduleFollowUp(std::make_unique<RequestChoiceAction>(
        player->entity, TargetRule{TargetDomain::OwnHand, 1, 1}, std::nullopt,
        std::nullopt, std::move(candidates)));
    context.scheduleFollowUp(std::make_unique<ApplyFeint>(
        id_, registry_, replacement_, player->lastSelection));
    return StepCompleted{};
  }

 private:
  PlayerId id_;
  const ContentRegistry& registry_;
  CardGenerationEntry replacement_;
};

/***************************************************************************
  类型名称：QueueFeints
  功    能：安排轮初的佯攻行为。
  说    明：按持有者记录依次安排选牌。
 ***************************************************************************/
class QueueFeints final : public GameAction {
 public:
  /***************************************************************************
    函数名称：QueueFeints
    功    能：保存席位和内容库指针。
    输入参数：id：玩家身份；registry：供查找定义和规则的内容注册表。
    返 回 值：无。
    说    明：执行时检查内容库是否可用。
   ***************************************************************************/
  QueueFeints(PlayerId id, const ContentRegistry* registry)
      : id_(id), registry_(registry) {}

  /***************************************************************************
    函数名称：advance
    功    能：安排待执行的佯攻。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：仅为仍存活且有待处理记录的席位安排行为。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    const auto* player = state.findPlayer(id_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive() || player->ronin.feints.empty())
      return StepCompleted{};
    if (!registry_) return ActionFault{ActionFaultCode::StateInvariant};
    // 每份已生效的副本都重新查找选项，先前选中的牌已变成佯攻。
    for (const auto& replacement : player->ronin.feints)
      context.scheduleFollowUp(
          std::make_unique<ChooseAttack>(id_, *registry_, replacement));
    return StepCompleted{};
  }

 private:
  PlayerId id_;
  const ContentRegistry* registry_;
};

}  // namespace

/***************************************************************************
  函数名称：ValidTrigger
  功    能：校验浪人卡牌触发规则。
  输入参数：spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：仅接受即时响应，按佯攻、流转和延迟伤害分别核对参数。
 ***************************************************************************/
bool ValidTrigger(const CardTriggerSpec& spec,
                  const ContentRegistry& registry) {
  if (spec.timing != CardTiming::Immediate) return false;
  switch (spec.response) {
    case CardResponse::RoninFeint:
      return spec.amount == 1 && ValidTransform({spec.generated}, registry);
    case CardResponse::RoninFlow:
      return spec.amount == 3 || spec.amount == 4;
    case CardResponse::RoninDelay:
      return spec.amount == 1;
    default:
      return false;
  }
}

/***************************************************************************
  函数名称：Install
  功    能：登记浪人的持续规则。
  输入参数：player：玩家状态，通过引用传入；spec：待解释的效果规格。
  返 回 值：成功登记支持的响应时为 true，响应或参数无效时为 false。
  说    明：按响应保存变牌定义、专注减层量或延迟攻击开关。
 ***************************************************************************/
bool Install(PlayerState& player, const CardTriggerSpec& spec) {
  switch (spec.response) {
    case CardResponse::RoninFeint:
      player.ronin.feints.push_back(spec.generated);
      return true;
    case CardResponse::RoninFlow: {
      if (spec.amount != 3 && spec.amount != 4) return false;
      const auto loss = static_cast<unsigned>(spec.amount);
      auto& current = player.ronin.flowLoss;
      current = current ? std::min(current, loss) : loss;
      return true;
    }
    case CardResponse::RoninDelay:
      player.ronin.delayEnemyAttacks = true;
      return true;
    default:
      return false;
  }
}

/***************************************************************************
  函数名称：DeferEnemyAttack
  功    能：记录需要延迟结算的敌方攻击。
  输入参数：state：战斗状态；player：玩家状态，通过引用传入；request：本次请求；amount：本次数值变化量。
  返 回 值：成功登记延迟命中时为 true，否则为 false。
  说    明：只延迟符合条件的正值攻击，已携带延迟记录的伤害不再延期。
 ***************************************************************************/
bool DeferEnemyAttack(const BattleState& state, PlayerState& player,
                      const DamageRequest& request, int amount) {
  if (!player.ronin.delayEnemyAttacks || amount <= 0 ||
      request.kind != DamageKind::Attack || request.deferredFocusLoss ||
      !request.source || !state.findEnemy(*request.source))
    return false;
  player.ronin.deferredHits.push_back({*request.source, amount,
                                       state.stamp.round,
                                       FocusLossAtHit(state, player)});
  return true;
}

/***************************************************************************
  函数名称：ApplyEnemyAttackFocusLoss
  功    能：结算敌方攻击造成的专注损失。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；request：本次请求。
  返 回 值：无需扣减或扣减成功时为 true，状态处理故障时为 false。
  说    明：延迟命中沿用原记录，普通命中按当前状态判定保护、减层或清空。
 ***************************************************************************/
bool ApplyEnemyAttackFocusLoss(BattleState& state, PlayerState& player,
                               const DamageRequest& request) {
  if (!player.isAlive()) return true;
  const auto loss = request.deferredFocusLoss ? *request.deferredFocusLoss
                                              : FocusLossAtHit(state, player);
  if (loss.mode == FocusMode::Protected) return true;
  const auto count = loss.mode == FocusMode::Reduce
                         ? std::optional<std::uint32_t>{loss.stacks}
                         : std::nullopt;
  return StatusSystem::Remove(state, player.entity, kFocusStatus, count) !=
         StatusResult::Fault;
}

/***************************************************************************
  函数名称：BeforeTurnCleanup
  功    能：构造轮末清理前的延迟伤害行为。
  输入参数：player：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：仅结算早于当前轮的命中，保留本轮新记录。
 ***************************************************************************/
std::unique_ptr<GameAction> BeforeTurnCleanup(PlayerId player) {
  return std::make_unique<SettleDeferredHits>(player);
}

/***************************************************************************
  函数名称：AfterNormalDraw
  功    能：构造常规抽牌后的佯攻行为。
  输入参数：player：玩家身份；registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：根据该席位保存的佯攻记录安排选牌和变牌。
 ***************************************************************************/
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player,
                                            const ContentRegistry* registry) {
  return std::make_unique<QueueFeints>(player, registry);
}

}  // namespace cts::battle::RoninCardRuntime
