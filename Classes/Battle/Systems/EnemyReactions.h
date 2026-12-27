#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYREACTIONS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYREACTIONS_H_

#include <cstddef>
#include <cstdint>

#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
struct BattleState;
struct EnemyState;
struct DamageRequest;
struct DamageResult;

namespace EnemyReactions {
int OpeningHp(const EnemyDefinition& definition, std::uint64_t seed,
              std::size_t slot, std::size_t playerCount,
              int multiplier = kEnemyScalingDenominator);
// 已扣格挡并应用无实体；只限制本段实际失血，不提前提交状态或改预告。
int LimitHpLoss(const EnemyState& enemy, int hpLoss);
// 倒影总是归属于站位在它之前的最近剑士，即使该剑士已死亡。
const EnemyState* MirrorLeader(const BattleState& state,
                               const EnemyState& mirror);
void BeginRound(BattleState& state);
int BaseEnergy(const BattleState& state, int base);
bool RecordCardPlay(BattleState& state, CardInstanceId card);
MonsterFacts Facts(const BattleState& state, const EnemyState& enemy);
bool ReplansOnBoardChange(MonsterMechanic mechanic);
bool RefreshLiving(BattleState& state);
bool AfterDamage(BattleState& state, const DamageRequest& request,
                 const DamageResult& hit);
bool AfterEnemyDeath(BattleState& state, const EnemyState& enemy);
bool BeforeMove(BattleState& state, EnemyState& enemy, const EnemyPlan& plan);
bool AfterMove(BattleState& state, EnemyState& enemy, std::uint32_t move);
}  // namespace EnemyReactions
}  // namespace cts::battle

#endif
