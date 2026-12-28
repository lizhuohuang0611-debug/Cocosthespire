/***************************************************************************
  文件名称：Shop.cpp
  功    能：实现生成商店卡牌、药水及交易记录。
  调用关系：AdventureResources、AdventureSave、ShopTests 引用本文件的实现，
            主要使用 CardRewards 中的声明。
  说    明：对应 Shop.h 的接口，文件内辅助逻辑服务于生成商店卡牌、药水及交易记录。
 ***************************************************************************/
#include "Content/Shop.h"

#include <array>
#include <utility>

#include "Content/CardRewards.h"

namespace cts::content {
namespace {
using battle::DecisionRandom;
using battle::DeckEntry;

/***************************************************************************
  类型名称：Tier
  功    能：保存档位相关的weight、基础值价格、候选池。
  说    明：包含 weight、basePrice、pool 字段。
 ***************************************************************************/
template <class T>
struct Tier {
  unsigned weight;
  int basePrice;
  std::vector<T> pool;
};

// 空档不参与随机，剩余品质按原权重比例抽取（例如尚无已发布稀有牌的角色）。
/***************************************************************************
  函数名称：RollTier
  功    能：取得随机抽取档位。
  输入参数：tiers：array档位T3参数；random：用于候选抽取的随机源。
  返 回 值：档位T指针，未找到时返回 nullptr。
  说    明：处理过程中调用 random.uniformIndex。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：DrawOne
  功    能：计算可选T中的抽牌单个。
  输入参数：pool：可选条目的候选池；random：用于候选抽取的随机源。
  返 回 值：T，未取得结果时为空。
  说    明：处理过程中调用 random.uniformIndex。
 ***************************************************************************/
template <class T>
std::optional<T> DrawOne(std::vector<T>& pool, DecisionRandom& random) {
  if (pool.empty()) return std::nullopt;
  const auto index = random.uniformIndex(static_cast<unsigned>(pool.size()));
  if (index >= pool.size()) return std::nullopt;
  const auto item = pool[index];
  pool.erase(pool.begin() + index);
  return item;
}

/***************************************************************************
  函数名称：RollPrice
  功    能：取得随机抽取价格。
  输入参数：base：修正前的基础值；random：用于候选抽取的随机源。
  返 回 值：数值，未取得结果时为空。
  说    明：处理过程中调用 random.uniformIndex。
 ***************************************************************************/
std::optional<int> RollPrice(int base, DecisionRandom& random) {
  const int spread = base / 10;
  const auto bound = static_cast<unsigned>(2 * spread + 1);
  const auto offset = random.uniformIndex(bound);
  if (offset >= bound) return std::nullopt;
  return base - spread + static_cast<int>(offset);
}

}  // namespace

/***************************************************************************
  函数名称：GenerateShop
  功    能：计算商店库存中的生成商店。
  输入参数：character：角色定义编号；multiplayer：是否为联机模式；stage：当前章节；
            random：用于候选抽取的随机源。
  返 回 值：当前房间商品清单。
  说    明：处理过程中调用 PlayableRewardCards、RollTier、addCard。
 ***************************************************************************/
ShopStock GenerateShop(CardPool character, bool multiplayer, int stage,
                       DecisionRandom& random) {
  if (stage < 1 || stage > 4 ||
      (character != CardPool::Ironclad && character != CardPool::Silent &&
       character != CardPool::Ronin))
    return {};

  ShopStock stock;
  const auto addCard = [&](std::vector<DeckEntry>& pool, int basePrice) {
    auto card = DrawOne(pool, random);
    if (!card) return false;
    // 角色牌试玩时沿用无色牌的逐张升级率和附价。未发布升级形态时保留基础版，不加价。
    constexpr unsigned chances[] = {0, 10, 20, 20};
    const auto roll = random.uniformIndex(100);
    if (roll >= 100) return false;
    if (roll < chances[stage - 1])
      *card = NextCardUpgrade(*card).value_or(*card);
    const auto price = RollPrice(basePrice, random);
    if (!price) return false;
    stock.cards.push_back({*card, *price + (card->upgraded ? 25 : 0)});
    return true;
  };

  // 试玩配置：角色牌各品质权重、基础价；同店不同升级形态也只展示同一定义一次。
  std::array<Tier<DeckEntry>, 3> cards{
      {{55, 60,
        PlayableRewardCards(character, multiplayer, Rarity::Common, false)},
       {35, 90,
        PlayableRewardCards(character, multiplayer, Rarity::Uncommon, false)},
       {10, 150,
        PlayableRewardCards(character, multiplayer, Rarity::Rare, false)}}};
  for (int i = 0; i < 4; ++i) {
    auto* tier = RollTier(cards, random);
    if (!tier || !addCard(tier->pool, tier->basePrice)) return {};
  }
  const auto halfPrice = random.uniformIndex(4);
  if (halfPrice >= 4) return {};
  stock.cards[halfPrice].halfPriceCard = true;

  // ColorlessShop 是完整设计池预览，实机货架只从已发布定义中抽取。
  auto uncommon = PlayableRewardCards(CardPool::Colorless, multiplayer,
                                      Rarity::Uncommon, false);
  auto rare = PlayableRewardCards(CardPool::Colorless, multiplayer,
                                  Rarity::Rare, false);
  if (!addCard(uncommon, 110) || !addCard(rare, 180)) return {};

  constexpr std::array<std::pair<Rarity, int>, 3> potions{
      {{Rarity::Common, 50}, {Rarity::Uncommon, 75}, {Rarity::Rare, 100}}};
  for (const auto& [rarity, basePrice] : potions) {
    const auto potion = RollPotion(character, rarity, random);
    if (!potion) return {};
    const auto price = RollPrice(basePrice, random);
    if (!price) return {};
    stock.potions.push_back({*potion, *price});
  }
  return stock;
}

}  // namespace cts::content
