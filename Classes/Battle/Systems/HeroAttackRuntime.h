#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_HEROATTACKRUNTIME_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_HEROATTACKRUNTIME_H_

#include <memory>

#include "Battle/Actions/GameAction.h"
#include "Common/Ids.h"

namespace cts::battle {
struct BattleState;
struct CardInstance;
struct PlayerState;

CardInstance* ResolvingAttackInstance(BattleState& state,
                                      const PlayerState& owner);
std::unique_ptr<GameAction> MakeConsumeAttack(EntityId actor, EntityId target,
                                              int damage);
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_HEROATTACKRUNTIME_H_
