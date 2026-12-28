/***************************************************************************
  文件名称：DamageResolver.h
  功    能：声明用于按伤害类别处理格挡、生命损失及伤害结果的接口和数据类型。
  调用关系：DamageAction、BattleLifecycle、BossMechanics 引用本文件的声明，
            主要使用 ActionTypes、RoninCardRuntime、Ids 中的声明。
  说    明：具体实现位于 DamageResolver.cpp，调用方通过本文件使用战斗规则接口。
 ***************************************************************************/
// 文件职责：声明伤害请求、结算结果和伤害计算接口。
// 调用关系：DamageAction 在 advance() 中调用 DamageResolver::Resolve()；
// 测试也可直接调用它，单独验证格挡与生命值的计算是否正确。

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

// 描述一次尚未执行的伤害。只保存 ID 和数值，不保存实体指针，
// 因为从创建行为到执行行为之间，战斗状态可能已经变化。
/***************************************************************************
  类型名称：DamageRequest
  功    能：保存伤害请求相关的来源、目标、数值。
  说    明：包含 source、target、amount、kind、deferredFocusLoss 字段。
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

// 描述实际发生的变化，而不是请求的伤害值。
// 例如目标只有 2 HP，受到 10 点伤害，则 hp_lost 为 2。
/***************************************************************************
  类型名称：DamageResult
  功    能：汇总伤害的处理结果。
  说    明：包含 block_absorbed、hp_lost、target_died、skipped、shared 字段。
 ***************************************************************************/
struct DamageResult {
  int block_absorbed = 0;
  int hp_lost = 0;
  bool target_died = false;  // 仅当本次结算使存活目标变为死亡时为真。
  bool skipped = false;      // 目标已死亡，正常跳过本次伤害。
  std::optional<SharedHpLoss>
      shared{};  // 倒影已实际扣除的生命，不另算一次攻击。
};

// 成功时返回实际结算结果；内部数据或效果错误时返回故障。
// 已死亡目标的跳过属于正常结果，而不是内部故障。
/***************************************************************************
  类型名称：DamageResolution
  功    能：为伤害结算定义类型别名。
  说    明：通过 variant 保存一个分支，调用方按实际类型访问。
 ***************************************************************************/
using DamageResolution = std::variant<DamageResult, ActionFault>;

// 集中实现伤害规则。它没有成员数据，不持有 BattleState，
// 不负责调度行为、播放动画或发布战斗事件。
/***************************************************************************
  类型名称：DamageResolver
  功    能：按伤害类别处理格挡、生命损失及伤害结果。
  说    明：通过 Resolve 提供相关操作。
 ***************************************************************************/
class DamageResolver {
 public:
  // 通过目标 ID 在当前战斗中查找实体，原地修改其 HP 和格挡。
  // 先检查请求和目标数据；失败时不修改目标。source 在本阶段仅作为
  // 来源记录保留，来源权限、状态修正及出牌合法性由后续系统处理。
  /***************************************************************************
    函数名称：Resolve
    功    能：按伤害类别处理格挡、生命损失及伤害结果。
    输入参数：state：战斗状态，通过引用传入；request：本次请求。
    返 回 值：伤害结算。
    说    明：查询 DamageResolver 当前保存的数据。
   ***************************************************************************/
  static DamageResolution Resolve(BattleState& state,
                                  const DamageRequest& request);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_DAMAGE_RESOLVER_H_
