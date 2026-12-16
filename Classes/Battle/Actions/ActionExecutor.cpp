// 文件职责：实现行为链的调度算法、对象释放和故障处理。
// 调用关系：begin() 接收根行为，runUntilBlocked() 调用队列取出行为，
// 为行为构造 ActionContext 并调用 advance()；随后根据结果继续或停止。
// 后续计划栈保证某个效果及其派生行为完成后才执行下一个效果。

#include "Battle/Actions/ActionExecutor.h"

#include <stdexcept>
#include <utility>

#include "Battle/Actions/ActionContext.h"

namespace cts::battle {

ActionExecutor::ActionExecutor(BattleState& state, std::size_t step_limit)
    : state_(state), step_limit_(step_limit) {
  if (step_limit_ == 0) {
    throw std::invalid_argument("Step limit must be positive");
  }
}

void ActionExecutor::begin(std::unique_ptr<GameAction> root) {
  // 一次只接受一条根行为链；出错停止后也不能开始新链。
  if (active_ || fault_) {
    throw std::logic_error("Executor is busy or stopped");
  }
  // 接管根行为。此时仅准备执行，尚未修改 BattleState。
  queue_.pushBack(std::move(root));
  steps_ = 0;
  active_ = true;
}

void ActionExecutor::PromoteNext() {
  // 已有可执行行为时先运行它，不能越过 FIFO 中的行为。
  if (!queue_.empty()) {
    return;
  }

  // 最内层计划优先；一个兄弟行为及其全部后续步骤完成后，
  // 才能展开同一父步骤登记的下一个兄弟行为。
  while (!plans_.empty()) {
    // 读取栈顶（最近产生的计划），而不是复制计划中的智能指针。
    auto& plan = plans_.back();
    if (plan.next == plan.actions.size()) {
      // 该层所有行为都已取走，而且其子计划已完成；返回上一层。
      plans_.pop_back();
      continue;
    }
    // 一次只放入一个行为，防止后面的兄弟行为抢在其派生效果之前。
    queue_.pushBack(std::move(plan.actions[plan.next]));
    ++plan.next;
    return;
  }
}

void ActionExecutor::Fail(ActionFaultCode code) noexcept {
  // 保存错误原因。清空所有持有行为的容器即释放对应对象，
  // 因此后续 runUntilBlocked() 不会继续执行原行为链。
  fault_ = code;
  current_.reset();
  queue_.clear();
  plans_.clear();
  active_ = false;
}

ExecutorState ActionExecutor::runUntilBlocked() {
  if (running_) {
    throw std::logic_error("Executor cannot be reentered");
  }
  if (fault_) {
    return ExecutorState::Stopped;
  }

  // 从这里开始禁止重入，直到本次推进函数返回。
  running_ = true;
  try {
    while (active_) {
      // 先展开一个满足前置条件的后续行为，再从 FIFO 取出。
      PromoteNext();
      current_ = queue_.popFront();
      // 队列和后续计划都没有剩余工作，整条链才真正完成。
      if (!current_) {
        active_ = false;
        break;
      }
      // 在调用下一行为之前检查上限，防止无限派生行为。
      if (steps_ >= step_limit_) {
        Fail(ActionFaultCode::StepLimit);
        break;
      }
      ++steps_;

      // 后续行为先暂存在本次步骤的局部计划，避免执行过程重入。
      std::vector<std::unique_ptr<GameAction>> follow_ups;
      // 上下文引用原始 BattleState 和本次局部列表，不复制状态。
      ActionContext context(state_, follow_ups);
      const ResumeInput input{std::monostate{}};
      // 多态调用：current_ 是 GameAction 指针，但实际运行具体子类。
      const StepResult result = current_->advance(context, input);
      if (const auto* fault = std::get_if<ActionFault>(&result)) {
        // 当前步骤失败时不提交它登记的后续行为。
        Fail(fault->code);
        break;
      }

      // 当前行为结束不等于整条链结束。其子计划仍待展开。
      current_.reset();
      if (!follow_ups.empty()) {
        // 将刚生成的后续行为整个压到栈顶；下轮先展开这层计划。
        plans_.push_back(FollowUpPlan{std::move(follow_ups), 0});
      }
    }
  } catch (...) {
    // 意外异常属于内部故障，不允许继续使用可能不一致的状态。
    // 已写入的状态不回滚；后续发布机制负责保留最后公开快照。
    Fail(ActionFaultCode::StateInvariant);
  }
  running_ = false;
  return fault_ ? ExecutorState::Stopped : ExecutorState::Idle;
}

std::optional<ActionFaultCode> ActionExecutor::lastFault() const {
  return fault_;
}

}  // namespace cts::battle
