#pragma once

#include <algorithm>
#include <string_view>

#include "Content/Dragon.h"
#include "Content/Monsters.h"
#include "Content/StageBoss.h"

namespace cocosthespire {

struct EnemyDisplayInfo
{
    std::string_view name;
    bool is_boss = false;
};

inline EnemyDisplayInfo ResolveEnemyDisplayInfo(cts::battle::EnemyDefinitionId definition)
{
    using namespace cts::content;
    if (const auto name = BossEnemyName(definition); !name.empty())
    {
        const auto& bosses = StageBosses();
        const bool main_boss = std::any_of(bosses.begin(), bosses.end(), [definition](const auto& boss) {
            return boss.solo.id == definition || boss.duo.id == definition;
        });
        return {name, main_boss};
    }
    if (definition == DragonDefinition(1)->id || definition == DragonDefinition(2)->id)
    {
        return {"巨龙", true};
    }
    if (const auto* monster = MonsterForDefinition(definition))
    {
        return {monster->name, false};
    }
    return {};
}

}  // namespace cocosthespire
