#include "Content/Shop.h"

#include <algorithm>
#include <array>

#include "Content/CardRewards.h"

namespace cts::content {
namespace {
using battle::DecisionRandom;
using battle::DeckEntry;

template <class T>
struct Tier {
  unsigned weight;
  int basePrice;
  std::vector<T> pool;
};

// 空档不参与随机，剩余品质按原权重比例抽取（例如尚无已发布稀有牌的角色）。
template <class T>
Tier<T>* RollTier(std::array<Tier<T>, 3>& tiers, DecisionRandom& random) {
  unsigned total = 0;
  for (const auto& tier : tiers) {
    if (!tier.pool.empty()) total += tier.weight;
  }
  if (!total) return nullptr;
  auto roll = random.uniformIndex(total);
  for (auto& tier : tiers) {
    if (tier.pool.empty()) continue;
    if (roll < tier.weight) return &tier;
    roll -= tier.weight;
  }
  return nullptr;
}

template <class T>
std::optional<T> DrawOne(std::vector<T>& pool, DecisionRandom& random) {
  if (pool.empty()) return std::nullopt;
  const auto index = random.uniformIndex(static_cast<unsigned>(pool.size()));
  if (index >= pool.size()) return std::nullopt;
  const auto item = pool[index];
  pool.erase(pool.begin() + index);
  return item;
}

std::optional<int> RollPrice(int base, DecisionRandom& random) {
  const int spread = base / 10;
  const auto bound = static_cast<unsigned>(2 * spread + 1);
  const auto offset = random.uniformIndex(bound);
  if (offset >= bound) return std::nullopt;
  return base - spread + static_cast<int>(offset);
}

std::vector<PotionId> UsablePotions(CardPool character, Rarity rarity) {
  auto pool = PotionCandidates(character, rarity);
  pool.erase(std::remove_if(pool.begin(), pool.end(), [](PotionId id) {
    const auto* info = FindPotionInfo(id);
    if (!info) return true;
    const bool outside = info->outsideBattleHeal > 0 || info->outsideBattleHealPercent > 0;
    return !outside &&
        FindPotionBattleDefinition(static_cast<battle::PotionDefinitionId>(id)) == nullptr;
  }), pool.end());
  return pool;
}

std::array<Tier<PotionId>, 3> PotionTiers(CardPool character) {
  // 试玩配置：不限品质的供给权重、商店基础价；不代表战后掉落率或大锅的品质表。
  return {{{60, 40, UsablePotions(character, Rarity::Common)},
           {30, 60, UsablePotions(character, Rarity::Uncommon)},
           {10, 90, UsablePotions(character, Rarity::Rare)}}};
}
}  // namespace

std::optional<PotionId> RollPotion(CardPool character, std::optional<Rarity> rarity,
                                   DecisionRandom& random) {
  if (rarity) {
    auto pool = UsablePotions(character, *rarity);
    return DrawOne(pool, random);
  }
  auto tiers = PotionTiers(character);
  auto* tier = RollTier(tiers, random);
  if (!tier) return std::nullopt;
  return DrawOne(tier->pool, random);
}

ShopStock GenerateShop(CardPool character, bool multiplayer, int stage, DecisionRandom& random) {
  if (stage < 1 || stage > 4 || (character != CardPool::Ironclad && character != CardPool::Silent &&
                                character != CardPool::Ronin)) return {};

  ShopStock stock;
  const auto addCard = [&](std::vector<DeckEntry>& pool, int basePrice) {
    auto card = DrawOne(pool, random);
    if (!card) return false;
    // 角色牌试玩时沿用无色牌的逐张升级率和附价。未发布升级形态时保留基础版，不加价。
    constexpr unsigned chances[] = {0, 10, 20, 20};
    const auto roll = random.uniformIndex(100);
    if (roll >= 100) return false;
    if (roll < chances[stage - 1]) *card = NextCardUpgrade(*card).value_or(*card);
    const auto price = RollPrice(basePrice, random);
    if (!price) return false;
    stock.cards.push_back({*card, *price + (card->upgraded ? 25 : 0)});
    return true;
  };

  // 试玩配置：角色牌各品质权重、基础价；同店不同升级形态也只展示同一定义一次。
  std::array<Tier<DeckEntry>, 3> cards{{
      {55, 60, PlayableRewardCards(character, multiplayer, Rarity::Common, false)},
      {35, 90, PlayableRewardCards(character, multiplayer, Rarity::Uncommon, false)},
      {10, 150, PlayableRewardCards(character, multiplayer, Rarity::Rare, false)}}};
  for (int i = 0; i < 4; ++i) {
    auto* tier = RollTier(cards, random);
    if (!tier || !addCard(tier->pool, tier->basePrice)) return {};
  }
  const auto halfPrice = random.uniformIndex(4);
  if (halfPrice >= 4) return {};
  stock.cards[halfPrice].halfPriceCard = true;

  // ColorlessShop 是完整设计池预览，实机货架只从已发布定义中抽取。
  auto uncommon = PlayableRewardCards(CardPool::Colorless, multiplayer, Rarity::Uncommon, false);
  auto rare = PlayableRewardCards(CardPool::Colorless, multiplayer, Rarity::Rare, false);
  if (!addCard(uncommon, 110) || !addCard(rare, 180)) return {};

  auto potions = PotionTiers(character);
  for (int i = 0; i < 3; ++i) {
    auto* tier = RollTier(potions, random);
    if (!tier) return {};
    const auto potion = DrawOne(tier->pool, random);
    if (!potion) return {};
    const auto price = RollPrice(tier->basePrice, random);
    if (!price) return {};
    stock.potions.push_back({*potion, *price});
  }
  return stock;
}

}  // namespace cts::content
