/***************************************************************************
  文件名称：ActionExecutor.cpp
  功    能：实现调度、选择挂起恢复、正常取消及故障停止。
  调用关系：出牌入口启动根链；执行器构造上下文并调用行为。
  说    明：取消只清理未执行步骤；已生效效果保留，故障仍为 Stopped。
 ***************************************************************************/
#include "Battle/Actions/ActionExecutor.h"

#include <stdexcept>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Model/BattleState.h"

namespace cts::battle {

/***************************************************************************
  函数名称：ActionExecutor::ActionExecutor
  功    能：初始化引用和上限。
  输入参数：state：原始状态；step_limit：最大步数。
  返 回 值：无。
  说    明：零上限属于错误。
 ***************************************************************************/
ActionExecutor::ActionExecutor(BattleState& state, std::size_t step_limit)
    : state_(state), step_limit_(step_limit) {
  if (step_limit_ == 0) {
    throw std::invalid_argument("Step limit must be positive");
  }
}

/***************************************************************************
  函数名称：ActionExecutor::begin
  功    能：转移根行为所有权。
  输入参数：root：根行为。
  返 回 值：无。
  说    明：先检查空闲，再入队。
 ***************************************************************************/
void ActionExecutor::begin(std::unique_ptr<GameAction> root) {
  // 一次只接受一条根行为链；出错停止后也不能开始新链。
  if (!canBegin()) {
    throw std::logic_error("Executor is busy or stopped");
  }
  // 接管根行为。此时仅准备执行，尚未修改 BattleState。
  queue_.pushBack(std::move(root));
  steps_ = 0;
  active_ = true;
}

/***************************************************************************
  函数名称：ActionExecutor::PromoteNext
  功    能：按依赖顺序入队。
  输入参数：无。
  返 回 值：无。
  说    明：先处理最内层计划。
 ***************************************************************************/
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

void ActionExecutor::CancelPlans() {
  current_.reset();
  queue_.clear();
  // 仅访问已经登记、尚未执行的收尾。已完成的子牌和未开始的下一张牌
  // 都没有待执行的收尾，不会重复归堆或提前处理。
  while (!plans_.empty()) {
    auto& plan = plans_.back();
    for (auto i = plan.next; i < plan.actions.size(); ++i) {
      auto* finalizer = dynamic_cast<ActionFinalizer*>(plan.actions[i].get());
      if (!finalizer) continue;
      const auto result = finalizer->cancel(state_);
      if (result == CancelResult::Fault) {
        Fail(ActionFaultCode::StateInvariant);
        return;
      }
      if (result == CancelResult::ResumeParent) {
        plans_.pop_back();
        return;
      }
    }
    plans_.pop_back();
  }
  active_ = false;
}

/***************************************************************************
  函数名称：ActionExecutor::Fail
  功    能：保存错误并停止。
  输入参数：code：故障码。
  返 回 值：无。
  说    明：释放剩余行为，不回滚已执行状态。
 ***************************************************************************/
void ActionExecutor::Fail(ActionFaultCode code) noexcept {
  // 保存错误原因。清空所有持有行为的容器即释放对应对象，
  // 因此后续 runUntilBlocked() 不会继续执行原行为链。
  fault_ = code;
  state_.events.Discard();
  if (choices_) choices_->Abort();
  resume_input_ = std::monostate{};
  play_.reset();
  potion_.reset();
  current_.reset();
  queue_.clear();
  plans_.clear();
  active_ = false;
}

/***************************************************************************
  函数名称：ActionExecutor::runUntilBlocked
  功    能：执行行为链。
  输入参数：无。
  返 回 值：Idle、WaitingForChoice 或 Stopped。
  说    明：每步调用一次 advance，区别完成、取消与故障。
 ***************************************************************************/
ExecutorState ActionExecutor::runUntilBlocked() {
  if (running_) {
    throw std::logic_error("Executor cannot be reentered");
  }
  if (fault_) {
    return ExecutorState::Stopped;
  }

  if (choices_ && choices_->hasPending()) {
    return ExecutorState::WaitingForChoice;
  }
  // 从这里开始禁止重入，直到本次推进函数返回。
  running_ = true;
  try {
    while (active_) {
      // 先展开一个满足前置条件的后续行为，再从 FIFO 取出。
      // 恢复时仍持有原行为，不从队列取走其兄弟步骤。
      if (!current_) {
        PromoteNext();
        current_ = queue_.popFront();
      }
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
      const ResumeInput input = std::move(resume_input_);
      resume_input_ = std::monostate{};
      // 多态调用：current_ 是 GameAction 指针，但实际运行具体子类。
      const StepResult result = current_->advance(context, input);
      if (const auto* fault = std::get_if<ActionFault>(&result)) {
        // 当前步骤失败时不提交它登记的后续行为。
        Fail(fault->code);
        break;
      }

      if (const auto* wait = std::get_if<WaitForChoice>(&result)) {
        // 等待步骤不能同时登记未提交的子计划，防止恢复时重复或丢失。
        if (!follow_ups.empty()) {
          Fail(ActionFaultCode::InvalidContinuation);
          break;
        }
        if (!choices_) choices_.emplace(state_.stamp.battle);
        const auto opened =
            choices_->Open(state_, wait->owner, wait->rule,
                           wait->allowedDefinitions, wait->allowedInstances,
                           wait->generatedOptions, wait->excludeDeckBound);
        if (opened == ChoiceOpenResult::Opened) {
          const auto pending = choices_->pending();
          state_.events.RecordChoiceRequested(
              state_,
              ChoiceView{pending->request, pending->owner, pending->rule,
                         pending->options, pending->generatedOptions});
          running_ = false;
          return ExecutorState::WaitingForChoice;
        }
        if (opened == ChoiceOpenResult::Empty ||
            opened == ChoiceOpenResult::Unavailable) {
          resume_input_ = ChoiceSkipped{};
          continue;
        }
        Fail(ActionFaultCode::InvalidContinuation);
        break;
      }

      // 取消时不进入另一条根链；仅按依赖逆序完成已提交步骤的必要清理。
      if (std::holds_alternative<StepCancelChain>(result)) {
        CancelPlans();
        continue;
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

/***************************************************************************
  函数名称：ActionExecutor::lastFault
  功    能：读取故障码。
  输入参数：无。
  返 回 值：optional 故障码。
  说    明：无故障返回空。
 ***************************************************************************/
std::optional<ActionFaultCode> ActionExecutor::lastFault() const {
  return fault_;
}

/***************************************************************************
  函数名称：ActionExecutor::canBegin
  功    能：查询是否可以接收根链。
  输入参数：无。
  返 回 值：空闲且无故障时为 true。
  说    明：不改变队列或战斗数据。
 ***************************************************************************/
bool ActionExecutor::canBegin() const noexcept {
  return !active_ && !running_ && !fault_ && !play_ && !potion_;
}

/***************************************************************************
  函数名称：ActionExecutor::state
  功    能：取得所绑定的战斗状态。
  输入参数：无。
  返 回 值：原始状态引用。
  说    明：入口与执行器访问同一个对象。
 ***************************************************************************/
BattleState& ActionExecutor::state() noexcept { return state_; }

/***************************************************************************
  函数名称：ActionExecutor::stopForFault
  功    能：由核心入口报告不可继续的内部数据错误。
  输入参数：code：故障原因。
  返 回 值：无。
  说    明：当前行为正在执行时禁止从外部销毁该对象。
 ***************************************************************************/
void ActionExecutor::stopForFault(ActionFaultCode code) {
  if (running_) {
    throw std::logic_error("Cannot stop during advance");
  }
  if (!fault_) {
    Fail(code);
  }
}

/***************************************************************************
  函数名称：ActionExecutor::pendingChoice
  功    能：查询会话。
  输入参数：无。
  返 回 值：等待请求副本。
  说    明：不暴露内部可修改引用。
 ***************************************************************************/
std::optional<PendingChoice> ActionExecutor::pendingChoice() const {
  return choices_ ? choices_->pending() : std::nullopt;
}

/***************************************************************************
  函数名称：ActionExecutor::submitChoice
  功    能：验证回应并保存一次恢复输入。
  输入参数：battle/request/owner/values：可信入口提供。
  返 回 值：校验结果。
  说    明：非法回应不改变原行为和等待；成功后等待下一次推进。
 ***************************************************************************/
ChoiceReplyResult ActionExecutor::submitChoice(
    BattleId battle, ChoiceRequestId request, PlayerId owner,
    const std::vector<ChoiceOption>& values) {
  if (running_ || fault_ || !choices_ || !current_ || !active_) {
    return ChoiceReplyResult::NoPending;
  }
  try {
    auto reply = choices_->Submit(state_, battle, request, owner, values);
    if (reply.result == ChoiceReplyResult::Accepted) {
      resume_input_ = std::move(*reply.selection);
    }
    return reply.result;
  } catch (...) {
    Fail(ActionFaultCode::StateInvariant);
    return ChoiceReplyResult::InternalFault;
  }
}

}  // namespace cts::battle
