/***************************************************************************
  文件名称：StatusActions.cpp
  功    能：实现执行状态施加、中毒伤害及限时状态衰减。
  调用关系：由ActionExecutor推进；调用StatusSystem和已有DamageAction。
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
  功    能：构造内部故障导致的中断结果。
  输入参数：无。
  返 回 值：状态为 Interrupted 的分派结果。
  说    明：调用方据此停止正常结算。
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

// 触媒只在一条毒伤链开始时汇总；玩家不会吃到触媒额外结算。
/***************************************************************************
  函数名称：ExtraPoisonTicks
  功    能：取得额外中毒结算次数。
  输入参数：state：战斗状态；target：实体编号。
  返 回 值：额外中毒结算次数。
  说    明：处理过程中调用 state.findEnemy、player.isAlive。
 ***************************************************************************/
std::int64_t ExtraPoisonTicks(const BattleState& state, EntityId target) {
  std::int64_t extra = 0;
  if (state.findEnemy(target)) {
    for (const auto& player : state.players)
      if (player.isAlive()) extra += player.extraPoisonTicks;
  }
  return extra;
}

constexpr int kPoisonDecayPerHit = 1;

// 轮末的其他行为可能先改变层数，不能在 TurnManager 登记计划时提前取值。
/***************************************************************************
  类型名称：PlatingAction
  功    能：封装金属化所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存目标。
 ***************************************************************************/
class PlatingAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PlatingAction
    功    能：初始化 PlatingAction 对象，接收目标。
    输入参数：target：实体编号。
    返 回 值：无。
    说    明：由 PlatingAction 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit PlatingAction(EntityId target) : target_(target) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进金属化的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、StatusSystem::Stacks。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    const auto stacks = StatusSystem::Stacks(state, target_, kPlatingStatus);
    if (!stacks) return Fault();
    if (*stacks > 0) {
      context.scheduleFollowUp(
          std::make_unique<GainBlockAction>(target_, *stacks));
      context.scheduleFollowUp(
          std::make_unique<RemoveStatusAction>(target_, kPlatingStatus, 1));
    }
    return StepCompleted{};
  }

 private:
  EntityId target_;
};
}  // namespace

/***************************************************************************
  函数名称：PreviewPoisonDamage
  功    能：取得预览中毒伤害。
  输入参数：state：战斗状态；target：实体编号。
  返 回 值：预览中毒伤害。
  说    明：处理过程中调用 BattleLifecycle::IsClosed、StatusSystem::EffectiveStacks、state.findEnemy。
 ***************************************************************************/
int PreviewPoisonDamage(const BattleState& state, EntityId target) {
  if (BattleLifecycle::IsClosed(state)) return 0;
  const auto stacks =
      StatusSystem::EffectiveStacks(state, target, kPoisonStatus).value_or(0);
  if (stacks <= 0) return 0;

  // 只推演伤害相关状态，沿用 DamageResolver 的上限和镜像转移规则，不推进行为、策略、随机数、遗物或事件。
  BattleState projected;
  if (state.findEnemy(target)) {
    projected.enemies = state.enemies;
  } else {
    const auto player = std::find_if(
        state.players.begin(), state.players.end(),
        [target](const auto& seat) { return seat.entity == target; });
    if (player == state.players.end()) return 0;
    auto& copy = projected.players.emplace_back();
    copy.entity = target;
    copy.hp = player->hp;
    copy.maxHp = player->maxHp;
    copy.block = player->block;
    copy.statuses = player->statuses;
  }

  auto extra = ExtraPoisonTicks(state, target);
  int total = 0;
  for (int amount = stacks; amount > 0; amount -= kPoisonDecayPerHit) {
    const auto damage = DamageResolver::Resolve(
        projected, {std::nullopt, target, amount, DamageKind::Poison});
    const auto* hit = std::get_if<DamageResult>(&damage);
    if (!hit || hit->skipped) break;
    total += hit->hp_lost;
    // 生命条耗尽时停止预测，包括巨龙清除中毒的情况。
    // 若本次未扣血，后续更小的伤害也无法突破同一上限。
    if (hit->target_died || hit->hp_lost == 0 || extra-- <= 0) break;
  }
  return total;
}

