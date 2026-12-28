/***************************************************************************
  文件名称：CardCatalog.cpp
  功    能：实现登记卡牌目录、可执行定义及角色初始牌组。
  调用关系：由卡牌目录查询、奖励抽取及内容注册表使用。
  说    明：卡池编号和池内编号共同确定定义 ID，实例编号在战斗内单独分配。
 ***************************************************************************/
/***************************************************************************
  卡牌目录：固定设计身份和归属，独立于战斗实例及其所在牌区。
  内容只初始化一次。未完成的形态不交给 ContentAssembly 预检。
 ***************************************************************************/
#include "Content/CardCatalog.h"

#include <algorithm>
#include <utility>

#include "Content/Cards/Definitions.h"
#include "Content/Cards/AdvancedCards.h"

namespace cts::content {

/***************************************************************************
  函数名称：cards::Pool::Add
  功    能：向当前卡池添加卡牌目录条目。
  输入参数：number：池内编号；name：卡牌的显示名称；kind：本次操作的类别；rarity：稀有度；
            base：修正前的基础值；upgraded：升级后的可选卡牌形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId。
 ***************************************************************************/
void cards::Pool::Add(std::uint16_t number, const char* name, CardKind kind,
                      Rarity rarity, CardForm base,
                      std::optional<CardForm> upgraded) {
  const auto id = CardId(pool, number);
  const std::optional<int> cost =
      upgraded ? std::optional<int>(upgraded->energyCost) : std::nullopt;
  entries.push_back(
      {id, pool, name, kind, rarity, base.energyCost, cost, false,
       battle::CardDefinition{id, name, std::move(base), std::move(upgraded)}});
}

/***************************************************************************
  函数名称：cards::Pool::Pending
  功    能：登记暂未提供可执行形态的卡牌。
  输入参数：number：池内编号；name：卡牌的显示名称；kind：本次操作的类别；rarity：稀有度；
            base：修正前的基础值；upgraded：升级后的可选数值；multiplayerOnly：是否联机仅。
  返 回 值：无。
  说    明：处理过程中调用 CardId。
 ***************************************************************************/
void cards::Pool::Pending(std::uint16_t number, const char* name, CardKind kind,
                          Rarity rarity, std::optional<int> base,
                          std::optional<int> upgraded, bool multiplayerOnly) {
  entries.push_back({CardId(pool, number), pool, name, kind, rarity, base,
                     upgraded, multiplayerOnly, std::nullopt});
}

/***************************************************************************
  函数名称：cards::Pool::BaseOnly
  功    能：登记只有基础形态的卡牌。
  输入参数：number：池内编号；name：卡牌的显示名称；kind：本次操作的类别；rarity：稀有度；
            base：修正前的基础值；upgradedCost：升级费用。
  返 回 值：无。
  说    明：处理过程中调用 Add。
 ***************************************************************************/
void cards::Pool::BaseOnly(std::uint16_t number, const char* name,
                           CardKind kind, Rarity rarity, CardForm base,
                           int upgradedCost) {
  Add(number, name, kind, rarity, std::move(base), std::nullopt);
  entries.back().upgradedCost = upgradedCost;
}

/***************************************************************************
  函数名称：CardInfo::IsCharacterReward
  功    能：检查卡牌是否属于角色奖励范围。
  输入参数：multiplayer：是否为联机模式。
  返 回 值：属于角色卡池、品质符合且模式允许时为 true。
  说    明：仅接受普通、罕见和稀有牌，单机排除联机专属牌。
 ***************************************************************************/
bool CardInfo::IsCharacterReward(bool multiplayer) const {
  return (pool == CardPool::Ironclad || pool == CardPool::Silent ||
          pool == CardPool::Ronin) &&
         (rarity == Rarity::Common || rarity == Rarity::Uncommon ||
          rarity == Rarity::Rare) &&
         (multiplayer || !multiplayerOnly);
}

/***************************************************************************
  函数名称：CardInfo::CanPlayForm
  功    能：检查指定形态是否有可执行定义。
  输入参数：upgraded：是否使用升级形态。
  返 回 值：定义存在且所需形态可用时为 true，否则为 false。
  说    明：升级牌还需检查 upgraded 字段。
 ***************************************************************************/
bool CardInfo::CanPlayForm(bool upgraded) const {
  return playable && (!upgraded || playable->upgraded.has_value());
}

/***************************************************************************
  函数名称：CardCatalog
  功    能：读取完整卡牌设计目录。
  输入参数：无。
  返 回 值：卡牌条目列表的只读引用。
  说    明：目录包含尚未提供可执行形态的条目。
 ***************************************************************************/
const std::vector<CardInfo>& CardCatalog() {
  static const auto catalog = [] {
    std::vector<CardInfo> entries;
    cards::Ironclad({CardPool::Ironclad, entries});
    cards::Silent({CardPool::Silent, entries});
    cards::Ronin({CardPool::Ronin, entries});
    cards::Colorless({CardPool::Colorless, entries});
    cards::SpecialCards({CardPool::Special, entries});
    cards::MerchantCards({CardPool::Event, entries});
    cards::RegisterAdvanced(entries);
    cards::RegisterReactionCards(entries);
    cards::RegisterDefenseCards(entries);
    cards::RegisterScalingCards(entries);
    cards::RegisterAutoCards(entries);
    cards::RegisterPileCards(entries);
    cards::FinalizePools(entries);
    cards::FinalizePileCards(entries);
    for (auto& card : entries) {
      if (!card.playable) continue;
      const auto kind =
          card.kind == CardKind::Attack  ? battle::CardClass::Attack
          : card.kind == CardKind::Skill ? battle::CardClass::Skill
          : card.kind == CardKind::Power ? battle::CardClass::Power
                                         : battle::CardClass::Other;
      const bool defend = card.id == CardId(CardPool::Ironclad, 2) ||
                          card.id == CardId(CardPool::Silent, 2) ||
                          card.id == CardId(CardPool::Ronin, 2) ||
                          card.id == CardId(CardPool::Colorless, 52);
      const auto tag = [&](battle::CardForm& form) {
        form.cardClass = kind;
        form.defendTag = defend;
        form.strikeTag = cards::HasStrikeTag(card.id);
        form.shivTag = card.id == CardId(CardPool::Special, 2);
      };
      tag(card.playable->base);
      if (card.playable->upgraded) tag(*card.playable->upgraded);
    }
    std::sort(entries.begin(), entries.end(),
              [](const auto& a, const auto& b) { return a.id < b.id; });
    return entries;
  }();
  return catalog;
}

/***************************************************************************
  函数名称：FindCardInfo
  功    能：按定义编号查找目录条目。
  输入参数：id：卡牌定义编号。
  返 回 值：指向目录中条目的借用指针，未找到时返回 nullptr。
  说    明：调用方不接管条目所有权。
 ***************************************************************************/
const CardInfo* FindCardInfo(battle::CardDefinitionId id) {
  const auto& entries = CardCatalog();
  const auto it =
      std::lower_bound(entries.begin(), entries.end(), id,
                       [](const CardInfo& card, battle::CardDefinitionId key) {
                         return card.id < key;
                       });
  return it != entries.end() && it->id == id ? &*it : nullptr;
}

/***************************************************************************
  函数名称：NextCardUpgrade
  功    能：查询卡牌可执行的下一阶。
  输入参数：entry：当前记录。
  返 回 值：下一阶牌组条目，已满级或无效时为空。
  说    明：普通牌切换升级形态，T21 前进到下一定义。
 ***************************************************************************/
std::optional<battle::DeckEntry> NextCardUpgrade(battle::DeckEntry entry) {
  const auto* card = FindCardInfo(entry.definition);
  if (!card || entry.upgraded || !card->CanPlayForm(false)) return std::nullopt;
  if (card->pool == CardPool::Event) {
    const auto number = static_cast<std::uint16_t>(entry.definition);
    if (number != 11 && number != 12 && number != 21 && number != 22)
      return std::nullopt;
    const auto* next = FindCardInfo(CardId(CardPool::Event, number + 1));
    if (!next || !next->CanPlayForm(false)) return std::nullopt;
    return battle::DeckEntry{next->id, false};
  }
  if (!card->CanPlayForm(true)) return std::nullopt;
  return battle::DeckEntry{entry.definition, true};
}

/***************************************************************************
  函数名称：StarterDeck
  功    能：计算牌组条目列表中的初始牌组。
  输入参数：pool：可选条目的候选池。
  返 回 值：牌组条目列表。
  说    明：处理过程中调用 add。
 ***************************************************************************/
std::vector<battle::DeckEntry> StarterDeck(CardPool pool) {
  std::vector<battle::DeckEntry> deck;
  const auto add = [&](std::uint16_t number, int copies) {
    deck.insert(deck.end(), copies,
                battle::DeckEntry{CardId(pool, number), false});
  };
  // 三个角色的 1、2 均为本角色打击、防御，3、4 为独有初始牌。
  switch (pool) {
    case CardPool::Ironclad:
      add(1, 5);
      add(2, 4);
      add(3, 1);
      break;
    case CardPool::Silent:
      add(1, 5);
      add(2, 5);
      add(3, 1);
      add(4, 1);
      break;
    case CardPool::Ronin:
      add(1, 4);
      add(2, 4);
      add(3, 1);
      add(4, 1);
      break;
    default:
      break;
  }
  return deck;
}

/***************************************************************************
  函数名称：CardRegistry::colorlessPool
  功    能：取得无色牌候选池。
  输入参数：pool：可选条目的候选池；character：角色定义编号；multiplayer：是否为联机模式；
            original：变换前的原始条目。
  返 回 值：牌生成条目列表。
  说    明：处理过程中调用 cards::ColorlessCandidates。
 ***************************************************************************/
std::vector<battle::CardGenerationEntry> CardRegistry::colorlessPool(
    battle::ColorlessPool pool, battle::CharacterDefinitionId character,
    bool multiplayer, battle::CardDefinitionId original) const {
  return cards::ColorlessCandidates(pool, character, multiplayer, original);
}

/***************************************************************************
  函数名称：CardRegistry::findCard
  功    能：按定义编号查找牌。
  输入参数：id：卡牌定义编号。
  返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
  说    明：通过 FindCardInfo 定位条目，调用者不拥有目录数据。
 ***************************************************************************/
const battle::CardDefinition* CardRegistry::findCard(
    battle::CardDefinitionId id) const {
  const auto* info = FindCardInfo(id);
  return info && info->playable ? &*info->playable : nullptr;
}

}  // namespace cts::content
