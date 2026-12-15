#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_CONTEXT_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_CONTEXT_H_

#include <memory>
#include <vector>

#include "Battle/Actions/GameAction.h"

namespace cts::battle {

struct BattleState;
class ActionExecutor;

// 为当前行为提供受控的执行环境。仅在一次 advance 调用内有效，
// 不持有战斗状态，也不直接执行后续行为。
class ActionContext {
 public:
  ActionContext(const ActionContext&) = delete;
  ActionContext& operator=(const ActionContext&) = delete;

  // 返回实际战斗状态，而不是状态的副本。
  BattleState& state();

  // 按登记顺序转移后续行为的所有权。空行为属于内部使用错误。
  // 执行器将在当前步骤成功完成后按依赖顺序调度它们。
  void scheduleFollowUp(std::unique_ptr<GameAction> action);

 private:
  friend class ActionExecutor;

  ActionContext(BattleState& state,
                std::vector<std::unique_ptr<GameAction>>& follow_ups);

  BattleState& state_;
  std::vector<std::unique_ptr<GameAction>>& follow_ups_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_CONTEXT_H_
