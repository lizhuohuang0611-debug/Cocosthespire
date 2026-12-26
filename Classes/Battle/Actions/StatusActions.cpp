/***************************************************************************
  文件名称：StatusActions.cpp
  功    能：实现状态行为与毒伤、普通伤害的依赖关系。
  调用关系：由 ActionExecutor 推进；调用 StatusSystem 和已有 DamageAction。
  说    明：中毒只在行动起点触发；原伤害规则负责格挡、死亡与胜负。
 ***************************************************************************/

#include "Battle/Actions/StatusActions.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Systems/EventRelicRuntime.h"
#include "Battle/Actions/ResourceActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：Fault
  功    能：构造统一状态不变量故障。
  输入参数：无。
  返 回 值：ActionFault。
  说    明：执行器停止本场。
 ***************************************************************************/
StepResult Fault() { return ActionFault{ActionFaultCode::StateInvariant}; }

/***************************************************************************
  函数名称：Result
  功    能：将状态规则层的结果转换为行为结果。
  输入参数：result：状态变更结果。
  返 回 值：完成或故障。
  说    明：正常跳过不取消整条根链。
 ***************************************************************************/
StepResult Result(StatusResult result) {
  if (result == StatusResult::Fault) {
    return Fault();
  }
  return StepCompleted{};
}

// 轮末的其他行为可能先改变层数，不能在 TurnManager 登记计划时提前取值。
class PlatingAction final : public GameAction {
 public:
  explicit PlatingAction(EntityId target) : target_(target) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    const auto stacks = StatusSystem::Stacks(state, target_, kPlatingStatus);
    if (!stacks) return Fault();
    if (*stacks > 0) {
      context.scheduleFollowUp(std::make_unique<GainBlockAction>(target_, *stacks));
      context.scheduleFollowUp(std::make_unique<RemoveStatusAction>(target_, kPlatingStatus, 1));
    }
    return StepCompleted{};
  }

 private:
  EntityId target_;
};
}  // namespace

void QueuePlating(ActionContext& context, EntityId target) {
  context.scheduleFollowUp(std::make_unique<PlatingAction>(target));
}

/***************************************************************************
  函数名称：ApplyStatusAction::ApplyStatusAction
  功    能：保存施加状态的参数。
  输入参数：source/target：来源和目标；type：类型；stacks：数量。
  返 回 值：无。
  说    明：不修改状态。
 ***************************************************************************/
ApplyStatusAction::ApplyStatusAction(std::optional<EntityId> source,
                                     EntityId target, StatusTypeId type,
                                     std::int32_t stacks)
    : source_(source), target_(target), type_(type), stacks_(stacks) {}

/***************************************************************************
  函数名称：ApplyStatusAction::advance
  功    能：应用状态叠加规则。
  输入参数：context：权威状态；恢复输入不用。
  返 回 值：完成、取消或故障。
  说    明：终局不再执行普通状态变更。
 ***************************************************************************/
StepResult ApplyStatusAction::advance(ActionContext& context,
                                      const ResumeInput&) {
  if (BattleLifecycle::IsClosed(context.state())) {
    return StepCancelChain{};
  }
  auto& state = context.state();
  bool debuffApplied = false;
  const auto applied = StatusSystem::Apply(state, source_, target_, type_, stacks_, &debuffApplied);
  if (applied != StatusResult::Changed) return Result(applied);
  if (type_ == kFocusStatus && stacks_ > 0)
    QueueCardTriggers(context, target_, CardTiming::GainedFocus);
  if (debuffApplied && source_ && state.findEnemy(target_)) {
    QueueCardTriggers(context, *source_, CardTiming::AppliedDebuff, target_);
    if (type_ == kVulnerableStatus)
      QueueCardTriggers(context, *source_, CardTiming::AppliedVulnerable, target_);
  }
  return StepCompleted{};
}

/***************************************************************************
  函数名称：StatusDamageAction::StatusDamageAction
  功    能：保存普通攻击参数。
  输入参数：actor/target：实体；base：基础值；kind：伤害种类。
  返 回 值：无。
  说    明：只允许 Attack；保留默认构造参数以兼容现有调用。
 ***************************************************************************/
StatusDamageAction::StatusDamageAction(EntityId actor, EntityId target,
                                       std::int32_t base, DamageKind kind, bool card_attack,
                                       int focus_multiplier)
    : actor_(actor), target_(target), base_(base), kind_(kind), card_attack_(card_attack),
      focus_multiplier_(focus_multiplier) {}

/***************************************************************************
  函数名称：StatusDamageAction::advance
  功    能：读取实时状态，登记原伤害动作。
  输入参数：context：战斗；恢复输入不用。
  返 回 值：完成、取消或故障。
  说    明：不直接扣 HP；原 DamageAction 继续处理格挡和终局。
 ***************************************************************************/
StepResult StatusDamageAction::advance(ActionContext& context,
                                       const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) {
    return StepCancelChain{};
  }
  if (kind_ != DamageKind::Attack) {
    return Fault();
  }
  // 先区分不存在的 ID 与正常死亡，避免对死亡目标计算溢出伤害。
  const auto actor_alive = StatusSystem::IsAlive(state, actor_);
  const auto target_alive = StatusSystem::IsAlive(state, target_);
  if (!actor_alive || !target_alive || base_ < 0) {
    return Fault();
  }
  if (!*actor_alive || !*target_alive) {
    for (auto& player : state.players) if (player.entity == actor_) player.lastDamage.reset();
    return StepCompleted{};
  }
  const auto amount = StatusSystem::AttackAmount(state, actor_, target_, base_, focus_multiplier_);
  if (!amount) {
    return Fault();
  }
  // Measure the status contribution per attack segment, before block and card
  // relic modifiers. CardAttackDamage mutates one-shot relic state; call it only once.
  if (const auto aid = StatusSystem::TeammateAttackAid(state, actor_, target_, base_, focus_multiplier_);
      aid && (aid->prevented > 0 || aid->bonus > 0)) {
    context.events().Record(AllyAttackAssistEvent{aid->player, aid->prevented, aid->bonus});
  }
  const auto damage = card_attack_ ? EventRelicRuntime::CardAttackDamage(state, actor_, target_, *amount) : *amount;
  context.scheduleFollowUp(std::make_unique<DamageAction>(actor_, target_, damage));
  return StepCompleted{};
}

