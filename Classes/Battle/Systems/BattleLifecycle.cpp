/***************************************************************************
  文件名称：BattleLifecycle.cpp
  功    能：依据存活情况判定终局并处理伤害后的战斗阶段。
  调用关系：DamageAction调用AfterDamage；PlayCardSystem调用IsClosed。
  说    明：胜利保留在VictorySettlement，直到后续正式复活与结算模块完成。
 ***************************************************************************/
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/PotionSystem.h"

#include <algorithm>

#include "Model/BattleState.h"
#include "Battle/Systems/StatusSystem.h"
#include "Battle/Systems/BossMechanics.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Battle/Systems/EnemyDefeat.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/EnemyPlanning.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：ClearDeadPlayer
  功    能：清空死亡玩家的本场牌区及卡牌实例。
  输入参数：state：权威战斗；player：死亡玩家。
  返 回 值：无。
  说    明：按owner删除实例；其他玩家的牌与永久牌组不受影响。
 ***************************************************************************/
void ClearDeadPlayer(BattleState& state, PlayerState& player) {
  player.ready = true;
  player.piles = CardPiles{};
  player.resolvingHandIndex.reset();
  player.lastSelection.reset();
  player.lastDrawn.clear();
  player.lastDrawnBeforeMutation.reset();
  player.triggers.clear();
  player.playDamage.clear();
  player.resolvingCard.reset();
  auto& cards = state.cardInstances;
  cards.erase(std::remove_if(cards.begin(), cards.end(),
                             [&player](const CardInstance& card) {
                               return card.owner == player.player;
                             }),
              cards.end());
}

}  // namespace

/***************************************************************************
  函数名称：BattleLifecycle::IsClosed
  功    能：检查普通行为是否关闭。
  输入参数：state：只读状态。
  返 回 值：关闭时true。
  说    明：不依赖UI或网络。
 ***************************************************************************/
bool BattleLifecycle::IsClosed(const BattleState& state) {
  return state.phase == BattlePhase::VictorySettlement ||
         state.phase == BattlePhase::Victory ||
         state.phase == BattlePhase::Defeat || state.outcome.has_value();
}

/***************************************************************************
  函数名称：BattleLifecycle::AfterDamage
  功    能：根据实际伤害判断新死亡及终局。
  输入参数：state：战斗状态，通过引用传入；request：本次请求；result：结算结果。
  返 回 值：继续或取消当前行为链。
  说    明：先处理主目标，继续结算时再处理分摊伤害，避免重复处理同一目标。
 ***************************************************************************/
StepResult BattleLifecycle::AfterDamage(BattleState& state,
                                        const DamageRequest& request,
                                        const DamageResult& result) {
  // 若倒影分去正数，剑士此段必存活：分伤的基数已受剑士当前生命限制。
  // 先记录直接命中，再处理倒影失血及死亡；不重新计算伤害或触发攻击段效果。
  const auto step = AfterSingleDamage(state, request, result, false);
  if (!std::holds_alternative<StepCompleted>(step) || !result.shared)
    return step;
  const auto& shared = *result.shared;
  return AfterSingleDamage(
      state,
      {request.source, shared.target, shared.hp_lost, DamageKind::HpLoss},
      {0, shared.hp_lost, shared.target_died}, true);
}

/***************************************************************************
  函数名称：BattleLifecycle::AfterSingleDamage
  功    能：处理一次命中引起的实体死亡和击杀归属。
  输入参数：state：战斗状态，通过引用传入；request：本次请求；result：上一步的处理结果；
            shared：是否属于共享伤害。
  返 回 值：本次处理的步骤结果。
  说    明：先核对敌人的真实死亡条件，再登记击杀并处理战斗事件。
 ***************************************************************************/
