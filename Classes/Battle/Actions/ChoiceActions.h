/***************************************************************************
  文件名称：ChoiceActions.h
  功    能：声明用于在需要玩家选择时挂起行为并接收恢复输入的接口和数据类型。
  调用关系：RuntimeEffectSystem创建请求行为；执行器恢复并执行其移牌子行为。
  说    明：本人牌区可按定义或按房主已抽样的实际实例筛选。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_CHOICE_ACTIONS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_CHOICE_ACTIONS_H_

#include "Battle/Actions/GameAction.h"

namespace cts::battle {
/***************************************************************************
  类型名称：RequestChoiceAction
  功    能：在执行时请求选牌，恢复后登记移牌行为。
  说    明：使用实体ID查找归属席位，不保存容器指针。
 ***************************************************************************/
class RequestChoiceAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：RequestChoiceAction
    功    能：保存选择约束及去向。
    输入参数：actor：发起效果的实体编号；rule：限制候选和选择数量的规则；destination：目的牌区；
              allowed_definitions：允许出现的卡牌定义集合，默认为 std::nullopt；
              allowed_instances：允许选择的实例集合，默认为 std::nullopt；
              exclude_deck_bound：是否排除绑定永久牌组的牌，默认为 false。
    返 回 值：无。
    说    明：不提前生成候选。
   ***************************************************************************/
  RequestChoiceAction(
      EntityId actor, TargetRule rule, std::optional<CardZone> destination,
      std::optional<std::vector<CardDefinitionId>> allowed_definitions =
          std::nullopt,
      std::optional<std::vector<CardInstanceId>> allowed_instances =
          std::nullopt,
      bool exclude_deck_bound = false);
  /***************************************************************************
    函数名称：advance
    功    能：建立等待或消费可信恢复输入。
    输入参数：context：当前状态；input：首次执行标记、选择结果或跳过标记。
    返 回 值：等待、完成或故障。
    说    明：同一个对象恢复后不重新发起请求。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  EntityId actor_;
  TargetRule rule_;
  std::optional<CardZone> destination_;
  std::optional<std::vector<CardDefinitionId>> allowed_definitions_;
  std::optional<std::vector<CardInstanceId>> allowed_instances_;
  bool exclude_deck_bound_;
  bool requested_ = false;
  PlayerId owner_{};
};
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_CHOICE_ACTIONS_H_
