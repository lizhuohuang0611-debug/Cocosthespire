/***************************************************************************
  文件名称：BossRewardTests.cpp
  功    能：验证首领奖励相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 CardCatalog、BossRewards、RelicRegistry 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "Content/CardCatalog.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Relics/RelicRegistry.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

// 脚本同时验证每次抽取的池大小和抽取顺序，不用概率阈值判定测试结果。
/***************************************************************************
  类型名称：Draw
  功    能：记录一次抽取的范围与结果。
  说    明：候选数量限定合法下标，供核对随机选择。
 ***************************************************************************/
struct Draw {
  std::uint32_t count, index;
};
/***************************************************************************
  类型名称：Script
  功    能：保存脚本相关的抽牌、下一项。
  说    明：继承 DecisionRandom，实现 uniformIndex、Done。
 ***************************************************************************/
class Script final : public DecisionRandom {
 public:
  /***************************************************************************
    函数名称：Script
    功    能：初始化 Script 对象，接收抽牌。
    输入参数：draws：抽牌。
    返 回 值：无。
    说    明：由 Script 提供，使用当前实例的状态。
   ***************************************************************************/
  Script(std::initializer_list<Draw> draws) : draws_(draws) {}
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：处理过程中调用 Require、Done。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Require(!Done() && count == draws_[next_].count,
            "抽取次数或候选池大小不符");
    return draws_[next_++].index;
  }
  /***************************************************************************
    函数名称：Done
    功    能：完成。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 next_ == draws_.size() 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool Done() const { return next_ == draws_.size(); }

 private:
  std::vector<Draw> draws_;
  std::size_t next_ = 0;
};

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BossRelicId、GeneralBossRelicId、BossRelicCatalog。
 ***************************************************************************/
void CheckCatalog() {
  static_assert(BossRelicId(StageBoss::Minotaur, 2) == RelicDefinitionId{2052});
  static_assert(GeneralBossRelicId(19) == RelicDefinitionId{3019});
  for (const auto& relic : BossRelicCatalog()) {
    Require(!relic.name.empty() && FindBossRelicInfo(relic.id) == &relic,
            "空名或重复编号");
  }
  for (const auto& info : StageBosses()) {
    for (std::uint8_t slot = 1; slot <= 3; ++slot) {
      const auto* relic = FindBossRelicInfo(BossRelicId(info.boss, slot));
      Require(relic && relic->pool == BossRelicPool::Exclusive &&
                  relic->boss == info.boss,
              "专属遗物归属错误");
    }
  }
  for (std::uint8_t n = 1; n <= 19; ++n) {
    const auto* relic = FindBossRelicInfo(GeneralBossRelicId(n));
    if (n == 7)
      Require(!relic, "BG07 不得复用");
    else
      Require(relic && !relic->boss &&
                  relic->pool ==
                      (n <= 11 ? BossRelicPool::Costly : BossRelicPool::Free),
              "通用遗物分池错误");
  }
}

/***************************************************************************
  函数名称：CheckProgress
  功    能：验证进度的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StarterDeck、Require、rewards.Open。
 ***************************************************************************/