/***************************************************************************
  函数名称：QueuePlating
  功    能：队列金属化。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；target：实体编号。
  返 回 值：无。
  说    明：处理过程中调用 context.scheduleFollowUp。
 ***************************************************************************/
void QueuePlating(ActionContext& context, EntityId target) {
  context.scheduleFollowUp(std::make_unique<PlatingAction>(target));
}

/***************************************************************************
  函数名称：ApplyStatusAction::ApplyStatusAction
  功    能：保存施加状态的参数。
  输入参数：source：操作来源；target：实体编号；type：状态类型编号；stacks：本次涉及的状态层数。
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
  输入参数：context：权威状态；未命名的恢复输入：本步不读取选择结果。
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
  const auto applied = StatusSystem::Apply(state, source_, target_, type_,
                                           stacks_, &debuffApplied);
  if (applied != StatusResult::Changed) return Result(applied);
  if (type_ == kFocusStatus && stacks_ > 0)
    QueueCardTriggers(context, target_, CardTiming::GainedFocus);
  if (debuffApplied && source_ && state.findEnemy(target_)) {
    QueueCardTriggers(context, *source_, CardTiming::AppliedDebuff, target_);
    if (type_ == kVulnerableStatus)
      QueueCardTriggers(context, *source_, CardTiming::AppliedVulnerable,
                        target_);
  }
  return StepCompleted{};
}

/***************************************************************************
  函数名称：StatusDamageAction::StatusDamageAction
  功    能：保存普通攻击参数。
  输入参数：actor：发起效果的实体编号；target：实体编号；base：修正前的基础值；kind：伤害种类；
            card_attack：是否按卡牌攻击处理；focus_multiplier：专注的修正倍率。
  返 回 值：无。
  说    明：只允许Attack；保留默认构造参数以兼容现有调用。
 ***************************************************************************/
StatusDamageAction::StatusDamageAction(EntityId actor, EntityId target,
                                       std::int32_t base, DamageKind kind,
                                       bool card_attack, int focus_multiplier)
    : actor_(actor),
      target_(target),
      base_(base),
      kind_(kind),
      card_attack_(card_attack),
      focus_multiplier_(focus_multiplier) {}

/***************************************************************************
  函数名称：StatusDamageAction::advance
  功    能：读取实时状态，登记原伤害动作。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成、取消或故障。
  说    明：不直接扣HP；原DamageAction继续处理格挡和终局。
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
  const auto* target_enemy = state.findEnemy(target_);
  if (!*actor_alive || !*target_alive ||
      (target_enemy && target_enemy->dragonTransitionGuard)) {
    for (auto& player : state.players)
      if (player.entity == actor_) player.lastDamage.reset();
    return StepCompleted{};
  }
  const auto amount = StatusSystem::AttackAmount(state, actor_, target_, base_,
                                                 focus_multiplier_);
  if (!amount) {
    return Fault();
  }
  // 在格挡和卡牌遗物修正前，逐段计算状态贡献。CardAttackDamage 会消耗一次性遗物效果，只能调用一次。
  if (const auto aid = StatusSystem::TeammateAttackAid(
          state, actor_, target_, base_, focus_multiplier_);
      aid && (aid->prevented > 0 || aid->bonus > 0)) {
    context.events().Record(
        AllyAttackAssistEvent{aid->player, aid->prevented, aid->bonus});
  }
  const auto damage = card_attack_ ? EventRelicRuntime::CardAttackDamage(
                                         state, actor_, target_, *amount)
                                   : *amount;
  context.scheduleFollowUp(
      std::make_unique<DamageAction>(actor_, target_, damage));
  return StepCompleted{};
}

/***************************************************************************
  函数名称：PoisonTickAction::PoisonTickAction
  功    能：保存中毒实体。
  输入参数：target：实体编号；trigger：触发器。
  返 回 值：无。
  说    明：不提前取层数。
 ***************************************************************************/
