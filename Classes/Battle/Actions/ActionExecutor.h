// 文件职责：声明行为执行器及其维护的队列、当前行为和后续计划。
// 调用关系：测试（未来为 BattleSystem）调用 begin() 提交根行为，
// 再调用 runUntilBlocked() 推进；执行器统一调用所有行为的 advance()。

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
    // 同一父步骤登记的多个行为，例如先抽牌再获得格挡。
    std::vector<std::unique_ptr<GameAction>> actions;
    // 下标：前面的行为已取走；从 next 位置取出下一个行为。
    std::size_t next = 0;
  };

  // 仅在可执行队列为空时展开最内层尚未完成的计划。
  void PromoteNext();
  // 记录故障并释放当前行为、可执行队列和未展开计划。
  void Fail(ActionFaultCode code) noexcept;

  // 原始战斗状态由外部持有；执行器只保存引用。
  BattleState& state_;
  // 单条行为链最多允许执行多少步，防止行为不断产生后续行为。
  const std::size_t step_limit_;
  // 当前链已经调用 advance() 的次数；每次 begin() 重新计数。
  std::size_t steps_ = 0;
  // 已接收根行为且链尚未结束，即使当前没有执行 advance 也可能为真。
  bool active_ = false;
  // runUntilBlocked() 正在运行。防止行为在执行中再次调用该函数。
  bool running_ = false;
  // 未发生故障时为空；有值时执行器已经停止。
  std::optional<ActionFaultCode> fault_;
  // 仅存放已经满足依赖条件的行为。
  ActionQueue queue_;
  // 从队列取出的行为由此指针持有，完成时 reset() 销毁。
  std::unique_ptr<GameAction> current_;
  // vector 作为栈使用：back() 是最新产生的子计划。
  // 必须先完成它，才能返回上一层继续执行后续兄弟行为。
  std::vector<FollowUpPlan> plans_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_EXECUTOR_H_