/***************************************************************************
  函数名称：PoisonTickAction::PoisonTickAction
  功    能：保存中毒实体。
  输入参数：target：实体。
  返 回 值：无。
  说    明：不提前取层数。
 ***************************************************************************/
PoisonTickAction::PoisonTickAction(EntityId target) : target_(target) {}

/***************************************************************************
  函数名称：PoisonTickAction::advance
  功    能：按实时层数登记毒伤及衰减。
  输入参数：context：战斗；恢复输入不用。
  返 回 值：完成、取消或故障。
  说    明：毒伤无攻击者修正、绕过格挡；死亡后不衰减。
 ***************************************************************************/
StepResult PoisonTickAction::advance(ActionContext& context,
                                     const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) {
    return StepCancelChain{};
  }
  const auto stacks = StatusSystem::Stacks(state, target_, kPoisonStatus);
  if (!stacks) {
    return Fault();
  }
  if (*stacks == 0) {
    return StepCompleted{};
  }
  const auto effective = StatusSystem::EffectiveStacks(state, target_, kPoisonStatus);
  if (!effective) return Fault();
  if (*effective == 0) {
    // 打盹时不产生毒伤或额外触媒结算，但正常行动时仍衰减一层。
    return StatusSystem::Decay(state, target_, kPoisonStatus) == StatusResult::Fault
        ? Fault() : StepResult{StepCompleted{}};
  }
  // 仅首段汇总存活玩家的触媒。每次仅接续一段，减层后重读，死亡或无毒即止。
  std::int64_t extra = remaining_.value_or(0);
  if (!remaining_ && state.findEnemy(target_)) {
    for (const auto& player : state.players) {
      if (player.isAlive()) extra += player.extraPoisonTicks;
    }
  }
  // 多来源毒层不归为某个单一攻击者，避免误用攻击修正或烧血规则。
  context.scheduleFollowUp(std::make_unique<DamageAction>(
      std::nullopt, target_, *effective, DamageKind::Poison));
  context.scheduleFollowUp(std::make_unique<RemoveStatusAction>(target_, kPoisonStatus, 1));
  if (extra > 0) {
    auto next = std::make_unique<PoisonTickAction>(target_);
    next->remaining_ = extra - 1;
    context.scheduleFollowUp(std::move(next));
  }
  return StepCompleted{};
}

/***************************************************************************
  函数名称：DecayTimedStatusesAction::DecayTimedStatusesAction
  功    能：保存持续型状态归属。
  输入参数：target：实体。
  返 回 值：无。
  说    明：实际衰减在自身行动结束。
 ***************************************************************************/
DecayTimedStatusesAction::DecayTimedStatusesAction(EntityId target)
    : target_(target) {}

/***************************************************************************
  函数名称：DecayTimedStatusesAction::advance
  功    能：衰减虚弱和易伤。
  输入参数：context：真实状态；恢复输入不用。
  返 回 值：完成、取消或故障。
  说    明：先检查记录，再分别减一；死亡者不参与。
 ***************************************************************************/
StepResult DecayTimedStatusesAction::advance(ActionContext& context,
                                              const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) {
    return StepCancelChain{};
  }
  if (!StatusSystem::Stacks(state, target_, kWeakStatus) ||
      !StatusSystem::Stacks(state, target_, kVulnerableStatus) ||
      !StatusSystem::Stacks(state, target_, kFrailStatus)) {
    return Fault();
  }
  if (StatusSystem::Decay(state, target_, kWeakStatus) == StatusResult::Fault ||
      StatusSystem::Decay(state, target_, kVulnerableStatus) == StatusResult::Fault ||
      StatusSystem::Decay(state, target_, kFrailStatus) == StatusResult::Fault ||
      StatusSystem::Decay(state, target_, kRendStatus) == StatusResult::Fault ||
      StatusSystem::Remove(state, target_, kTemporaryStrengthStatus, std::nullopt) == StatusResult::Fault ||
      StatusSystem::Remove(state, target_, kTemporaryDexterityStatus, std::nullopt) == StatusResult::Fault) {
    return Fault();
  }
  const auto regeneration = StatusSystem::Stacks(state, target_, kRegenerationStatus);
  if (!regeneration) return Fault();
  if (*regeneration > 0) {
    if (auto* enemy = state.findEnemy(target_)) {
      if (enemy->hp > enemy->maxHp) return Fault();
      enemy->hp += std::min(*regeneration, enemy->maxHp - enemy->hp);
      if (StatusSystem::Decay(state, target_, kRegenerationStatus) == StatusResult::Fault) return Fault();
    } else {
      context.scheduleFollowUp(std::make_unique<HealAction>(target_, *regeneration));
      context.scheduleFollowUp(std::make_unique<RemoveStatusAction>(target_, kRegenerationStatus, 1));
    }
  }
  return StepCompleted{};
}

}  // namespace cts::battle
