#include "Battle/Systems/EnemyReactions.h"

#include <algorithm>
#include <limits>
#include <random>

#include "Battle/Systems/DamageResolver.h"
#include "Battle/Systems/EnemyPlanning.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace cts::battle::EnemyReactions {
namespace {
using Rule = MonsterMechanic;

bool Add(BattleState& state, EnemyState& enemy, StatusTypeId status, int stacks) {
  return StatusSystem::Apply(state, enemy.entity, enemy.entity, status, stacks) != StatusResult::Fault;
}

bool Wake(BattleState& state, EnemyState& enemy) {
  if (!enemy.isAlive() || enemy.monsterAwakened) return true;
  enemy.monsterAwakened = true;
  return StatusSystem::Remove(state, enemy.entity, kDormantStatus, std::nullopt) != StatusResult::Fault &&
         StatusSystem::Remove(state, enemy.entity, kMetallicizeStatus, std::nullopt) != StatusResult::Fault;
}

bool UsesCards(Rule rule) {
  return rule == Rule::Hearing || rule == Rule::Imitate;
}

int ChampionThreshold(const EnemyState& enemy) {
  return static_cast<int>((static_cast<long long>(3 - enemy.monsterCrossedHealth) * enemy.maxHp + 3) / 4);
}
}

int OpeningHp(const EnemyDefinition& definition, std::uint64_t seed, std::size_t slot,
              std::size_t playerCount) {
  if (definition.monster != Rule::BatSwarm) return definition.maxHp;
  // 用开战种子和站位独立抽取；单/双人用同一个单人值，重试不会推进其他随机流。
  std::seed_seq opening{static_cast<std::uint32_t>(seed), static_cast<std::uint32_t>(seed >> 32),
                        std::uint32_t{0x42415448}, static_cast<std::uint32_t>(slot)};
  std::mt19937_64 random(opening);
  // 2^64 % 3 == 1；拒绝 0，避免取模偏差和库实现不同导致的分布差异。
  std::uint64_t roll;
  do { roll = random(); } while (roll == 0);
  const int hp = 13 + static_cast<int>(roll % 3);
  return playerCount == 2 ? (hp * 9 + 4) / 5 : hp;
}

int LimitHpLoss(const EnemyState& enemy, int hpLoss) {
  if (enemy.monster != Rule::Champion) return hpLoss;
  if (enemy.monsterChampionPending) return 0;
  if (enemy.monsterCrossedHealth >= 3) return hpLoss;
  return std::min(hpLoss, std::max(0, enemy.hp - ChampionThreshold(enemy)));
}

void BeginRound(BattleState& state) {
  state.monsterPlayedThisRound.clear();
  for (auto& enemy : state.enemies) {
    enemy.monsterFuryHits = 0;
    enemy.monsterMaxAttackLoss = 0;
    enemy.monsterShieldBeforeClear.reset();
  }
}

int BaseEnergy(const BattleState& state, int base) {
  if (state.stamp.round < 2 || std::none_of(state.enemies.begin(), state.enemies.end(), [](const auto& e) {
        return e.isAlive() && e.monster == Rule::Pendulum;
      })) return base;
  const bool extra = (state.stamp.round - 2) % 3 == 2;
  return extra ? base + (base < std::numeric_limits<int>::max()) : std::max(0, base - 1);
}

bool RecordCardPlay(BattleState& state, CardInstanceId card) {
  const bool tracksCards = std::any_of(state.enemies.begin(), state.enemies.end(), [](const auto& e) {
    return e.isAlive() && UsesCards(e.monster);
  });
  if (!tracksCards && std::none_of(state.enemies.begin(), state.enemies.end(), [](const auto& e) {
        return e.isAlive() && e.monster == Rule::Discipline;
      })) return true;
  const auto found = std::find_if(state.cardInstances.begin(), state.cardInstances.end(), [card](const auto& entry) {
    return entry.id == card;
  });
  if (found == state.cardInstances.end()) return false;
  const auto* player = state.findPlayer(found->owner);
  if (!player) return false;
  if (tracksCards) state.monsterPlayedThisRound.push_back(found->definition);
  for (auto& enemy : state.enemies) {
    if (!enemy.isAlive()) continue;
    if (UsesCards(enemy.monster) && !EnemyPlanning::RefreshMonster(state, enemy)) return false;
    if (enemy.monster != Rule::Discipline || state.stamp.round == 0 ||
        enemy.monsterActionRound == state.stamp.round) continue;
    // 轮初抽牌触发的自动出牌可能先于新意图；用本轮禁令，不能误读上一轮意图。
    const auto window = (state.stamp.round - 1) % 4;
    const auto kind = player->resolvingClass;
    // 预告保留同一招式的基础段数，展示层从同帧力量状态计算当前伤害。
    if (((window == 0 && kind == CardClass::Attack) || (window == 1 && kind == CardClass::Skill)) &&
        !Add(state, enemy, kStrengthStatus, 2)) return false;
  }
  return true;
}

MonsterFacts Facts(const BattleState& state, const EnemyState& enemy) {
  MonsterFacts facts;
  facts.previousHit = enemy.monsterPreviousHit;
  if (UsesCards(enemy.monster)) facts.played = state.monsterPlayedThisRound;
  facts.awakened = enemy.monsterAwakened;
  facts.reflectedLoss = enemy.monsterReflection;
  facts.enraged = enemy.monsterEnraged;
  facts.crossedThreshold = enemy.monsterChampionPending;
  facts.shieldBeforeClear = enemy.monsterShieldBeforeClear;
  facts.firstRound = enemy.defeat.firstRound;
  facts.skipped = enemy.defeat.skipAction;
  if (enemy.monster == Rule::Mirror && !state.enemies.empty()) {
    const auto& leader = state.enemies.front();
    facts.leaderDead = !leader.isAlive();
    if (leader.lastExecutedMove && (!leader.isAlive() || leader.monsterLastMoveRound + 1 == state.stamp.round)) {
      facts.leaderMove = leader.lastExecutedMove;
    }
    facts.leaderLastAttackReady = true;
    facts.leaderLastAttack = leader.monsterLastAttack;
    facts.leaderSwordCopied = enemy.monsterLeaderSwordCopied;
  }
  return facts;
}

