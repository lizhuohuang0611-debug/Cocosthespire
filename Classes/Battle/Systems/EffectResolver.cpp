/***************************************************************************
  文件名称：EffectResolver.cpp
  功    能：实现将静态效果规格转换为有序的运行时行为。
  调用关系：PlayCardSystem在扣费前解析；PlayCardAction登记效果。
  说    明：支持单目标攻击、Actor烧血、Actor抽牌与Actor格挡；其他规格明确拒绝。
 ***************************************************************************/

#include "Battle/Systems/EffectResolver.h"

#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Actions/GroupEffectAction.h"
#include "Battle/Actions/ResourceActions.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/StatusSystem.h"

namespace cts::battle {

/***************************************************************************
  函数名称：EffectResolver::Resolve
  功    能：将效果规格按声明顺序转换为待执行行为。
  输入参数：effects：效果规格；actor：发起效果的实体编号；command_targets：命令目标；
            card_modifier：是否应用卡牌修正；card_attack：是否按卡牌攻击处理；
            actor_status_source：施放者状态的来源实体。
  返 回 值：拥有行为序列的成功结果或 ActionFault。
  说    明：按效果类型选择对应行为，处理伤害、格挡、抽牌、状态及资源变化。
 ***************************************************************************/
EffectResolution EffectResolver::Resolve(
    const std::vector<EffectSpec>& effects, EntityId actor,
    const std::vector<EntityId>& command_targets, bool card_modifier,
    bool card_attack, std::optional<EntityId> actor_status_source) {
  std::vector<std::unique_ptr<GameAction>> actions;
  for (const auto& effect : effects) {
    const auto* primitive = std::get_if<PrimitiveEffectSpec>(&effect);
    if (!primitive) {
      return ActionFault{ActionFaultCode::InvalidEffect};
    }
    // 群体绑定与单体绑定分开验证；实际目标在动作执行时展开。
    const auto binding = primitive->targets;
    const bool enemy_group = binding == TargetBinding::AllLivingEnemies ||
                             binding == TargetBinding::OtherLivingEnemies ||
                             binding == TargetBinding::RandomLivingEnemy;
    const bool player_group = binding == TargetBinding::AllLivingPlayers ||
                              binding == TargetBinding::CommandPlayer;
    if (enemy_group || player_group) {
      bool valid = false;
      if (const auto* status =
              std::get_if<ApplyStatusSpec>(&primitive->effect)) {
        valid = StatusSystem::CanApply(status->status, status->stacks);
      } else if (const auto* damage =
                     std::get_if<DealDamageSpec>(&primitive->effect)) {
        valid = enemy_group && damage->amount >= 0 &&
                damage->focusMultiplier >= 1 && damage->focusMultiplier <= 4;
      } else if (const auto* damage =
                     std::get_if<DirectDamageSpec>(&primitive->effect)) {
        valid = enemy_group && damage->amount >= 0;
      } else if (const auto* block =
                     std::get_if<GainBlockSpec>(&primitive->effect)) {
        valid = player_group && block->amount >= 0;
      } else if (const auto* energy =
                     std::get_if<GainEnergySpec>(&primitive->effect)) {
        valid = player_group && energy->amount >= 0;
      } else if (const auto* heal = std::get_if<HealSpec>(&primitive->effect)) {
        valid = player_group && heal->amount >= 0;
      }
      if (!valid || ((binding == TargetBinding::OtherLivingEnemies ||
                      binding == TargetBinding::CommandPlayer) &&
                     command_targets.size() != 1)) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      actions.push_back(std::make_unique<GroupEffectAction>(
          actor, *primitive, command_targets, card_modifier, card_attack));
      continue;
    }
    if (const auto* damage = std::get_if<DealDamageSpec>(&primitive->effect)) {
      if (primitive->targets != TargetBinding::CommandTargets ||
          command_targets.size() != 1 || damage->amount < 0 ||
          damage->focusMultiplier < 1 || damage->focusMultiplier > 4) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      actions.push_back(std::make_unique<StatusDamageAction>(
          actor, command_targets.front(), damage->amount, DamageKind::Attack,
          card_attack, damage->focusMultiplier));
    } else if (const auto* direct =
                   std::get_if<DirectDamageSpec>(&primitive->effect)) {
      if (direct->amount < 0 ||
          (primitive->targets != TargetBinding::Actor &&
           (primitive->targets != TargetBinding::CommandTargets ||
            command_targets.size() != 1))) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      const auto target = primitive->targets == TargetBinding::Actor
                              ? actor
                              : command_targets.front();
      actions.push_back(std::make_unique<DamageAction>(
          actor, target, direct->amount, DamageKind::NonAttack));
    } else if (const auto* cost = std::get_if<PayHpSpec>(&primitive->effect)) {
      if (primitive->targets != TargetBinding::Actor || cost->amount < 0) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      actions.push_back(std::make_unique<DamageAction>(
          actor, actor, cost->amount, DamageKind::HpCost));
    } else if (const auto* draw =
                   std::get_if<DrawCardsSpec>(&primitive->effect)) {
      if (primitive->targets != TargetBinding::Actor) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      // 执行时才读取实时牌堆和随机状态。
      actions.push_back(std::make_unique<DrawCardsAction>(
          actor, draw->count, false, false, draw->untilHandFull));
    } else if (const auto* status =
                   std::get_if<ApplyStatusSpec>(&primitive->effect)) {
      // CTS_P4_RESOLVER：在扣费前检查状态类型、层数和目标绑定。
      if (!StatusSystem::CanApply(status->status, status->stacks)) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      EntityId target = actor;
      if (primitive->targets == TargetBinding::CommandTargets &&
          command_targets.size() == 1) {
        target = command_targets.front();
      } else if (primitive->targets != TargetBinding::Actor) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      const auto source = primitive->targets == TargetBinding::Actor
                              ? actor_status_source.value_or(actor)
                              : actor;
      actions.push_back(std::make_unique<ApplyStatusAction>(
          source, target, status->status, status->stacks));
    } else if (const auto* energy =
                   std::get_if<GainEnergySpec>(&primitive->effect)) {
      if (primitive->targets != TargetBinding::Actor || energy->amount < 0) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      actions.push_back(
          std::make_unique<GainEnergyAction>(actor, energy->amount));
    } else if (const auto* heal = std::get_if<HealSpec>(&primitive->effect)) {
      if (primitive->targets != TargetBinding::Actor || heal->amount < 0) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      actions.push_back(std::make_unique<HealAction>(actor, heal->amount));
    } else if (const auto* remove =
                   std::get_if<RemoveStatusSpec>(&primitive->effect)) {
      if (!StatusSystem::IsSupported(remove->status)) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      EntityId target = actor;
      if (primitive->targets == TargetBinding::CommandTargets &&
          command_targets.size() == 1) {
        target = command_targets.front();
      } else if (primitive->targets != TargetBinding::Actor) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      actions.push_back(std::make_unique<RemoveStatusAction>(
          target, remove->status, remove->count, actor));
    } else if (const auto* adjust =
                   std::get_if<AdjustNormalDrawSpec>(&primitive->effect)) {
      if (primitive->targets != TargetBinding::Actor) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      actions.push_back(
          std::make_unique<AdjustNormalDrawAction>(actor, adjust->delta));
    } else if (const auto* block =
                   std::get_if<GainBlockSpec>(&primitive->effect)) {
      if (primitive->targets != TargetBinding::Actor || block->amount < 0) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      // 格挡作用于施放者；实际加值发生在执行器推进时。
      actions.push_back(std::make_unique<GainBlockAction>(actor, block->amount,
                                                          card_modifier));
    } else {
      return ActionFault{ActionFaultCode::InvalidEffect};
    }
  }
  return EffectResolution{std::move(actions)};
}

}  // namespace cts::battle
