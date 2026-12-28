/***************************************************************************
  文件名称：ReshuffleAction.h
  功    能：将弃牌堆洗入抽牌堆并记录洗牌事件。
  调用关系：EffectResolver或抽牌行为创建；ActionExecutor调用advance。
  说    明：抽牌流程在需要补充抽牌堆时安排该行为。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_RESHUFFLEACTION_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_RESHUFFLEACTION_H_

#include <cstdint>

#include "Battle/Actions/GameAction.h"
#include "Common/Ids.h"

namespace cts::battle {

/***************************************************************************
  类型名称：ReshuffleAction
  功    能：执行一次弃牌堆洗牌。
  说    明：只负责一次洗牌，不承担剩余张数。
 ***************************************************************************/
class ReshuffleAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ReshuffleAction
    功    能：执行一次弃牌堆洗牌。
    输入参数：player：玩家身份。
    返 回 值：无。
    说    明：只负责一次洗牌，不承担剩余张数。
   ***************************************************************************/
  explicit ReshuffleAction(PlayerId player);

  /***************************************************************************
    函数名称：advance
    功    能：执行本次牌堆步骤。
    输入参数：context：原始状态及后续计划；input：同步阶段不使用。
    返 回 值：StepCompleted或ActionFault。
    说    明：只登记后续行为，不直接调用执行器或其他行为的advance。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  PlayerId player_;  // 只能洗本人的弃牌堆。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_RESHUFFLEACTION_H_
