/***************************************************************************
  文件名称：CardRewards.cpp
  功    能：实现筛选奖励、商店、变牌及战斗内生成的候选牌。
  调用关系：AdventureContent、AdventureRewards、EventCatalog 引用本文件的实现。
  说    明：对应 CardRewards.h 的接口，文件内辅助逻辑服务于筛选奖励、商店、变牌及战斗内生成的候选牌。
 ***************************************************************************/
#include "Content/CardRewards.h"

#include <algorithm>
#include <limits>
#include <unordered_set>
#include <utility>

namespace cts::content {
using battle::DecisionRandom;
using battle::DeckEntry;

/***************************************************************************
  函数名称：RewardCards
  功    能：取得奖励卡牌。
  输入参数：pool：可选条目的候选池；multiplayer：是否为联机模式；rarity：稀有度；
            excludeName：exclude名称。
  返 回 值：牌组条目列表。
  说    明：处理过程中调用 CardCatalog、card.IsCharacterReward。
 ***************************************************************************/
std::vector<DeckEntry> RewardCards(CardPool pool, bool multiplayer,
                                   std::optional<Rarity> rarity,
                                   std::string_view excludeName) {
  std::vector<DeckEntry> cards;
  for (const auto& card : CardCatalog()) {
    if (card.pool != pool || card.name == excludeName ||
        (rarity && card.rarity != *rarity))
      continue;
    if (pool == CardPool::Colorless || card.IsCharacterReward(multiplayer)) {
      cards.push_back({card.id, false});
    }
  }
  return cards;
}

/***************************************************************************
  函数名称：PlayableRewardCards
  功    能：可执行奖励卡牌。
  输入参数：pool：可选条目的候选池；multiplayer：是否为联机模式；rarity：稀有度；
            upgraded：是否使用升级形态。
  返 回 值：牌组条目列表。
  说    明：处理过程中调用 RewardCards。
 ***************************************************************************/
std::vector<DeckEntry> PlayableRewardCards(CardPool pool, bool multiplayer,
                                           Rarity rarity, bool upgraded) {
  auto cards = RewardCards(pool, multiplayer, rarity);
  for (auto& entry : cards) entry.upgraded = upgraded;
  cards.erase(
      std::remove_if(cards.begin(), cards.end(),
                     [](const auto& entry) {
                       const auto* card = FindCardInfo(entry.definition);
                       return !card || !card->CanPlayForm(entry.upgraded);
                     }),
      cards.end());
  return cards;
}

/***************************************************************************
  函数名称：TransformCandidates
  功    能：计算牌组条目列表中的变换候选。
  输入参数：original：变换前的原始条目；multiplayer：是否为联机模式。
  返 回 值：牌组条目列表。
  说    明：处理过程中调用 FindCardInfo、CardId、CardCatalog。
 ***************************************************************************/
std::vector<DeckEntry> TransformCandidates(battle::CardDefinitionId original,
                                           bool multiplayer) {
  const auto* card = FindCardInfo(original);
  const auto bell = CardId(CardPool::Special, 7);
  if (!card || card->id == bell ||
      (card->playable && card->playable->base.battleOnly))
    return {};
  if (card->kind == CardKind::Status || card->kind == CardKind::Curse) {
    std::vector<DeckEntry> candidates;
    for (const auto& other : CardCatalog()) {
      if (other.kind == card->kind && other.id != original &&
          other.id != bell &&
          (!other.playable || !other.playable->base.battleOnly))
        candidates.push_back({other.id, false});
    }
    return candidates;
  }
  if (card->rarity == Rarity::Special) return {};
  return RewardCards(card->pool, multiplayer, std::nullopt, card->name);
}

namespace {
/***************************************************************************
  函数名称：Sample
  功    能：采样牌组条目列表。
  输入参数：pool：可选条目的候选池；count：本次处理的数量；distinct：是否互异；
            random：用于候选抽取的随机源。
  返 回 值：牌组条目列表，未取得结果时为空。
  说    明：处理过程中调用 random.uniformIndex。
 ***************************************************************************/
std::optional<std::vector<DeckEntry>> Sample(std::vector<DeckEntry> pool,
                                             std::size_t count, bool distinct,
                                             DecisionRandom& random) {
  if (pool.empty() || pool.size() > std::numeric_limits<std::uint32_t>::max() ||
      (distinct && count > pool.size()))
    return std::nullopt;
  std::vector<DeckEntry> picks;
  for (std::size_t n = 0; n < count; ++n) {
    const auto index =
        random.uniformIndex(static_cast<std::uint32_t>(pool.size()));
    if (index >= pool.size()) return std::nullopt;
    picks.push_back(pool[index]);
    if (distinct) pool.erase(pool.begin() + index);
  }
  return picks;
}
}  // namespace

/***************************************************************************
  函数名称：SampleDistinct
  功    能：取得采样互异。
  输入参数：pool：可选条目的候选池；count：本次处理的数量；random：用于候选抽取的随机源。
  返 回 值：牌组条目列表，通过 optional 表示结果是否存在。
  说    明：处理过程中调用 pool.resize、Sample。
 ***************************************************************************/
std::optional<std::vector<DeckEntry>> SampleDistinct(
    std::vector<DeckEntry> pool, std::size_t count, DecisionRandom& random) {
  std::unordered_set<battle::CardDefinitionId> seen;
  std::size_t unique = 0;
  for (const auto& entry : pool) {
    if (seen.insert(entry.definition).second) pool[unique++] = entry;
  }
  pool.resize(unique);
  return Sample(std::move(pool), count, true, random);
}

/***************************************************************************
  函数名称：GenerateCardChoices
  功    能：生成牌选择。
  输入参数：source：操作来源；character：角色定义编号；multiplayer：是否为联机模式；
            upgraded：是否使用升级形态；random：用于候选抽取的随机源。
  返 回 值：牌组条目列表，未取得结果时为空。
  说    明：处理过程中调用 Sample、RewardCards、SampleDistinct。
 ***************************************************************************/
std::optional<std::vector<DeckEntry>> GenerateCardChoices(
    Generation source, CardPool character, bool multiplayer, bool upgraded,
    DecisionRandom& random) {
  if (source == Generation::RandomColorless ||
      source == Generation::Magnetism) {
    // C007+ 两次独立抽取；磁力即使升级也始终只请求一次。
    const auto count =
        source == Generation::RandomColorless && upgraded ? 2 : 1;
    return Sample(RewardCards(CardPool::Colorless, multiplayer), count, false,
                  random);
  }
  if (character != CardPool::Ironclad && character != CardPool::Silent &&
      character != CardPool::Ronin)
    return std::nullopt;
  auto pool = RewardCards(character, multiplayer);
  if (source == Generation::Discovery)
    return SampleDistinct(std::move(pool), 3, random);
  if (source != Generation::Jackpot && source != Generation::RandomAttack)
    return std::nullopt;
  const bool jackpot = source == Generation::Jackpot;
  pool.erase(std::remove_if(pool.begin(), pool.end(),
                            [jackpot](const auto& entry) {
                              const auto& info =
                                  *FindCardInfo(entry.definition);
                              return jackpot ? info.baseCost != 0
                                             : info.kind != CardKind::Attack;
                            }),
             pool.end());
  // C064+ 先按未升级费用筛选，不能把升级后才免费的牌纳入候选。
  if (jackpot && upgraded) {
    for (auto& entry : pool) entry.upgraded = true;
  }
  return Sample(std::move(pool), jackpot ? 3 : 1, false, random);
}

/***************************************************************************
  函数名称：ColorlessShop
  功    能：取得无色牌商店。
  输入参数：stage：当前章节；random：用于候选抽取的随机源。
  返 回 值：array商店牌2，未取得结果时为空。
  说    明：处理过程中调用 SampleDistinct、RewardCards、random.uniformIndex。
 ***************************************************************************/
std::optional<std::array<ShopCard, 2>> ColorlessShop(int stage,
                                                     DecisionRandom& random) {
  constexpr unsigned chances[] = {0, 10, 20, 20};
  if (stage < 1 || stage > 4) return std::nullopt;
  std::array<ShopCard, 2> result{};
  for (std::size_t i = 0; i < result.size(); ++i) {
    const auto rarity = i == 0 ? Rarity::Uncommon : Rarity::Rare;
    const int base = i == 0 ? 110 : 180;
    auto pick = SampleDistinct(RewardCards(CardPool::Colorless, false, rarity),
                               1, random);
    if (!pick) return std::nullopt;
    const auto upgrade = random.uniformIndex(100);
    const auto spread = static_cast<unsigned>(base / 10);
    // 直接在 ±10% 的整金币闭区间取值，不对升级附加价再次浮动。
    const auto offset = random.uniformIndex(2 * spread + 1);
    if (upgrade >= 100 || offset > 2 * spread) return std::nullopt;
    auto& item = result[i];
    item.card = pick->front();
    item.card.upgraded = upgrade < chances[stage - 1];
    item.price = base - static_cast<int>(spread) + static_cast<int>(offset) +
                 (item.card.upgraded ? 25 : 0);
  }
  return result;
}

}  // namespace cts::content
