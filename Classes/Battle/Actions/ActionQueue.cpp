// 文件职责：实现行为入队、出队、判空和清空操作。
// 调用关系：ActionExecutor 调用这些函数转移行为对象的所有权。
// 本文件不调用 advance()，也不直接修改任何战斗状态。

#include "Battle/Actions/ActionQueue.h"

#include <stdexcept>
#include <utility>

namespace cts::battle {

void ActionQueue::pushBack(std::unique_ptr<GameAction> action) {
  if (!action) {
    throw std::invalid_argument("Cannot enqueue a null action");
  }
  // 入队只转移所有权，不调用行为的 advance()。
  ready_.push_back(std::move(action));
}

std::unique_ptr<GameAction> ActionQueue::popFront() {
  if (ready_.empty()) {
    return nullptr;
  }

  // 必须先转移所有权，再移除容器中的空指针。
  // 取走指针后，队首只剩空智能指针；pop_front 不会销毁被取走的行为。
  auto action = std::move(ready_.front());
  ready_.pop_front();
  return action;
}

bool ActionQueue::empty() const { return ready_.empty(); }

void ActionQueue::clear() noexcept { ready_.clear(); }

}  // namespace cts::battle
