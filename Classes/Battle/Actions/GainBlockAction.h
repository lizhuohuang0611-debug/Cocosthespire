/***************************************************************************
  文件名称：GainBlockAction.h
  功    能：声明用于根据目标和效果参数结算格挡的接口和数据类型。
  调用关系：EffectResolver创建；ActionExecutor调用advance。
  说    明：仅修改当前目标格挡，不清除格挡或扣除能量。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GAINBLOCKACTION_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GAINBLOCKACTION_H_

#include <cstdint>

#include "Battle/Actions/GameAction.h"
#include "Common/Ids.h"

namespace cts::battle {

/***************************************************************************
  类型名称：GainBlockAction
  功    能：封装一个已解析的格挡效果。
  说    明：仅保存实体ID与数值，执行时按ID查找真实实体。
 ***************************************************************************/
class GainBlockAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：GainBlockAction
    功    能：保存目标和格挡量。
    输入参数：target：目标实体；amount：本次数值变化量；card_modifier：是否应用卡牌修正，
              默认为 false。
    返 回 值：无。
    说    明：构造不修改战斗状态。
   ***************************************************************************/
  GainBlockAction(EntityId target, std::int32_t amount,
                  bool card_modifier = false);

  /***************************************************************************
    函数名称：advance
    功    能：验证并增加目标的格挡。
    输入参数：context：真实战斗；input：首次执行标记、选择结果或跳过标记。
    返 回 值：完成、正常取消或内部故障。
    说    明：死亡目标跳过；负数、溢出或重复实体ID为故障。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  EntityId target_;
  std::int32_t amount_;
  bool card_modifier_;  // 仅卡牌格挡应用敏捷与脆弱。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GAINBLOCKACTION_H_
