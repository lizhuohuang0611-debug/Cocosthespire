#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_TYPES_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_TYPES_H_

#include <variant>

namespace cts::battle
{

  // P0.3 只支持首次执行；以后加入已验证的选择和宿主信号。
  using ResumeInput = std::variant<std::monostate>;

  // 表示当前行为已完成，不代表整条行为链已完成。
  struct StepCompleted
  {
  };

  // 内部故障不同于玩家提交非法命令；发生后应停止本场执行。
  enum class ActionFaultCode
  {
    StateInvariant,
    InvalidEffect,
    InvalidContinuation,
    StepLimit
  };

  struct ActionFault
  {
    ActionFaultCode code;
  };

  // P0.3 的同步子集；后续扩展 WaitForChoice 和 WaitForSignal。
  using StepResult = std::variant<StepCompleted, ActionFault>;

  // 表示一次执行推进返回时的状态，而不是战斗阶段。
  enum class ExecutorState
  {
    Idle,
    Stopped
  };

} // namespace cts::battle

#endif // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_TYPES_H_
