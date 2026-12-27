// 文件职责：验证行为执行器的运行顺序、状态修改和故障停止。
// 调用关系：TestMain.cpp 调用 runActionExecutorTests()；这里构造
// 测试专用 GameAction 子类并交给执行器，检查实际结果是否符合预期。

#include "Battle/Actions/ActionExecutor.h"

#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {

using battle::ActionContext;
using battle::ActionExecutor;
using battle::ActionFault;
using battle::ActionFaultCode;
using battle::BattleState;
using battle::ExecutorState;
using battle::GameAction;
using battle::PlayerId;
using battle::PlayerState;
using battle::ResumeInput;
using battle::StepCompleted;
using battle::StepResult;

// 记录执行顺序，并按预定顺序登记后续步骤。
// 引用只用于同步测试，测试数据的生命周期长于执行器。
class TraceAction final : public GameAction {
 public:
  TraceAction(std::vector<int>& trace, int value,
              std::vector<std::unique_ptr<GameAction>> children = {})
      : trace_(trace), value_(value), children_(std::move(children)) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    // 记录当前行为已经执行，再把预先准备的后续行为交给上下文。
    trace_.push_back(value_);
    for (auto& child : children_) {
      context.scheduleFollowUp(std::move(child));
    }
    return StepCompleted{};
  }

 private:
  std::vector<int>& trace_;
  int value_;
  std::vector<std::unique_ptr<GameAction>> children_;
};

// 验证行为通过上下文修改的确实是原始战斗状态。
// 这不是正式能量规则，因而仅存在于测试中。
class EnergyProbeAction final : public GameAction {
 public:
  explicit EnergyProbeAction(PlayerId player) : player_(player) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto* player = context.state().findPlayer(player_);
    if (!player) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    --player->energy;
    return StepCompleted{};
  }

 private:
  PlayerId player_;
};

// 先登记一个后续步骤，再返回故障；该步骤必须被丢弃。
class FaultProbeAction final : public GameAction {
 public:
  explicit FaultProbeAction(std::vector<int>& trace) : trace_(trace) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    trace_.push_back(7);
    context.scheduleFollowUp(std::make_unique<TraceAction>(trace_, 8));
    return ActionFault{ActionFaultCode::InvalidEffect};
  }

 private:
  std::vector<int>& trace_;
};

// 每次执行都生成新的同类行为，用来验证行为链步数上限。
class LoopProbeAction final : public GameAction {
 public:
  explicit LoopProbeAction(int& count) : count_(count) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    ++count_;
    context.scheduleFollowUp(std::make_unique<LoopProbeAction>(count_));
    return StepCompleted{};
  }

 private:
  int& count_;
};

// 故意抛出异常，检查执行器能否把意外异常转化为内部故障。
class ThrowProbeAction final : public GameAction {
 public:
  StepResult advance(ActionContext&, const ResumeInput&) override {
    throw std::runtime_error("Test action failure");
  }
};

}  // namespace

bool runActionExecutorTests() {
  bool passed = true;
  BattleState state;
  std::vector<int> trace;
  ActionExecutor executor(state);

  passed = check(executor.runUntilBlocked() == ExecutorState::Idle,
                 "Empty executor is idle") &&
           passed;

  // 根步骤 0 登记 A、B；A 又登记 X、Y。正确顺序是 0,A,X,Y,B。
  std::vector<std::unique_ptr<GameAction>> children_a;
  children_a.push_back(std::make_unique<TraceAction>(trace, 2));
  children_a.push_back(std::make_unique<TraceAction>(trace, 3));
  std::vector<std::unique_ptr<GameAction>> children_root;
  children_root.push_back(
      std::make_unique<TraceAction>(trace, 1, std::move(children_a)));
  children_root.push_back(std::make_unique<TraceAction>(trace, 4));
  executor.begin(
      std::make_unique<TraceAction>(trace, 0, std::move(children_root)));

  // 根行为已入队但未运行，执行器应当拒绝第二条普通行为链。
  bool rejected_busy = false;
  try {
    executor.begin(std::make_unique<TraceAction>(trace, 99));
  } catch (const std::logic_error&) {
    rejected_busy = true;
  }
  passed = check(rejected_busy, "Busy executor rejects another root") && passed;
  passed = check(executor.runUntilBlocked() == ExecutorState::Idle &&
                     trace == std::vector<int>{0, 1, 2, 3, 4} &&
                     !executor.lastFault(),
                 "Descendants finish before next sibling") &&
           passed;
  passed = check(executor.runUntilBlocked() == ExecutorState::Idle &&
                     trace.size() == 5,
                 "Completed actions are not repeated") &&
           passed;

  bool rejected_null = false;
  try {
    executor.begin(nullptr);
  } catch (const std::invalid_argument&) {
    rejected_null = true;
  }
  passed = check(rejected_null, "Executor rejects null root") && passed;

  // 复用执行器运行新行为链，并验证两名玩家的状态相互独立。
  PlayerState player1;
  player1.player = PlayerId{1};
  player1.energy = 3;
  PlayerState player2;
  player2.player = PlayerId{2};
  player2.energy = 3;
  state.players.push_back(player1);
  state.players.push_back(player2);
  executor.begin(std::make_unique<EnergyProbeAction>(PlayerId{1}));
  passed =
      check(executor.runUntilBlocked() == ExecutorState::Idle &&
                state.players[0].energy == 2 && state.players[1].energy == 3,
            "Action mutates authoritative player state") &&
      passed;

  // 验证故障步骤登记的后续行为及祖先计划中的后续兄弟均不执行。
  std::vector<std::unique_ptr<GameAction>> fault_children;
  fault_children.push_back(std::make_unique<FaultProbeAction>(trace));
  fault_children.push_back(std::make_unique<TraceAction>(trace, 9));
  trace.clear();
  executor.begin(
      std::make_unique<TraceAction>(trace, 6, std::move(fault_children)));
  passed = check(executor.runUntilBlocked() == ExecutorState::Stopped &&
                     executor.lastFault() == ActionFaultCode::InvalidEffect &&
                     trace == std::vector<int>{6, 7},
                 "Fault discards remaining action chain") &&
           passed;
  // 内部故障不是普通的规则拒绝；停止后不能继续本场执行。
  bool rejected_stopped = false;
  try {
    executor.begin(std::make_unique<TraceAction>(trace, 10));
  } catch (const std::logic_error&) {
    rejected_stopped = true;
  }
  passed = check(rejected_stopped &&
                     executor.runUntilBlocked() == ExecutorState::Stopped &&
                     trace == std::vector<int>{6, 7},
                 "Stopped executor cannot restart") &&
           passed;

  int count = 0;
  // 设置较小的执行上限，使无限生成行为的测试快速结束。
  ActionExecutor limited(state, 3);
  limited.begin(std::make_unique<TraceAction>(trace, 11));
  const auto first_chain = limited.runUntilBlocked();
  limited.begin(std::make_unique<LoopProbeAction>(count));
  passed =
      check(first_chain == ExecutorState::Idle &&
                limited.runUntilBlocked() == ExecutorState::Stopped &&
                limited.lastFault() == ActionFaultCode::StepLimit && count == 3,
            "Per-chain step limit stops infinite follow-ups") &&
      passed;

  ActionExecutor throwing(state);
  throwing.begin(std::make_unique<ThrowProbeAction>());
  passed = check(throwing.runUntilBlocked() == ExecutorState::Stopped &&
                     throwing.lastFault() == ActionFaultCode::StateInvariant,
                 "Unexpected exception stops executor") &&
           passed;
  return passed;
}

}  // namespace cts::test
