/***************************************************************************
  文件名称：BossTestConfig.h
  功    能：描述独立首领测试模式的入场配置。
  调用关系：GameSession、SceneRouter、BattleScene 引用本文件的声明，
            主要使用 AdventureContent、Characters、ContentTypes 中的声明。
  说    明：使用 AdventureContent、Characters 定义的类型表达应用公共层数据。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_
#define COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_

#include <cstdint>
#include <vector>

#include "Content/AdventureContent.h"
#include "Content/Characters.h"
#include "Core/Contracts/ContentTypes.h"

namespace cocosthespire {

inline constexpr int kCustomDeckLimit = 50;

/***************************************************************************
  类型名称：BossTestConfig
  功    能：描述独立首领测试模式的入场配置。
  说    明：包含 encounter、character、seed、practice、custom 等字段。
 ***************************************************************************/
struct BossTestConfig {
  cts::content::BattleEncounter encounter =
      cts::content::EncounterGroup{cts::content::EncounterPool::Weak, 1, 1};
  cts::battle::CharacterDefinitionId character =
      cts::content::kIroncladCharacter;
  std::uint64_t seed = 1;
  bool practice = false;
  bool custom = false;
  std::vector<cts::battle::DeckEntry> custom_deck;
};

/***************************************************************************
  类型名称：BossTestResult
  功    能：区分首领测试结果的取值。
  说    明：取值包括 None、Abandoned、Victory、Defeat。
 ***************************************************************************/
enum class BossTestResult { None, Abandoned, Victory, Defeat };

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_COMMON_BOSS_TEST_CONFIG_H_
