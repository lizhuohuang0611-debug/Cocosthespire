/***************************************************************************
  文件名称：ActionQueueTests.cpp
  功    能：验证行为队列相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 ActionQueue、TestSupport 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：QueueProbeAction
  功    能：封装队列探针所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，通过上下文访问当前战斗。
 ***************************************************************************/
class QueueProbeAction final : public battle::GameAction {
 public:
  /***************************************************************************
    函数名称：QueueProbeAction
    功    能：初始化 QueueProbeAction 对象，接收destroyed。
    输入参数：destroyed：数值参数。
    返 回 值：无。
    说    明：由 QueueProbeAction 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit QueueProbeAction(int& destroyed) : destroyed_(destroyed) {}
  /***************************************************************************
    函数名称：~QueueProbeAction
    功    能：结束 QueueProbeAction 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：覆写基类的 ~QueueProbeAction 接口。
   ***************************************************************************/
  ~QueueProbeAction() override { ++destroyed_; }

  /***************************************************************************
    函数名称：advance
    功    能：推进队列探针的当前步骤。
    输入参数：未命名的行为上下文：本步不访问战斗状态；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：覆写基类的 advance 接口。
   ***************************************************************************/
  battle::StepResult advance(battle::ActionContext&,
                             const battle::ResumeInput&) override {
    return battle::StepCompleted{};
  }

 private:
  int& destroyed_;
};

}  // namespace

/***************************************************************************
  函数名称：runActionQueueTests
  功    能：执行行为队列测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 check、queue.popFront、queue.pushBack。
 ***************************************************************************/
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
