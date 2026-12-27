/***************************************************************************
  文件名称：BattleLifecycle.h
  功    能：声明死亡清理、胜负锁定与烧血取消规则。
  调用关系：DamageAction 在伤害实际生效后调用。
  说    明：此处只锁定胜利阶段，不执行未来的复活与事件发布。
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
    返 回 值：已锁定胜利或失败时为 true。
    说    明：VictorySettlement 也视为普通操作关闭。
   ***************************************************************************/
  static bool IsClosed(const BattleState& state);

  /***************************************************************************
    函数名称：AfterDamage
    功    能：清理新死亡玩家，检查全灭及烧血取消。
    输入参数：state：权威状态；request：伤害请求；result：实际伤害结果。
    返 回 值：StepCompleted 或 StepCancelChain。
    说    明：先判玩家全灭，再判敌人全灭；施放者烧血死亡时只取消当前链。
   ***************************************************************************/
  static StepResult CheckOutcome(BattleState& state, bool actor_died = false);
  static StepResult AfterDamage(BattleState& state,
                                const DamageRequest& request,
                                const DamageResult& result);

 private:
  static StepResult AfterSingleDamage(BattleState& state,
                                      const DamageRequest& request,
                                      const DamageResult& result, bool shared);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BATTLE_LIFECYCLE_H_