void CheckProgress() {
  const auto deck = StarterDeck(CardPool::Ironclad);
  const auto a = StageBoss::Taotie, b = StageBoss::Giant, c = StageBoss::Angel;
  BossRewards rewards;
  Script none{};
  Require(!rewards.Open(StageBoss{7}, deck, none) &&
              !rewards.Preview(StageBoss{}) && !rewards.Open(b, deck, none) &&
              !rewards.Choose(a, GeneralBossRelicId(1)),
          "未知 Boss、跳阶段或未展示即确认");
  const auto preview = rewards.Preview(a);
  Require(preview && preview->gold == 50 && preview->rareCardChoices == 3 &&
              preview->canSkipCard && preview->healToFull,
          "阶段奖励预览不符");

  Script first{{10, 3}, {8, 0}, {3, 0}};
  const auto* offer = rewards.Open(a, deck, first);
  Require(offer && first.Done() && offer->relics[0] == GeneralBossRelicId(4) &&
              offer->relics[1] == GeneralBossRelicId(12),
          "首轮三栏错误");
  for (auto id : offer->relics)
    Require(rewards.HasSeen(id), "未选择时也应立即移出");
  Require(rewards.Open(a, {}, none) == offer &&
              !rewards.Open(StageBoss::Medusa, deck, none) &&
              !rewards.Open(b, deck, none),
          "重抽、同阶段换 Boss 或跳过必选项");
  Require(!rewards.Choose(a, GeneralBossRelicId(3)) &&
              !rewards.Choose(a, offer->relics[0], deck, 0),
          "接受了非法选择");
  Require(rewards.Choose(a, offer->relics[0]) &&
              !rewards.Choose(a, offer->relics[1]) &&
              rewards.Open(a, {}, none) == offer &&
              offer->selected == offer->relics[0],
          "重复领取");
  Require(rewards.Preview(a)->gold == 50 && rewards.Preview(b)->gold == 0,
          "灵体外质只影响后续奖励");

  BossRewards other;
  Script same{{10, 3}, {8, 0}, {3, 0}};
  const auto* independent = other.Open(a, deck, same);
  Require(independent && independent->relics == offer->relics &&
              !independent->selected,
          "两人不应共享已见或领取记录");

  Script later{{9, 0}, {7, 0}, {3, 1}, {7, 0}, {6, 0}, {3, 2}};
  const auto* second = rewards.Open(b, deck, later);
  Require(second && second->relics[1] == GeneralBossRelicId(13) &&
              rewards.Choose(b, GeneralBossRelicId(1)),
          "未选星盘不应返回通用池");
  const auto finalPreview = rewards.Preview(c);
  Require(finalPreview && finalPreview->rareCardChoices == 1 &&
              finalPreview->gold == 0 && finalPreview->healToFull &&
              rewards.Preview(b)->rareCardChoices == 3,
          "金冠预览错误");
  const auto* third = rewards.Open(c, deck, later);
  Require(third && later.Done() && rewards.Choose(c, third->relics[2]) &&
              !rewards.Open(StageBoss::Minotaur, deck, none),
          "第三阶段仍应且只能选一次");
}

/***************************************************************************
  函数名称：CheckAllBossPools
  功    能：验证全部首领候选池的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StarterDeck、rewards.Open、Require。
 ***************************************************************************/
void CheckAllBossPools() {
  const auto deck = StarterDeck(CardPool::Silent);
  for (const auto& route :
       {std::array{StageBoss::Taotie, StageBoss::Giant, StageBoss::Minotaur},
        std::array{StageBoss::Medusa, StageBoss::Mirror, StageBoss::Angel}}) {
    for (std::uint8_t slot = 1; slot <= 3; ++slot) {
      BossRewards rewards;
      // 前两次留下 BG01、03、04、13 未见，以验证阶段过滤并非仅靠去重。
      const auto index = slot - 1u;
      Script script{{10, 9},    {8, 7}, {3, index}, {8, 7},    {7, 6},
                    {3, index}, {5, 0}, {5, 0},     {3, index}};
      for (auto boss : route) {
        const auto* offer = rewards.Open(boss, deck, script);
        Require(offer && offer->relics[2] == BossRelicId(boss, slot),
                "专属池错误");
        if (boss == route.back()) {
          Require(offer->relics[0] == GeneralBossRelicId(2) &&
                      offer->relics[1] == GeneralBossRelicId(12),
                  "第三阶段通用池错误");
        }
        Require(rewards.Choose(boss, offer->relics[0]).has_value(),
                "通用选择失败");
      }
      Require(script.Done(), "未抽全三栏");
    }
  }
}

/***************************************************************************
  函数名称：CheckPublishedMedusaPool
  功    能：验证已发布美杜莎候选池的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BossRelicCatalog、LookupRelic、Require。
 ***************************************************************************/
