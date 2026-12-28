/***************************************************************************
  文件名称：DamageResolver.h
  功    能：声明伤害请求、结算结果与处理接口。
  调用关系：DamageAction 在 advance 中调用 DamageResolver::Resolve，
            测试可直接检查结算结果。
  说    明：请求使用实体编号定位目标，结果记录实际格挡吸收及生命损失。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_DAMAGE_RESOLVER_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_DAMAGE_RESOLVER_H_

#include <optional>
#include <variant>

#include "Battle/Actions/ActionTypes.h"
#include "Battle/Systems/RoninCardRuntime.h"
#include "Common/Ids.h"
#include "Core/Contracts/BattleTypes.h"

namespace cts::battle {

struct BattleState;

/***************************************************************************
  类型名称：DamageRequest
  功    能：记录待结算的伤害来源、目标、数值及类别。
  说    明：只保存实体编号，执行时重新定位目标，避免使用失效指针。
 ***************************************************************************/
struct DamageRequest {
  std::optional<EntityId> source;  // 来源可为空，例如无明确来源的伤害。
  EntityId target{};               // 目标可以是玩家，也可以是敌人。
  int amount = 0;                  // 请求的原始伤害，必须非负。
  DamageKind kind = DamageKind::Attack;
  std::optional<EnemyAttackFocusLoss> deferredFocusLoss{};
};

/***************************************************************************
  类型名称：SharedHpLoss
  功    能：记录共享伤害中单个目标的生命损失。
  说    明：保留目标身份及实际损失量，供后续死亡判定使用。
 ***************************************************************************/
struct SharedHpLoss {
  EntityId target;
  int hp_lost;
  bool target_died;
};

/***************************************************************************
  类型名称：DamageResult
  功    能：记录实际吸收的格挡、生命损失和死亡情况。
  说    明：实际扣血以剩余生命为上限，另行记录跳过结算和共享伤害。
 ***************************************************************************/
struct DamageResult {
  int block_absorbed = 0;
  int hp_lost = 0;
  bool target_died = false;  // 仅当本次结算使存活目标变为死亡时为真。
  bool skipped = false;      // 目标已死亡，正常跳过本次伤害。
  std::optional<SharedHpLoss>
      shared{};  // 倒影已实际扣除的生命，不另算一次攻击。
};

/***************************************************************************
  类型名称：DamageResolution
  功    能：区分正常结算结果和内部故障。
  说    明：variant 保存 DamageResult 或 ActionFault，已死亡目标的跳过属于正常结果。
 ***************************************************************************/
using DamageResolution = std::variant<DamageResult, ActionFault>;

/***************************************************************************
  类型名称：DamageResolver
  功    能：提供战斗伤害的静态结算入口。
  说    明：通过传入的 BattleState 更新实体，行为调度和事件发布由调用方处理。
 ***************************************************************************/
class DamageResolver {
 public:
  /***************************************************************************
    函数名称：Resolve
    功    能：按目标实体编号结算伤害并更新生命和格挡。
    输入参数：state：本场战斗状态，成功结算时更新目标；request：来源、目标、伤害类别及数值。
    返 回 值：实际伤害结果或内部故障。
    说    明：先校验伤害类别和数值，再查找当前目标。
   ***************************************************************************/
  static DamageResolution Resolve(BattleState& state,
                                  const DamageRequest& request);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_DAMAGE_RESOLVER_H_
