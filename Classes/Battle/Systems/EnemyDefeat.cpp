#include "Battle/Systems/EnemyDefeat.h"

#include <algorithm>
#include <limits>
#include <random>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

using Monster = MonsterMechanic;
using Zero = EnemyDefeat::ZeroResult;
constexpr std::uint32_t kLastRound = std::numeric_limits<std::uint32_t>::max();

ActionFault Fault() { return {ActionFaultCode::StateInvariant}; }

void ClearIntent(BattleState& state, EnemyState& enemy) {
  enemy.plannedMove.reset();
  if (!enemy.intent) return;
  enemy.intent.reset();
  state.events.Record(EnemyIntentChangedEvent{enemy.entity, std::nullopt});
}

enum class Retirement { Death, Disarmed, Escaped };

// 只由无直接伤害来源的退场调用。普通伤害的真死亡事件由 BattleLifecycle 登记。
void Retire(BattleState& state, EnemyState& enemy,
            Retirement reason = Retirement::Death) {
  if (enemy.defeat.retired) return;
  enemy.hp = 0;
  enemy.block = 0;
  enemy.defeat.wakeRound = 0;
  enemy.defeat.fuseRound = 0;
  enemy.defeat.revengePending = false;
  enemy.defeat.retired = true;
  enemy.defeat.disarmed = reason == Retirement::Disarmed;
  if (reason == Retirement::Escaped) {
    enemy.monsterEscaped = true;
    enemy.statuses.clear();
  }
  if (reason == Retirement::Death)
    state.events.Record(EnemyDiedEvent{enemy.entity});
  ClearIntent(state, enemy);
}

void DisarmBarrels(BattleState& state) {
  for (auto& barrel : state.enemies) {
    if (barrel.monster == Monster::Barrel && barrel.isAlive())
      Retire(state, barrel, Retirement::Disarmed);
  }
}

bool HasStanding(const BattleState& state, Monster monster) {
  return std::any_of(state.enemies.begin(), state.enemies.end(),
                     [=](const auto& enemy) {
                       return enemy.monster == monster && enemy.isAlive();
                     });
}

bool HasOtherStanding(const BattleState& state, const EnemyState& fallen) {
  return std::any_of(state.enemies.begin(), state.enemies.end(),
                     [&](const auto& enemy) {
                       return enemy.entity != fallen.entity && enemy.isAlive();
                     });
}

bool SettleRevenge(BattleState& state) {
  for (auto& fallen : state.enemies) {
    if (fallen.monster != Monster::LifeLink || !fallen.defeat.revengePending)
      continue;
    for (const auto& ally : state.enemies) {
      if (ally.monster == Monster::LifeLink && ally.isAlive() &&
          StatusSystem::Apply(state, fallen.entity, ally.entity,
                              kStrengthStatus, 2) == StatusResult::Fault) {
        return false;
      }
    }
    fallen.defeat.revengePending = false;
  }
  return true;
}

StepResult SettleBatch(BattleState& state) {
  if (!SettleRevenge(state)) return Fault();
  return BattleLifecycle::CheckOutcome(
      state, std::exchange(state.defeatBatch.actorDied, false));
}

StepResult Revive(BattleState& state, EnemyState& enemy) {
  if (enemy.isAlive() || enemy.defeat.retired) return Fault();
  const bool linked = enemy.monster == Monster::LifeLink;
  if (linked) {
    const int reviveHp = ScaleEnemyValue(15, state.enemyScalingMultiplier);
    if (enemy.maxHp < reviveHp) return Fault();
    enemy.hp = reviveHp;
  } else {
    const int growth = ScaleEnemyValue(4, state.enemyScalingMultiplier);
    if (state.stamp.round == kLastRound || enemy.maxHp <= 0 ||
        enemy.maxHp > std::numeric_limits<int>::max() - growth)
      return Fault();
    enemy.maxHp += growth;
    enemy.hp = enemy.maxHp;
    enemy.defeat.firstRound = state.stamp.round + 1;
  }
  enemy.block = 0;
  enemy.defeat.wakeRound = 0;
  // 状态接口只处理存活实体；先恢复生命，再清除假死前的临时状态。
  // 死士的永久力量在假死时不参与任何其他机制，可直接保留原登记。
  for (std::size_t i = enemy.statuses.size(); i > 0; --i) {
    const auto type = enemy.statuses[i - 1].type;
    if (linked && type == kStrengthStatus) continue;
    if (StatusSystem::Remove(state, enemy.entity, type, std::nullopt) !=
        StatusResult::Changed)
      return Fault();
  }
  // 不同来源的力量可相互抵消，显示为零时仍需保留来源。
  if ((!linked && StatusSystem::Remove(state, enemy.entity, kStrengthStatus,
                                       std::nullopt) == StatusResult::Fault) ||
      StatusSystem::Remove(state, enemy.entity, kTemporaryStrengthStatus,
                           std::nullopt) == StatusResult::Fault) {
    return Fault();
  }
  return StepCompleted{};
}

