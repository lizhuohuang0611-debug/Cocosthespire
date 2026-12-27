#include "Content/AdventureResources.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

#include "Content/BattleContent.h"
#include "Content/Relics/RelicCatalog.h"

namespace cts::content {
namespace {
using namespace cts::battle;
constexpr std::size_t kDeckLimit = 4096;
constexpr RelicDefinitionId kLunchbox{4006};

bool ValidDeck(const std::vector<DeckEntry>& deck) {
  return deck.size() <= kDeckLimit &&
         std::all_of(deck.begin(), deck.end(), [](const auto& entry) {
           const auto* card = FindCardInfo(entry.definition);
           return card && card->CanPlayForm(entry.upgraded);
         });
}

bool InRange(int value, int delta, int minimum = 0) {
  const auto total = static_cast<std::int64_t>(value) + delta;
  return total >= minimum && total <= std::numeric_limits<int>::max();
}

// 货架和拾取使用各自的席位/房间随机流，不受其他玩家行动或选牌次数影响。
class RewardRandom final : public DecisionRandom {
 public:
  RewardRandom(std::uint64_t seed, PlayerId player, int stage, MapNodeId node,
               bool pickup = false)
      : stream_(
            seed ^ (static_cast<std::uint64_t>(player) * 0x9E3779B97F4A7C15ULL),
            stage,
            (pickup ? 0x50494300u : 0x524C4300u) +
                static_cast<std::uint32_t>(node)) {}
  std::uint32_t uniformIndex(std::uint32_t count) override {
    return static_cast<std::uint32_t>(stream_.Below(static_cast<int>(count)));
  }

