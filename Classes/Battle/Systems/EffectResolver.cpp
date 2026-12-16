/***************************************************************************
  文件名称：EffectResolver.cpp
  功    能：把基础效果转换成尚未执行的行为对象。
  调用关系：PlayCardSystem 在扣费前解析全部效果，再交给 PlayCardAction。
  说    明：只支持单目标攻击与施放者烧血；不认识的规格拒绝，不修改状态。
 ***************************************************************************/
#include "Battle/Systems/EffectResolver.h"

#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/DamageAction.h"

namespace cts::battle {

/***************************************************************************
  函数名称：EffectResolver::Resolve
  功    能：按声明顺序生成攻击或烧血行为。
  输入参数：effects：效果；actor：施放者；command_targets：已校验的目标。
  返 回 值：行为列表或 InvalidEffect。
  说    明：烧血绑定 Actor，不需要额外选目标；原有单目标攻击契约保留。
 ***************************************************************************/
EffectResolution EffectResolver::Resolve(
    const std::vector<EffectSpec>& effects, EntityId actor,
    const std::vector<EntityId>& command_targets) {
  std::vector<std::unique_ptr<GameAction>> actions;
  for (const auto& effect : effects) {
    const auto* primitive = std::get_if<PrimitiveEffectSpec>(&effect);
    if (!primitive) {
      return ActionFault{ActionFaultCode::InvalidEffect};
    }
    if (const auto* damage = std::get_if<DealDamageSpec>(&primitive->effect)) {
      if (primitive->targets != TargetBinding::CommandTargets ||
          command_targets.size() != 1 || damage->amount < 0) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      actions.push_back(std::make_unique<DamageAction>(
          actor, command_targets.front(), damage->amount));
    } else if (const auto* cost =
                   std::get_if<PayHpSpec>(&primitive->effect)) {
      if (primitive->targets != TargetBinding::Actor || cost->amount < 0) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      // 来源与目标都是 actor；HpCost 绕过格挡，允许扣至零。
      actions.push_back(std::make_unique<DamageAction>(
          actor, actor, cost->amount, DamageKind::HpCost));
    } else {
      return ActionFault{ActionFaultCode::InvalidEffect};
    }
  }
  // 此时所有行为仍未执行；若中途解析失败，局部智能指针自动释放。
  return EffectResolution{std::move(actions)};
}

}  // namespace cts::battle
