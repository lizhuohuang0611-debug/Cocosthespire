/***************************************************************************
  文件名称：StatusActions.h
  功    能：声明 P4 的状态及普通攻击修正行为。
  调用关系：EffectResolver、TurnManager 创建；ActionExecutor 推进。
  说    明：所有动作保存 ID、数值，不缓存实体指针。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_STATUSACTIONS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_STATUSACTIONS_H_

#include <cstdint>
#include <optional>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/BattleTypes.h"
#include "Model/StatusEffect.h"

namespace cts::battle {

struct BattleState;

// 估算按当前战况触发一次毒伤链时，目标当前生命条会失去的生命。
int PreviewPoisonDamage(const BattleState& state, EntityId target);

// 轮末实际结算时读取覆甲，先获非卡牌格挡，再衰减一层。
void QueuePlating(ActionContext& context, EntityId target);

/***************************************************************************
  类型名称：ApplyStatusAction
  功    能：施加状态
  说    明：保存来源、目标、类型和新增层数；实际修改由 StatusSystem 完成。
 ***************************************************************************/
class ApplyStatusAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ApplyStatusAction
    功    能：保存行为所需的参数。
    输入参数：std::optional<EntityId> source, EntityId target,
                          StatusTypeId type, std::int32_t stacks
    返 回 值：无。
    说    明：构造时不修改真实状态。
   ***************************************************************************/
  ApplyStatusAction(std::optional<EntityId> source, EntityId target,
                    StatusTypeId type, std::int32_t stacks);

  /***************************************************************************
    函数名称：advance
    功    能：施加状态
    输入参数：context：权威战斗；恢复输入不用。
    返 回 值：完成、取消或故障。
    说    明：保存来源、目标、类型和新增层数；实际修改由 StatusSystem 完成。
   ***************************************************************************/
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override;

 private:
  std::optional<EntityId> source_;
  EntityId target_;
  StatusTypeId type_;
  std::int32_t stacks_;
};

/***************************************************************************
  类型名称：StatusDamageAction
  功    能：普通攻击伤害修正
  说    明：执行时读取实时状态，然后登记原 DamageAction；禁止用于中毒或烧血。
 ***************************************************************************/
class StatusDamageAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：StatusDamageAction
    功    能：保存行为所需的参数。
    输入参数：EntityId actor, EntityId target, std::int32_t base,
                           DamageKind kind = DamageKind::Attack
    返 回 值：无。
    说    明：构造时不修改真实状态。
   ***************************************************************************/
  StatusDamageAction(EntityId actor, EntityId target, std::int32_t base,
                     DamageKind kind = DamageKind::Attack, bool card_attack = false,
                     int focus_multiplier = 1);

  /***************************************************************************
    函数名称：advance
    功    能：普通攻击伤害修正
    输入参数：context：权威战斗；恢复输入不用。
    返 回 值：完成、取消或故障。
    说    明：执行时读取实时状态，然后登记原 DamageAction；禁止用于中毒或烧血。
   ***************************************************************************/
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override;

 private:
  EntityId actor_;
  EntityId target_;
  std::int32_t base_;
  DamageKind kind_;
  bool card_attack_;
  int focus_multiplier_;
};

/***************************************************************************
  类型名称：PoisonTickAction
  功    能：实体行动起点或卡牌主动触发的中毒结算。
  说    明：每次独立结算当前层数并衰减；只有首段汇总触媒次数。
 ***************************************************************************/
class PoisonTickAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PoisonTickAction
    功    能：保存行为所需的参数。
    输入参数：EntityId target
    返 回 值：无。
    说    明：构造时不修改真实状态。
   ***************************************************************************/
  enum class Trigger { Natural, Extra };
  explicit PoisonTickAction(EntityId target, Trigger trigger = Trigger::Natural);

  /***************************************************************************
    函数名称：advance
    功    能：实体行动起点的中毒结算
    输入参数：context：权威战斗；恢复输入不用。
    返 回 值：完成、取消或故障。
    说    明：按当前毒层登记 Poison DamageAction，再登记存活者减一层。
   ***************************************************************************/
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override;

 private:
  EntityId target_;
  Trigger trigger_;
  // 空值为初次触发，0 表示最后一段；不按触媒数一次分配整批行为。
  std::optional<std::int64_t> remaining_;
};

/***************************************************************************
  类型名称：DecayTimedStatusesAction
  功    能：实体行动结束时持续型状态衰减
  说    明：虚弱、易伤分别减一层；力量和中毒不在这里衰减。
 ***************************************************************************/
class DecayTimedStatusesAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：DecayTimedStatusesAction
    功    能：保存行为所需的参数。
    输入参数：EntityId target
    返 回 值：无。
    说    明：构造时不修改真实状态。
   ***************************************************************************/
  explicit DecayTimedStatusesAction(EntityId target);

  /***************************************************************************
    函数名称：advance
    功    能：实体行动结束时持续型状态衰减
    输入参数：context：权威战斗；恢复输入不用。
    返 回 值：完成、取消或故障。
    说    明：虚弱、易伤分别减一层；力量和中毒不在这里衰减。
   ***************************************************************************/
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override;

 private:
  EntityId target_;
};


}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_STATUSACTIONS_H_
