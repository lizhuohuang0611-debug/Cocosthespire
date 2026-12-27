#include "Content/Relics/RelicPool.h"

#include <algorithm>
#include <array>
#include <utility>

#include "Content/Relics/BattleRelics.h"
#include "Content/Relics/BossRewards.h"

namespace cts::content {
namespace {
using battle::DecisionRandom;
using battle::RelicDefinitionId;

bool Eligible(const RelicInfo& item, const RelicContext& c) {
  if (item.character && item.character != c.character) return false;
  switch (item.id) {
    case CommonRelic(16):
    case CommonRelic(17): {
      const auto kind =
          item.id == CommonRelic(16) ? CardKind::Skill : CardKind::Attack;
      return std::any_of(c.deck.begin(), c.deck.end(),
                         [kind](const auto& entry) {
                           const auto* card = FindCardInfo(entry.definition);
                           return card && card->kind == kind &&
                                  NextCardUpgrade(entry).has_value();
                         });
    }
    case CommonRelic(19):
    case RareRelic(31):
    case ShopRelic(12):
      return c.stage < 4 && c.futureElite;
    case CommonRelic(11):
    case CommonRelic(32):
      return c.futureCamp && !c.owned.count(GeneralBossRelicId(2));
    case CommonRelic(22):
    case UncommonRelic(17):
    case UncommonRelic(34):
    case RareRelic(5):
      return c.futureCamp;
    case CommonRelic(18):
      return c.futureShop;
    case UncommonRelic(29):
      return c.stage < 4;
    case RareRelic(19):
    case CommonRelic(28):
    case CommonRelic(29):
    case UncommonRelic(22):
    case UncommonRelic(26):
      return c.canGainGold;
    case CommonRelic(36):
      return c.canGainGold && !c.spentInShop && c.stage < 4;
    case CommonRelic(10):
    case UncommonRelic(14):
    case ShopRelic(1):
      return c.canGainPotion;
    case ShopRelic(4):
      return c.deck.size() < 4096 &&
             std::any_of(c.deck.begin(), c.deck.end(), CanCopyRelicDeckCard);
    case ShopRelic(11):
      return c.deck.size() < 4096;
    default:
      return true;
  }
}

int Tier(Rarity rarity) {
  switch (rarity) {
    case Rarity::Common:
      return 0;
    case Rarity::Uncommon:
      return 1;
    case Rarity::Rare:
      return 2;
    default:
      return -1;
  }
}

std::optional<int> Price(RelicDefinitionId id, DecisionRandom& random) {
  if (id == kRelicPlaceholder) return 150;
  const auto* info = FindRelicInfo(id);
  if (!info) return std::nullopt;
  const int base =
      info->source == RelicSource::Shop ? 175 : 150 + 50 * Tier(info->rarity);
  const int spread = base / 10;
  const auto bound = static_cast<unsigned>(2 * spread + 1);
  const auto roll = random.uniformIndex(bound);
  if (roll >= bound) return std::nullopt;
  return base - spread + static_cast<int>(roll);
}
}  // namespace

bool HasRelicEffect(RelicDefinitionId id) {
  // 专属首领遗物在独立的奖励系统中，不属于此处的常规/商店来源。
  if (!FindRelicInfo(id)) return false;
  if (FindBattleRelic(id)) return true;
  // 这些效果由冒险层在拾取、进入房间、消费或胜利时处理，不注册空战斗钩子。
  switch (id) {
    case RareRelic(9):
    case ShopRelic(1):
    case CommonRelic(10):
    case CommonRelic(11):
    case CommonRelic(12):
    case CommonRelic(16):
    case CommonRelic(17):
    case CommonRelic(18):
    case CommonRelic(23):
    case CommonRelic(28):
    case CommonRelic(29):
    case CommonRelic(36):
    case UncommonRelic(14):
    case UncommonRelic(6):
    case UncommonRelic(8):
    case UncommonRelic(12):
    case UncommonRelic(13):
    case UncommonRelic(17):
    case UncommonRelic(20):
    case UncommonRelic(26):
    case UncommonRelic(29):
    case RareRelic(18):
    case RareRelic(19):
    case ShopRelic(4):
    case ShopRelic(7):
    case ShopRelic(9):
      return true;
    default:
      return false;
  }
}

bool CanCopyRelicDeckCard(const battle::DeckEntry& entry) {
  const auto* card = FindCardInfo(entry.definition);
  if (!card || !card->CanPlayForm(entry.upgraded)) return false;
  const auto& def = *card->playable;
  return !def.base.deckBound && (!entry.upgraded || !def.upgraded->deckBound);
}

bool CanTradeInRelic(RelicDefinitionId id) {
  switch (id) {
    case CommonRelic(1):
    case CommonRelic(2):
    case CommonRelic(9):
    case CommonRelic(11):
    case CommonRelic(15):
    case CommonRelic(18):
    case CommonRelic(21):
    case CommonRelic(27):
      return true;
    default:
      return false;
  }
}

int ShopPrice(int price, bool membership, bool halfPriceCard) {
  if (price <= 0) return 0;
  const int divisor = (membership ? 2 : 1) * (halfPriceCard ? 2 : 1);
  const auto rounded =
      (static_cast<std::int64_t>(price) + divisor / 2) / divisor;
  return std::max(1, static_cast<int>(rounded));
}

int RelicSlot::Price(bool membership) const {
  return ShopPrice(price, membership);
}

void RelicPool::MarkShown(RelicDefinitionId id) {
  if (id != kRelicPlaceholder) seen_.insert(id);
}

std::vector<RegularRelicCandidate> RelicPool::Candidates(
    const RelicContext& context, RelicSource source, RelicScope scope) const {
  std::vector<RegularRelicCandidate> result;
  if (context.stage < 1 || context.stage > 4 ||
      (context.character != CardPool::Ironclad &&
       context.character != CardPool::Silent &&
       context.character != CardPool::Ronin))
    return result;
  const auto unavailable = [&](RelicDefinitionId id) {
    return Seen(id) || context.owned.count(id);
  };
  for (const auto& item : RelicCatalog()) {
    if (item.source != source || unavailable(item.id) ||
        !Eligible(item, context))
      continue;
    if (scope == RelicScope::Playable && !HasRelicEffect(item.id)) continue;
    // 两条鱼属于同一机制，展示任意一件即排除另一档。
    if ((item.id == CommonRelic(29) && unavailable(UncommonRelic(26))) ||
        (item.id == UncommonRelic(26) && unavailable(CommonRelic(29))))
      continue;
    result.push_back({item.id, item.rarity});
  }
  return result;
}

bool RelicPool::HasUncommon(const RelicContext& context) const {
  const auto pool = Candidates(context, RelicSource::Regular);
  return std::any_of(pool.begin(), pool.end(), [](const auto& entry) {
    return entry.rarity == Rarity::Uncommon;
  });
}

std::optional<RelicDefinitionId> DrawRegularRelic(
    RelicRoom room, const std::vector<RegularRelicCandidate>& candidates,
    DecisionRandom& random) {
  std::array<unsigned, 3> weights{};
  switch (room) {
    case RelicRoom::Elite:
      weights = {45, 40, 15};
      break;
    case RelicRoom::Chest:
      weights = {60, 30, 10};
      break;
    case RelicRoom::Shop:
      weights = {50, 35, 15};
      break;
    case RelicRoom::UncommonEvent:
      weights = {0, 1, 0};
      break;
    case RelicRoom::CommonEvent:
      weights = {1, 0, 0};
      break;
    default:
      return std::nullopt;
  }
  std::array<std::vector<RelicDefinitionId>, 3> tiers;
  for (const auto& candidate : candidates) {
    const auto index = Tier(candidate.rarity);
    if (index < 0) return std::nullopt;
    tiers[index].push_back(candidate.id);
  }
  unsigned total = 0;
  for (std::size_t i = 0; i < tiers.size(); ++i) {
    if (tiers[i].empty()) weights[i] = 0;
    total += weights[i];
  }
  const bool fixedTier =
      room == RelicRoom::CommonEvent || room == RelicRoom::UncommonEvent;
  if (!total) {
    if (fixedTier) return std::nullopt;
    return kRelicPlaceholder;
  }
  auto roll = fixedTier ? 0u : random.uniformIndex(total);
  for (std::size_t i = 0; i < tiers.size(); ++i) {
    if (roll < weights[i]) {
      const auto pick =
          random.uniformIndex(static_cast<unsigned>(tiers[i].size()));
      if (pick >= tiers[i].size()) return std::nullopt;
      return tiers[i][pick];
    }
    roll -= weights[i];
  }
  return std::nullopt;
}

std::optional<RelicOffer> RelicPool::Draw(RelicRoom room,
                                          const RelicContext& context,
                                          DecisionRandom& random,
                                          RelicScope scope) {
  if (context.stage < 1 || context.stage > 4 ||
      (context.stage == 4 && room != RelicRoom::Shop) ||
      (context.character != CardPool::Ironclad &&
       context.character != CardPool::Silent &&
       context.character != CardPool::Ronin)) {
    return std::nullopt;
  }
  RelicOffer offer{room, {}};
  auto next = *this;
  const bool extra =
      (room == RelicRoom::Elite &&
       context.owned.count(GeneralBossRelicId(13))) ||
      (room == RelicRoom::Chest && context.owned.count(ancient::C03));
  const int count = room == RelicRoom::Shop ? 3 : extra ? 2 : 1;
  for (int i = 0; i < count; ++i) {
    const bool exclusive = room == RelicRoom::Shop && i == 2;
    const auto candidates = next.Candidates(
        context, exclusive ? RelicSource::Shop : RelicSource::Regular, scope);
    RelicDefinitionId id = kRelicPlaceholder;
    if (!exclusive) {
      const auto pick = DrawRegularRelic(room, candidates, random);
      if (!pick) return std::nullopt;
      id = *pick;
    } else if (!candidates.empty()) {
      const auto pick =
          random.uniformIndex(static_cast<unsigned>(candidates.size()));
      if (pick >= candidates.size()) return std::nullopt;
      id = candidates[pick].id;
    }
    auto price =
        room == RelicRoom::Shop ? Price(id, random) : std::optional<int>{0};
    if (!price) return std::nullopt;
    offer.slots.push_back({id, *price});
    next.MarkShown(id);
  }
  seen_ = std::move(next.seen_);
  return offer;
}

}  // namespace cts::content
