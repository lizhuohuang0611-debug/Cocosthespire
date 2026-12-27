/***************************************************************************
  文件名称：GroupEffectAction.h
  功    能：在实际执行时展开存活目标，支持独立随机单敌。
  调用关系：EffectResolver 创建，ActionExecutor 逐个执行子动作。
  说    明：只接受已校验基础规格，不允许递归解析或嵌套根链。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GROUP_EFFECT_ACTION_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GROUP_EFFECT_ACTION_H_
#include <utility>
#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentTypes.h"
namespace cts::battle {
/***************************************************************************
  类型名称：GroupEffectAction
  功    能：保存本段效果、施放者、初始命令目标与格挡修正标志。
  说    明：随机只在存在至少两个候选时推进；正常空目标跳过。
 ***************************************************************************/
class GroupEffectAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：GroupEffectAction / advance
    功    能：保存值；实际展开并登记子行为。
    输入参数：actor、spec、targets、card_modifier；context、input。
    返 回 值：构造无；完成或故障。
    说    明：不保存跨行为引用，不直接写伤害或状态。
   ***************************************************************************/
  GroupEffectAction(EntityId actor, PrimitiveEffectSpec spec,
                    std::vector<EntityId> targets, bool card_modifier,
                    bool card_attack = false)
      : actor_(actor),
        spec_(std::move(spec)),
        targets_(std::move(targets)),
        card_modifier_(card_modifier),
        card_attack_(card_attack) {}
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  EntityId actor_;
  PrimitiveEffectSpec spec_;
  std::vector<EntityId> targets_;
  bool card_modifier_, card_attack_;
};
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GROUP_EFFECT_ACTION_H_
