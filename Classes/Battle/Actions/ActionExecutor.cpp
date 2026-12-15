#include "Battle/Actions/ActionExecutor.h"

#include <stdexcept>
#include <utility>

#include "Battle/Actions/ActionContext.h"

namespace cts::battle
{

  ActionExecutor::ActionExecutor(BattleState &state, std::size_t step_limit)
      : state_(state), step_limit_(step_limit)
  {
    if (step_limit_ == 0)
    {
      throw std::invalid_argument("Step limit must be positive");
    }
  }

  void ActionExecutor::begin(std::unique_ptr<GameAction> root)
  {
    if (active_ || fault_)
    {
      throw std::logic_error("Executor is busy or stopped");
    }
    queue_.pushBack(std::move(root));
    steps_ = 0;
    active_ = true;
  }

  void ActionExecutor::PromoteNext()
  {
    if (!queue_.empty())
    {
      return;
    }

    // 最内层计划优先；一个兄弟行为及其全部后续步骤完成后，
    // 才能展开同一父步骤登记的下一个兄弟行为。
    while (!plans_.empty())
    {
      auto &plan = plans_.back();
      if (plan.next == plan.actions.size())
      {
        plans_.pop_back();
        continue;
      }
      queue_.pushBack(std::move(plan.actions[plan.next]));
      ++plan.next;
      return;
    }
  }

  void ActionExecutor::Fail(ActionFaultCode code) noexcept
  {
    fault_ = code;
    current_.reset();
    queue_.clear();
    plans_.clear();
    active_ = false;
  }

  ExecutorState ActionExecutor::runUntilBlocked()
  {
    if (running_)
    {
      throw std::logic_error("Executor cannot be reentered");
    }
    if (fault_)
    {
      return ExecutorState::Stopped;
    }

    running_ = true;
    try
    {
      while (active_)
      {
        PromoteNext();
        current_ = queue_.popFront();
        if (!current_)
        {
          active_ = false;
          break;
        }
        if (steps_ >= step_limit_)
        {
          Fail(ActionFaultCode::StepLimit);
          break;
        }
        ++steps_;

        // 后续行为先暂存在本次步骤的局部计划，避免执行过程重入。
        std::vector<std::unique_ptr<GameAction>> follow_ups;
        ActionContext context(state_, follow_ups);
        const ResumeInput input{std::monostate{}};
        const StepResult result = current_->advance(context, input);
        if (const auto *fault = std::get_if<ActionFault>(&result))
        {
          // 当前步骤失败时不提交它登记的后续行为。
          Fail(fault->code);
          break;
        }

        // 当前行为结束不等于整条链结束。其子计划仍待展开。
        current_.reset();
        if (!follow_ups.empty())
        {
          plans_.push_back(FollowUpPlan{std::move(follow_ups), 0});
        }
      }
    }
    catch (...)
    {
      // 意外异常属于内部故障，不允许继续使用可能不一致的状态。
      // 已写入的状态不回滚；后续发布机制负责保留最后公开快照。
      Fail(ActionFaultCode::StateInvariant);
    }
    running_ = false;
    return fault_ ? ExecutorState::Stopped : ExecutorState::Idle;
  }

  std::optional<ActionFaultCode> ActionExecutor::lastFault() const
  {
    return fault_;
  }

} // namespace cts::battle