PoisonTickAction::PoisonTickAction(EntityId target, Trigger trigger)
    : target_(target), trigger_(trigger) {}

/***************************************************************************
  函数名称：PoisonTickAction::advance
  功    能：按实时层数登记毒伤及衰减。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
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
  const auto effective =
      StatusSystem::EffectiveStacks(state, target_, kPoisonStatus);
  if (!effective) return Fault();
  if (*effective == 0) {
    // 沉睡时只衰减自然结算的一层；主动触毒和触媒追加均不消耗层数。
    if (trigger_ == Trigger::Extra) return StepCompleted{};
    return Result(StatusSystem::Remove(state, target_, kPoisonStatus,
                                       kPoisonDecayPerHit));
  }
  // 仅首段汇总存活玩家的触媒。每次仅接续一段，减层后重读，死亡或无毒即止。
  const std::int64_t extra =
      remaining_ ? *remaining_ : ExtraPoisonTicks(state, target_);
  // 多来源毒层不归为某个单一攻击者，避免误用攻击修正或烧血规则。
  context.scheduleFollowUp(std::make_unique<DamageAction>(
      std::nullopt, target_, *effective, DamageKind::Poison));
  context.scheduleFollowUp(std::make_unique<RemoveStatusAction>(
      target_, kPoisonStatus, kPoisonDecayPerHit));
  if (extra > 0) {
    auto next = std::make_unique<PoisonTickAction>(target_, Trigger::Extra);
    next->remaining_ = extra - 1;
    context.scheduleFollowUp(std::move(next));
  }
  return StepCompleted{};
}

/***************************************************************************
  函数名称：DecayTimedStatusesAction::DecayTimedStatusesAction
  功    能：保存持续型状态归属。
  输入参数：target：实体编号。
  返 回 值：无。
  说    明：实际衰减在自身行动结束。
 ***************************************************************************/
DecayTimedStatusesAction::DecayTimedStatusesAction(EntityId target)
    : target_(target) {}

/***************************************************************************
  函数名称：DecayTimedStatusesAction::advance
  功    能：衰减虚弱和易伤。
  输入参数：context：真实状态；未命名的恢复输入：本步不读取选择结果。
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
      StatusSystem::Decay(state, target_, kVulnerableStatus) ==
          StatusResult::Fault ||
      StatusSystem::Decay(state, target_, kFrailStatus) ==
          StatusResult::Fault ||
      StatusSystem::Decay(state, target_, kRendStatus) == StatusResult::Fault ||
      StatusSystem::Remove(state, target_, kTemporaryStrengthStatus,
                           std::nullopt) == StatusResult::Fault ||
      StatusSystem::Remove(state, target_, kTemporaryDexterityStatus,
                           std::nullopt) == StatusResult::Fault) {
    return Fault();
  }
  const auto regeneration =
      StatusSystem::Stacks(state, target_, kRegenerationStatus);
  if (!regeneration) return Fault();
  if (*regeneration > 0) {
    if (auto* enemy = state.findEnemy(target_)) {
      if (enemy->hp > enemy->maxHp) return Fault();
      // 按基础层数衰减，只缩放本次治疗量。
      const auto healing =
          ScaleEnemyValue(*regeneration, state.enemyScalingMultiplier);
      enemy->hp += std::min(healing, enemy->maxHp - enemy->hp);
      if (StatusSystem::Decay(state, target_, kRegenerationStatus) ==
          StatusResult::Fault)
        return Fault();
    } else {
      context.scheduleFollowUp(
          std::make_unique<HealAction>(target_, *regeneration));
      context.scheduleFollowUp(std::make_unique<RemoveStatusAction>(
          target_, kRegenerationStatus, 1));
    }
  }
  return StepCompleted{};
}

}  // namespace cts::battle