StepResult BattleLifecycle::AfterSingleDamage(BattleState& state,
                                              const DamageRequest& request,
                                              const DamageResult& result,
                                              bool shared) {
  if (!result.skipped) {
    state.events.Record(DamageAppliedEvent{request.source, request.target,
                                           request.kind, result.block_absorbed,
                                           result.hp_lost});
  }
  if (!result.skipped) {
    for (auto& player : state.players) {
      if (request.source == player.entity) {
        const auto* enemy = state.findEnemy(request.target);
        const bool switching =
            enemy && enemy->phase == 1 && enemy->secondPhaseHp;
        const bool killed = result.target_died && !switching &&
                            (!enemy || EnemyDefeat::IsTrueKill(state, *enemy));
        const bool ghoulFeign = !shared && result.target_died && !switching &&
                                enemy &&
                                EnemyDefeat::WillGhoulFeign(state, *enemy);
        const DamageReadResult damage{
            request.target, request.kind,       result.block_absorbed,
            result.hp_lost, result.target_died, killed,
            ghoulFeign};
        if (!shared) player.lastDamage = damage;
        if (enemy && player.resolvingCard && !player.piles.resolving.empty()) {
          player.playDamage.push_back(damage);
          if (killed) {
            ++player.roundHistory.kills;
            ++player.battleHistory.kills;
            // 斩杀只认本次攻击；出牌后触发的能力伤害也可能在该牌归堆前击杀。
            if (request.kind == DamageKind::Attack &&
                !RecordKillReward(player)) {
              return ActionFault{ActionFaultCode::StateInvariant};
            }
          }
        }
      }
      if (player.entity == request.target) {
        if (result.hp_lost > 0) {
          ++player.roundHistory.hpLossCount;
          ++player.battleHistory.hpLossCount;
        }
        player.roundHistory.hpLost += result.hp_lost;
        player.battleHistory.hpLost += result.hp_lost;
        if (request.kind == DamageKind::Attack && request.source &&
            state.findEnemy(*request.source)) {
          player.roundHistory.enemyAttackHpLost += result.hp_lost;
          player.battleHistory.enemyAttackHpLost += result.hp_lost;
        }
      }
    }
  } else if (request.source) {
    // 明确无本段有效伤害，不能让后续规则误读前一段。
    for (auto& player : state.players)
      if (player.entity == *request.source) player.lastDamage.reset();
  }
  bool revived = false;
  if (result.target_died) {
    for (auto& player : state.players)
      if (player.entity == request.target) {
        revived = PotionSystem::TryRevive(state, player);
        break;
      }
  }
  // 完全格挡、中毒、付血不清除专注；仅实际敌方攻击失血。
  if (result.hp_lost > 0 && request.kind == DamageKind::Attack &&
      request.source && state.findEnemy(*request.source)) {
    for (auto& player : state.players) {
      if (player.entity != request.target) continue;
      if (!RoninCardRuntime::ApplyEnemyAttackFocusLoss(state, player,
                                                       request)) {
        return ActionFault{ActionFaultCode::StateInvariant};
      }
      break;
    }
  }
  EnemyDefeat::AfterHit(state, request, result);
  if (!BossMechanics::AfterDamage(state, request, result) ||
      !EnemyReactions::AfterDamage(state, request, result)) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }
  if (!result.target_died || revived) {
    return StepCompleted{};
  }

  // 第一条生命归零时先分流，不能登记死亡、击杀奖励或胜利。
  for (auto& enemy : state.enemies) {
    if (enemy.entity != request.target || enemy.phase != 1 ||
        !enemy.secondPhaseHp)
      continue;
    if (*enemy.secondPhaseHp <= 0 || enemy.hp != 0)
      return ActionFault{ActionFaultCode::StateInvariant};
    enemy.phase = 2;
    enemy.hp = enemy.maxHp = *enemy.secondPhaseHp;
    enemy.block = 0;
    enemy.phaseOpeningPending = true;
    if (enemy.mechanic == BossMechanic::Dragon) {
      enemy.dragonTransitionGuard = true;
      if (StatusSystem::Remove(state, enemy.entity, kStrengthStatus,
                               std::nullopt) == StatusResult::Fault ||
          StatusSystem::Remove(state, enemy.entity, kTemporaryStrengthStatus,
                               std::nullopt) == StatusResult::Fault ||
          StatusSystem::CleanseDragon(state, enemy.entity) ==
              StatusResult::Fault)
        return ActionFault{ActionFaultCode::StateInvariant};
      for (auto& player : state.players) {
        auto& flank = player.flankedEnemies;
        flank.erase(std::remove(flank.begin(), flank.end(), enemy.entity),
                    flank.end());
        auto& triggers = player.triggers;
        triggers.erase(std::remove_if(triggers.begin(), triggers.end(),
                                      [&](const auto& trigger) {
                                        return trigger.boundTarget ==
                                                   enemy.entity &&
                                               trigger.spec.response ==
                                                   CardResponse::BoundHpLoss;
                                      }),
                       triggers.end());
      }
    } else if (StatusSystem::Remove(state, enemy.entity,
                                    kTemporaryStrengthStatus,
                                    std::nullopt) == StatusResult::Fault ||
               StatusSystem::Remove(state, enemy.entity,
                                    kTemporaryDexterityStatus,
                                    std::nullopt) == StatusResult::Fault) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    enemy.intent.reset();
    enemy.plannedMove.reset();
    state.events.Record(EnemyPhaseChangedEvent{enemy.entity, enemy.phase,
                                               enemy.hp, enemy.maxHp});
    if (!EnemyPlanning::RefreshBoss(state, enemy))
      return ActionFault{ActionFaultCode::InvalidEffect};
    return StepCompleted{};
  }
  // 玩家死亡和敌人死亡都由 HP 表示；只有玩家需要清理自己的牌区。
  bool actor_died = false;
  for (auto& player : state.players) {
    if (player.entity == request.target) {
      const bool was_ready = player.ready;
      actor_died = !player.piles.resolving.empty() ||
                   (request.kind == DamageKind::HpCost &&
                    request.source == request.target);
      ClearDeadPlayer(state, player);
      state.events.Record(PlayerDiedEvent{player.player});
      if (!was_ready)
        state.events.Record(ReadyChangedEvent{player.player, true});
      break;
    }
  }

  for (auto& enemy : state.enemies) {
    if (enemy.entity != request.target) continue;
    const auto zero = EnemyDefeat::OnZero(state, request);
    if (zero == EnemyDefeat::ZeroResult::Fault)
      return ActionFault{ActionFaultCode::StateInvariant};
    if (zero == EnemyDefeat::ZeroResult::Handled) break;
    state.enemyGold.Refund(enemy.entity);
    state.events.Record(EnemyDiedEvent{enemy.entity});
    if (enemy.intent) {
      enemy.intent.reset();
      state.events.Record(EnemyIntentChangedEvent{enemy.entity, std::nullopt});
    }
    enemy.plannedMove.reset();
    if (!BossMechanics::AfterEnemyDeath(state, enemy) ||
        !EnemyReactions::AfterEnemyDeath(state, enemy))
      return ActionFault{ActionFaultCode::InvalidEffect};
    break;
  }

  if (EnemyDefeat::DefersOutcome(state)) {
    EnemyDefeat::DeferOutcome(state, actor_died);
    return StepCompleted{};
  }
  return CheckOutcome(state, actor_died);
}