// 炸死出牌者时，先执行存活队友已登记的受击响应，再取消剩余牌效果。
class CancelDeadActor final : public GameAction {
 public:
  StepResult advance(ActionContext&, const ResumeInput&) override {
    return StepCancelChain{};
  }
};

// 同一批的状态清理有取消收尾；非终局取消也不能把延迟判定带到下一根链。
class FinishBatch final : public ActionFinalizer {
 public:
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (state.defeatBatch.depth == 0) return Fault();
    if (--state.defeatBatch.depth != 0) return StepCompleted{};
    return SettleBatch(state);
  }

  CancelResult cancel(BattleState& state) override {
    if (state.defeatBatch.depth == 0) return CancelResult::Fault;
    if (--state.defeatBatch.depth == 0 && !BattleLifecycle::IsClosed(state)) {
      if (!SettleRevenge(state)) return CancelResult::Fault;
      BattleLifecycle::CheckOutcome(
          state, std::exchange(state.defeatBatch.actorDied, false));
    }
    return CancelResult::Unwind;
  }
};

}  // namespace

bool EnemyDefeat::Initialize(BattleState& state) {
  std::vector<EnemyState*> barrels;
  for (auto& enemy : state.enemies) {
    if (enemy.monster == Monster::FeignDeath) enemy.defeat.undyingRemaining = 2;
    if (enemy.monster == Monster::Barrel) barrels.push_back(&enemy);
  }
  if (barrels.size() == 2) {
    const auto first =
        (state.monsterPrivateSeed ? std::mt19937_64{*state.monsterPrivateSeed}()
                                  : state.enemyDecisionRandom()) &
        1u;
    barrels[first]->defeat.fuseRound = 3;
    barrels[1 - first]->defeat.fuseRound = 5;
  }
  return true;
}

bool EnemyDefeat::WillGhoulFeign(const BattleState& state,
                                 const EnemyState& enemy) {
  return UndyingRemaining(enemy) > 0 && HasOtherStanding(state, enemy);
}

bool EnemyDefeat::IsTrueKill(const BattleState& state,
                             const EnemyState& enemy) {
  return enemy.monster != Monster::LifeLink && !WillGhoulFeign(state, enemy);
}

bool EnemyDefeat::IsFeigning(const EnemyState& enemy) {
  return !enemy.isAlive() && !enemy.defeat.retired &&
         (enemy.monster == Monster::LifeLink ||
          (enemy.monster == Monster::FeignDeath &&
           enemy.defeat.wakeRound != 0));
}

int EnemyDefeat::UndyingRemaining(const EnemyState& enemy) {
  return enemy.monster == Monster::FeignDeath && !enemy.defeat.retired
             ? enemy.defeat.undyingRemaining
             : 0;
}

void EnemyDefeat::RetirePendingGhouls(BattleState& state) {
  for (auto& enemy : state.enemies) {
    if (enemy.monster == Monster::FeignDeath && IsFeigning(enemy))
      Retire(state, enemy);
  }
}

