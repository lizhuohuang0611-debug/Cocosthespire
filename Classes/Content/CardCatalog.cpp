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

void cards::Pool::Pending(std::uint16_t number, const char* name, CardKind kind,
                          Rarity rarity, std::optional<int> base,
                          std::optional<int> upgraded, bool multiplayerOnly) {
  entries.push_back({CardId(pool, number), pool, name, kind, rarity, base,
                     upgraded, multiplayerOnly, std::nullopt});
}

void cards::Pool::BaseOnly(std::uint16_t number, const char* name,
                           CardKind kind, Rarity rarity, CardForm base,
                           int upgradedCost) {
  Add(number, name, kind, rarity, std::move(base), std::nullopt);
  entries.back().upgradedCost = upgradedCost;
}

bool CardInfo::IsCharacterReward(bool multiplayer) const {
  return (pool == CardPool::Ironclad || pool == CardPool::Silent ||
          pool == CardPool::Ronin) &&
         (rarity == Rarity::Common || rarity == Rarity::Uncommon ||
          rarity == Rarity::Rare) &&
         (multiplayer || !multiplayerOnly);
}

bool CardInfo::CanPlayForm(bool upgraded) const {
  return playable && (!upgraded || playable->upgraded.has_value());
}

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

const CardInfo* FindCardInfo(battle::CardDefinitionId id) {
  const auto& entries = CardCatalog();
  const auto it =
      std::lower_bound(entries.begin(), entries.end(), id,
                       [](const CardInfo& card, battle::CardDefinitionId key) {
                         return card.id < key;
                       });
  return it != entries.end() && it->id == id ? &*it : nullptr;
}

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

std::vector<battle::CardGenerationEntry> CardRegistry::colorlessPool(
    battle::ColorlessPool pool, battle::CharacterDefinitionId character,
    bool multiplayer, battle::CardDefinitionId original) const {
  return cards::ColorlessCandidates(pool, character, multiplayer, original);
}

const battle::CardDefinition* CardRegistry::findCard(
    battle::CardDefinitionId id) const {
  const auto* info = FindCardInfo(id);
  return info && info->playable ? &*info->playable : nullptr;
}

}  // namespace cts::content
