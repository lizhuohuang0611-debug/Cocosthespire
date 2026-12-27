#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "Content/CardRewards.h"
#include "Content/Relics/AncientRelics.h"
#include "Content/Relics/RelicPool.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using namespace cts::content::ancient;
using Cards = std::vector<DeckEntry>;

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

// 未指定时取末项。三池加两组三选一最多九次，拒绝空池和重抽。
struct Script final : DecisionRandom {
  std::vector<std::size_t> values, bounds;
  Script(std::initializer_list<std::size_t> init = {}) : values(init) {}
  std::uint32_t uniformIndex(std::uint32_t count) override {
    const auto i = bounds.size();
    Check(count && i < 9, "抽取空池或重复抽取");
    bounds.push_back(count);
    return i < values.size() ? static_cast<std::uint32_t>(values[i])
                             : count - 1;
  }
};

bool Same(DeckEntry a, DeckEntry b) {
  return a.definition == b.definition && a.upgraded == b.upgraded;
}

Cards Published(const Cards& design, bool upgraded = false) {
  Cards cards;
  for (auto entry : design) {
    const auto* info = FindCardInfo(entry.definition);
    if (info && info->CanPlayForm(upgraded))
      cards.push_back({entry.definition, upgraded});
  }
  return cards;
}

std::size_t CheckPreviews(CardPool hero, bool multi, const Cards& deck) {
  struct Option {
    RelicDefinitionId id;
    Cards cards;
  };
  std::vector<Option> options{
      {A01, Published(RewardCards(hero, multi, Rarity::Uncommon))},
      {A02, {}},
      {A03, Published(RewardCards(CardPool::Colorless, multi))},
      {A04, Published(RewardCards(hero, multi, Rarity::Rare))},
      {A05, Published(RewardCards(hero, multi, Rarity::Common), true)},
      {A06, deck},
      {A07, {{CardId(CardPool::Colorless, 53)}}},
      {A08, {{CardId(CardPool::Colorless, 52)}}}};
  // 稀有即使仅一张也能直接赠送；三选一则不能跨品质补位或缩组。
  options.erase(std::remove_if(options.begin(), options.end(),
                               [](const Option& option) {
                                 if (option.id == A04)
                                   return option.cards.empty();
                                 return (option.id == A01 || option.id == A03 ||
                                         option.id == A05) &&
                                        option.cards.size() < 3;
                               }),
                options.end());
  const RelicSet owned;
  const auto regular =
      RelicPool{}.Candidates({hero, deck, owned}, RelicSource::Regular);
  for (std::size_t i = 0; i < options.size(); ++i) {
    const auto& [id, pool] = options[i];
    Script random{i, 0, 0};
    auto offer = AncientOffer::DrawPlayable(hero, multi, random).value();
    const auto& preview = offer.preview();
    Check(preview.candidates[0].id == id, "A 项未按过滤后的编号顺序抽取");
    std::vector<std::size_t> bounds{options.size(), 8, 8};
    AncientChoice choice{id};
    Cards expected = deck;
    if (id == A01 || id == A03 || id == A05) {
      Check(preview.groups.size() == (id == A03 ? 1u : 2u) &&
                preview.gifts.empty(),
            "分组数量错误");
      for (const auto& group : preview.groups) {
        for (std::size_t j = 0; j < group.size(); ++j) {
          bounds.push_back(pool.size() - j);
          Check(Same(group[j], pool[pool.size() - 1 - j]),
                "组内抽取顺序、品质或升级形态错误");
        }
        choice.picks.push_back(2);
        expected.push_back(group[2]);
      }
    } else if (id == A02) {
      bounds.push_back(regular.size());
      Check(!regular.empty() && preview.shownRelic == regular.back().id,
            "A02 未使用角色实机池");
    } else {
      if (id == A04) bounds.push_back(pool.size());
      const auto gifts = id == A04 ? Cards{pool.back()} : pool;
      Check(std::equal(gifts.begin(), gifts.end(), preview.gifts.begin(),
                       preview.gifts.end(), Same),
            "赠牌不是应展示的可执行形态");
      expected.insert(expected.end(), gifts.begin(), gifts.end());
    }
    const auto result = offer.Confirm(choice, 60, 60, random).value();
    Check(random.bounds == bounds && result.HasPlayableDeck() &&
              result.gainedRelic == preview.shownRelic &&
              std::equal(expected.begin(), expected.end(), result.deck.begin(),
                         result.deck.end(), Same),
          "A 项确认重抽或未兑现展示的牌组");
  }
  Script invalid{options.size()};
  Check(!AncientOffer::DrawPlayable(hero, multi, invalid) &&
            invalid.bounds.size() == 1,
        "越界下标不应回退或重抽");
  return options.size();
}