EnemyDefeat::ZeroResult EnemyDefeat::OnZero(BattleState& state,
                                            const DamageRequest& request) {
  auto* enemy = state.findEnemy(request.target);
  if (!enemy || enemy->hp != 0) return Zero::Fault;
  auto& traits = enemy->defeat;
  switch (enemy->monster) {
    case Monster::Barrel:
      if (traits.retired) return Zero::Fault;
      traits.retired = true;
      traits.fuseRound = 0;
      state.defeatBatch.pendingExplosions.push_back(enemy->entity);
      return Zero::TrueDeath;
    case Monster::Demolition:
      traits.stunned = false;
      state.defeatBatch.disarmPending = true;
      return Zero::TrueDeath;
    case Monster::Swordsman: {
      // 倒影属于阵容中在它前面的最近剑士。只让仍存活的倒影退场，不作击杀结算。
      for (auto& minion : state.enemies) {
        if (minion.monster == Monster::Mirror && minion.isAlive() &&
            EnemyReactions::MirrorLeader(state, minion) == enemy) {
          Retire(state, minion, Retirement::Escaped);
        }
      }
      return Zero::TrueDeath;
    }
    case Monster::Infection: {
      // 试药鼠属于阵容中在它前面的最近医生；只让该医生仍存活的爪牙退场。
      bool owned = false;
      for (auto& minion : state.enemies) {
        if (minion.monster == Monster::Infection) owned = &minion == enemy;
        if (owned && minion.monster == Monster::InfectionMinion &&
            minion.isAlive()) {
          Retire(state, minion, Retirement::Escaped);
        }
      }
      return Zero::TrueDeath;
    }
    case Monster::FeignDeath: {
      const bool hasOtherStanding = HasOtherStanding(state, *enemy);
      if (WillGhoulFeign(state, *enemy)) {
        if (state.stamp.round == kLastRound) return Zero::Fault;
        --traits.undyingRemaining;
        traits.wakeRound = state.stamp.round + 1;
        enemy->block = 0;
        ClearIntent(state, *enemy);
        return Zero::Handled;
      }
      if (!hasOtherStanding) RetirePendingGhouls(state);
      traits.retired = true;
      return Zero::TrueDeath;
    }
    case Monster::LifeLink:
      if (!HasStanding(state, Monster::LifeLink)) {
        for (auto& ally : state.enemies) {
          if (ally.monster == Monster::LifeLink) Retire(state, ally);
        }
      } else {
        enemy->block = 0;
        traits.wakeRound = 0;  // 从归零后的本人下一次行动起算。
        traits.revengePending = true;
        ClearIntent(state, *enemy);
      }
      return Zero::Handled;
    default:
      return Zero::TrueDeath;
  }
}

void EnemyDefeat::AfterHit(BattleState& state, const DamageRequest& request,
                           const DamageResult& hit) {
  if (!state.defeatBatch.explosionSource ||
      request.source != state.defeatBatch.explosionSource || hit.hp_lost <= 0 ||
      hit.target_died)
    return;
  auto* enemy = state.findEnemy(request.target);
  if (enemy && enemy->monster == Monster::Demolition)
    enemy->defeat.stunned = true;
}

bool EnemyDefeat::DefersOutcome(const BattleState& state) {
  const auto& batch = state.defeatBatch;
  return batch.depth != 0 || batch.disarmPending || batch.explosionSource ||
         !batch.pendingExplosions.empty();
}

void EnemyDefeat::DeferOutcome(BattleState& state, bool actorDied) {
  state.defeatBatch.actorDied = state.defeatBatch.actorDied || actorDied;
}

StepResult EnemyDefeat::ResolveExplosion(ActionContext& context) {
  auto& state = context.state();
  auto& batch = state.defeatBatch;
  // 已归零的桶才在队列中。每桶的所有伤害先于易伤，再处理伤害刚加入的桶。
  for (std::size_t i = 0; i < batch.pendingExplosions.size(); ++i) {
    const auto source = batch.pendingExplosions[i];
    const auto* barrel = state.findEnemy(source);
    if (!barrel || barrel->monster != Monster::Barrel ||
        !barrel->defeat.retired || barrel->isAlive()) {
      return Fault();
    }
    batch.explosionSource = source;
    std::vector<EntityId> targets;
    for (const auto& player : state.players)
      if (player.isAlive()) targets.push_back(player.entity);
    for (const auto& enemy : state.enemies)
      if (enemy.isAlive()) targets.push_back(enemy.entity);
    for (const auto target : targets) {
      // 前一段可能杀死或遣散后续目标（例如剑士的倒影）。
      const auto alive = StatusSystem::IsAlive(state, target);
      if (!alive) return Fault();
      if (!*alive) continue;
      // 只有此机制可从已死的桶出手；AttackAmount 仍使用目标的易伤和减伤规则。
      const auto amount = StatusSystem::AttackAmount(state, source, target, 8);
      if (!amount) return Fault();
      const auto hit = DamageAction::ResolveHit(
          context, {source, target, *amount, DamageKind::Attack});
      if (!std::holds_alternative<StepCompleted>(hit)) return hit;
    }
    for (const auto target : targets) {
      const auto alive = StatusSystem::IsAlive(state, target);
      if (!alive) return Fault();
      if (*alive &&
          StatusSystem::Apply(state, source, target, kVulnerableStatus, 2) ==
              StatusResult::Fault) {
        return Fault();
      }
    }
  }
  batch.pendingExplosions.clear();
  batch.explosionSource.reset();
  return StepCompleted{};
}

