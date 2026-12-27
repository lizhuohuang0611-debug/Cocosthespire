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
// 在实际洗牌后、下次抽牌前，对暂存状态应用反应。
bool CardPileShuffled(BattleState& staged, PlayerState& player);

std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player);

struct HandInfection {
  std::int32_t layers = 0;
  // 零表示无相邻牌，首尾两张牌互不相邻。
  std::array<CardInstanceId, 2> neighbors{};
};
HandInfection CaptureInfection(const BattleState& state,
                               const PlayerState& player,
                               std::size_t handIndex);
// 支付费用后、调度首次出牌效果前调用一次。
void ScheduleInfection(ActionContext& context, PlayerId player,
                       HandInfection infection);

}  // namespace EnemyCards
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMY_CARDS_H_
