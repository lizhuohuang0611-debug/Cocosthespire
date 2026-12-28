/***************************************************************************
  文件名称：StatusActions.h
  功    能：声明用于执行状态施加、中毒伤害及限时状态衰减的接口和数据类型。
  调用关系：EffectResolver、TurnManager创建；ActionExecutor推进。
  说    明：所有动作保存ID、数值，不缓存实体指针。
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
/***************************************************************************
  函数名称：PreviewPoisonDamage
  功    能：取得预览中毒伤害。
  输入参数：state：战斗状态；target：实体编号。
  返 回 值：预览中毒伤害。
  说    明：用于战斗规则中的执行状态施加、中毒伤害及限时状态衰减。
 ***************************************************************************/
int PreviewPoisonDamage(const BattleState& state, EntityId target);

// 轮末实际结算时读取覆甲，先获非卡牌格挡，再衰减一层。
/***************************************************************************
  函数名称：QueuePlating
  功    能：队列金属化。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；target：实体编号。
  返 回 值：无。
  说    明：用于战斗规则中的执行状态施加、中毒伤害及限时状态衰减。
 ***************************************************************************/
void QueuePlating(ActionContext& context, EntityId target);

/***************************************************************************
  类型名称：ApplyStatusAction
  功    能：施加状态。
  说    明：保存来源、目标、类型和新增层数；实际修改由StatusSystem完成。
 ***************************************************************************/
class ApplyStatusAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ApplyStatusAction
    功    能：保存行为所需的参数。
    输入参数：source：操作来源；target：实体编号；type：状态类型编号；stacks：本次涉及的状态层数。
    返 回 值：无。
    说    明：构造时不修改真实状态。
   ***************************************************************************/
  ApplyStatusAction(std::optional<EntityId> source, EntityId target,
                    StatusTypeId type, std::int32_t stacks);

  /***************************************************************************
    函数名称：advance
    功    能：计算步骤结果中的施加状态。
    输入参数：context：权威战斗；input：首次执行标记、选择结果或跳过标记。
    返 回 值：完成、取消或故障。
    说    明：保存来源、目标、类型和新增层数；实际修改由StatusSystem完成。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  std::optional<EntityId> source_;
  EntityId target_;
  StatusTypeId type_;
  std::int32_t stacks_;
};

/***************************************************************************
  类型名称：StatusDamageAction
  功    能：普通攻击伤害修正。
  说    明：执行时读取实时状态，然后登记原DamageAction；禁止用于中毒或烧血。
 ***************************************************************************/
class StatusDamageAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：StatusDamageAction
    功    能：保存行为所需的参数。
    输入参数：actor：发起效果的实体编号；target：实体编号；base：修正前的基础值；kind：本次操作的类别，
              默认为 DamageKind::Attack；card_attack：是否按卡牌攻击处理，
              默认为 false；focus_multiplier：专注的修正倍率，默认为 1。
    返 回 值：无。
    说    明：构造时不修改真实状态。
   ***************************************************************************/
  StatusDamageAction(EntityId actor, EntityId target, std::int32_t base,
                     DamageKind kind = DamageKind::Attack,
                     bool card_attack = false, int focus_multiplier = 1);

  /***************************************************************************
    函数名称：advance
    功    能：普通攻击伤害修正。
    输入参数：context：权威战斗；input：首次执行标记、选择结果或跳过标记。
    返 回 值：完成、取消或故障。
    说    明：执行时读取实时状态，然后登记原DamageAction；禁止用于中毒或烧血。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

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
  /***************************************************************************
    类型名称：Trigger
    功    能：保存行为所需的参数。
    说    明：构造时不修改真实状态。
   ***************************************************************************/
  enum class Trigger { Natural, Extra };
  /***************************************************************************
    函数名称：PoisonTickAction
    功    能：初始化 PoisonTickAction 对象，接收目标、触发器。
    输入参数：target：实体编号；trigger：触发器，默认为 Trigger::Natural。
    返 回 值：无。
    说    明：由 PoisonTickAction 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  explicit PoisonTickAction(EntityId target,
                            Trigger trigger = Trigger::Natural);

  /***************************************************************************
    函数名称：advance
    功    能：实体行动起点的中毒结算。
    输入参数：context：权威战斗；input：首次执行标记、选择结果或跳过标记。
    返 回 值：完成、取消或故障。
    说    明：按当前毒层登记PoisonDamageAction，再登记存活者减一层。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  EntityId target_;
  Trigger trigger_;
  // 空值为初次触发，0 表示最后一段；不按触媒数一次分配整批行为。
  std::optional<std::int64_t> remaining_;
};

/***************************************************************************
  类型名称：DecayTimedStatusesAction
  功    能：实体行动结束时持续型状态衰减。
  说    明：虚弱、易伤分别减一层；力量和中毒不在这里衰减。
 ***************************************************************************/
class DecayTimedStatusesAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：DecayTimedStatusesAction
    功    能：保存行为所需的参数。
    输入参数：target：实体编号。
    返 回 值：无。
    说    明：构造时不修改真实状态。
   ***************************************************************************/
  explicit DecayTimedStatusesAction(EntityId target);

  /***************************************************************************
    函数名称：advance
    功    能：实体行动结束时持续型状态衰减。
    输入参数：context：权威战斗；input：首次执行标记、选择结果或跳过标记。
    返 回 值：完成、取消或故障。
    说    明：虚弱、易伤分别减一层；力量和中毒不在这里衰减。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  EntityId target_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_STATUSACTIONS_H_
