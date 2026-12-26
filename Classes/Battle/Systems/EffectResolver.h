/***************************************************************************
  文件名称：EffectResolver.h
  功    能：把数据型效果规格转换成待执行的行为。
  调用关系：PlayCardSystem 在扣费前调用；PlayCardAction 登记生成的行为。
  说    明：P3 支持单目标普通伤害、Actor 烧血、抽牌及格挡；其他规格明确返回内部故障。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EFFECTRESOLVER_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EFFECTRESOLVER_H_

#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {

/***************************************************************************
  类型名称：EffectResolution
  功    能：返回行为序列或解析故障。
  说    明：成功时调用方取得 unique_ptr 所有权；解析阶段不修改 BattleState。
 ***************************************************************************/
using EffectResolution = std::variant<
    std::vector<std::unique_ptr<GameAction>>, ActionFault>;

/***************************************************************************
  类型名称：EffectResolver
  功    能：从静态数据生成具有运行时参数的行为。
  说    明：与 DamageResolver 不同，这里不负责实际伤害结算。
 ***************************************************************************/
class EffectResolver {
 public:
  /***************************************************************************
    函数名称：EffectResolver::Resolve
    功    能：按声明顺序解析一组效果。
    输入参数：effects：效果规格；actor：施放者实体；command_targets：命令目标。
    返 回 值：行为序列或 ActionFault。
    说    明：目标是否合法由 PlayCardSystem 检查；这里只解析当前已实现的攻击、烧血、抽牌及格挡。
   ***************************************************************************/
  static EffectResolution Resolve(
      const std::vector<EffectSpec>& effects, EntityId actor,
      const std::vector<EntityId>& command_targets,
      bool card_modifier = true, bool card_attack = false,
      std::optional<EntityId> actor_status_source = std::nullopt);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EFFECTRESOLVER_H_
