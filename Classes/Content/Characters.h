#ifndef COCOSTHESPIRE_CLASSES_CONTENT_CHARACTERS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_CHARACTERS_H_

#include <array>
#include <optional>
#include <string_view>

#include "Content/CardCatalog.h"

namespace cts::content {

inline constexpr battle::CharacterDefinitionId kIroncladCharacter{1};
inline constexpr battle::CharacterDefinitionId kSilentCharacter{2};
inline constexpr battle::CharacterDefinitionId kRoninCharacter{3};

// B04 试玩参数，独立于另外两名角色，调整时同步更新浪人角色设计。
inline constexpr int kRoninMaxHp = 75;
inline constexpr int kRoninStartingGold = 99;
inline constexpr int kRoninBaseEnergy = 3;
inline constexpr unsigned kRoninDrawPerTurn = 5;

inline constexpr battle::RelicDefinitionId kBurningBlood{1};
inline constexpr battle::RelicDefinitionId kSnakeRing{2};
inline constexpr battle::RelicDefinitionId kMindsEye{3};
inline constexpr battle::RelicDefinitionId kBlackBlood{4};
inline constexpr battle::RelicDefinitionId kSnakeRingReplacement{5};

// 设计资料与能交给 core 的定义分开。永久牌组可能在开战前已经调整。
struct CharacterInfo {
  battle::CharacterDefinitionId id;
  CardPool pool;
  std::string_view name;
  battle::RelicDefinitionId starterRelic;
  std::string_view relicName;
  std::optional<int> startingGold;
  std::optional<battle::CharacterDefinition> definition;
};

const std::array<CharacterInfo, 3>& Characters();
const CharacterInfo* FindCharacterInfo(battle::CharacterDefinitionId id);
// 返回本次应恢复的生命值；由战后结算方在阶段回满前应用，不在出牌结束时触发。
int BurningBloodHealing(int hp, int maxHp);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CHARACTERS_H_