 private:
  map_detail::Random stream_;
};

bool GainRelic(EventPlayer& p, SeatAssets& assets, RelicDefinitionId id,
               std::optional<std::size_t> copyTarget, DecisionRandom& random) {
  if ((id == ShopRelic(4)) != copyTarget.has_value()) return false;
  if (id == kRelicPlaceholder) {
    ++assets.placeholders;
    return true;
  }
  const auto* info = FindRelicInfo(id);
  if (!info || (info->character && info->character != p.character) ||
      !HasRelicEffect(id) || !assets.AddRelic(id))
    return false;
  assets.pool.MarkShown(id);
  if (copyTarget) {
    if (*copyTarget >= p.deck.size() || p.deck.size() >= kDeckLimit)
      return false;
    const auto card = p.deck[*copyTarget];
    if (!CanCopyRelicDeckCard(card)) return false;
    p.deck.push_back(card);
    p.canAddCard = p.deck.size() < kDeckLimit;
  } else if (id == CommonRelic(16) || id == CommonRelic(17)) {
    const auto kind =
        id == CommonRelic(16) ? CardKind::Skill : CardKind::Attack;
    std::vector<std::size_t> targets;
    for (std::size_t i = 0; i < p.deck.size(); ++i) {
      const auto* card = FindCardInfo(p.deck[i].definition);
      if (card && card->kind == kind && NextCardUpgrade(p.deck[i]))
        targets.push_back(i);
    }
    if (targets.empty()) return false;
    for (int n = 0; n < 2 && !targets.empty(); ++n) {
      const auto index =
          random.uniformIndex(static_cast<std::uint32_t>(targets.size()));
      auto& target = p.deck[targets[index]];
      target = NextCardUpgrade(target).value();
      targets.erase(targets.begin() + index);
    }
  } else if (id == CommonRelic(10)) {
    if (!InRange(assets.potionSlots, 2)) return false;
    assets.potionSlots += 2;
  } else if (id == ShopRelic(1)) {
    if (!p.canGainPotion || !assets.potions.canGainPotion) return false;
    // 大锅走逐瓶奖励而非直购：开盖时锁定五个品种，满栏仍可替换或放弃。
    for (int i = 0; i < 5; ++i) {
      const auto potion = RollPotion(p.character, std::nullopt, random);
      if (!potion) return false;
      assets.QueuePotionDrop(*potion, PotionRewardSource::Relic);
    }
  } else if (id == RareRelic(19)) {
    if (!p.canGainGold || !InRange(p.gold, 300)) return false;
    p.gold += 300;
  } else if (id == CommonRelic(12) || id == UncommonRelic(20) ||
             id == RareRelic(18) || id == ShopRelic(7)) {
    const int bonus = id == RareRelic(18)       ? 14
                      : id == UncommonRelic(20) ? 10
                                                : 7;
    if (!InRange(p.maxHp, bonus)) return false;
    p.maxHp += bonus;
    if (id == ShopRelic(7)) p.hp = p.maxHp;
  }
  assets.potions.ExpandTo(assets.potionSlots);
  return true;
}

// 顺序固定为开局、地图补给、事件。T04 的两瓶普通药水分别消耗一次领取权。
std::optional<Rarity> PotionRarity(const PendingBenefit& reward) {
  if (reward.request != EventRequest::Potion) return std::nullopt;
  switch (reward.event) {
    case EventId::T04:
      return reward.option == 0 ? Rarity::Uncommon : Rarity::Common;
    case EventId::T14:
      return Rarity::Rare;
    case EventId::Z06:
      return Rarity::Uncommon;
    case EventId::Z08:
      return Rarity::Common;
    default:
      return std::nullopt;
  }
}

bool IsCampfire(const EventRun& rooms) {
  const auto node = rooms.Rooms().Current();
  return node && rooms.Rooms().Map().nodes[*node].type == RoomType::Campfire;
}
}  // namespace

bool AdventureResources::GainRegularRelic(EventPlayer& player,
                                          SeatAssets& assets,
                                          RelicDefinitionId id,
                                          DecisionRandom& random) {
  const auto* info = FindRelicInfo(id);
  return info && info->source == RelicSource::Regular &&
         !assets.pool.Seen(id) &&
         GainRelic(player, assets, id, std::nullopt, random);
}

bool SeatAssets::AddRelic(RelicDefinitionId id) {
  if (!relics.insert(id).second) return false;
  acquisitionOrder.push_back(id);
  return true;
}

bool SeatAssets::TradeIn(RelicDefinitionId id) {
  if (!CanTradeInRelic(id) || !relics.erase(id)) return false;
  acquisitionOrder.erase(
      std::remove(acquisitionOrder.begin(), acquisitionOrder.end(), id),
      acquisitionOrder.end());
  return true;
}

// 只处理已经确认的新副本，不能在生成候选、重开货架或旧牌升级时执行。
void AdventureResources::OnCardAdded(EventPlayer& player, SeatAssets& assets,
                                     DeckEntry& entry) {
  const auto& owned = assets.relics;
  const auto* card = FindCardInfo(entry.definition);
  if (card &&
      ((card->kind == CardKind::Attack && owned.count(UncommonRelic(8))) ||
       (card->kind == CardKind::Skill && owned.count(UncommonRelic(13))))) {
    // 入组自动升级只处理初始形态；多利之镜复制已强化的事件牌时不再升阶。
    const bool initial = card->pool != CardPool::Event ||
                         card->id == CardId(CardPool::Event, 11) ||
                         card->id == CardId(CardPool::Event, 21);
    if (initial) entry = NextCardUpgrade(entry).value_or(entry);
  }
  if (player.canGainGold) {
    const int gold = owned.count(UncommonRelic(26)) ? 15
                     : owned.count(CommonRelic(29)) ? 9
                                                    : 0;
    player.gold +=
        std::min(gold, std::numeric_limits<int>::max() - player.gold);
  }
  if (owned.count(CommonRelic(23)) && ++assets.newCards == 5) {
    player.hp += std::min(20, player.maxHp - player.hp);
    assets.newCards = 0;
  }
}

AdventureResources::AdventureResources(const std::vector<AdventureSeat>& seats,
                                       std::uint64_t seed)
    : seed_(seed) {
  if (seats.empty() || seats.size() > 2)
    throw std::invalid_argument("冒险需要一至两名玩家");
  for (const auto& seat : seats) {
    const auto* hero = FindCharacterInfo(seat.character);
    if (!hero || !hero->definition || !hero->startingGold ||
        assets_.count(seat.player)) {
      throw std::invalid_argument("角色未发布或席位重复");
    }
    EventPlayer p;
    p.player = seat.player;
    p.character = hero->pool;
    p.hp = p.maxHp = hero->definition->baseMaxHp;
    p.deck = hero->definition->starterDeck;
    p.gold = *hero->startingGold;
    if (!seat.hasUncommonRelic) disabledUncommon_.insert(p.player);
    SeatAssets assets{seat.character};
    assets.AddRelic(hero->starterRelic);
    assets.potions = PotionInventory(hero->pool);
    if (seat.ancient) {
      const auto& start = *seat.ancient;
      if (!InRange(p.gold, start.goldBonus) ||
          !InRange(assets.potionSlots, start.extraPotionSlots, 1)) {
        throw std::invalid_argument("开局资源越界");
      }
      p.hp = start.hp;
      p.maxHp = start.maxHp;
      p.deck = start.deck;
      p.gold += start.goldBonus;
      assets.AddRelic(start.id);
      assets.potionSlots += start.extraPotionSlots;
      assets.potions.ExpandTo(assets.potionSlots);
      assets.startingPotion = start.potionRequest;
      if (start.shownRelic) assets.pool.MarkShown(*start.shownRelic);
      if (start.gainedRelic) {
        const auto* item = FindRelicInfo(*start.gainedRelic);
        RewardRandom random(seed_, p.player, 0, 0, true);
        if (start.id != ancient::A02 || !item ||
            item->source != RelicSource::Regular ||
            (start.shownRelic && start.shownRelic != start.gainedRelic) ||
            !ValidDeck(p.deck) ||
            !GainRelic(p, assets, item->id, std::nullopt, random)) {
          throw std::invalid_argument("A02 遗物不可用或与展示结果不符");
        }
      }
    }
    if (p.hp <= 0 || p.hp > p.maxHp || !ValidDeck(p.deck)) {
      throw std::invalid_argument("开局生命或永久牌组无效");
    }
    p.canAddCard = p.deck.size() < kDeckLimit;
    players_.push_back(std::move(p));
    assets_.emplace(seat.player, std::move(assets));
  }
  RefreshEventRelics(1, 1);
}

void AdventureResources::RefreshEventRelics(int stage, int floor) {
  for (auto& p : players_) {
    const auto& assets = assets_.at(p.player);
    const auto candidates = assets.pool.Candidates(
        {p.character, p.deck, assets.relics, stage,
         stage < 3 || (stage == 3 && floor < 9), stage < 4, stage < 4,
         p.canGainGold, p.canGainPotion, assets.spentInShop},
        RelicSource::Regular);
    const auto has = [&](Rarity tier) {
      return std::any_of(candidates.begin(), candidates.end(),
                         [tier](const auto& r) { return r.rarity == tier; });
    };
    p.hasCommonRelic = has(Rarity::Common);
    p.hasUncommonRelic =
        !disabledUncommon_.count(p.player) && has(Rarity::Uncommon);
    p.tradeableRelics.clear();
    for (const auto id : assets.relics) {
      if (CanTradeInRelic(id)) p.tradeableRelics.insert(id);
    }
  }
}

const RelicOffer* AdventureResources::OpenRelics(const EventRun& rooms,
                                                 PlayerId player,
                                                 RelicRoom source) {
  const auto node = rooms.Rooms().Current();
  const auto& map = rooms.Rooms().Map();
  auto* p = Find(player);
  if (!node || !p || p->hp <= 0) return nullptr;
  auto& assets = assets_.at(player);
  const RoomKey key{map.stage, *node};
  auto& offers = assets.relicOffers;
  const auto old = offers.find(key);
  if (old != offers.end())
    return old->second.room == source ? &old->second : nullptr;

  const bool regular = map.stage < 4;
  const int floor = map.nodes[*node].floor;
  const RelicContext context{p->character,
                             p->deck,
                             assets.relics,
                             map.stage,
                             map.stage < 3 || (map.stage == 3 && floor < 9),
                             regular,
                             regular,
                             p->canGainGold,
                             p->canGainPotion,
                             assets.spentInShop || source == RelicRoom::Shop};
  RewardRandom random(seed_, player, map.stage, *node);
  auto offer = assets.pool.Draw(source, context, random);
  if (!offer) return nullptr;
  if (source == RelicRoom::Chest && assets.relics.count(ancient::C04) &&
      p->canGainGold) {
    p->gold += std::min(35, std::numeric_limits<int>::max() - p->gold);
  }
  const auto& stored = offers.emplace(key, std::move(*offer)).first->second;
  RefreshEventRelics(map.stage, floor);
  return &stored;
}

bool AdventureResources::ChooseRelic(PlayerId player, RoomKey room,
                                     std::optional<std::size_t> slot,
                                     std::optional<std::size_t> copyTarget) {
  auto* p = Find(player);
  if (!p || p->hp <= 0) return false;
  auto& assets = assets_.at(player);
  const auto it = assets.relicOffers.find(room);
  if (it == assets.relicOffers.end() || it->second.closed) return false;
  auto& offer = it->second;
  if (!slot) {
    if (copyTarget || offer.room == RelicRoom::UncommonEvent ||
        offer.room == RelicRoom::CommonEvent)
      return false;
    offer.closed = true;
    return true;
  }
  if (*slot >= offer.slots.size() || offer.slots[*slot].taken) return false;
  const auto& item = offer.slots[*slot];
  const auto price = item.Price(assets.relics.count(ShopRelic(9)) != 0);
  if (p->gold < price) return false;
  // 在副本上同时验证付款和目标，失败不扣钱、不消耗领取权。
  auto nextPlayer = *p;
  auto nextAssets = assets;
  nextPlayer.gold -= price;
  RewardRandom random(seed_ ^ static_cast<std::uint32_t>(item.id), player,
                      room.first, room.second, true);
  if (!GainRelic(nextPlayer, nextAssets, item.id, copyTarget, random))
    return false;
  if (price > 0) nextAssets.spentInShop = true;
  if (copyTarget) OnCardAdded(nextPlayer, nextAssets, nextPlayer.deck.back());
  // 诅咒钥匙随实际开箱（领取）生效；展示、放弃和重载都不生成诅咒。
  if (offer.room == RelicRoom::Chest &&
      nextAssets.relics.count(GeneralBossRelicId(3))) {
    if (!nextPlayer.canAddCard || nextPlayer.deck.size() >= 4096) return false;
    nextPlayer.deck.push_back({CardId(CardPool::Special, 8), false});
    OnCardAdded(nextPlayer, nextAssets, nextPlayer.deck.back());
    nextPlayer.canAddCard = nextPlayer.deck.size() < 4096;
  }
  auto& next = nextAssets.relicOffers.at(room);
  next.slots[*slot].taken = true;
  next.closed = next.room == RelicRoom::Chest ||
                std::all_of(next.slots.begin(), next.slots.end(),
                            [](const auto& s) { return s.taken; });
  *p = std::move(nextPlayer);
  assets = std::move(nextAssets);
  return true;
}

const SeatAssets* AdventureResources::Assets(PlayerId player) const {
  const auto it = assets_.find(player);
  return it == assets_.end() ? nullptr : &it->second;
}

EventPlayer* AdventureResources::Find(PlayerId player) {
  for (auto& p : players_)
    if (p.player == player) return &p;
  return nullptr;
}

bool AdventureResources::Ready() const {
  if (camp_ || !offers_.empty()) return false;
  return std::all_of(players_.begin(), players_.end(), [&](const auto& player) {
    return player.hp > 0 && !assets_.at(player.player).potions.pending();
  });
}

void AdventureResources::EnterMap(int stage) {
  // 只由整局构造和成功换图调用；同房重开不补给。
  for (const auto& p : players_) {
    auto& assets = assets_.at(p.player);
    if (!p.canGainPotion || !assets.relics.count(ancient::C08)) continue;
    const auto rarity = AncientMapPotion(ancient::C08, stage, true);
    if (rarity) assets.mapPotions.push_back(*rarity);
  }
}

void SeatAssets::QueuePotionDrop(PotionId id, PotionRewardSource source) {
  dropSources.resize(drops.size());  // 旧单机队列读档后没有来源标记。
  drops.push_back(id);
  dropSources.push_back(source);
}

std::optional<PotionRewardSource> AdventureResources::NextPotionSource(
    PlayerId player) const {
  const auto* assets = Assets(player);
  if (!assets || !assets->potions.canGainPotion) return std::nullopt;
  if (assets->startingPotion) return PotionRewardSource::Starting;
  if (!assets->mapPotions.empty()) return PotionRewardSource::Map;
  for (const auto& request : assets->pending) {
    if (PotionRarity(request)) return PotionRewardSource::Event;
  }
  return std::nullopt;
}

std::optional<Rarity> AdventureResources::NextPotion(PlayerId player) const {
  const auto* assets = Assets(player);
  if (!assets || !assets->potions.canGainPotion) return std::nullopt;
  if (assets->startingPotion) return assets->startingPotion;
  if (!assets->mapPotions.empty()) return assets->mapPotions.front();
  for (const auto& request : assets->pending) {
    if (const auto rarity = PotionRarity(request)) return rarity;
  }
  return std::nullopt;
}

bool AdventureResources::OfferPotion(PlayerId player, PotionId id) {
  const auto* p = Find(player);
  const auto* potion = FindPotionInfo(id);
  const auto rarity = NextPotion(player);
  if (!p || p->hp <= 0 || !p->canGainPotion || !potion || !rarity ||
      potion->rarity != rarity || assets_.at(player).showingDrop)
    return false;
  return assets_.at(player).potions.Offer(id);
}

bool AdventureResources::ResolvePotion(PlayerId player, bool take,
                                       std::optional<std::size_t> replacement) {
  const auto* p = Find(player);
  if (!p || (!take && replacement)) return false;
  auto& assets = assets_.at(player);
  if (assets.showingDrop) {
    if (assets.drops.empty() ||
        assets.potions.pending() != assets.drops.front())
      return false;
  } else if (!NextPotion(player))
    return false;
  if (take) {
    if (!p->canGainPotion) return false;
    const auto result = assets.potions.Take(replacement);
    if (result != PotionResult::Added && result != PotionResult::Replaced)
      return false;
  } else if (!assets.potions.Skip()) {
    return false;
  }
  if (assets.showingDrop) {
    assets.drops.erase(assets.drops.begin());
    if (!assets.dropSources.empty())
      assets.dropSources.erase(assets.dropSources.begin());
    assets.showingDrop = false;
  } else if (assets.startingPotion)
    assets.startingPotion.reset();
  else if (!assets.mapPotions.empty())
    assets.mapPotions.erase(assets.mapPotions.begin());
  else {
    const auto it = std::find_if(
        assets.pending.begin(), assets.pending.end(),
        [](const auto& request) { return PotionRarity(request).has_value(); });
    if (--it->remaining == 0) assets.pending.erase(it);
  }
  return true;
}

bool AdventureResources::SettleEvent(EventRun& rooms,
                                     const EventTargets& targets,
                                     const EventRelicTargets& tradeIns) {
  const auto* current = rooms.Current();
  if (!Ready() || !current || settled_.count(current->id)) return false;
  auto trial = rooms;
  auto next = *this;
  const auto& map = trial.Rooms().Map();
  const RoomKey key{map.stage, *trial.Rooms().Current()};
  const int floor = map.nodes[key.second].floor;
  next.RefreshEventRelics(map.stage, floor);
  const auto receipt = trial.Settle(next.players_, targets, tradeIns);
  if (!receipt || !next.Apply(*receipt)) return false;
  if (std::none_of(next.players_.begin(), next.players_.end(),
                   [](const auto& p) { return p.hp > 0; })) {
    trial.events_.at(key.second).phase = EventPhase::Defeat;
    rooms = std::move(trial);
    *this = std::move(next);
    return true;
  }
  for (const auto& change : receipt->changes) {
    if (change.request != EventRequest::CommonRelic &&
        change.request != EventRequest::UncommonRelic)
      continue;
    const auto source = change.request == EventRequest::CommonRelic
                            ? RelicRoom::CommonEvent
                            : RelicRoom::UncommonEvent;
    if (!next.OpenRelics(trial, change.player, source) ||
        !next.ChooseRelic(change.player, key, 0, std::nullopt))
      return false;
  }
  next.RefreshEventRelics(map.stage, floor);
  rooms = std::move(trial);
  *this = std::move(next);
  return true;
}

bool AdventureResources::Apply(const EventResult& result) {
  if (result.changes.size() != players_.size() ||
      !settled_.insert(result.id).second)
    return false;
  for (std::size_t i = 0; i < players_.size(); ++i) {
    const auto& change = result.changes[i];
    auto& p = players_[i];
    if (change.player != p.player || !InRange(p.gold, change.goldDelta) ||
        !InRange(p.maxHp, change.maxHpDelta, 1))
      return false;
    p.gold += change.goldDelta;
    const auto hp = static_cast<std::int64_t>(p.hp) + change.hpDelta;
    if (hp > std::numeric_limits<int>::max()) return false;
    p.hp = static_cast<int>(std::max<std::int64_t>(0, hp));
    p.maxHp += change.maxHpDelta;
    if (p.hp > p.maxHp) return false;
    auto& assets = assets_.at(p.player);
    if (!p.hp) {
      p.hp = assets.potions.ReviveOutsideBattle(
          p.maxHp, assets.relics.count(GeneralBossRelicId(17)) != 0);
      if (!p.hp && assets.relics.count(RareRelic(9)) &&
          !assets.lizardTailSpent) {
        assets.lizardTailSpent = true;
        p.hp = std::max(1, p.maxHp / 2);
      }
    }
    if (change.changedDeck) {
      if (!ValidDeck(*change.changedDeck)) return false;
      const auto previous = p.deck.size();
      p.deck = *change.changedDeck;
      // 事件的复制追加到末尾，删除、原位变化与升级不算新增。
      for (auto index = previous; index < p.deck.size(); ++index)
        OnCardAdded(p, assets, p.deck[index]);
      p.canAddCard = p.deck.size() < kDeckLimit;
    }
    if (change.eventRelic) {
      const auto* relic = FindEventRelic(*change.eventRelic);
      if (!relic || relic->source != result.id || !assets.AddRelic(relic->id))
        return false;
    }
    if (change.tradedRelic) {
      const auto id = *change.tradedRelic;
      if (result.id != EventId::T27 || !assets.TradeIn(id)) return false;
      assets.pool.MarkShown(id);
    }
    if (change.request && change.request != EventRequest::UncommonRelic &&
        change.request != EventRequest::CommonRelic) {
      const unsigned count =
          result.id == EventId::T04 && change.option == 1 ? 2u : 1u;
      assets.pending.push_back(
          {result.id, change.option, *change.request, count});
    }
    for (std::size_t group = 0; group < change.cardOffers.size(); ++group) {
      const auto& cards = change.cardOffers[group];
      if (cards.size() != 3 || !ValidDeck(cards)) return false;
      offers_.emplace(OfferKey{p.player, group}, cards);
    }
  }
  if (std::any_of(players_.begin(), players_.end(),
                  [](const auto& p) { return p.hp > 0; })) {
    // 仅有队友存活时以 1 HP 救回倒下的一席；全灭保持零血，不再前进。
    for (auto& p : players_)
      if (!p.hp) p.hp = 1;
  } else if (!players_.empty()) {
    offers_.clear();
  }
  if (!offers_.empty()) offering_ = result.id;
  return true;
}

const std::vector<DeckEntry>* AdventureResources::EventOffer(
    EventId event, PlayerId player, std::size_t group) const {
  if (offering_ != event) return nullptr;
  const auto it = offers_.find({player, group});
  return it == offers_.end() ? nullptr : &it->second;
}

bool AdventureResources::ChooseEventCard(EventId event, PlayerId player,
                                         std::size_t group,
                                         std::optional<std::size_t> selected) {
  const auto* cards = EventOffer(event, player, group);
  if (!cards) return false;
  if (selected) {
    auto* p = Find(player);
    if (!p || !p->canAddCard || p->deck.size() >= kDeckLimit ||
        *selected >= cards->size())
      return false;
    p->deck.push_back((*cards)[*selected]);
    OnCardAdded(*p, assets_.at(player), p->deck.back());
    p->canAddCard = p->deck.size() < kDeckLimit;
  }
  offers_.erase({player, group});
  if (offers_.empty()) offering_.reset();
  return true;
}

bool AdventureResources::ArriveCampfire(const EventRun& rooms) {
  if (!Ready() || !IsCampfire(rooms) || rooms.Seats().size() != players_.size())
    return false;
  for (std::size_t i = 0; i < players_.size(); ++i) {
    if (rooms.Seats()[i] != players_[i].player) return false;
  }
  const auto stage = rooms.Rooms().Map().stage;
  const RoomKey key{stage, *rooms.Rooms().Current()};
  const bool first =
      std::none_of(visitedCamps_.begin(), visitedCamps_.end(),
                   [stage](const auto& prior) { return prior.first == stage; });
  if (!visitedCamps_.insert(key).second) return false;
  camp_ = key;
  for (auto& p : players_) {
    const auto& owned = assets_.at(p.player).relics;
    int heal = first && stage <= 3 && owned.count(kLunchbox) ? 10 : 0;
    if (owned.count(UncommonRelic(17)))
      heal += static_cast<int>(p.deck.size() / 5) * 3;
    p.hp += std::min(heal, p.maxHp - p.hp);
  }
  return true;
}

bool AdventureResources::UseCampfire(const EventRun& rooms, PlayerId player,
                                     CampAction action,
                                     std::optional<std::size_t> target) {
  auto* p = Find(player);
  if (!p || !camp_ || campChoices_.count(player) || !IsCampfire(rooms) ||
      *camp_ != RoomKey{rooms.Rooms().Map().stage, *rooms.Rooms().Current()})
    return false;
  const auto& owned = assets_.at(player).relics;
  if (action == CampAction::Rest) {
    if (target || owned.count(GeneralBossRelicId(2))) return false;
    const auto bonus =
        assets_.at(player).relics.count(ancient::C07)
            ? AncientEventBonus(ancient::C07, AncientEvent::Rest).maxHp
            : 0;
    if (!InRange(p->maxHp, bonus, 1)) return false;
    // 先按休息前上限向下取整，再增加余温石提供的上限。
    const int extra = assets_.at(player).relics.count(CommonRelic(11)) ? 15 : 0;
    p->hp += std::min(p->maxHp / 4 + extra, p->maxHp - p->hp);
    p->maxHp += bonus;
  } else {
    if (!target || *target >= p->deck.size()) return false;
    auto& entry = p->deck[*target];
    if (action == CampAction::Upgrade) {
      const auto next = NextCardUpgrade(entry);
      if (owned.count(GeneralBossRelicId(5)) || !CanUpgradeEventCard(entry) ||
          !next)
        return false;
      entry = *next;
    } else if (action == CampAction::Remove) {
      if (!CanRemoveEventCard(entry)) return false;
      p->deck.erase(p->deck.begin() + *target);
      p->canAddCard = true;
    } else
      return false;
  }
  campChoices_.insert(player);
  if (campChoices_.size() == players_.size()) {
    camp_.reset();
    campChoices_.clear();
  }
  return true;
}
}  // namespace cts::content
