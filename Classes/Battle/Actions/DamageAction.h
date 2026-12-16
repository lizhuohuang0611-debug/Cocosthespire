// 文件职责：定义一次具体的伤害行为，保存来源、目标、类别与伤害值。
// 调用关系：未来 EffectResolver 会创建 DamageAction 并交给执行器；
// 当前由测试创建。ActionExecutor 通过 GameAction::advance() 调用它，
// 它再把伤害请求交给 DamageResolver 处理。

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_DAMAGE_ACTION_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_DAMAGE_ACTION_H_

#include <optional>

#include "Battle/Actions/GameAction.h"
#include "Battle/Systems/DamageResolver.h"
#include "Common/Ids.h"
#include "Core/Contracts/BattleTypes.h"

namespace cts::battle {

// 一次同步伤害行为。构造对象只记录参数，不会造成伤害。
// 实际扣血必须等执行器调用 advance()；成功后执行器会销毁该对象。
class DamageAction final : public GameAction {
 public:
  // source 为伤害来源，target 为受伤实体，amount 为原始伤害。
  // kind 默认普通攻击；中毒与 HP 消耗需显式指定类别。
  DamageAction(std::optional<EntityId> source, EntityId target, int amount,
               DamageKind kind = DamageKind::Attack);

  // 从上下文获取真实状态，调用伤害规则，再将结果反馈给执行器。
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override;

 private:
  DamageRequest request_;  // 本行为自己的参数，不是战斗状态的副本。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_DAMAGE_ACTION_H_