void CheckPublishedMedusaPool() {
  // 保留上面的完整设计池测试；实机首领三栏只接收已经发布的候选。
  std::vector<RelicDefinitionId> unavailable;
  for (const auto& relic : BossRelicCatalog()) {
    const auto* record = LookupRelic(relic.id);
    Require(record != nullptr, "首领遗物未进入统一目录");
    if (record->support != RelicSupport::Battle &&
        record->support != RelicSupport::Adventure) {
      unavailable.push_back(relic.id);
    }
  }
  constexpr auto boss = StageBoss::Medusa;
  for (std::uint32_t pick : {0u, 1u}) {
    BossRewards rewards;
    Script script{{8, 7}, {6, 0}, {2, pick}};
    const auto* offer = rewards.Open(boss, StarterDeck(CardPool::Ironclad),
                                     script, unavailable);
    const auto id = BossRelicId(boss, static_cast<std::uint8_t>(pick + 1));
    Require(
        offer && script.Done() && offer->relics[0] == GeneralBossRelicId(11) &&
            offer->relics[2] == id && !rewards.HasSeen(BossRelicId(boss, 3)),
        "通用栏应含召唤铃铛，美杜莎专属栏只含蛇瞳、石化心脏");
    const auto choice = rewards.Choose(boss, id);
    Require(choice && !choice->upgradedCopy,
            "专属遗物领取时不能往永久牌组发牌");
  }
}

/***************************************************************************
  函数名称：CheckDeckAndStamp
  功    能：验证牌组与状态标记的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、FindCardInfo、Require。
 ***************************************************************************/
