/***************************************************************************
  文件名称：Characters.h
  功    能：提供角色属性、起始牌组和角色专属规则。
  调用关系：BossTestConfig、GameSession、AdventureResources 引用本文件的声明，
            主要使用 CardCatalog 中的声明。
  说    明：使用 CardCatalog 定义的类型表达游戏内容数据。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：CharacterInfo
  功    能：保存角色信息相关的编号、候选池、名称。
  说    明：包含 id、pool、name、starterRelic、relicName 等字段。
 ***************************************************************************/
struct CharacterInfo {
  battle::CharacterDefinitionId id;
  CardPool pool;
  std::string_view name;
  battle::RelicDefinitionId starterRelic;
  std::string_view relicName;
  std::optional<int> startingGold;
  std::optional<battle::CharacterDefinition> definition;
};

/***************************************************************************
  函数名称：Characters
  功    能：读取角色目录。
  输入参数：无。
  返 回 值：已登记的角色信息。
  说    明：用于角色属性查询和入场装配。
 ***************************************************************************/
const std::array<CharacterInfo, 3>& Characters();
/***************************************************************************
  函数名称：FindCharacterInfo
  功    能：查找角色信息。
  输入参数：id：待定位的角色定义编号。
  返 回 值：角色信息指针。
  说    明：用于游戏内容中的提供角色属性、起始牌组和角色专属规则。
 ***************************************************************************/
const CharacterInfo* FindCharacterInfo(battle::CharacterDefinitionId id);
// 返回本次应恢复的生命值；由战后结算方在阶段回满前应用，不在出牌结束时触发。
/***************************************************************************
  函数名称：BurningBloodHealing
  功    能：取得燃烧鲜血治疗。
  输入参数：hp：当前生命值；maxHp：生命上限。
  返 回 值：燃烧鲜血治疗。
  说    明：用于游戏内容中的提供角色属性、起始牌组和角色专属规则。
 ***************************************************************************/
int BurningBloodHealing(int hp, int maxHp);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CHARACTERS_H_
