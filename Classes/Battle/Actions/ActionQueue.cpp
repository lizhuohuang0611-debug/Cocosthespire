#include "Battle/Actions/ActionQueue.h"

#include <stdexcept>
#include <utility>

namespace cts::battle
{

  void ActionQueue::pushBack(std::unique_ptr<GameAction> action)
  {
    if (!action)
    {
      throw std::invalid_argument("Cannot enqueue a null action");
    }
    ready_.push_back(std::move(action));
  }

  std::unique_ptr<GameAction> ActionQueue::popFront()
  {
    if (ready_.empty())
    {
      return nullptr;
    }

    // 必须先转移所有权，再移除容器中的空指针。
    auto action = std::move(ready_.front());
    ready_.pop_front();
    return action;
  }

  bool ActionQueue::empty() const { return ready_.empty(); }

  void ActionQueue::clear() noexcept { ready_.clear(); }

} // namespace cts::battle
