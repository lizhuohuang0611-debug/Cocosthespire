/***************************************************************************
  文件名称：GroupEffectAction.cpp
  功    能：实现按目标集合展开一组关联效果。
  调用关系：EffectResolver->GroupEffectAction->已有基础行为。
  说    明：按站位登记，终局由执行器取消普通后续；不使用敌人AIRNG。
 ***************************************************************************/
#include "Battle/Actions/GroupEffectAction.h"
#include <algorithm>
#include <memory>
#include <utility>
#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Actions/ResourceActions.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/EnemyDefeat.h"
#include "Model/BattleState.h"
namespace cts::battle {
/***************************************************************************
  函数名称：GroupEffectAction::advance
  功    能：重新取得目标，登记有序基础动作。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成、取消或内部故障。
  说    明：每个随机段独立求值；不重新选择已指定的死亡目标。
 ***************************************************************************/
StepResult GroupEffectAction::advance(ActionContext& context,
                                      const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  PlayerState* owner = nullptr;
  for (auto& p : state.players)
    if (p.entity == actor_) {
      if (owner) return ActionFault{ActionFaultCode::StateInvariant};
      owner = &p;
    }
  if (!owner) return ActionFault{ActionFaultCode::StateInvariant};
  if (!owner->isAlive()) return StepCompleted{};
  std::vector<EntityId> chosen;
  switch (spec_.targets) {
    case TargetBinding::AllLivingPlayers:
      for (const auto& p : state.players)
        if (p.isAlive()) chosen.push_back(p.entity);
      break;
    case TargetBinding::CommandPlayer: {
      if (targets_.size() != 1)
        return ActionFault{ActionFaultCode::InvalidEffect};
      bool found = false;
      for (const auto& p : state.players)
        if (p.entity == targets_.front()) {
          found = true;
          if (p.isAlive()) chosen.push_back(p.entity);
        }
      if (!found) return ActionFault{ActionFaultCode::InvalidEffect};
      break;
    }
    case TargetBinding::AllLivingEnemies:
    case TargetBinding::OtherLivingEnemies:
    case TargetBinding::RandomLivingEnemy:
      for (const auto& e : state.enemies)
        if (e.canReceiveHostileTarget() &&
            (spec_.targets != TargetBinding::OtherLivingEnemies ||
             std::find(targets_.begin(), targets_.end(), e.entity) ==
                 targets_.end())) {
          chosen.push_back(e.entity);
        }
      if (spec_.targets == TargetBinding::RandomLivingEnemy &&
          chosen.size() > 1) {
        const auto bound = static_cast<std::uint64_t>(chosen.size());
        const auto threshold = (std::uint64_t{0} - bound) % bound;
        std::uint64_t value;
        do {
          value = owner->effectRandom();
        } while (value < threshold);
        const auto id = chosen[value % bound];
        chosen = {id};
      }
      break;
    default:
      return ActionFault{ActionFaultCode::InvalidEffect};
  }
  const auto* attack = std::get_if<DealDamageSpec>(&spec_.effect);
  const auto* direct = std::get_if<DirectDamageSpec>(&spec_.effect);
  if (attack || direct) {
    std::vector<std::unique_ptr<GameAction>> hits;
    hits.reserve(chosen.size());
    for (const auto target : chosen) {
      if (attack)
        hits.push_back(std::make_unique<StatusDamageAction>(
            actor_, target, attack->amount, DamageKind::Attack, card_attack_,
            attack->focusMultiplier));
      else
        hits.push_back(std::make_unique<DamageAction>(
            actor_, target, direct->amount, DamageKind::NonAttack));
    }
    EnemyDefeat::ScheduleBatch(context, std::move(hits));
    return StepCompleted{};
  }
  for (const auto target : chosen) {
    if (const auto* status = std::get_if<ApplyStatusSpec>(&spec_.effect)) {
      context.scheduleFollowUp(std::make_unique<ApplyStatusAction>(
          actor_, target, status->status, status->stacks));
    } else if (const auto* block = std::get_if<GainBlockSpec>(&spec_.effect)) {
      // 队友获得的是直接格挡，不读取受益者敏捷来修正施放者卡牌。
      context.scheduleFollowUp(std::make_unique<GainBlockAction>(
          target, block->amount, card_modifier_ && target == actor_));
    } else if (const auto* heal = std::get_if<HealSpec>(&spec_.effect)) {
      context.scheduleFollowUp(
          std::make_unique<HealAction>(target, heal->amount));
    } else if (const auto* energy =
                   std::get_if<GainEnergySpec>(&spec_.effect)) {
      context.scheduleFollowUp(
          std::make_unique<GainEnergyAction>(target, energy->amount));
    } else {
      return ActionFault{ActionFaultCode::InvalidEffect};
    }
  }
  return StepCompleted{};
}
}  // namespace cts::battle