bool ReplansOnBoardChange(Rule rule) {
  switch (rule) {
    case Rule::Overload: case Rule::Supply: case Rule::Sleep: case Rule::Bell:
    case Rule::ProtectThief: case Rule::ShieldBash: case Rule::Escort: case Rule::Enrage:
    case Rule::Judgment: case Rule::Train: case Rule::Champion: case Rule::Imbalance: case Rule::Mirror:
      return true;
    default: return false;
  }
}

bool RefreshLiving(BattleState& state) {
  for (auto& enemy : state.enemies) {
    if (enemy.isAlive() && ReplansOnBoardChange(enemy.monster) &&
        !EnemyPlanning::RefreshMonster(state, enemy)) return false;
  }
  return true;
}

bool AfterDamage(BattleState& state, const DamageRequest& request, const DamageResult& hit) {
  if (hit.skipped) return true;
  if (request.kind == DamageKind::Attack && hit.hp_lost > 0 && request.source) {
    auto* source = state.findEnemy(*request.source);
    if (source && source->isAlive() && !state.findEnemy(request.target)) {
      if (source->monster == Rule::Probe && source->lastExecutedMove % 10 == 1) source->monsterPreviousHit = true;
      if (source->monster == Rule::Drain && source->lastExecutedMove % 10 == 2) {
        source->hp += std::min(4, source->maxHp - source->hp);
      }
    }
  }
  auto* enemy = state.findEnemy(request.target);
  if (!enemy || !enemy->isAlive()) return true;
  const auto move = enemy->intent ? enemy->intent->moveId % 10 : 0;
  const bool pending = enemy->monsterActionRound != state.stamp.round;
  if (hit.hp_lost > 0) {
    if (enemy->monster == Rule::Sleep && !Wake(state, *enemy)) return false;
    if (enemy->monster == Rule::Enrage && !enemy->monsterEnraged && 2LL * enemy->hp <= enemy->maxHp) {
      enemy->monsterEnraged = true;
      if (!Add(state, *enemy, kStrengthStatus, 3)) return false;
    }
    if (enemy->monster == Rule::Champion && !enemy->monsterChampionPending &&
        enemy->monsterCrossedHealth < 3 && enemy->hp == ChampionThreshold(*enemy)) {
      ++enemy->monsterCrossedHealth;
      enemy->monsterChampionPending = true;
      if (!Add(state, *enemy, kStrengthStatus, 2)) return false;
    }
    if (request.kind == DamageKind::Attack && pending && move == 1 && enemy->monster == Rule::Reflection) {
      enemy->monsterMaxAttackLoss = std::max(enemy->monsterMaxAttackLoss, hit.hp_lost);
    }
    if (request.kind == DamageKind::Attack && pending && move == 2 && enemy->monster == Rule::Fury &&
        enemy->monsterFuryHits < 3) {
      ++enemy->monsterFuryHits;
      if (!Add(state, *enemy, kTemporaryStrengthStatus, 2)) return false;
    }
  }
  return (hit.block_absorbed == 0 && hit.hp_lost == 0) || RefreshLiving(state);
}

bool AfterEnemyDeath(BattleState& state, const EnemyState& enemy) {
  if (enemy.monster == Rule::Bell && !state.enemies.empty() && state.enemies.front().monster == Rule::Sleep &&
      !Wake(state, state.enemies.front())) return false;
  return RefreshLiving(state);
}

bool BeforeMove(BattleState& state, EnemyState& enemy, const EnemyPlan& plan) {
  const auto move = plan.moveId % 10;
  enemy.monsterActionRound = state.stamp.round;
  if (enemy.monster == Rule::Probe && move == 1) enemy.monsterPreviousHit = false;
  if (enemy.monster == Rule::Pride && enemy.hp == enemy.maxHp && !Add(state, enemy, kStrengthStatus, 2)) return false;
  if (enemy.monster == Rule::Judgment && move == 4 &&
      StatusSystem::Remove(state, enemy.entity, kArtifactStatus, 1) == StatusResult::Fault) return false;
  return true;
}

bool AfterMove(BattleState& state, EnemyState& enemy, std::uint32_t id) {
  const auto move = id % 10;
  enemy.monsterLastMoveRound = state.stamp.round;
  if (enemy.monster == Rule::Swordsman && move != 4) enemy.monsterLastAttack = id;
  if (enemy.monster == Rule::Mirror && move == 4 && !state.enemies.front().isAlive())
    enemy.monsterLeaderSwordCopied = true;
  if (enemy.monster == Rule::Reflection && move == 1) enemy.monsterReflection = enemy.monsterMaxAttackLoss;
  if (enemy.monster == Rule::Champion && move == 4) enemy.monsterChampionPending = false;
  if (enemy.monster == Rule::Reflection && move == 2) enemy.monsterReflection = 0;
  if (enemy.monster == Rule::Bell && move == 2 && !state.enemies.empty() &&
      state.enemies.front().monster == Rule::Sleep) {
    if (!Wake(state, state.enemies.front())) return false;
    return RefreshLiving(state);
  }
  return true;
}
}  // namespace cts::battle::EnemyReactions
