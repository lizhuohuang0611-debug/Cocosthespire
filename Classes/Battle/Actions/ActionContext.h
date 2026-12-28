/***************************************************************************
  文件名称：ActionContext.h
  功    能：声明行为访问战斗状态和登记后续步骤的接口。
  调用关系：ActionExecutor 构造上下文，
            具体行为通过 state、events 和 scheduleFollowUp 访问相应数据。
  说    明：上下文只在当前步骤有效，后续行为由执行器接管。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_CONTEXT_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_CONTEXT_H_

#include <memory>
#include <vector>

#include "Battle/Actions/GameAction.h"

namespace cts::battle {

struct BattleState;
class BattleEventDispatcher;
class ActionExecutor;

/***************************************************************************
  类型名称：ActionContext
  功    能：为当前行为提供状态、事件及后续步骤登记入口。
  说    明：只在一次 advance 调用内有效，执行器接管已登记的后续行为。
 ***************************************************************************/
class ActionContext {
 public:
  /***************************************************************************
    函数名称：ActionContext
    功    能：禁止复制构造 ActionContext 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  ActionContext(const ActionContext&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 ActionContext 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  ActionContext& operator=(const ActionContext&) = delete;

  /***************************************************************************
    函数名称：state
    功    能：访问执行器绑定的战斗状态。
    输入参数：无。
    返 回 值：本场 BattleState 的引用。
    说    明：仅在当前行为步骤中使用该引用。
   ***************************************************************************/
  BattleState& state();

  /***************************************************************************
    函数名称：events
    功    能：访问当前战斗的事件收集器。
    输入参数：无。
    返 回 值：BattleEventDispatcher 的引用。
    说    明：行为通过该入口记录已经生效的变化。
   ***************************************************************************/
  BattleEventDispatcher& events();

  /***************************************************************************
    函数名称：scheduleFollowUp
    功    能：登记当前行为派生的后续步骤。
    输入参数：action：待执行的行为，按值移交所有权。
    返 回 值：无。
    说    明：空行为属于内部使用错误，执行器在本步成功后按登记顺序展开计划。
   ***************************************************************************/
  void scheduleFollowUp(std::unique_ptr<GameAction> action);

 private:
  // 只有执行器能够构造上下文，保证它与当前行为的计划相绑定。
  friend class ActionExecutor;

  /***************************************************************************
    函数名称：ActionContext
    功    能：初始化 ActionContext 对象，接收状态、后续ups。
    输入参数：state：战斗状态，通过引用传入；follow_ups：当前步骤登记的后续行为。
    返 回 值：无。
    说    明：由 ActionContext 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  ActionContext(BattleState& state,
                std::vector<std::unique_ptr<GameAction>>& follow_ups);

  // 引用而非值对象：修改 state_ 就是修改外部原始 BattleState。
  BattleState& state_;
  // 引用执行器本次调用的临时列表；行为登记时只向此列表追加。
  std::vector<std::unique_ptr<GameAction>>& follow_ups_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_ACTION_CONTEXT_H_
