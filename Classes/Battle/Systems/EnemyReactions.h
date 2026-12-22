#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYREACTIONS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYREACTIONS_H_

#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
struct BattleState;
struct EnemyState;
struct DamageRequest;
struct DamageResult;

namespace EnemyReactions {
void BeginRound(BattleState& state);
int BaseEnergy(const BattleState& state, int base);
bool RecordCardPlay(BattleState& state, CardInstanceId card);
MonsterFacts Facts(const BattleState& state, const EnemyState& enemy);
bool ReplansOnBoardChange(MonsterMechanic mechanic);
bool RefreshLiving(BattleState& state);
bool AfterDamage(BattleState& state, const DamageRequest& request, const DamageResult& hit);
bool AfterEnemyDeath(BattleState& state, const EnemyState& enemy);
bool BeforeMove(BattleState& state, EnemyState& enemy, const EnemyPlan& plan);
bool AfterMove(BattleState& state, EnemyState& enemy, std::uint32_t move);
}  // namespace EnemyReactions
}  // namespace cts::battle

#endif
