// 文件职责：为当前行为提供访问战斗状态和登记后续行为的接口。
// 调用关系：ActionExecutor 每次调用 advance() 前创建上下文，
// 具体行为通过 context.state() 访问原始状态，通过 scheduleFollowUp()
// 登记后续行为；执行器在本次调用结束后接管这些后续行为。

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_CONTEXT_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_CONTEXT_H_

#include <memory>
#include <vector>

#include "Battle/Actions/GameAction.h"

namespace cts::battle {

struct BattleState;
class BattleEventDispatcher;
class ActionExecutor;

// 为当前行为提供受控的执行环境。仅在一次 advance 调用内有效，
// 不持有战斗状态，也不直接执行后续行为。
class ActionContext {
 public:
  // 禁止复制上下文；它引用本次执行的临时计划，不能长期保存。
  ActionContext(const ActionContext&) = delete;
  ActionContext& operator=(const ActionContext&) = delete;

  // 返回实际战斗状态，而不是状态的副本。
  BattleState& state();

  /***************************************************************************
    函数名称：events
    功    能：获取当前战斗唯一的事件收集器。
    输入参数：无。
    返 回 值：收集器引用。
    说    明：仅在 advance 内使用，规则层也可访问同一个 state.events。
   ***************************************************************************/
  BattleEventDispatcher& events();

  // 按登记顺序转移后续行为的所有权。空行为属于内部使用错误。
  // 执行器将在当前步骤成功完成后按依赖顺序调度它们。
  void scheduleFollowUp(std::unique_ptr<GameAction> action);

 private:
  // 只有执行器能够构造上下文，保证它与当前行为的计划相绑定。
  friend class ActionExecutor;

  ActionContext(BattleState& state,
                std::vector<std::unique_ptr<GameAction>>& follow_ups);

  // 引用而非值对象：修改 state_ 就是修改外部原始 BattleState。
  BattleState& state_;
  // 引用执行器本次调用的临时列表；行为登记时只向此列表追加。
  std::vector<std::unique_ptr<GameAction>>& follow_ups_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_CONTEXT_H_
