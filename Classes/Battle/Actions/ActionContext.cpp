/***************************************************************************
  文件名称：ActionContext.cpp
  功    能：实现向当前行为提供状态、事件及后续步骤登记入口。
  调用关系：ActionExecutor、ChoiceActions、DamageAction 引用本文件的实现，
            主要使用 BattleState 中的声明。
  说    明：对应 ActionContext.h 的接口，文件内辅助逻辑服务于向当前行为提供状态、事件及后续步骤登记入口。
 ***************************************************************************/
// 文件职责：实现上下文的构造、战斗状态访问和后续行为登记。
// 调用关系：ActionExecutor 构造 ActionContext，具体行为调用它的
// state() 和 scheduleFollowUp()。本文件只登记行为，不负责运行行为。

#include "Battle/Actions/ActionContext.h"

#include <stdexcept>
#include <utility>

#include "Model/BattleState.h"

namespace cts::battle {

/***************************************************************************
  函数名称：ActionContext::ActionContext
  功    能：初始化 ActionContext 对象，接收状态、后续ups。
  输入参数：state：战斗状态，通过引用传入；follow_ups：当前步骤登记的后续行为。
  返 回 值：无。
  说    明：由 ActionContext 提供，使用当前实例的状态。
 ***************************************************************************/
ActionContext::ActionContext(
    BattleState& state, std::vector<std::unique_ptr<GameAction>>& follow_ups)
    // 初始化引用，将两个成员分别绑定到执行器传入的原始对象。
    : state_(state), follow_ups_(follow_ups) {}

/***************************************************************************
  函数名称：ActionContext::state
  功    能：访问执行器绑定的战斗状态。
  输入参数：无。
  返 回 值：本场 BattleState 的引用。
  说    明：仅在当前行为步骤中使用该引用。
 ***************************************************************************/
BattleState& ActionContext::state() { return state_; }

/***************************************************************************
  函数名称：ActionContext::events
  功    能：访问当前战斗的事件收集器。
  输入参数：无。
  返 回 值：BattleEventDispatcher 的引用。
  说    明：行为通过该入口记录已经生效的变化。
 ***************************************************************************/
BattleEventDispatcher& ActionContext::events() { return state_.events; }

/***************************************************************************
  函数名称：ActionContext::scheduleFollowUp
  功    能：登记当前行为派生的后续步骤。
  输入参数：action：待执行的行为，按值移交所有权。
  返 回 值：无。
  说    明：执行器在本步成功完成后展开计划。
 ***************************************************************************/
void ActionContext::scheduleFollowUp(std::unique_ptr<GameAction> action) {
  if (!action) {
    throw std::invalid_argument("Cannot schedule a null action");
  }
  // unique_ptr 只能有一个所有者。move 将所有权交给列表，
  // 不会复制或执行实际的 GameAction 对象。
  follow_ups_.push_back(std::move(action));
}

}  // namespace cts::battle
