/***************************************************************************
  文件名称：ReshuffleAction.cpp
  功    能：实现将弃牌堆洗入抽牌堆并记录洗牌事件。
  调用关系：DrawCardsAction发现空抽牌堆且有有效需求时创建。
  说    明：通过DrawSystem操作牌区；不直接抽牌，后续续接由执行器推进。
 ***************************************************************************/

#include "Battle/Actions/ReshuffleAction.h"

#include "Battle/Actions/ActionContext.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Model/BattleState.h"

namespace cts::battle {

/***************************************************************************
  函数名称：ReshuffleAction::ReshuffleAction
  功    能：保存洗牌归属。
  输入参数：player：玩家ID。
  返 回 值：无。
  说    明：不在构造时消耗随机数。
 ***************************************************************************/
ReshuffleAction::ReshuffleAction(PlayerId player) : player_(player) {}

/***************************************************************************
  函数名称：ReshuffleAction::advance
  功    能：执行一次受检的洗牌。
  输入参数：context：战斗状态；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成或内部故障。
  说    明：正常跳过不停止整个战斗，非法牌区则停止执行器。
 ***************************************************************************/
StepResult ReshuffleAction::advance(ActionContext& context,
                                    const ResumeInput&) {
  std::vector<CardInstanceId> moved;
  const auto result = DrawSystem::Reshuffle(context.state(), player_, &moved);
  if (result == ShuffleResult::Shuffled) {
    const auto* seat = context.state().findPlayer(player_);
    if (seat) {
      QueueCardTriggers(context, seat->entity, CardTiming::Shuffled);
      EventRelicRuntime::QueueAfterReshuffle(context, player_, moved);
    }
  }
  if (result == ShuffleResult::Fault) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }
  return StepCompleted{};
}

}  // namespace cts::battle
