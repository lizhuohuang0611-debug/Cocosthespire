#ifndef COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_
#define COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_

#include <cstdint>
#include <vector>

#include "Content/AdventureContent.h"
#include "Content/Characters.h"
#include "Core/Contracts/ContentTypes.h"

namespace cocosthespire {

inline constexpr int kCustomDeckLimit = 50;

struct BossTestConfig
{
    cts::content::BattleEncounter encounter =
        cts::content::EncounterGroup{cts::content::EncounterPool::Weak, 1, 1};
    cts::battle::CharacterDefinitionId character = cts::content::kIroncladCharacter;
    std::uint64_t seed = 1;
    bool practice = false;
    bool custom = false;
    std::vector<cts::battle::DeckEntry> custom_deck;
};

enum class BossTestResult { None, Abandoned, Victory, Defeat };

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_
