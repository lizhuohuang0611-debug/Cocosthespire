/***************************************************************************
  文件名称：BattleLifecycle.h
  功    能：声明用于依据存活情况判定终局并处理伤害后的战斗阶段的接口和数据类型。
  调用关系：DamageAction在伤害实际生效后调用。
  说    明：具体实现位于 BattleLifecycle.cpp，调用方通过本文件使用战斗规则接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BATTLE_LIFECYCLE_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BATTLE_LIFECYCLE_H_

#include "Battle/Systems/DamageResolver.h"

namespace cts::battle {

struct BattleState;

/***************************************************************************
  类型名称：BattleLifecycle
  功    能：集中处理伤害后的死亡与终局判断。
  说    明：不计算伤害，不拥有状态；根据实际结算结果修改权威状态。
 ***************************************************************************/
class BattleLifecycle {
 public:
  /***************************************************************************
    函数名称：IsClosed
    功    能：判断是否不再允许普通战斗行为。
    输入参数：state：只读战斗状态。
    返 回 值：已锁定胜利或失败时为true。
    说    明：VictorySettlement也视为普通操作关闭。
   ***************************************************************************/
  static bool IsClosed(const BattleState& state);

  /***************************************************************************
    函数名称：CheckOutcome
    功    能：检查战场是否达到胜利或失败条件。
    输入参数：state：权威状态；actor_died：施放者是否已死亡，默认为 false。
    返 回 值：当前行为应继续、取消或报告故障的结果。
    说    明：锁定胜利时清理仍在假死的敌人，避免后续行动改变终局。
   ***************************************************************************/
  static StepResult CheckOutcome(BattleState& state, bool actor_died = false);
  /***************************************************************************
    函数名称：AfterDamage
    功    能：根据实际伤害判断新死亡及终局。
    输入参数：state：战斗状态，通过引用传入；request：本次请求；result：上一步的处理结果。
    返 回 值：继续或取消当前行为链。
    说    明：查询 BattleLifecycle 当前保存的数据。
   ***************************************************************************/
  static StepResult AfterDamage(BattleState& state,
                                const DamageRequest& request,
                                const DamageResult& result);

 private:
  /***************************************************************************
    函数名称：AfterSingleDamage
    功    能：处理一次命中引起的实体死亡和击杀归属。
    输入参数：state：战斗状态，通过引用传入；request：本次请求；result：上一步的处理结果；
              shared：是否属于共享伤害。
    返 回 值：本次处理的步骤结果。
    说    明：先核对敌人的真实死亡条件，再登记击杀并处理战斗事件。
   ***************************************************************************/
  static StepResult AfterSingleDamage(BattleState& state,
                                      const DamageRequest& request,
                                      const DamageResult& result, bool shared);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BATTLE_LIFECYCLE_H_