void CheckDeckAndStamp() {
  const auto basic = CardId(CardPool::Ironclad, 3);  // 痛击不是打击或防御
  const auto rare = CardId(CardPool::Ironclad, 311);
  const auto colorless = CardId(CardPool::Colorless, 27);
  const auto blind = CardId(CardPool::Colorless, 20);
  const auto trip = CardId(CardPool::Colorless, 28);
  const auto discovery = CardId(CardPool::Colorless, 2);
  const auto entropy = CardId(CardPool::Colorless, 60);
  const auto noUpgrade =
      CardId(CardPool::Special, 7);  // 铃铛的诅咒只有基础形态。
  const auto unknown = CardId(CardPool::Colorless, 69);
  const auto* curse = FindCardInfo(noUpgrade);
  const auto* definition = CardRegistry{}.findCard(noUpgrade);
  Require(curse && curse->CanPlayForm(false) && !curse->CanPlayForm(true) &&
              definition && !definition->upgraded && !FindCardInfo(unknown) &&
              !CardRegistry{}.findCard(unknown),
          "印章反例应覆盖非法升级和未知编号");
  std::vector<DeckEntry> deck{
      {CardId(CardPool::Special, 1)}, {CardId(CardPool::Special, 5)},
      {CardId(CardPool::Special, 6)}, {noUpgrade, true},
      {CardDefinitionId{}},           {unknown}};
  BossRewards rewards;
  Script script{{10, 0}, {5, 0}, {3, 0}};
  const auto* first = rewards.Open(StageBoss::Medusa, deck, script);
  Require(first && first->relics[1] == GeneralBossRelicId(13) &&
              rewards.Choose(StageBoss::Medusa, first->relics[2]),
          "无效牌计入删牌或变化目标");

  constexpr auto boss = StageBoss::Mirror;
  for (std::uint32_t index : {0u, 1u}) {
    auto noTarget = rewards;
    Script two{{8, 0}, {4, 0}, {2, index}};
    const auto* offer = noTarget.Open(boss, deck, two);
    Require(
        offer && offer->relics[2] ==
                     BossRelicId(boss, static_cast<std::uint8_t>(index + 1)),
        "无合法目标时应从剩余两件等概率抽取");
  }
  deck.push_back({basic});
  auto oneCard = rewards;
  Script cage{{8, 0}, {4, 0}, {3, 0}};
  const auto* cageOffer = oneCard.Open(boss, deck, cage);
  Require(cageOffer && cageOffer->relics[1] == GeneralBossRelicId(16),
          "一张可删牌不足以允许空鸟笼");
  deck.push_back({basic, true});  // 同 ID 的另一份必须有各自的下标及形态。
  auto withPair = rewards;
  Script twoForCage{{8, 0}, {5, 0}, {3, 0}};
  const auto* pairOffer = withPair.Open(boss, deck, twoForCage);
  Require(pairOffer && pairOffer->relics[1] == GeneralBossRelicId(14),
          "两张可删牌应允许空鸟笼");
  deck.push_back({colorless, true});
  deck.push_back({blind});
  deck.push_back({trip});
  deck.push_back({discovery});
  deck.push_back({entropy});
  deck.push_back({rare});  // 刚领取的阶段稀有牌
  const auto eventId = [](std::uint16_t number) {
    return CardId(CardPool::Event, number);
  };
  for (auto number : {11u, 12u, 13u, 21u, 22u, 23u})
    deck.push_back({eventId(number)});
  deck.push_back({eventId(13), true});  // T21 不允许伪造布尔升级形态。
  deck.push_back({noUpgrade});          // 即使是真实形态，永恒诅咒也不可选。
  auto fullDeck = deck;
  fullDeck.resize(4096, {basic});
  auto fullRewards = rewards;
  Script full{{8, 0}, {6, 0}, {2, 1}};
  const auto* fullOffer = fullRewards.Open(boss, fullDeck, full);
  Require(fullOffer && fullOffer->relics[2] == BossRelicId(boss, 2),
          "满牌组不应展示印章");

  Script stamp{{8, 0}, {6, 0}, {3, 2}};
  const auto* offer = rewards.Open(boss, deck, stamp);
  const auto id = BossRelicId(boss, 3);
  const std::vector<std::size_t> valid{6,  7,  8,  9,  10, 11, 12,
                                       13, 14, 15, 16, 17, 18, 19};
  Require(offer && offer->relics[1] == GeneralBossRelicId(12) &&
              offer->relics[2] == id && offer->ValidStampSlots(deck) == valid,
          "印章必须按实例下标发放可用目标");
  auto stale = deck;
  std::swap(stale[6], stale[7]);  // 只变更形态，ID 不变。
  stale.push_back({basic});       // 合法 ID 也不能在未发下标领取。
  const auto refreshed = offer->ValidStampSlots(stale);
  Script noRoll{};
  Require(rewards.Open(boss, stale, noRoll) == offer &&
              refreshed.size() == valid.size() - 2 && refreshed.front() == 8 &&
              refreshed.back() == 19 && !rewards.Choose(boss, id, deck) &&
              !rewards.Choose(boss, id, deck, 0) &&
              !rewards.Choose(boss, id, deck, 5) &&
              !rewards.Choose(boss, id, deck, 20) &&
              !rewards.Choose(boss, id, deck, 21) &&
              !rewards.Choose(boss, id, stale, 6) &&
              !rewards.Choose(boss, id, stale, stale.size() - 1) &&
              !rewards.Choose(boss, id, fullDeck, 6) && !offer->selected,
          "无效、未发、过期或超容量目标不能锁死奖励");
  const std::vector<DeckEntry> expected{
      {basic, true}, {basic, true},     {colorless, true}, {blind, true},
      {trip, true},  {discovery, true}, {entropy, true},   {rare, true},
      {eventId(12)}, {eventId(13)},     {eventId(13)},     {eventId(22)},
      {eventId(23)}, {eventId(23)}};
  for (std::size_t i = 0; i < valid.size(); ++i) {
    auto copy = rewards;
    const auto chosen = copy.Choose(boss, id, deck, valid[i]);
    Require(chosen && chosen->upgradedCopy &&
                chosen->upgradedCopy->definition == expected[i].definition &&
                chosen->upgradedCopy->upgraded == expected[i].upgraded &&
                !copy.Choose(boss, id, deck, valid[i]),
            "必须得到本次指定实例的真实升级形态且拒绝重复领取");
  }
}

/***************************************************************************
  函数名称：CheckExhaustion
  功    能：验证消耗的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BossRelicCatalog、Require、rewards.Open。
 ***************************************************************************/
void CheckExhaustion() {
  const auto boss = StageBoss::Taotie;
  BossRewards rewards;
  Script none{};
  for (auto pool :
       {BossRelicPool::Costly, BossRelicPool::Free, BossRelicPool::Exclusive}) {
    std::vector<RelicDefinitionId> excluded;
    for (const auto& relic : BossRelicCatalog()) {
      if (relic.pool == pool) excluded.push_back(relic.id);
    }
    Require(!rewards.Open(boss, {}, none, excluded),
            "空栏不应生成占位或不完整奖励");
  }
  Script retry{{10, 0}, {5, 0}, {3, 0}};
  Require(rewards.Open(boss, {}, retry) && retry.Done(), "失败后不应消耗候选");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行首领奖励相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckCatalog();
    CheckProgress();
    CheckAllBossPools();
    CheckPublishedMedusaPool();
    CheckDeckAndStamp();
    CheckExhaustion();
    std::cout << "Boss reward tests passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
