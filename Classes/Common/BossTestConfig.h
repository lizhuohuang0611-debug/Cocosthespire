#ifndef COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_
#define COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_

#include <cstdint>

#include "Content/AdventureContent.h"
#include "Content/Characters.h"

namespace cocosthespire {

struct BossTestConfig
{
    cts::content::BattleEncounter encounter =
        cts::content::EncounterGroup{cts::content::EncounterPool::Weak, 1, 1};
    cts::battle::CharacterDefinitionId character = cts::content::kIroncladCharacter;
    std::uint64_t seed = 1;
    bool practice = false;
};

enum class BossTestResult { None, Abandoned, Victory, Defeat };

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_
