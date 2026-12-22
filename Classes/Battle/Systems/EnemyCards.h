#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMY_CARDS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMY_CARDS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "Common/Ids.h"

namespace cts::battle {
class ActionContext;
class GameAction;
struct BattleState;
struct PlayerState;

namespace EnemyCards {

bool HasShatter(const BattleState& state);
// Applies the reaction to a staged state after the real shuffle, before the next draw.
bool CardPileShuffled(BattleState& staged, PlayerState& player);

std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player);

struct HandInfection {
  std::int32_t layers = 0;
  // Zero denotes no neighbor; the first and last cards are not adjacent.
  std::array<CardInstanceId, 2> neighbors{};
};
HandInfection CaptureInfection(const BattleState& state, const PlayerState& player,
                               std::size_t handIndex);
// Called once, after payment and before scheduling the initial play's effects.
void ScheduleInfection(ActionContext& context, PlayerId player, HandInfection infection);

}  // namespace EnemyCards
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMY_CARDS_H_
