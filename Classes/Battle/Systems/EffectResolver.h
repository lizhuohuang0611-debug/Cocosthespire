/***************************************************************************
  文件名称：EffectResolver.h
  功    能：声明用于将静态效果规格转换为有序的运行时行为的接口和数据类型。
  调用关系：PlayCardSystem 在支付费用前预检效果，PlayCardAction 登记生成的行为。
  说    明：解析阶段移交行为所有权，实际结算由执行器推进。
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
  说    明：成功时调用方取得unique_ptr所有权；解析阶段不修改BattleState。
 ***************************************************************************/
using EffectResolution =
    std::variant<std::vector<std::unique_ptr<GameAction>>, ActionFault>;

/***************************************************************************
  类型名称：EffectResolver
  功    能：从静态数据生成具有运行时参数的行为。
  说    明：与DamageResolver不同，这里不负责实际伤害结算。
 ***************************************************************************/
class EffectResolver {
 public:
  /***************************************************************************
    函数名称：Resolve
    功    能：将效果规格按声明顺序转换为待执行行为。
    输入参数：effects：效果规格；actor：施放者实体；command_targets：命令目标；
              card_modifier：是否应用卡牌修正，默认为 true；
              card_attack：是否按卡牌攻击处理，默认为 false；
              actor_status_source：施放者状态的来源实体，默认为 std::nullopt。
    返 回 值：拥有行为序列的成功结果或 ActionFault。
    说    明：按效果类型选择对应行为，处理伤害、格挡、抽牌、状态及资源变化。
   ***************************************************************************/
  static EffectResolution Resolve(
      const std::vector<EffectSpec>& effects, EntityId actor,
      const std::vector<EntityId>& command_targets, bool card_modifier = true,
      bool card_attack = false,
      std::optional<EntityId> actor_status_source = std::nullopt);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EFFECTRESOLVER_H_
