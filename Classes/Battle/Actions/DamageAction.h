/***************************************************************************
  文件名称：DamageAction.h
  功    能：声明用于按伤害请求逐次结算命中、触发反应和死亡处理的接口和数据类型。
  调用关系：EffectResolver或核心测试创建；ActionExecutor调用advance。
  说    明：实际伤害由DamageResolver计算，死亡和终局由BattleLifecycle处理。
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
  功    能：封装一次伤害或HP消耗。
  说    明：构造仅保存参数，不复制战斗状态；执行时通过上下文查找实体。
 ***************************************************************************/
class DamageAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：DamageAction
    功    能：初始化伤害请求。
    输入参数：request：本次请求。
    返 回 值：无。
    说    明：不立即扣血，默认类别为普通攻击。
   ***************************************************************************/
  explicit DamageAction(DamageRequest request) : request_(request) {}
  /***************************************************************************
    函数名称：DamageAction
    功    能：初始化 DamageAction 对象，接收来源、目标、数值。
    输入参数：source：操作来源；target：实体编号；amount：本次数值变化量；kind：本次操作的类别，
              默认为 DamageKind::Attack。
    返 回 值：无。
    说    明：由 DamageAction 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  DamageAction(std::optional<EntityId> source, EntityId target, int amount,
               DamageKind kind = DamageKind::Attack);

  /***************************************************************************
    函数名称：advance
    功    能：执行伤害并检查死亡和终局。
    输入参数：context：权威状态及调度上下文；input：同步行为不用。
    返 回 值：StepCompleted、StepCancelChain或ActionFault。
    说    明：执行器据结果继续、正常取消或停止；不在行为中直接清队列。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  friend class EnemyDefeat;
  /***************************************************************************
    函数名称：ResolveHit
    功    能：计算步骤结果中的结算命中。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；request：本次请求。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：查询 DamageAction 当前保存的数据。
   ***************************************************************************/
  static StepResult ResolveHit(ActionContext& context,
                               const DamageRequest& request);

  DamageRequest request_;  // 保存伤害参数，而不是整个战斗状态。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_DAMAGE_ACTION_H_
