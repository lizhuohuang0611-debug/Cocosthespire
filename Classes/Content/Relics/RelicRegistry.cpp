/***************************************************************************
  文件名称：RelicRegistry.cpp
  功    能：实现汇总遗物来源、支持范围及查询入口。
  调用关系：GameSession、RelicInfo、BattleContent 引用本文件的实现，
            主要使用 BattleContent、EventCatalog、BossRewards 中的声明。
  说    明：对应 RelicRegistry.h 的接口，文件内辅助逻辑服务于汇总遗物来源、支持范围及查询入口。
 ***************************************************************************/
#include "Content/Relics/RelicRegistry.h"

#include <algorithm>
#include <utility>

#include "Content/BattleContent.h"
#include "Content/Events/EventCatalog.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Relics/RelicPool.h"

namespace cts::content {
namespace {
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 battle::RelicDefinitionId，用于游戏内容中的编号。
 ***************************************************************************/
using Id = battle::RelicDefinitionId;
/***************************************************************************
  类型名称：Family
  功    能：为类别定义类型别名。
  说    明：对应 RelicFamily，用于游戏内容中的类别。
 ***************************************************************************/
using Family = RelicFamily;
/***************************************************************************
  类型名称：Support
  功    能：为支援定义类型别名。
  说    明：对应 RelicSupport，用于游戏内容中的支援。
 ***************************************************************************/
using Support = RelicSupport;

/***************************************************************************
  函数名称：TwoDigits
  功    能：取得双数字。
  输入参数：n：数值参数。
  返 回 值：双数字对应的文本。
  说    明：用于游戏内容中的汇总遗物来源、支持范围及查询入口。
 ***************************************************************************/
std::string TwoDigits(unsigned n) {
  return (n < 10 ? "0" : "") + std::to_string(n);
}

/***************************************************************************
  函数名称：EffectSupport
  功    能：取得效果支援。
  输入参数：id：待定位的编号；family：类别。
  返 回 值：支援。
  说    明：处理过程中调用 BattleContent、HasRelicEffect、BossRelicId。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：AllRelics
  功    能：取得全部遗物。
  输入参数：无。
  返 回 值：遗物记录列表的引用。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：LookupRelic
  功    能：计算遗物记录中的查询遗物。
  输入参数：id：待定位的编号。
  返 回 值：遗物记录指针。
  说    明：处理过程中调用 AllRelics。
 ***************************************************************************/
const RelicRecord* LookupRelic(Id id) {
  const auto& data = AllRelics();
  const auto it = std::lower_bound(
      data.begin(), data.end(), id,
      [](const RelicRecord& entry, Id key) { return entry.id < key; });
  return it != data.end() && it->id == id ? &*it : nullptr;
}

/***************************************************************************
  函数名称：LookupRelic
  功    能：计算遗物记录中的查询遗物。
  输入参数：code：用于区分错误或状态的编号。
  返 回 值：遗物记录指针，未找到时返回 nullptr。
  说    明：处理过程中调用 AllRelics。
 ***************************************************************************/
const RelicRecord* LookupRelic(std::string_view code) {
  for (const auto& entry : AllRelics()) {
    if (entry.code == code) return &entry;
  }
  return nullptr;
}

}  // namespace cts::content
