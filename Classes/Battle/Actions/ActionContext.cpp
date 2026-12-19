// 文件职责：实现上下文的构造、战斗状态访问和后续行为登记。
// 调用关系：ActionExecutor 构造 ActionContext，具体行为调用它的
// state() 和 scheduleFollowUp()。本文件只登记行为，不负责运行行为。

#include "Battle/Actions/ActionContext.h"

#include <stdexcept>
#include <utility>

#include "Model/BattleState.h"

namespace cts::battle {

ActionContext::ActionContext(
    BattleState& state, std::vector<std::unique_ptr<GameAction>>& follow_ups)
    // 初始化引用，将两个成员分别绑定到执行器传入的原始对象。
    : state_(state), follow_ups_(follow_ups) {}

BattleState& ActionContext::state() { return state_; }

BattleEventDispatcher& ActionContext::events() { return state_.events; }

void ActionContext::scheduleFollowUp(std::unique_ptr<GameAction> action) {
  if (!action) {
    throw std::invalid_argument("Cannot schedule a null action");
  }
  // unique_ptr 只能有一个所有者。move 将所有权交给列表，
  // 不会复制或执行实际的 GameAction 对象。
  follow_ups_.push_back(std::move(action));
}

}  // namespace cts::battle
