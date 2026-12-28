/***************************************************************************
  文件名称：ActionQueue.cpp
  功    能：实现按先进先出次序移交可执行行为的所有权。
  调用关系：ActionExecutor 调用入队和出队接口，队列用 deque 持有 GameAction 对象。
  说    明：空行为入队时抛出 invalid_argument，出队先移走所有权再移除队首。
 ***************************************************************************/

#include "Battle/Actions/ActionQueue.h"

#include <stdexcept>
#include <utility>

namespace cts::battle {

/***************************************************************************
  函数名称：ActionQueue::pushBack
  功    能：将可执行行为移入队尾。
  输入参数：action：待执行的行为，按值移交所有权。
  返 回 值：无。
  说    明：队列接管所有权，空行为被拒绝。
 ***************************************************************************/
void ActionQueue::pushBack(std::unique_ptr<GameAction> action) {
  if (!action) {
    throw std::invalid_argument("Cannot enqueue a null action");
  }
  // 入队只转移所有权，不调用行为的 advance()。
  ready_.push_back(std::move(action));
}

/***************************************************************************
  函数名称：ActionQueue::popFront
  功    能：取出最早入队的可执行行为。
  输入参数：无。
  返 回 值：移交给调用方的行为对象，空队列返回 nullptr。
  说    明：取出后原队首从队列中删除。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：ActionQueue::empty
  功    能：检查是否还有可执行行为。
  输入参数：无。
  返 回 值：队列为空时为 true，否则为 false。
  说    明：只检查就绪队列，待展开的计划另由执行器维护。
 ***************************************************************************/
bool ActionQueue::empty() const { return ready_.empty(); }

/***************************************************************************
  函数名称：ActionQueue::clear
  功    能：释放所有尚未取出的行为。
  输入参数：无。
  返 回 值：无。
  说    明：清空 deque 时由 unique_ptr 销毁所持有的对象。
 ***************************************************************************/
void ActionQueue::clear() noexcept { ready_.clear(); }

}  // namespace cts::battle