StepResult EnemyDefeat::AfterDamage(ActionContext& context) {
  auto& state = context.state();
  const bool exploded = !state.defeatBatch.pendingExplosions.empty();
  if (exploded) {
    const auto result = ResolveExplosion(context);
    if (!std::holds_alternative<StepCompleted>(result)) return result;
  }
  const bool disarmed = std::exchange(state.defeatBatch.disarmPending, false);
  if (disarmed) DisarmBarrels(state);
  // 仍锁定真实终局；非终局的爆炸先保留存活队友的受击响应。
  if (std::exchange(state.defeatBatch.actorDied, false)) {
    if (!exploded) return BattleLifecycle::CheckOutcome(state, true);
    const auto outcome = BattleLifecycle::CheckOutcome(state);
    if (!std::holds_alternative<StepCompleted>(outcome)) return outcome;
    context.scheduleFollowUp(std::make_unique<CancelDeadActor>());
    return StepCompleted{};
  }
  if (state.defeatBatch.depth != 0) return StepCompleted{};
  if (exploded || disarmed) return SettleBatch(state);
  return SettleRevenge(state) ? StepResult{StepCompleted{}}
                              : StepResult{Fault()};
}

bool EnemyDefeat::NeedsBatch(const BattleState& state) {
  return HasStanding(state, Monster::LifeLink);
}

void EnemyDefeat::ScheduleBatch(
    ActionContext& context, std::vector<std::unique_ptr<GameAction>> actions) {
  const bool batch = !actions.empty() && NeedsBatch(context.state());
  if (batch) ++context.state().defeatBatch.depth;
  for (auto& action : actions) context.scheduleFollowUp(std::move(action));
  if (batch) context.scheduleFollowUp(std::make_unique<FinishBatch>());
}

StepResult EnemyDefeat::BeginPhase(ActionContext& context) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  // 先统一结算本阶段到期的假死，不按敌方站位或后续伤害的顺序复活。
  for (auto& enemy : state.enemies) {
    const auto wake = enemy.defeat.wakeRound;
    if (enemy.monster == Monster::FeignDeath && IsFeigning(enemy) &&
        wake <= state.stamp.round) {
      const auto result = Revive(state, enemy);
      if (!std::holds_alternative<StepCompleted>(result)) return result;
    }
  }
  for (auto& enemy : state.enemies) {
    if (enemy.monster == Monster::Barrel && enemy.isAlive() &&
        enemy.defeat.fuseRound != 0 &&
        enemy.defeat.fuseRound <= state.stamp.round) {
      Retire(state, enemy);
      state.defeatBatch.pendingExplosions.push_back(enemy.entity);
      const auto result = AfterDamage(context);
      if (!std::holds_alternative<StepCompleted>(result)) return result;
    }
  }
  return StepCompleted{};
}

StepResult EnemyDefeat::BeginAction(ActionContext& context, EntityId id) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  auto* enemy = state.findEnemy(id);
  if (!enemy) return Fault();
  auto& traits = enemy->defeat;
  traits.skipAction = false;
  if (traits.retired) return StepCompleted{};
  if (enemy->monster == Monster::LifeLink && IsFeigning(*enemy)) {
    traits.skipAction = true;
    if (traits.wakeRound == 0) {
      if (state.stamp.round == kLastRound) return Fault();
      traits.wakeRound = state.stamp.round + 1;
    } else if (traits.wakeRound <= state.stamp.round) {
      return Revive(state, *enemy);
    }
  } else if (enemy->monster == Monster::FeignDeath) {
    traits.skipAction = state.stamp.round < traits.firstRound;
  } else if (enemy->monster == Monster::Demolition) {
    traits.skipAction = std::exchange(traits.stunned, false);
  }
  return StepCompleted{};
}

}  // namespace cts::battle
