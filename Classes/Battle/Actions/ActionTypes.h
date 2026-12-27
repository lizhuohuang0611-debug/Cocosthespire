/***************************************************************************
  文件名称：ActionTypes.h
  功    能：统一行为与执行器返回值。
  调用关系：GameAction 返回 StepResult；ActionExecutor 依据结果调度。
  说    明：正常取消一条链不等于内部故障。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_TYPES_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_TYPES_H_

#include <variant>

#include "Battle/Systems/ChoiceSystem.h"

namespace cts::battle {

/***************************************************************************
  类型名称：ResumeInput
  功    能：表示恢复输入。
  说    明：空值表示首次执行；选择结果或跳过标记表示恢复。
 ***************************************************************************/
// 空候选或数量不足时，由执行器传入跳过标记，不伪造合法回应。
struct ChoiceSkipped {};
using ResumeInput =
    std::variant<std::monostate, ChoiceSelection, ChoiceSkipped>;

/***************************************************************************
  类型名称：WaitForChoice
  功    能：请求执行器依据最新状态建立选择会话。
  说    明：当前对象及计划栈保持原样；请求 ID 由 ChoiceSession 分配。
 ***************************************************************************/
struct WaitForChoice {
  PlayerId owner{};
  TargetRule rule{};
  std::optional<std::vector<CardDefinitionId>> allowedDefinitions;
  std::optional<std::vector<CardInstanceId>> allowedInstances{};
  std::vector<CardView> generatedOptions{};
  bool excludeDeckBound = false;
};

/***************************************************************************
  类型名称：StepCompleted
  功    能：表示当前行为完成。
  说    明：执行器仍须展开其后续计划。
 ***************************************************************************/
struct StepCompleted {};

/***************************************************************************
  类型名称：StepCancelChain
  功    能：正常结束当前整条行为链。
  说    明：死亡施放者或终局锁定时使用；丢弃未执行步骤，不回滚已生效状态。
 ***************************************************************************/
struct StepCancelChain {};

/***************************************************************************
  类型名称：ActionFaultCode
  功    能：描述核心内部故障原因。
  说    明：与玩家非法操作不同；内部故障停止执行器。
 ***************************************************************************/
enum class ActionFaultCode {
  StateInvariant,
  InvalidEffect,
  InvalidContinuation,
  StepLimit
};

/***************************************************************************
  类型名称：ActionFault
  功    能：携带故障原因。
  说    明：由行为返回给执行器。
 ***************************************************************************/
struct ActionFault {
  ActionFaultCode code;
};

/***************************************************************************
  类型名称：StepResult
  功    能：统一保存行为结果。
  说    明：variant 每次只保存一种结果；新增正常取消分支。
 ***************************************************************************/
using StepResult =
    std::variant<StepCompleted, ActionFault, StepCancelChain, WaitForChoice>;

/***************************************************************************
  类型名称：ExecutorState
  功    能：表示推进函数返回时的执行状态。
  说    明：Idle 表示链结束；WaitingForChoice 表示挂起；Stopped 表示故障。
 ***************************************************************************/
enum class ExecutorState { Idle, Stopped, WaitingForChoice };

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_TYPES_H_
