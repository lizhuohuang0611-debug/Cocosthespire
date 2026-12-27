// 文件职责：测试 FIFO、智能指针所有权、对象析构及非法入队处理。
// 调用关系：TestMain.cpp 调用 runActionQueueTests()；测试用行为只验证
// 队列，不实现任何正式游戏规则。

#include "Battle/Actions/ActionQueue.h"

#include <memory>
#include <stdexcept>
#include <utility>

#include "TestSupport.h"

namespace cts::test {
namespace {

// 测试专用行为，仅用于检查队列是否正确管理对象所有权。
class QueueProbeAction final : public battle::GameAction {
 public:
  explicit QueueProbeAction(int& destroyed) : destroyed_(destroyed) {}
  ~QueueProbeAction() override { ++destroyed_; }

  battle::StepResult advance(battle::ActionContext&,
                             const battle::ResumeInput&) override {
    return battle::StepCompleted{};
  }

 private:
  int& destroyed_;
};

}  // namespace

bool runActionQueueTests() {
  using battle::ActionQueue;
  bool passed = true;
  int destroyed = 0;
  ActionQueue queue;
  passed =
      check(queue.empty() && !queue.popFront(), "Empty action queue") && passed;

  // 创建两个独立行为，再观察入队、出队时指针所有权如何变化。
  auto first = std::make_unique<QueueProbeAction>(destroyed);
  auto second = std::make_unique<QueueProbeAction>(destroyed);
  // get() 只借用地址，不接管对象；用地址判断出队是否保持顺序。
  const auto* first_id = first.get();
  const auto* second_id = second.get();
  queue.pushBack(std::move(first));
  queue.pushBack(std::move(second));
  passed = check(!first && !second && !queue.empty(),
                 "Queue owns enqueued actions") &&
           passed;

  auto popped_first = queue.popFront();
  auto popped_second = queue.popFront();
  passed = check(popped_first.get() == first_id &&
                     popped_second.get() == second_id && queue.empty(),
                 "Queue preserves FIFO order") &&
           passed;
  passed = check(destroyed == 0, "Popped actions remain alive") && passed;

  // 直到持有行为的智能指针被释放，行为析构函数才会被调用。
  popped_first.reset();
  popped_second.reset();
  passed =
      check(destroyed == 2, "Virtual destruction releases actions") && passed;

  queue.pushBack(std::make_unique<QueueProbeAction>(destroyed));
  queue.clear();
  passed = check(queue.empty() && destroyed == 3,
                 "Queue clear releases pending actions") &&
           passed;

  bool rejected_null = false;
  try {
    queue.pushBack(nullptr);
  } catch (const std::invalid_argument&) {
    rejected_null = true;
  }
  passed = check(rejected_null && queue.empty(), "Queue rejects null action") &&
           passed;
  return passed;
}

}  // namespace cts::test
