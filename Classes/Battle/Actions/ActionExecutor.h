/***************************************************************************
  文件名称：ActionExecutor.h
  功    能：声明行为调度器、计划栈、选择挂起与恢复入口。
  调用关系：核心入口提交根行为；执行器调用 GameAction::advance。
  说    明：保留正常取消语义；等待期间同一根链及当前行为继续存活。
 ***************************************************************************/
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

// 已经取得资源的子计划可登记一个收尾步骤。正常时由 advance 执行；
// 规则取消时仅允许清理已提交的状态，不能再登记普通效果或等待选择。
enum class CancelResult { Unwind, ResumeParent, Fault };
class ActionFinalizer : public GameAction {
 public:
  virtual CancelResult cancel(BattleState& state) = 0;
};

/***************************************************************************
  类型名称：ActionExecutor
  功    能：在同一线程上运行一条根行为链。
  说    明：引用外部 BattleState；FIFO 加计划栈保证派生顺序，不负责具体规则。
 ***************************************************************************/
class ActionExecutor {
 public:
  /***************************************************************************
    函数名称：ActionExecutor::ActionExecutor
    功    能：绑定权威状态并设定步数限制。
    输入参数：state：原始状态；step_limit：每链最大调用次数。
    返 回 值：无（构造函数）。
    说    明：state 必须比执行器存活更久。
   ***************************************************************************/
  explicit ActionExecutor(BattleState& state, std::size_t step_limit = 1024);

  // 禁止复制：执行器独占行为对象，且绑定一场战斗。
  ActionExecutor(const ActionExecutor&) = delete;
  ActionExecutor& operator=(const ActionExecutor&) = delete;

  /***************************************************************************
    函数名称：begin
    功    能：接管根行为。
    输入参数：root：拥有根行为的智能指针。
    返 回 值：无。
    说    明：忙碌、已停止或空行为时抛异常；不立即执行。
   ***************************************************************************/
  void begin(std::unique_ptr<GameAction> root);

  /***************************************************************************
    函数名称：runUntilBlocked
    功    能：推进至整条链结束、等待选择或故障。
    输入参数：无。
    返 回 值：Idle、WaitingForChoice 或 Stopped。
    说    明：不允许重入；正常取消返回 Idle。
   ***************************************************************************/
  ExecutorState runUntilBlocked();

  /***************************************************************************
  函数名称：pendingChoice
  功    能：读取等待请求副本。
  输入参数：无。
  返 回 值：可选请求。
  说    明：不改变会话。
 ***************************************************************************/
  std::optional<PendingChoice> pendingChoice() const;

  /***************************************************************************
  函数名称：submitChoice
  功    能：验证并消费一次回应，登记恢复输入。
  输入参数：battle/request/owner/values：已认证回应。
  返 回 值：回应结果。
  说    明：不立即推进；调用方须继续 runUntilBlocked。
 ***************************************************************************/
  ChoiceReplyResult submitChoice(BattleId battle, ChoiceRequestId request,
                                 PlayerId owner,
                                 const std::vector<ChoiceOption>& values);

  /***************************************************************************
    函数名称：lastFault
    功    能：查询内部故障。
    输入参数：无。
    返 回 值：可选的故障码。
    说    明：正常结束或取消时为空。
   ***************************************************************************/
  std::optional<ActionFaultCode> lastFault() const;

  /***************************************************************************
    函数名称：canBegin
    功    能：检查能否接收下一条根链。
    输入参数：无。
    返 回 值：空闲且未故障时为 true。
    说    明：供出牌入口先检查，防止忙碌时修改状态。
   ***************************************************************************/
  bool canBegin() const noexcept;

  // 只有手动出牌根持有此续接；轮初自动打出的选择仍由原回合根恢复。
  bool hasPlayContinuation() const noexcept { return play_.has_value(); }
  bool hasPotionContinuation() const noexcept { return potion_.has_value(); }

  /***************************************************************************
    函数名称：state
    功    能：提供执行器绑定的战斗状态。
    输入参数：无。
    返 回 值：原始 BattleState 的引用。
    说    明：仅核心内部入口使用；避免误传另一场战斗。
   ***************************************************************************/
  BattleState& state() noexcept;

  /***************************************************************************
    函数名称：stopForFault
    功    能：入口发现内部数据损坏时停止执行器。
    输入参数：code：故障原因。
    返 回 值：无。
    说    明：仅在 advance 调用之外使用，不允许在执行中的对象上调用。
   ***************************************************************************/
  void stopForFault(ActionFaultCode code);

 private:
  // 手动根只需保留施放者。每张牌的去向和父上下文跟随其自己的收尾行为。
  friend class PlayCardSystem;
  std::optional<PlayerId> play_;
  // 药水使用单独的根续接，不承担卡牌归堆。
  friend class PotionSystem;
  struct PotionContinuation {
    PlayerId player;
  };
  std::optional<PotionContinuation> potion_;
  // 会话跟随执行器整场存活；不在每次 begin 时重新编号。
  std::optional<ChoiceSession> choices_;
  ResumeInput resume_input_{std::monostate{}};
  /***************************************************************************
    类型名称：FollowUpPlan
    功    能：保存同一父步骤登记的兄弟行为。
    说    明：next 指向下一个尚未移交所有权的行为。
   ***************************************************************************/
  struct FollowUpPlan {
    // 同一父步骤登记的多个行为，例如先抽牌再获得格挡。
    std::vector<std::unique_ptr<GameAction>> actions;
    // 下标：前面的行为已取走；从 next 位置取出下一个行为。
    std::size_t next = 0;
  };

  /***************************************************************************
    函数名称：PromoteNext
    功    能：展开最内层可执行后续步骤。
    输入参数：无。
    返 回 值：无。
    说    明：每次只将一个满足依赖的行为入队。
   ***************************************************************************/
  void PromoteNext();
  // 从最内层向外释放已进入的作用域，不执行被取消的效果。
  void CancelPlans();
  /***************************************************************************
    函数名称：Fail
    功    能：记录故障并释放所有行为。
    输入参数：code：故障原因。
    返 回 值：无。
    说    明：停止后不能开始新的根链。
   ***************************************************************************/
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
