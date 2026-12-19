// 文件职责：定义保存可执行行为的 FIFO 队列。
// 调用关系：ActionExecutor 调用 pushBack() 放入行为、popFront() 取出
// 行为；故障时调用 clear() 销毁还没有运行的对象。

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

  // 检查是否还有可执行行为；不修改队列。
  bool empty() const;

  // 销毁尚未执行的行为，供故障清理使用。
  void clear() noexcept;

 private:
  // deque 支持高效地从队尾追加、从队首删除。unique_ptr 统一持有
  // 不同的派生行为对象；销毁智能指针会自动释放行为对象。
  std::deque<std::unique_ptr<GameAction>> ready_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_QUEUE_H_
