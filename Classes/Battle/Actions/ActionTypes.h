// 文件职责：定义所有行为返回的结果类型，以及执行器返回的状态。
// 调用关系：GameAction 的 advance() 使用这些类型返回结果，
// ActionExecutor 根据返回值决定继续执行还是停止。

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_TYPES_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_TYPES_H_

#include <variant>

namespace cts::battle {

// P0.3 只支持首次执行；以后加入已验证的选择和宿主信号。
// variant 表示值在某一时刻只能保存其中一种类型。
// monostate 是空值占位符；当前还没有玩家选择等恢复数据。
using ResumeInput = std::variant<std::monostate>;

// 表示当前行为已完成，不代表整条行为链已完成。
struct StepCompleted {};

// 内部故障不同于玩家提交非法命令；发生后应停止本场执行。
enum class ActionFaultCode {
  StateInvariant,
  InvalidEffect,
  InvalidContinuation,
  StepLimit
};

// 将错误原因交还执行器，供执行器记录并停止剩余行为。
struct ActionFault {
  ActionFaultCode code;
};

// P0.3 的同步子集；后续扩展 WaitForChoice 和 WaitForSignal。
using StepResult = std::variant<StepCompleted, ActionFault>;

// 表示一次执行推进返回时的状态，而不是战斗阶段。
// Idle 表示没有剩余行为；Stopped 表示执行器因故障停止，不能重启。
enum class ExecutorState { Idle, Stopped };

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_TYPES_H_
