#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_POTIONEFFECTSRUNTIME_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_POTIONEFFECTSRUNTIME_H_

#include <memory>
#include <vector>

#include "Battle/Actions/GameAction.h"
#include "Battle/Systems/PlayCardSystem.h"

namespace cts::battle {

struct BattleState;
struct PlayerState;

namespace PotionEffectsRuntime {

// 检查特殊效果及首批候选，不变更状态。Resolved 可能不需要追加行为。
PlayCardResult Prepare(const BattleState& state, PlayerId owner,
                       const PotionDefinition& definition,
                       const std::vector<EntityId>& targets,
                       const ContentRegistry* registry,
                       std::unique_ptr<GameAction>& action);

std::unique_ptr<GameAction> AfterNormalDraw(PlayerId owner);
std::unique_ptr<GameAction> AtTurnEnd(PlayerId owner);
void ExpireTurn(PlayerState& player);

}  // namespace PotionEffectsRuntime
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_POTIONEFFECTSRUNTIME_H_
