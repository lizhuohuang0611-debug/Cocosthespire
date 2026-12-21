#ifndef COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_
#define COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_

#include <cstdint>
#include <optional>

#include "Content/Characters.h"
#include "Content/StageBoss.h"

namespace cocosthespire {

struct BossTestConfig
{
    // 阶段 Boss 为空表示最终巨龙。
    std::optional<cts::content::StageBoss> boss = cts::content::StageBoss::Taotie;
    cts::battle::CharacterDefinitionId character = cts::content::kIroncladCharacter;
    std::uint64_t seed = 1;
    bool practice = false;
};

enum class BossTestResult { None, Abandoned, Victory, Defeat };

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_
