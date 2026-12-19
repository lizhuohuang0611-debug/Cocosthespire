/***************************************************************************
  文件名称：GainBlockAction.h
  功    能：表示一次增加格挡的行为。
  调用关系：EffectResolver 创建；ActionExecutor 调用 advance。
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
  说    明：仅保存实体 ID 与数值，执行时按 ID 查找真实实体。
 ***************************************************************************/
class GainBlockAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：GainBlockAction
    功    能：保存目标和格挡量。
    输入参数：target：目标实体；amount：格挡量。
    返 回 值：无。
    说    明：构造不修改战斗状态。
   ***************************************************************************/
  GainBlockAction(EntityId target, std::int32_t amount,
                  bool card_modifier = false);

  /***************************************************************************
    函数名称：advance
    功    能：验证并增加目标的格挡。
    输入参数：context：真实战斗；恢复输入不用。
    返 回 值：完成、正常取消或内部故障。
    说    明：死亡目标跳过；负数、溢出或重复实体 ID 为故障。
   ***************************************************************************/
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override;

 private:
  EntityId target_;
  std::int32_t amount_;
  bool card_modifier_;  // 仅卡牌格挡应用敏捷与脆弱。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GAINBLOCKACTION_H_
