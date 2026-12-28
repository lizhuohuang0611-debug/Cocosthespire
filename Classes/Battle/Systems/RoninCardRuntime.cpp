/***************************************************************************
  文件名称：RoninCardRuntime.cpp
  功    能：实现处理浪人的延迟伤害、专注损失及回合触发。
  调用关系：DamageResolver、RoninCardRuntimeTests、PlayerState 引用本文件的实现，
            主要使用 ActionContext、ChoiceActions、DamageAction 中的声明。
  说    明：对应 RoninCardRuntime.h 的接口，文件内辅助逻辑服务于处理浪人的延迟伤害、专注损失及回合触发。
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
  功    能：为专注模式定义类型别名。
  说    明：对应 EnemyAttackFocusLoss::Mode，用于战斗规则中的专注模式。
 ***************************************************************************/
using FocusMode = EnemyAttackFocusLoss::Mode;

/***************************************************************************
  函数名称：FocusLossAtHit
  功    能：取得专注损失位于命中。
  输入参数：state：战斗状态；player：玩家状态。
  返 回 值：敌人攻击专注损失。
  说    明：用于战斗规则中的处理浪人的延迟伤害、专注损失及回合触发。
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
  功    能：封装结算延迟命中所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存编号。
 ***************************************************************************/
class SettleDeferredHits final : public GameAction {
 public:
  /***************************************************************************
    函数名称：SettleDeferredHits
    功    能：初始化 SettleDeferredHits 对象，接收编号。
    输入参数：id：玩家身份。
    返 回 值：无。
    说    明：由 SettleDeferredHits 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit SettleDeferredHits(PlayerId id) : id_(id) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进结算延迟命中的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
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
  功    能：封装应用佯攻所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存编号、替代项、上一。
 ***************************************************************************/
class ApplyFeint final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ApplyFeint
    功    能：初始化 ApplyFeint 对象，接收编号、注册表、替代项。
    输入参数：id：玩家身份；registry：供查找定义和规则的内容注册表；replacement：用于替换的条目；
              previous：上一。
    返 回 值：无。
    说    明：由 ApplyFeint 提供，使用当前实例的状态。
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
    功    能：推进应用佯攻的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、CardMutationSystem::Transform。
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
  功    能：封装选择攻击所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存编号、替代项。
 ***************************************************************************/
class ChooseAttack final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ChooseAttack
    功    能：初始化 ChooseAttack 对象，接收编号、注册表、替代项。
    输入参数：id：玩家身份；registry：供查找定义和规则的内容注册表；replacement：用于替换的条目。
    返 回 值：无。
    说    明：由 ChooseAttack 提供，使用当前实例的状态。
   ***************************************************************************/
  ChooseAttack(PlayerId id, const ContentRegistry& registry,
               CardGenerationEntry replacement)
      : id_(id), registry_(registry), replacement_(replacement) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进选择攻击的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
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
  功    能：封装队列佯攻所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存编号。
 ***************************************************************************/
class QueueFeints final : public GameAction {
 public:
  /***************************************************************************
    函数名称：QueueFeints
    功    能：初始化 QueueFeints 对象，接收编号、注册表。
    输入参数：id：玩家身份；registry：供查找定义和规则的内容注册表。
    返 回 值：无。
    说    明：由 QueueFeints 提供，使用当前实例的状态。
   ***************************************************************************/
  QueueFeints(PlayerId id, const ContentRegistry* registry)
      : id_(id), registry_(registry) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进队列佯攻的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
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
  功    能：检查触发器是否合法。
  输入参数：spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 ValidTransform。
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
  功    能：安装。
  输入参数：player：玩家状态，通过引用传入；spec：待解释的效果规格。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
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
  功    能：延迟敌人攻击。
  输入参数：state：战斗状态；player：玩家状态，通过引用传入；request：本次请求；amount：本次数值变化量。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 state.findEnemy、FocusLossAtHit。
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
  功    能：应用敌人攻击专注损失。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；request：本次请求。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 player.isAlive、FocusLossAtHit、StatusSystem::Remove。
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
  功    能：取得之前回合清理。
  输入参数：player：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：以 std::make_unique<SettleDeferredHits>(player) 为依据。
 ***************************************************************************/
std::unique_ptr<GameAction> BeforeTurnCleanup(PlayerId player) {
  return std::make_unique<SettleDeferredHits>(player);
}

/***************************************************************************
  函数名称：AfterNormalDraw
  功    能：取得之后常规抽牌。
  输入参数：player：玩家身份；registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的处理浪人的延迟伤害、专注损失及回合触发。
 ***************************************************************************/
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player,
                                            const ContentRegistry* registry) {
  return std::make_unique<QueueFeints>(player, registry);
}

}  // namespace cts::battle::RoninCardRuntime
