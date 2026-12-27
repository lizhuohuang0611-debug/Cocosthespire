/***************************************************************************
  文件名称：DamageAction.h
  功    能：声明一次伤害行为及其参数。
  调用关系：EffectResolver 或核心测试创建；ActionExecutor 调用 advance。
  说    明：实际伤害由 DamageResolver 计算，死亡和终局由 BattleLifecycle 处理。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_DAMAGE_ACTION_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_DAMAGE_ACTION_H_

#include <optional>

#include "Battle/Actions/GameAction.h"
#include "Battle/Systems/DamageResolver.h"
#include "Common/Ids.h"
#include "Core/Contracts/BattleTypes.h"

namespace cts::battle {

/***************************************************************************
  类型名称：DamageAction
  功    能：封装一次伤害或 HP 消耗。
  说    明：构造仅保存参数，不复制战斗状态；执行时通过上下文查找实体。
 ***************************************************************************/
class DamageAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：DamageAction
    功    能：初始化伤害请求。
    输入参数：source：可选来源；target：目标；amount：数值；kind：类别。
    返 回 值：无（构造函数）。
    说    明：不立即扣血，默认类别为普通攻击。
   ***************************************************************************/
  explicit DamageAction(DamageRequest request) : request_(request) {}
  DamageAction(std::optional<EntityId> source, EntityId target, int amount,
               DamageKind kind = DamageKind::Attack);

  /***************************************************************************
    函数名称：advance
    功    能：执行伤害并检查死亡和终局。
    输入参数：context：权威状态及调度上下文；input：同步行为不用。
    返 回 值：StepCompleted、StepCancelChain 或 ActionFault。
    说    明：执行器据结果继续、正常取消或停止；不在行为中直接清队列。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  friend class EnemyDefeat;
  static StepResult ResolveHit(ActionContext& context,
                               const DamageRequest& request);

  DamageRequest request_;  // 保存伤害参数，而不是整个战斗状态。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_DAMAGE_ACTION_H_
