/***************************************************************************
  文件名称：GroupEffectAction.h
  功    能：按目标集合展开一组关联效果。
  调用关系：EffectResolver创建，ActionExecutor逐个执行子动作。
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
    函数名称：GroupEffectAction
    功    能：保存群体效果和原始目标列表。
    输入参数：actor：发起效果的实体编号；spec：待解释的效果规格；targets：按选择顺序提供的目标集合；
              card_modifier：是否应用卡牌修正；card_attack：是否按卡牌攻击处理，
              默认为 false。
    返 回 值：无。
    说    明：执行时依据目标绑定重新筛选实体。
   ***************************************************************************/
  GroupEffectAction(EntityId actor, PrimitiveEffectSpec spec,
                    std::vector<EntityId> targets, bool card_modifier,
                    bool card_attack = false)
      : actor_(actor),
        spec_(std::move(spec)),
        targets_(std::move(targets)),
        card_modifier_(card_modifier),
        card_attack_(card_attack) {}
  /***************************************************************************
    函数名称：advance
    功    能：展开群体效果的实际目标。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；input：首次执行标记、选择结果或跳过标记。
    返 回 值：完成、取消或内部故障。
    说    明：按存活状态和敌对目标限制过滤，随机选敌使用行动者的效果随机流。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  EntityId actor_;
  PrimitiveEffectSpec spec_;
  std::vector<EntityId> targets_;
  bool card_modifier_, card_attack_;
};
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GROUP_EFFECT_ACTION_H_
