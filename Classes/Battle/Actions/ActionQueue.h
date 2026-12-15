#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_QUEUE_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_QUEUE_H_

#include <deque>
#include <memory>

#include "Battle/Actions/GameAction.h"

namespace cts::battle {

// FIFO 队列只存放已具备前置条件的行为，并独占这些对象。
class ActionQueue {
 public:
  // 将非空行为的所有权转移至队尾；空行为将被拒绝。
  void pushBack(std::unique_ptr<GameAction> action);

  // 从队首取出行为并转移所有权；空队列返回 nullptr。
  std::unique_ptr<GameAction> popFront();

  bool empty() const;

  // 销毁尚未执行的行为，供故障清理使用。
  void clear() noexcept;

 private:
  std::deque<std::unique_ptr<GameAction>> ready_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_QUEUE_H_
