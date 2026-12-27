#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_MISSING_COLORLESS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_MISSING_COLORLESS_H_

#include <memory>
#include <vector>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {
class ActionContext;
class ContentRegistry;
struct PlayerState;

std::unique_ptr<GameAction> MakeColorlessOperation(
    EntityId actor, const std::vector<EntityId>& targets,
    const ColorlessOperationSpec& spec, const ContentRegistry& registry);
bool ValidColorlessTrigger(const CardTriggerSpec& spec);
StepResult RunColorlessTrigger(ActionContext& context, PlayerState& player,
                               const CardTriggerSpec& spec);

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_MISSING_COLORLESS_H_
