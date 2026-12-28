/***************************************************************************
  文件名称：RelicPoolTests.cpp
  功    能：验证遗物候选池相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 AdventureResources、BattleContent、BossRewards 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <array>
#include <iostream>
#include <set>
#include <stdexcept>
#include <utility>

#include "Content/AdventureResources.h"
#include "Content/BattleContent.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Relics/RelicPool.h"
#include "Content/Relics/RelicRegistry.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 RelicDefinitionId，用于测试中的编号。
 ***************************************************************************/
using Id = RelicDefinitionId;
constexpr auto iron = CardPool::Ironclad;
constexpr auto silent = CardPool::Silent;
constexpr auto regular = RelicSource::Regular;
constexpr auto shop = RelicSource::Shop;
constexpr auto design = RelicScope::Design;

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  类型名称：Script
  功    能：保存脚本相关的脚本。
  说    明：继承 DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct Script final : DecisionRandom {
  /***************************************************************************
    函数名称：Script
    功    能：初始化 Script 对象，接收脚本。
    输入参数：script：脚本，默认为 {}。
    返 回 值：无。
    说    明：由 Script 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit Script(std::vector<unsigned> script = {})
      : script(std::move(script)) {}
  std::vector<unsigned> script, bounds;
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：处理过程中调用 Check。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Check(count > 0, "抽取了空池");
    const auto i = bounds.size();
    bounds.push_back(count);
    return i < script.size() ? script[i] : 0;
  }
};

/***************************************************************************
  函数名称：Contains
  功    能：包含。
  输入参数：items：按顺序写入的元素列表；id：待定位的编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：供遗物候选池相关用例使用。
 ***************************************************************************/
bool Contains(const std::vector<RegularRelicCandidate>& items, Id id) {
  return std::any_of(items.begin(), items.end(),
                     [id](const auto& item) { return item.id == id; });
}

/***************************************************************************
  函数名称：UnifiedRegistry
  功    能：统一注册表。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 AllRelics、Check、LookupRelic。
 ***************************************************************************/
void UnifiedRegistry() {
  std::set<Id> ids;
  std::set<std::string> codes;
  int battle = 0, adventure = 0, partial = 0, pending = 0;
  for (const auto& item : AllRelics()) {
    switch (item.support) {
      case RelicSupport::Battle:
        ++battle;
        break;
      case RelicSupport::Adventure:
        ++adventure;
        break;
      case RelicSupport::Partial:
        ++partial;
        break;
      case RelicSupport::CatalogOnly:
        ++pending;
        break;
    }
    Check(ids.insert(item.id).second && codes.insert(item.code).second &&
              !item.name.empty() && !item.code.empty() &&
              LookupRelic(item.id) == &item && LookupRelic(item.code) == &item,
          "跨来源的 ID 或设计号查找不一致");
    if (item.family == RelicFamily::Ancient) {
      Check(item.support == RelicSupport::Adventure,
            "先古开局效果须通过冒险层兑现");
    }
    Check((item.support == RelicSupport::Battle) ==
              (BattleContent().findRelic(item.id) != nullptr),
          "战斗发布状态与正式注册表不一致");
  }
  std::cout << "[RELICS] " << battle << " battle, " << adventure
            << " adventure, " << partial << " partial, " << pending
            << " catalog-only\n";
  Check(ids.size() == 206 && !LookupRelic(kRelicPlaceholder) &&
            !LookupRelic("BG07") && !LookupRelic("SH00") && !LookupRelic(Id{}),
        "目录总数或非法编号错误");
  const auto* eye = LookupRelic("START-03");
  Check(eye && eye->id == kMindsEye && eye->family == RelicFamily::Starter &&
            eye->character == CardPool::Ronin &&
            eye->support == RelicSupport::Battle,
        "浪人心眼未按初始遗物发布");
  for (const auto* code :
       {"B02-1", "B02-2", "B03-1", "B03-2", "B03-3", "B05-2", "B06-3", "BG01",
        "BG02", "BG04", "BG05", "BG06", "BG08", "BG18"}) {
    const auto* item = LookupRelic(code);
    Check(item && item->family == RelicFamily::Boss &&
              item->support == RelicSupport::Battle &&
              !HasRelicEffect(item->id),
          "首领战斗钩子缺失或进入了常规池");
  }
  for (const auto* code :
       {"B01-2", "B04-3", "BG11", "BG12", "BG13", "BG14", "BG15"}) {
    const auto* item = LookupRelic(code);
    Check(item && item->family == RelicFamily::Boss &&
              item->support == RelicSupport::Adventure,
          "局外首领遗物不应注册空战斗钩子");
  }
  Check(LookupRelic("B01")->id == ancient::B01 &&
            LookupRelic("B01-1")->id == BossRelicId(StageBoss::Taotie, 1) &&
            LookupRelic("ER06")->name == "铜饭盒" &&
            LookupRelic("SH-S01")->character == silent &&
            LookupRelic("REPLACE-01")->support == RelicSupport::CatalogOnly &&
            LookupRelic(kBurningBlood)->support == RelicSupport::Adventure &&
            LookupRelic("C04")->id == ancient::C04,
        "编号前缀混淆或把设计条目冒充成已完成效果");
}

/***************************************************************************
  函数名称：Catalog
  功    能：目录。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 RelicCatalog、Check、FindRelicInfo。
 ***************************************************************************/
void Catalog() {
  RelicSet ids;
  std::set<std::string_view> codes;
  int playable = 0;
  for (const auto& item : RelicCatalog()) {
    Check(!item.name.empty() && !item.effect.empty() && !item.code.empty() &&
              ids.insert(item.id).second && codes.insert(item.code).second &&
              FindRelicInfo(item.id) == &item && !FindBossRelicInfo(item.id) &&
              !FindEventRelic(item.id),
          "目录缺失、编号重复或跨池冲突");
    if (HasRelicEffect(item.id)) ++playable;
  }
  // 核对已发布的常规和商店遗物，不包括首领和初始遗物。
  Check(ids.size() == 132 && playable == 37 &&
            HasRelicEffect(CommonRelic(28)) &&
            HasRelicEffect(UncommonRelic(14)) && HasRelicEffect(RareRelic(9)) &&
            HasRelicEffect(ShopRelic(1)) && !FindRelicInfo(kRelicPlaceholder),
        "遗物目录发布范围不符");
  for (auto hero : {iron, silent, CardPool::Ronin}) {
    const auto deck = StarterDeck(hero);
    const RelicSet owned;
    const RelicContext c{hero, deck, owned};
    RelicPool pool;
    auto base = pool.Candidates(c, regular, design);
    const auto exclusive = pool.Candidates(c, shop, design);
    const bool ronin = hero == CardPool::Ronin;
    Check(base.size() == (ronin ? 103u : 109u) &&
              exclusive.size() == (ronin ? 15u : 16u),
          "角色常规池或专属池总量错误");
    for (auto tier : {Rarity::Common, Rarity::Uncommon, Rarity::Rare}) {
      const auto count =
          std::count_if(base.begin(), base.end(),
                        [tier](auto item) { return item.rarity == tier; });
      const int expected = tier == Rarity::Common     ? (ronin ? 36 : 37)
                           : tier == Rarity::Uncommon ? (ronin ? 36 : 38)
                                                      : (ronin ? 31 : 34);
      Check(count == expected, "角色品质分布错误");
    }
    Check(Contains(base, Id{5502}) == (hero == silent) &&
              !Contains(base, Id{6201}) &&
              Contains(exclusive, Id{6201}) == (hero == silent) &&
              Contains(exclusive, Id{6101}) == (hero == iron),
          "忍术卷轴、扭曲漏斗或硫磺来源错误");
    for (auto source : {regular, shop}) {
      for (auto entry : pool.Candidates(c, source))
        Check(HasRelicEffect(entry.id), "待实现条目进入实机池");
    }
    pool.MarkShown(CommonRelic(29));
    Check(!Contains(pool.Candidates(c, regular, design), UncommonRelic(26)),
          "两条鱼应互斥");
  }
}

/***************************************************************************
  函数名称：Weights
  功    能：权重。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CommonRelic、UncommonRelic、RareRelic。
 ***************************************************************************/
void Weights() {
  const std::vector<RegularRelicCandidate> three{
      {CommonRelic(1), Rarity::Common},
      {UncommonRelic(2), Rarity::Uncommon},
      {RareRelic(10), Rarity::Rare}};
  for (auto room : {RelicRoom::Elite, RelicRoom::Chest, RelicRoom::Shop}) {
    std::array<int, 3> counts{};
    for (unsigned i = 0; i < 100; ++i) {
      Script random({i, 0});
      auto id = DrawRegularRelic(room, three, random).value();
      ++counts[id == three[0].id ? 0 : id == three[1].id ? 1 : 2];
    }
    const auto expected = room == RelicRoom::Elite   ? std::array{45, 40, 15}
                          : room == RelicRoom::Chest ? std::array{60, 30, 10}
                                                     : std::array{50, 35, 15};
    Check(counts == expected, "精英、宝箱或商店分布错误");
  }
  for (unsigned i = 0; i < 40; ++i) {
    Script rng({i, 0});
    const auto id =
        DrawRegularRelic(RelicRoom::Chest, {three[1], three[2]}, rng);
    Check(rng.bounds.front() == 40 && id == three[i < 30 ? 1 : 2].id,
          "缺普通时应按 75% / 25% 回退");
  }
  Script none;
  Check(!DrawRegularRelic(RelicRoom::UncommonEvent, {three[0]}, none) &&
            !DrawRegularRelic(RelicRoom::CommonEvent, {three[1], three[2]},
                              none) &&
            none.bounds.empty(),
        "指定品质事件不能跨品质补位或消耗空池随机数");
  Check(DrawRegularRelic(RelicRoom::CommonEvent, three, none) == three[0].id &&
            DrawRegularRelic(RelicRoom::UncommonEvent, three, none) ==
                three[1].id,
        "指定品质事件抽错遗物池");
  Check(CanTradeInRelic(CommonRelic(1)) && CanTradeInRelic(CommonRelic(15)),
        "应允许换出锚和金刚杵");
  for (auto id : {CommonRelic(10), CommonRelic(12), CommonRelic(16),
                  CommonRelic(23), UncommonRelic(2), ancient::C03, ShopRelic(9),
                  kBurningBlood, kRelicPlaceholder, Id{4001}})
    Check(!CanTradeInRelic(id), "置换接受了非普通、一次性或带独立状态的遗物");
  auto both = DrawC03Chest({}, none).value();
  Check(both[0] == kRelicPlaceholder && both[1] == kRelicPlaceholder,
        "耗尽应允许两个占位");
}

/***************************************************************************
  函数名称：Offers
  功    能：候选奖励。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StarterDeck、GeneralBossRelicId、CommonRelic。
 ***************************************************************************/
void Offers() {
  const auto deck = StarterDeck(iron);
  const RelicSet owned{ancient::C03, GeneralBossRelicId(13), CommonRelic(1)};
  const RelicContext c{iron, deck, owned};
  const std::vector<DeckEntry> bound{{CardId(CardPool::Special, 7), false}};
  Check(!Contains(RelicPool{}.Candidates({iron, bound, owned}, shop),
                  ShopRelic(4)) &&
            Contains(RelicPool{}.Candidates(c, shop), ShopRelic(4)),
        "没有合法复制目标时才排除多利之镜");
  RelicPool pool;
  Script invalid({0, 0, 1000});
  Check(!pool.Draw(RelicRoom::Chest, c, invalid) && !pool.Seen(CommonRelic(2)),
        "失败时不应部分移出");
  Script rng;
  RelicSet taken;
  for (auto room : {RelicRoom::Chest, RelicRoom::Elite, RelicRoom::Shop,
                    RelicRoom::UncommonEvent}) {
    const auto offer = pool.Draw(room, c, rng).value();
    Check(offer.slots.size() == (room == RelicRoom::Shop            ? 3u
                                 : room == RelicRoom::UncommonEvent ? 1u
                                                                    : 2u),
          "备用钥匙、黑星或商店栏位错误");
    for (const auto& item : offer.slots) {
      Check(!owned.count(item.id) && taken.insert(item.id).second &&
                pool.Seen(item.id),
            "同批或跨来源重复");
      Check((room == RelicRoom::Shop) == (item.price > 0),
            "非商店扣费或商店免费");
    }
  }
  for (const auto& item : RelicCatalog()) pool.MarkShown(item.id);
  const auto empty = pool.Draw(RelicRoom::Shop, c, rng).value();
  for (const auto& item : empty.slots) {
    Check(item.id == kRelicPlaceholder && item.price == 150 &&
              !pool.Seen(item.id),
          "耗尽后的固定价格或占位记录错误");
  }
  const RelicContext last{iron, deck, owned, 4, false, false, false};
  Check(!Contains(RelicPool{}.Candidates(last, shop, design), ShopRelic(12)) &&
            !Contains(RelicPool{}.Candidates(last, regular, design),
                      CommonRelic(18)) &&
            !pool.Draw(RelicRoom::Elite, last, rng),
        "最终图不应提供无后续作用的候选");
  Script edge({0, 0, 0, 50, 0, 40, 0, 34});
  const auto shelf = RelicPool{}.Draw(RelicRoom::Shop, c, edge).value();
  Check(shelf.slots[0].price == 135 && shelf.slots[1].price == 220 &&
            shelf.slots[2].price == 192,
        "商店浮动价格边界错误");
  Check(ShopPrice(85, true, true) == 21 && ShopPrice(75, true) == 38 &&
            ShopPrice(25, true) == 13 && ShopPrice(1, true, true) == 1,
        "折扣应合并后只取整一次");
}

/***************************************************************************
  函数名称：Opening
  功    能：开场。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 AncientOffer::DrawPlayable、offer.preview、StarterDeck。
 ***************************************************************************/
void Opening() {
  Script random({1, 0, 0, 0});
  auto offer = AncientOffer::DrawPlayable(iron, true, random).value();
  const auto id = offer.preview().shownRelic.value();
  const RelicSet owned;
  const auto candidates =
      RelicPool{}.Candidates({iron, StarterDeck(iron), owned}, regular);
  Check(id == CommonRelic(1) &&
            random.bounds ==
                std::vector<unsigned>{8, 8, 8,
                                      static_cast<unsigned>(candidates.size())},
        "A02 应逐件等概率抽取");
  const auto deck = StarterDeck(silent);
  Check(Contains(RelicPool{}.Candidates({silent, deck, owned}, shop),
                 kTwistedFunnel) &&
            !Contains(RelicPool{}.Candidates({iron, deck, owned}, shop),
                      kTwistedFunnel),
        "扭曲漏斗只能出现在猎手实机商店");
  auto start = offer.Confirm({ancient::C01}, 80, 80, random).value();
  Check(!start.gainedRelic && start.shownRelic == id,
        "改选 C 项应保留展示记录");
  const PlayerId a{1}, b{2};
  AdventureResources resources(
      {{a, kIroncladCharacter, start}, {b, kIroncladCharacter}});
  Check(resources.Assets(a)->pool.Seen(id) &&
            !resources.Assets(a)->relics.count(id) &&
            !resources.Assets(b)->pool.Seen(id),
        "开局记录串席或未选仍生效");
  for (auto bad : {ShopRelic(9), Id{5502}, kRelicPlaceholder}) {
    Script rng({1});
    Check(!AncientOffer::Draw(iron, false, rng, {{bad, Rarity::Uncommon}}),
          "A02 接受了非法来源");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行遗物候选池相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    UnifiedRegistry();
    Catalog();
    Weights();
    Offers();
    Opening();
    std::cout
        << "[PASS] 132 件遗物目录、品质权重、跨来源去重、价格和耗尽回退\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
  }
}
