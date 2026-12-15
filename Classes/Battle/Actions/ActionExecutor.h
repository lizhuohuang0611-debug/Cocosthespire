#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_EXECUTOR_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_EXECUTOR_H_

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include "Battle/Actions/ActionQueue.h"
#include "Battle/Actions/ActionTypes.h"
#include "Battle/Actions/GameAction.h"

namespace cts::battle {

struct BattleState;

// 同一执行线程上的行为调度器。不拥有 BattleState，不负责具体规则。
// P0.3 实现同步行为链、依赖顺序和内部故障停止；不支持等待恢复。
class ActionExecutor {
 public:
  // state 必须比执行器存活得更久。步数上限必须大于零。
  explicit ActionExecutor(BattleState& state, std::size_t step_limit = 1024);

  ActionExecutor(const ActionExecutor&) = delete;
  ActionExecutor& operator=(const ActionExecutor&) = delete;

  // 在空闲时接收一个非空根行为。重复启动或停止后启动会抛出异常。
  void begin(std::unique_ptr<GameAction> root);

  // 推进整个同步行为链，直到全部完成或出现内部故障。
  // 不允许在行为执行期间重入此函数。
  ExecutorState runUntilBlocked();

  // 最近一次停止故障；正常执行时为空。
  std::optional<ActionFaultCode> lastFault() const;

 private:
  // 保存同一父步骤登记的兄弟行为及下一待调度位置。
  // 使用计划栈，确保子行为的派生结算先于后续兄弟行为。
  struct FollowUpPlan {
    std::vector<std::unique_ptr<GameAction>> actions;
    std::size_t next = 0;
  };

  // 仅在可执行队列为空时展开最内层尚未完成的计划。
  void PromoteNext();
  void Fail(ActionFaultCode code) noexcept;

  BattleState& state_;
  const std::size_t step_limit_;
  std::size_t steps_ = 0;
  bool active_ = false;
  bool running_ = false;
  std::optional<ActionFaultCode> fault_;
  ActionQueue queue_;
  std::unique_ptr<GameAction> current_;
  std::vector<FollowUpPlan> plans_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_EXECUTOR_H_
