#include "Content/AdventureRun.h"

#include <algorithm>
#include <iterator>
#include <limits>

#include "Content/CardRewards.h"
#include "Content/Events/EventBenefits.h"

namespace cts::content {
namespace {
using namespace cts::battle;

// 每一来源按席位、阶段、节点独立派生，开店、掉落和首领奖励互不改变抽取顺序。
class RoomRandom final : public DecisionRandom {
 public:
  RoomRandom(std::uint64_t seed, PlayerId player, int stage, MapNodeId node,
             unsigned domain)
      : random_(
            seed ^ (static_cast<std::uint64_t>(player) * 0x9E3779B97F4A7C15ULL),
            stage, domain + static_cast<unsigned>(node)) {}
  std::uint32_t uniformIndex(std::uint32_t count) override {
    return static_cast<std::uint32_t>(random_.Below(static_cast<int>(count)));
  }

 private:
  map_detail::Random random_;
};

constexpr auto kStamp = BossRelicId(StageBoss::Mirror, 3);
constexpr auto kStomach = BossRelicId(StageBoss::Taotie, 2);
constexpr auto kCallingBell = GeneralBossRelicId(11);
constexpr auto kBellCurse = CardId(CardPool::Special, 7);
constexpr auto kAstrolabe = GeneralBossRelicId(12);
constexpr auto kStar = GeneralBossRelicId(13);
constexpr auto kCage = GeneralBossRelicId(14);
constexpr auto kBox = GeneralBossRelicId(15);

bool BasicStrikeOrDefend(const DeckEntry& entry, CardPool pool) {
  return entry.definition == CardId(pool, 1) ||
         entry.definition == CardId(pool, 2);
}

bool IsEditable(const DeckEntry& entry) {
  const auto* card = FindCardInfo(entry.definition);
  return card && card->pool != CardPool::Event &&
         card->pool != CardPool::Special && card->rarity != Rarity::Special &&
         CanRemoveEventCard(entry);
}

bool Transform(DeckEntry& entry, bool upgraded, bool duo,
               DecisionRandom& random) {
  if (!IsEditable(entry)) return false;
  auto pool = TransformCandidates(entry.definition, duo);
  pool.erase(
      std::remove_if(
          pool.begin(), pool.end(),
          [upgraded](const auto& candidate) {
            return !FindCardInfo(candidate.definition)->CanPlayForm(upgraded);
          }),
      pool.end());
  if (pool.empty()) return false;
  entry = pool[random.uniformIndex(static_cast<unsigned>(pool.size()))];
  entry.upgraded = upgraded;
  return true;
}

bool HasBossEffect(RelicDefinitionId id) {
  return id == kStamp || id == kStomach || id == kCallingBell ||
         id == kAstrolabe || id == kStar || id == kCage || id == kBox ||
         id == GeneralBossRelicId(17) || BattleContent().findRelic(id);
}
}  // namespace

bool AdventureRun::ApplyCallingBell(EventPlayer& p, SeatAssets& assets) const {
  if (!p.canAddCard || p.deck.size() >= 4096) return false;
  p.deck.push_back({kBellCurse, false});
  AdventureResources::OnCardAdded(p, assets, p.deck.back());
  p.canAddCard = p.deck.size() < 4096;

  const auto& rooms = rooms_.Rooms();
  const auto& map = rooms.Map();
  const auto node = *rooms.Current();
  // 结算首领后只看后续地图；最终图仍可进火堆或商店，但已没有精英。
  const RelicContext context{p.character,       p.deck,        assets.relics,
                             map.stage,         map.stage < 3, map.stage < 4,
                             map.stage < 4,     p.canGainGold, p.canGainPotion,
                             assets.spentInShop};
  constexpr Rarity tiers[]{Rarity::Common, Rarity::Uncommon, Rarity::Rare};
  for (unsigned i = 0; i < std::size(tiers); ++i) {
    // 重新取本人合法池，上一档领取后立即排除同机制的另一件。各档随机流互不影响。
    auto candidates = assets.pool.Candidates(context, RelicSource::Regular);
    const bool keepUncommonFish =
        tiers[i] == Rarity::Common &&
        std::any_of(candidates.begin(), candidates.end(),
                    [](const auto& r) { return r.id == UncommonRelic(26); }) &&
        std::none_of(candidates.begin(), candidates.end(), [](const auto& r) {
          return r.rarity == Rarity::Uncommon && r.id != UncommonRelic(26);
        });
    // 两条鱼互斥；罕见档只剩这条时，不能先抽走会使罕见档空缺的普通鱼。
    candidates.erase(
        std::remove_if(candidates.begin(), candidates.end(),
                       [tier = tiers[i], keepUncommonFish](const auto& r) {
                         return r.rarity != tier ||
                                (keepUncommonFish && r.id == CommonRelic(29));
                       }),
        candidates.end());
    if (candidates.empty()) return false;
    RoomRandom draw(seed_, p.player, map.stage, node, 0x42454C00u + i * 0x100u);
    const auto id =
        candidates[draw.uniformIndex(static_cast<unsigned>(candidates.size()))]
            .id;
    RoomRandom pickup(seed_ ^ static_cast<std::uint32_t>(id), p.player,
                      map.stage, node, 0x42455000u);
    if (!AdventureResources::GainRegularRelic(p, assets, id, pickup))
      return false;
  }
  return true;
}

bool AdventureRun::IssueBossOffer(const EventPlayer& p, SeatAssets& assets,
                                  StageBoss boss) const {
  const auto& map = rooms_.Rooms().Map();
  RoomRandom random(seed_, p.player, map.stage, *rooms_.Rooms().Current(),
                    0x424F5300u);
  if (assets.bosses.Issued(boss)) {
    return assets.bosses.Open(boss, p.deck, random) != nullptr;
  }
  std::vector<RelicDefinitionId> excluded;
  const auto owns = [&](RelicDefinitionId id) {
    return assets.relics.count(id) != 0;
  };
  const bool hasBasics =
      std::any_of(p.deck.begin(), p.deck.end(), [&](const auto& entry) {
        return BasicStrikeOrDefend(entry, p.character);
      });
  for (const auto& relic : BossRelicCatalog()) {
    const auto id = relic.id;
    if (!HasBossEffect(id) || owns(id) || (id == kBox && !hasBasics) ||
        (id == kStamp && !p.canAddCard) ||
        (id == GeneralBossRelicId(8) && !p.canGainPotion) ||
        (id == GeneralBossRelicId(3) &&
         (!p.canAddCard || p.deck.size() >= 4096)) ||
        (id == GeneralBossRelicId(2) && owns(GeneralBossRelicId(5))) ||
        (id == GeneralBossRelicId(5) && owns(GeneralBossRelicId(2)))) {
      excluded.push_back(id);
    } else if (id == kCallingBell) {
      // 不展示无法完整兑现的铃铛；探测不登记已见、不修改实际牌组或资源。
      auto preview = p;
      auto previewAssets = assets;
      if (!previewAssets.AddRelic(id) ||
          !ApplyCallingBell(preview, previewAssets))
        excluded.push_back(id);
    }
  }
  return assets.bosses.Open(boss, p.deck, random, excluded) != nullptr;
}

bool AdventureRun::RequiresBossChoice() const {
  const auto& rooms = rooms_.Rooms();
  if (!battleCleared_ || !rooms.Current() ||
      rooms.Visited(*rooms.Current())->type != RoomType::Boss)
    return false;
  if (!rooms.Map().boss) return true;
  for (const auto& p : resources_.Players()) {
    const auto* offer =
        resources_.Assets(p.player)->bosses.Issued(*rooms.Map().boss);
    if (!offer || !offer->selected) return true;
  }
  return false;
}

std::optional<BossRelicOffer> AdventureRun::OpenBossRelics(PlayerId player) {
  if (statistics_.abandoned) return std::nullopt;
  const auto& rooms = rooms_.Rooms();
  const auto* p = resources_.Find(player);
  const bool reward_phase = InVictoryRewardPhase();
  if ((session_ && !reward_phase) || !p || (!battleCleared_ && !reward_phase) ||
      !rooms.Current() || !rooms.Map().boss ||
      rooms.Visited(*rooms.Current())->type != RoomType::Boss)
    return std::nullopt;
  if (!reward_phase && resources_.Players().size() > 1 &&
      resources_.Assets(player)->potions.pending())
    return std::nullopt;
  auto& assets = resources_.assets_.at(player);
  if (!IssueBossOffer(*p, assets, *rooms.Map().boss)) return std::nullopt;
  return *assets.bosses.Issued(*rooms.Map().boss);
}

bool AdventureRun::ChooseBossRelic(PlayerId player, StageBoss boss,
                                   RelicDefinitionId id,
                                   const std::vector<std::size_t>& targets) {
  if (statistics_.abandoned) return false;
  auto* current = resources_.Find(player);
  const bool reward_phase = InVictoryRewardPhase();
  if ((session_ && !reward_phase) || (!battleCleared_ && !reward_phase) ||
      !current || rooms_.Rooms().Map().boss != boss ||
      !rooms_.Rooms().Current() ||
      rooms_.Rooms().Visited(*rooms_.Rooms().Current())->type != RoomType::Boss)
    return false;
  if (!reward_phase && resources_.Players().size() > 1 &&
      resources_.Assets(player)->potions.pending())
    return false;
  const auto* offer = resources_.Assets(player)->bosses.Issued(boss);
  if (!offer || offer->selected || !HasBossEffect(id)) return false;
  const std::size_t count = id == kAstrolabe ? 3
                            : id == kCage    ? 2
                            : id == kStamp   ? 1
                                             : 0;
  if (targets.size() != count ||
      std::set<std::size_t>(targets.begin(), targets.end()).size() != count)
    return false;
  for (const auto index : targets) {
    if (index >= current->deck.size() ||
        (id != kStamp && !IsEditable(current->deck[index])))
      return false;
  }
  // 先在个人副本上校验候选及目标；任一步失败都不锁死首次选择。
  auto p = *current;
  auto assets = *resources_.Assets(player);
  const auto stamp =
      id == kStamp ? std::optional<std::size_t>{targets[0]} : std::nullopt;
  const auto choice = assets.bosses.Choose(boss, id, p.deck, stamp);
  if (!choice || !assets.AddRelic(id)) return false;
  const auto& rooms = rooms_.Rooms();
  RoomRandom random(seed_, player, rooms.Map().stage, *rooms.Current(),
                    0x434F5000u);
  const bool duo = resources_.Players().size() == 2;
  if (choice->upgradedCopy) {
    if (!p.canAddCard || p.deck.size() >= 4096) return false;
    p.deck[*stamp] = *choice->upgradedCopy;
    p.deck.push_back(*choice->upgradedCopy);
    AdventureResources::OnCardAdded(p, assets, p.deck.back());
  } else if (id == kCage) {
    p.deck.erase(p.deck.begin() + std::max(targets[0], targets[1]));
    p.deck.erase(p.deck.begin() + std::min(targets[0], targets[1]));
  } else if (id == kAstrolabe) {
    for (const auto i : targets)
      if (!Transform(p.deck[i], true, duo, random)) return false;
  } else if (id == kBox) {
    for (auto& entry : p.deck) {
      if (BasicStrikeOrDefend(entry, p.character) &&
          !Transform(entry, false, duo, random))
        return false;
    }
  } else if (id == kCallingBell) {
    if (!ApplyCallingBell(p, assets)) return false;
  } else if (id == GeneralBossRelicId(4)) {
    p.canGainGold = false;
  } else if (id == GeneralBossRelicId(8)) {
    p.canGainPotion = false;
    assets.potions.canGainPotion = false;
    assets.drops.clear();
    assets.dropSources.clear();
    assets.mapPotions.clear();
    assets.startingPotion.reset();
    assets.pending.erase(
        std::remove_if(
            assets.pending.begin(), assets.pending.end(),
            [](const auto& x) { return x.request == EventRequest::Potion; }),
        assets.pending.end());
  }
  p.canAddCard = p.deck.size() < 4096;
  *current = std::move(p);
  resources_.assets_.at(player) = std::move(assets);
  return true;
}

void AdventureRun::PayCombatLoot(EventPlayer& p, RoomType type) {
  const auto& rooms = rooms_.Rooms();
  auto& assets = resources_.assets_.at(p.player);
  RoomRandom random(seed_, p.player, rooms.Map().stage, *rooms.Current(),
                    0x4C4F4F00u);
  const bool elite = type == RoomType::Elite;
  const int minimum = elite ? balance_.eliteGoldMin : balance_.normalGoldMin;
  const int maximum = elite ? balance_.eliteGoldMax : balance_.normalGoldMax;
  int gold =
      minimum + static_cast<int>(random.uniformIndex(maximum - minimum + 1));
  if (elite && assets.relics.count(ancient::C02)) gold += 50;
  if (assets.relics.count(CommonRelic(28))) gold += 15;
  if (p.canGainGold)
    p.gold += std::min(gold, std::numeric_limits<int>::max() - p.gold);
  const int baseChance = balance_.potionChance;
  const int potionChance = elite && baseChance > 0 && baseChance < 100
                               ? std::min(100, baseChance + 20)
                               : baseChance;
  if (p.canGainPotion &&
      (assets.relics.count(UncommonRelic(14)) ||
       random.uniformIndex(100) < static_cast<unsigned>(potionChance))) {
    if (auto potion = RollPotion(p.character, std::nullopt, random)) {
      assets.QueuePotionDrop(*potion, PotionRewardSource::Battle);
    }
  }
}

void AdventureRun::ConsumeBenefits(EventPlayer& p, bool dragon, bool victory) {
  auto& pending = resources_.assets_.at(p.player).pending;
  pending.erase(
      std::remove_if(pending.begin(), pending.end(),
                     [&](const auto& bonus) {
                       if (bonus.request != EventRequest::NextBattle &&
                           bonus.request != EventRequest::DragonPreparation)
                         return false;
                       if (bonus.event == EventId::T12 && bonus.option == 1) {
                         if (victory) p.hp += std::min(16, p.maxHp - p.hp);
                         return true;
                       }
                       return EventBenefitRelic(bonus.event, bonus.option,
                                                dragon)
                           .has_value();
                     }),
      pending.end());
}

bool AdventureRun::PrepareShop(AdventureResources& resources, int stage,
                               MapNodeId node) const {
  for (const auto& p : resources.Players()) {
    auto& shops = resources.assets_.at(p.player).shops;
    RoomRandom random(seed_, p.player, stage, node, 0x53485000u);
    auto shop = GenerateShop(p.character, resources.Players().size() == 2,
                             stage, random);
    if (shop.cards.size() != 6 || shop.potions.size() != 3) return false;
    shops.emplace(std::make_pair(stage, node), std::move(shop));
  }
  return true;
}

bool AdventureRun::CurrentShop(PlayerId player, int stage,
                               MapNodeId node) const {
  const auto& rooms = rooms_.Rooms();
  const auto* assets = resources_.Assets(player);
  return !statistics_.abandoned && !session_ && resources_.Ready() && assets &&
         rooms.Map().stage == stage && rooms.Current() == node &&
         rooms.Visited(node)->type == RoomType::Shop &&
         assets->shops.count({stage, node});
}

std::optional<ShopStock> AdventureRun::Stock(PlayerId player) const {
  const auto stage = rooms_.Rooms().Map().stage;
  const auto node = rooms_.Rooms().Current();
  if (!node || !CurrentShop(player, stage, *node)) return std::nullopt;
  const auto& assets = *resources_.Assets(player);
  auto stock = assets.shops.at({stage, *node});
  const bool member = assets.relics.count(ShopRelic(9)) != 0;
  for (auto& slot : stock.cards)
    if (!slot.sold)
      slot.price = ShopPrice(slot.price, member, slot.halfPriceCard);
  for (auto& slot : stock.potions)
    if (!slot.sold) slot.price = ShopPrice(slot.price, member);
  return stock;
}

bool AdventureRun::BuyCard(PlayerId player, int stage, MapNodeId node,
                           std::size_t index) {
  if (!CurrentShop(player, stage, node)) return false;
  auto& assets = resources_.assets_.at(player);
  auto& p = *resources_.Find(player);
  auto& cards = assets.shops.at({stage, node}).cards;
  if (index >= cards.size() || cards[index].sold || !p.canAddCard ||
      p.deck.size() >= 4096)
    return false;
  auto& slot = cards[index];
  const int price = ShopPrice(
      slot.price, assets.relics.count(ShopRelic(9)) != 0, slot.halfPriceCard);
  if (price > p.gold) return false;
  p.deck.push_back(slot.card);
  p.gold -= price;
  AdventureResources::OnCardAdded(p, assets, p.deck.back());
  p.canAddCard = p.deck.size() < 4096;
  assets.spentInShop = true;
  slot.price = price;
  slot.sold = true;
  return true;
}

bool AdventureRun::BuyPotion(PlayerId player, int stage, MapNodeId node,
                             std::size_t index,
                             std::optional<std::size_t> replace) {
  if (!CurrentShop(player, stage, node)) return false;
  auto& assets = resources_.assets_.at(player);
  auto& p = *resources_.Find(player);
  auto& potions = assets.shops.at({stage, node}).potions;
  if (!p.canGainPotion || replace || assets.potions.full() ||
      index >= potions.size() || potions[index].sold)
    return false;
  auto& slot = potions[index];
  const int price =
      ShopPrice(slot.price, assets.relics.count(ShopRelic(9)) != 0);
  auto next = assets.potions;
  if (price > p.gold || !next.OfferSaved(slot.potion) ||
      next.Take() != PotionResult::Added)
    return false;
  assets.potions = std::move(next);
  p.gold -= price;
  slot.price = price;
  slot.sold = true;
  assets.spentInShop = true;
  return true;
}

bool AdventureRun::UsePotionOutsideBattle(PlayerId player, std::size_t slot) {
  auto* p = resources_.Find(player);
  if (statistics_.abandoned || session_ || won_ || !p) return false;
  auto& assets = resources_.assets_.at(player);
  const auto& bag = assets.potions.held();
  if (slot >= bag.size()) return false;
  const bool refills = bag[slot] == PotionId::ChaosPotion;
  if (refills && !p->canGainPotion) return false;
  RoomRandom random(seed_, player, rooms_.Rooms().Map().stage,
                    assets.potionRolls, 0x50545200u);
  const bool bark = assets.relics.count(GeneralBossRelicId(17)) != 0;
  if (!assets.potions.UseOutsideBattle(slot, p->hp, p->maxHp,
                                       refills ? &random : nullptr, bark))
    return false;
  if (refills) ++assets.potionRolls;
  return true;
}

std::optional<PotionId> AdventureRun::RevealPotion(
    PlayerId player, std::optional<PotionRewardSource> source) {
  const auto* p = resources_.Find(player);
  if (statistics_.abandoned || (session_ && !InVictoryRewardPhase()) || won_ ||
      !p || p->hp <= 0 || !p->canGainPotion)
    return std::nullopt;
  auto& assets = resources_.assets_.at(player);
  const auto requestSource = resources_.NextPotionSource(player);
  if (assets.potions.pending()) {
    const auto pendingSource =
        assets.showingDrop
            ? (assets.dropSources.empty() ? std::nullopt
                                          : assets.dropSources.front())
            : requestSource;
    return !source || source == pendingSource ? assets.potions.pending()
                                              : std::nullopt;
  }
  if (requestSource && (!source || source == requestSource)) {
    const auto rarity = resources_.NextPotion(player);
    RoomRandom random(seed_, player, rooms_.Rooms().Map().stage,
                      assets.potionRolls, 0x50544E00u);
    const auto id = RollPotion(p->character, rarity, random);
    if (!id || !resources_.OfferPotion(player, *id)) return std::nullopt;
    ++assets.potionRolls;
  } else if (!assets.drops.empty()) {
    std::size_t index = 0;
    if (source) {
      const auto found = std::find(assets.dropSources.begin(),
                                   assets.dropSources.end(), source);
      if (found == assets.dropSources.end()) return std::nullopt;
      index = static_cast<std::size_t>(found - assets.dropSources.begin());
    }
    if (assets.potions.OfferSaved(assets.drops[index])) {
      // ResolvePotion 移除队首，只把选中项移到队首，保持其他奖励的相对顺序和单机存档格式。
      std::rotate(assets.drops.begin(), assets.drops.begin() + index,
                  assets.drops.begin() + index + 1);
      if (!assets.dropSources.empty()) {
        std::rotate(assets.dropSources.begin(),
                    assets.dropSources.begin() + index,
                    assets.dropSources.begin() + index + 1);
      }
      assets.showingDrop = true;
    }
  }
  return assets.potions.pending();
}
}  // namespace cts::content
