/***************************************************************************
  文件名称：EffectResolver.cpp
  功    能：实现效果规格到实际 GameAction 的类型分派。
  调用关系：后续 PlayCardAction 将解析成功的动作登记给 ActionContext。
  说    明：此处只构造对象，实际状态变化由 ActionExecutor 推进时发生。
 ***************************************************************************/

#include "Battle/Systems/EffectResolver.h"

#include <memory>
#include <variant>
#include <vector>

#include "Battle/Actions/DamageAction.h"

namespace cts::battle {

/***************************************************************************
  函数名称：EffectResolver::Resolve
  功    能：将普通伤害规格转换为 DamageAction。
  输入参数：effects：静态效果；actor：来源；command_targets：已给定目标。
  返 回 值：拥有所有行为的 vector，或 InvalidEffect 故障。
  说    明：任意一项不支持就返回故障，局部行为自动销毁，不留下半套效果。
 ***************************************************************************/
EffectResolution EffectResolver::Resolve(
    const std::vector<EffectSpec>& effects, EntityId actor,
    const std::vector<EntityId>& command_targets) {
  std::vector<std::unique_ptr<GameAction>> actions;
  for (const auto& effect : effects) {
    // 外层 variant 先区分基础效果与自定义效果。
    const auto* primitive = std::get_if<PrimitiveEffectSpec>(&effect);
    if (!primitive || primitive->targets != TargetBinding::CommandTargets ||
        command_targets.size() != 1) {
      return ActionFault{ActionFaultCode::InvalidEffect};
    }

    // 内层 variant 再判断具体效果类型。此阶段只支持普通攻击。
    const auto* damage = std::get_if<DealDamageSpec>(&primitive->effect);
    if (!damage || damage->amount < 0) {
      return ActionFault{ActionFaultCode::InvalidEffect};
    }

    // make_unique 创建行为对象并交给 vector，尚未执行扣血。
    actions.push_back(std::make_unique<DamageAction>(
        actor, command_targets.front(), damage->amount));
  }
  // 按原声明顺序返回；C++17 允许将局部 vector 移入 variant。
  return EffectResolution{std::move(actions)};
}

}  // namespace cts::battle