/***************************************************************************
  函数名称：BattleLifecycle::CheckOutcome
  功    能：检查战场是否达到胜利或失败条件。
  输入参数：state：战斗状态，通过引用传入；actor_died：施放者是否已死亡。
  返 回 值：当前行为应继续、取消或报告故障的结果。
  说    明：锁定胜利时清理仍在假死的敌人，避免后续行动改变终局。
 ***************************************************************************/
StepResult BattleLifecycle::CheckOutcome(BattleState& state, bool actor_died) {
  if (IsClosed(state)) return StepCancelChain{};
  // 初始化应保证至少一名玩家与一名敌人；空容器不能被当成全灭。
  const auto alive = [](const auto& entity) { return entity.isAlive(); };
  if (!state.players.empty() &&
      std::none_of(state.players.begin(), state.players.end(), alive)) {
    state.phase = BattlePhase::Defeat;
    state.outcome = BattleOutcome::Defeat;
    state.events.Record(PhaseChangedEvent{state.phase, state.stamp.round});
    state.events.Record(BattleEndedEvent{BattleOutcome::Defeat});
    return StepCancelChain{};
  }
  if (!state.players.empty() && !state.enemies.empty() &&
      std::any_of(state.players.begin(), state.players.end(), alive) &&
      std::none_of(state.enemies.begin(), state.enemies.end(), alive)) {
    EnemyDefeat::RetirePendingGhouls(state);
    state.phase = BattlePhase::VictorySettlement;
    state.events.Record(PhaseChangedEvent{state.phase, state.stamp.round});
    return StepCancelChain{};
  }

  // 烧血导致当前施放者死亡时，队友仍然可以开启下一条根行为链。
  return actor_died ? StepResult{StepCancelChain{}}
                    : StepResult{StepCompleted{}};
}

}  // namespace cts::battle
