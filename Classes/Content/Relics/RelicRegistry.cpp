#include "Content/Relics/RelicRegistry.h"

#include <algorithm>
#include <utility>

#include "Content/BattleContent.h"
#include "Content/Events/EventCatalog.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Relics/RelicPool.h"

namespace cts::content {
namespace {
using Id = battle::RelicDefinitionId;
using Family = RelicFamily;
using Support = RelicSupport;

std::string TwoDigits(unsigned n) {
  return (n < 10 ? "0" : "") + std::to_string(n);
}

Support EffectSupport(Id id, Family family) {
  if (BattleContent().findRelic(id)) return Support::Battle;
  if (family == Family::Regular || family == Family::Shop) {
    return HasRelicEffect(id) ? Support::Adventure : Support::CatalogOnly;
  }
  // 实机先古选择和药水补给只使用已经发布的候选。
  if (family == Family::Ancient) return Support::Adventure;
  if (id == kBurningBlood || id == Id{4006}) return Support::Adventure;
  if (id == BossRelicId(StageBoss::Taotie, 2) ||
      id == BossRelicId(StageBoss::Mirror, 3) || id == GeneralBossRelicId(11) ||
      id == GeneralBossRelicId(12) || id == GeneralBossRelicId(13) ||
      id == GeneralBossRelicId(14) || id == GeneralBossRelicId(15) ||
      id == GeneralBossRelicId(17))
    return Support::Adventure;
  return Support::CatalogOnly;
}
}  // namespace

// 聚合各来源原有的静态目录，不把它们合成一个可抽取的池。
const std::vector<RelicRecord>& AllRelics() {
  static const auto index = [] {
    std::vector<RelicRecord> entries;
    auto add = [&](Id id, std::string code, std::string_view name,
                   Family family, std::optional<CardPool> character = {},
                   Rarity rarity = Rarity::Special) {
      entries.push_back({id, std::move(code), name, family, character, rarity,
                         EffectSupport(id, family)});
    };
    for (const auto& hero : Characters()) {
      add(hero.starterRelic,
          "START-" + TwoDigits(static_cast<unsigned>(hero.starterRelic)),
          hero.relicName, Family::Starter, hero.pool, Rarity::Basic);
    }
    add(kBlackBlood, "REPLACE-01", "黑暗之血", Family::Replacement,
        CardPool::Ironclad);
    add(kSnakeRingReplacement, "REPLACE-02", "长蛇戒指", Family::Replacement,
        CardPool::Silent);
    for (const auto& pool : AncientPools()) {
      for (const auto& relic : pool) {
        const auto number = static_cast<unsigned>(relic.id);
        add(relic.id,
            std::string(1, static_cast<char>('A' + number / 100 - 11)) +
                TwoDigits(number % 100),
            relic.name, Family::Ancient, {}, Rarity::Ancient);
      }
    }
    for (const auto& relic : BossRelicCatalog()) {
      const auto number = static_cast<unsigned>(relic.id);
      auto code = relic.boss
                      ? "B" + TwoDigits(static_cast<unsigned>(*relic.boss)) +
                            "-" + std::to_string(number % 10)
                      : "BG" + TwoDigits(number - 3000);
      add(relic.id, std::move(code), relic.name, Family::Boss);
    }
    for (const auto& relic : EventRelics()) {
      add(relic.id, "ER" + TwoDigits(static_cast<unsigned>(relic.id) - 4000),
          relic.name, Family::Event);
    }
    for (const auto& relic : RelicCatalog()) {
      add(relic.id, std::string(relic.code), relic.name,
          relic.source == RelicSource::Regular ? Family::Regular : Family::Shop,
          relic.character, relic.rarity);
    }
    std::sort(entries.begin(), entries.end(),
              [](const auto& a, const auto& b) { return a.id < b.id; });
    return entries;
  }();
  return index;
}

const RelicRecord* LookupRelic(Id id) {
  const auto& data = AllRelics();
  const auto it = std::lower_bound(
      data.begin(), data.end(), id,
      [](const RelicRecord& entry, Id key) { return entry.id < key; });
  return it != data.end() && it->id == id ? &*it : nullptr;
}

const RelicRecord* LookupRelic(std::string_view code) {
  for (const auto& entry : AllRelics()) {
    if (entry.code == code) return &entry;
  }
  return nullptr;
}

}  // namespace cts::content
