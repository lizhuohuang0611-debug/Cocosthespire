#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BOSS_MECHANICS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BOSS_MECHANICS_H_

#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

class ActionContext;
struct BattleState;
struct DamageRequest;
struct DamageResult;
struct EnemyState;
struct TurnConfig;

namespace BossMechanics {
bool IsOre(BossMechanic mechanic);
void RetireOre(BattleState& state, EnemyState& ore);
bool Initialize(BattleState& state, const TurnConfig& config);
bool AfterDamage(BattleState& state, const DamageRequest& request, const DamageResult& result);
bool AfterEnemyDeath(BattleState& state, EnemyState& enemy);
bool RecordCardPlay(BattleState& state, CardClass type);
void BeginRound(BattleState& state);
bool ExtraDraw(BattleState& state);
bool SettleEnergy(BattleState& state);
void BeforeMove(ActionContext& context, const EnemyState& enemy);
void BeforeHandDamage(ActionContext& context, PlayerId owner);
}  // namespace BossMechanics
}  // namespace cts::battle

#endif
