#ifndef COCOSTHESPIRE_CLASSES_CONTENT_CARDCATALOG_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_CARDCATALOG_H_

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 高 16 位分池，低 16 位为稳定局部编号。无色 C004 的局部编号为 4，空号不复用。
enum class CardPool : std::uint16_t {
  Ironclad = 1,
  Silent = 2,
  Ronin = 3,
  Colorless = 4,
  Special = 5,
  Event = 6
};
enum class CardKind { Attack, Skill, Power, Status, Curse };
enum class Rarity { Basic, Common, Uncommon, Rare, Ancient, Special };

constexpr battle::CardDefinitionId CardId(CardPool pool, std::uint16_t number) {
  return battle::CardDefinitionId{(static_cast<std::uint32_t>(pool) << 16) |
                                  number};
}

// 只在设计目录中表示特殊费用，不会作为 CardForm::energyCost 传入核心。
inline constexpr int kXCost = -1;
inline constexpr int kUnplayable = -2;

struct CardInfo {
  battle::CardDefinitionId id;
  CardPool pool;
  std::string_view name;
  CardKind kind;
  Rarity rarity;
  std::optional<int> baseCost;
  std::optional<int> upgradedCost;
  bool multiplayerOnly;
  std::optional<battle::CardDefinition> playable;

  // 表示设计上的获取范围；实际发牌前还需按所选形态检查 CanPlayForm。
  bool IsCharacterReward(bool multiplayer) const;
  bool CanPlayForm(bool upgraded) const;
};

// 目录含暂缺接口的牌。初始牌组保留所有副本，不能用删牌替代未实现的效果。
const std::vector<CardInfo>& CardCatalog();
const CardInfo* FindCardInfo(battle::CardDefinitionId id);
// 返回可执行的下一阶。普通牌变为升级形态，T21 则前进一个定义，满级或无效返回空。
std::optional<battle::DeckEntry> NextCardUpgrade(battle::DeckEntry entry);
std::vector<battle::DeckEntry> StarterDeck(CardPool pool);

// 仅向 core 发布可结算的定义。装配方可派生此类提供角色、遗物与敌人。
// 注册表本身必须比整场战斗活得更久。
class CardRegistry : public battle::ContentRegistry {
 public:
  const battle::CardDefinition* findCard(
      battle::CardDefinitionId id) const override;
  std::vector<battle::CardGenerationEntry> colorlessPool(
      battle::ColorlessPool pool, battle::CharacterDefinitionId character,
      bool multiplayer, battle::CardDefinitionId original = {}) const override;
  const battle::IContentRule* findRule(battle::ContentRuleId id) const override;
  const battle::CharacterDefinition* findCharacter(
      battle::CharacterDefinitionId) const override {
    return nullptr;
  }
  const battle::RelicDefinition* findRelic(
      battle::RelicDefinitionId) const override {
    return nullptr;
  }
  const battle::EnemyDefinition* findEnemy(
      battle::EnemyDefinitionId) const override {
    return nullptr;
  }
  const battle::IEnemyPolicy* findEnemyPolicy(
      battle::EnemyPolicyId) const override {
    return nullptr;
  }
};

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CARDCATALOG_H_