void CheckEdits(CardPool hero, bool multi, const Cards& deck,
                std::size_t aCount) {
  for (std::size_t b = 0; b < AncientPools()[1].size(); ++b) {
    const auto& item = AncientPools()[1][b];
    const auto id = item.id;
    Script draw{aCount - 1, b, b};  // A08 无额外随机，B 项变化应延迟到确认。
    auto offer = AncientOffer::DrawPlayable(hero, multi, draw).value();
    const auto& options = offer.preview().candidates;
    Check(options[0].id == A08 && options[1].id == id &&
              options[2].id == AncientPools()[2][b].id &&
              draw.bounds == std::vector<std::size_t>{aCount, 8, 8},
          "B/C 项顺序错误或提前抽取变化");
    AncientChoice choice{id};
    if (item.starterCount == 2) choice.starters.push_back(0);
    if (item.starterCount) choice.starters.push_back(deck.size() - 1);
    Script confirm;
    auto expected = deck;
    std::vector<std::size_t> bounds;
    if (id == B02 || id == B04 || id == B05) {
      for (auto index : choice.starters) {
        if (id == B05 && index == 0) continue;
        const auto pool =
            Published(TransformCandidates(deck[index].definition, multi));
        Check(!pool.empty(), "变化选项没有可执行结果");
        bounds.push_back(pool.size());
        expected[index] = pool.back();
      }
    }
    if (id == B01 || id == B03) expected.pop_back();
    if (id == B03 || id == B05) expected.erase(expected.begin());
    if (id == B06 || id == B07) {
      for (auto index : choice.starters)
        expected[index] = NextCardUpgrade(deck[index]).value();
    } else if (id == B08) {
      expected.clear();
      for (const auto& entry : deck) {
        if (entry.definition == CardId(hero, 1) ||
            entry.definition == CardId(hero, 2)) {
          expected.push_back(NextCardUpgrade(entry).value());
        }
      }
    }
    const auto result = offer.Confirm(choice, 60, 60, confirm).value();
    Check(result.HasPlayableDeck() && confirm.bounds == bounds &&
              std::equal(expected.begin(), expected.end(), result.deck.begin(),
                         result.deck.end(), Same),
          "B 项删除、变化池、独立抽取或升级形态错误");
  }
}

void CheckFailure() {
  Script none;
  Check(!AncientOffer::DrawPlayable(CardPool::Colorless, false, none) &&
            none.bounds.empty(),
        "非角色不应消耗随机数");
  Script draw{1, 3, 0, 0};
  auto offer =
      AncientOffer::DrawPlayable(CardPool::Ironclad, true, draw).value();
  Script bad{0, 999};
  Check(!offer.Confirm({B04, {0, 1}}, 80, 80, bad) && bad.bounds.size() == 2,
        "第二次变化越界不应发布部分结果或重抽");
  const auto other = offer.Confirm({C01}, 80, 80, none).value();
  Check(other.goldBonus == 150 && other.shownRelic == CommonRelic(1) &&
            !other.gainedRelic &&
            other.deck[0].definition == CardId(CardPool::Ironclad, 1) &&
            other.HasPlayableDeck() && !offer.Confirm({A02}, 80, 80, none),
        "失败后改选丢失展示记录、污染初始牌或重复领取");
}
}  // namespace

int main() {
  try {
    for (auto hero : {CardPool::Ironclad, CardPool::Silent, CardPool::Ronin}) {
      const auto deck = StarterDeck(hero);
      for (bool multi : {false, true}) {
        if (Published(deck).size() != deck.size()) {
          Script none;
          Check(!AncientOffer::DrawPlayable(hero, multi, none) &&
                    none.bounds.empty(),
                "初始形态未发布时不应删牌、补位或抽取");
          continue;
        }
        const auto aCount = CheckPreviews(hero, multi, deck);
        CheckEdits(hero, multi, deck, aCount);
      }
    }
    CheckFailure();
    std::cout << "[PASS] 先古实机候选、形态过滤、变化与确认时序\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
  }
}
