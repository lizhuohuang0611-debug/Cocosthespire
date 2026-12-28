/***************************************************************************
  文件名称：AncientTests.cpp
  功    能：验证先古遗物相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 AncientRelics、RelicCatalog 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>

#include "Content/Relics/AncientRelics.h"
#include "Content/Relics/RelicCatalog.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using namespace cts::content::ancient;
/***************************************************************************
  类型名称：Event
  功    能：为事件定义类型别名。
  说    明：对应 AncientEvent，用于测试中的事件。
 ***************************************************************************/
using Event = AncientEvent;
constexpr auto Ironclad = CardPool::Ironclad;
constexpr auto Silent = CardPool::Silent;
constexpr auto Ronin = CardPool::Ronin;
constexpr auto Colorless = CardPool::Colorless;
constexpr RelicDefinitionId r1{101}, r2{102}, r3{103}, r4{104};
const std::vector<RegularRelicCandidate> regular{{r1, Rarity::Common},
                                                 {r2, Rarity::Common},
                                                 {r3, Rarity::Uncommon},
                                                 {r4, Rarity::Rare}};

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

// 未指定的抽取取首项；记录每次上界，检查随机时机和池大小。
/***************************************************************************
  类型名称：Rolls
  功    能：保存随机抽取相关的values。
  说    明：继承 DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct Rolls final : DecisionRandom {
  std::vector<std::uint32_t> values, bounds;
  /***************************************************************************
    函数名称：Rolls
    功    能：初始化 Rolls 对象。
    输入参数：无。
    返 回 值：无。
    说    明：由编译器生成默认实现。
   ***************************************************************************/
  Rolls() = default;
  /***************************************************************************
    函数名称：Rolls
    功    能：初始化 Rolls 对象，接收初始化。
    输入参数：init：初始化。
    返 回 值：无。
    说    明：由 Rolls 提供，使用当前实例的状态。
   ***************************************************************************/
  Rolls(std::initializer_list<std::uint32_t> init) : values(init) {}
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：覆写基类的 uniformIndex 接口。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    const auto i = bounds.size();
    bounds.push_back(count);
    return i < values.size() ? values[i] : 0;
  }
};

/***************************************************************************
  函数名称：Offer
  功    能：取得候选奖励。
  输入参数：id：遗物定义编号；character：角色定义编号，默认为 Ironclad；
            multiplayer：是否为联机模式，默认为 false。
  返 回 值：先古遗物候选奖励。
  说    明：处理过程中调用 AncientOffer::Draw。
 ***************************************************************************/
AncientOffer Offer(RelicDefinitionId id, CardPool character = Ironclad,
                   bool multiplayer = false) {
  Rolls rolls{6, 0, 0};
  const auto number = static_cast<std::uint32_t>(id);
  rolls.values.at(number / 100 - 11) = number % 100 - 1;
  return AncientOffer::Draw(character, multiplayer, rolls, regular).value();
}

/***************************************************************************
  函数名称：Choose
  功    能：向被测流程提交选择结果。
  输入参数：choice：本次选择；hp：当前生命值，默认为 80；maxHp：生命上限，默认为 80；
            pool：可选条目的候选池，默认为 Ironclad。
  返 回 值：先古遗物结果。
  说    明：处理过程中调用 Offer。
 ***************************************************************************/
AncientResult Choose(AncientChoice choice, int hp = 80, int maxHp = 80,
                     CardPool pool = Ironclad) {
  Rolls random;
  return Offer(choice.id, pool).Confirm(choice, hp, maxHp, random).value();
}

/***************************************************************************
  函数名称：SameCard
  功    能：比较两个牌是否一致。
  输入参数：a：第一个比较对象；b：第二个比较对象。
  返 回 值：匹配时为 true，否则为 false。
  说    明：以 a.definition == b.definition && a.upgraded == b.upgraded 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool SameCard(DeckEntry a, DeckEntry b) {
  return a.definition == b.definition && a.upgraded == b.upgraded;
}

/***************************************************************************
  函数名称：CheckOffers
  功    能：验证候选奖励的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 AncientPools、Require、AncientOffer::Draw。
 ***************************************************************************/
void CheckOffers() {
  std::set<RelicDefinitionId> ids;
  for (const auto& pool : AncientPools()) {
    for (const auto& item : pool) {
      Require(ids.insert(item.id).second && !item.name.empty() &&
                  !item.effect.empty() && !CardRegistry{}.findRelic(item.id),
              "先古遗物身份、说明或发布范围有误");
    }
  }
  int free = 0, paid = 0;
  for (unsigned a = 0; a < 8; ++a)
    for (unsigned b = 0; b < 8; ++b)
      for (unsigned c = 0; c < 8; ++c) {
        Rolls random{a, b, c};
        auto offer =
            AncientOffer::Draw(Ironclad, false, random, regular).value();
        const auto& options = offer.preview().candidates;
        for (int i = 0; i < 3; ++i) {
          Require(random.bounds[i] == 8 &&
                      options[i].id == AncientPools()[i][random.values[i]].id,
                  "未从三池各等概率抽一件");
        }
        Require(!options[0].HasCost() && !options[2].HasCost(), "A/C 不应收费");
        options[1].HasCost() ? ++paid : ++free;
      }
  Require(ids.size() == 24 && free == 192 && paid == 320,
          "512 种组合代价分布错误");
  Rolls invalid{8};
  Require(!AncientOffer::Draw(Colorless, false, invalid) &&
              invalid.bounds.empty() &&
              !AncientOffer::Draw(Ironclad, false, invalid),
          "非法角色或随机下标未拒绝");
}

/***************************************************************************
  函数名称：CheckPreview
  功    能：验证预览的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Offer、offer.preview、Require。
 ***************************************************************************/
void CheckPreview() {
  for (auto id : {A01, A05}) {
    auto offer = Offer(id, Silent);
    const auto& groups = offer.preview().groups;
    Require(groups.size() == 2, "必须同时展示两组");
    std::set<CardDefinitionId> ids;
    for (std::size_t i = 0; i < 3; ++i) {
      const auto& entry = groups[0][i];
      const auto* info = FindCardInfo(entry.definition);
      Require(
          ids.insert(entry.definition).second &&
              SameCard(entry, groups[1][i]) && info && info->pool == Silent &&
              info->IsCharacterReward(false) &&
              info->rarity == (id == A01 ? Rarity::Uncommon : Rarity::Common) &&
              entry.upgraded == (id == A05),
          "每组本体唯一，跨组允许重复，品质与升级须匹配");
    }
    Rolls random;
    Require(!offer.Confirm({id, {}, {1}}, 70, 70, random),
            "不能省略第二组决定");
    auto result =
        offer.Confirm({id, {}, {std::nullopt, 2}}, 70, 70, random).value();
    Require(result.deck.size() == 13 &&
                SameCard(result.deck.back(), groups[1][2]) &&
                !result.goldBonus && random.bounds.empty(),
            "跳过不补偿，确认不得重抽");
  }
  Rolls random{2, 0, 0};
  auto book = AncientOffer::Draw(Ironclad, false, random).value();
  const auto& cards = book.preview().groups.at(0);
  Require(random.bounds == std::vector<std::uint32_t>{8, 8, 8, 58, 57, 56} &&
              cards[0].definition == CardId(Colorless, 1) &&
              cards[1].definition == CardId(Colorless, 2) &&
              cards[2].definition == CardId(Colorless, 3),
          "无色牌应从完整 58 张中不放回抽取");
  Require(!book.Confirm({A03, {}, {std::nullopt}}, 80, 80, random) &&
              !book.Confirm({A03, {}, {3}}, 80, 80, random),
          "A03 必须且只能拿展示的一张");
  // 用相同的抽取脚本独立确认三种选择；全都应原样发放且无需重抽。
  for (std::size_t pick = 0; pick < cards.size(); ++pick) {
    auto repeat = Offer(A03);
    const auto playable =
        repeat.Confirm({A03, {}, {pick}}, 80, 80, random).value();
    Require(CardRegistry{}.findCard(cards[pick].definition) &&
                playable.HasPlayableDeck() &&
                SameCard(cards[pick], playable.deck.back()) &&
                !playable.deck.back().upgraded && random.bounds.size() == 6,
            "包括发现的三张展示牌都应直接入战，确认时不得重抽");
  }
  auto invalidDeck = book.Confirm({A03, {}, {1}}, 80, 80, random).value();
  const auto curse = CardId(CardPool::Special, 7);
  invalidDeck.deck.back() = {curse, false};
  Require(invalidDeck.HasPlayableDeck(), "铃铛的诅咒基础形态应能入战");
  invalidDeck.deck.back().upgraded = true;
  Require(!invalidDeck.HasPlayableDeck(), "非法诅咒升级不得通过牌组形态检查");
  invalidDeck.deck.back() = {CardId(Colorless, 69), false};
  Require(!invalidDeck.HasPlayableDeck(), "未知编号不得通过牌组形态检查");

  for (bool multi : {false, true}) {
    std::vector<CardDefinitionId> rare;
    for (const auto& card : CardCatalog()) {
      if (card.pool == Ironclad && card.IsCharacterReward(multi) &&
          card.rarity == Rarity::Rare) {
        rare.push_back(card.id);
      }
    }
    Rolls last{3, 0, 0, static_cast<std::uint32_t>(rare.size() - 1)};
    auto offer = AncientOffer::Draw(Ironclad, multi, last).value();
    const auto gift = offer.preview().gifts.at(0);
    Require(last.bounds.back() == rare.size() &&
                gift.definition == rare.back() && !gift.upgraded &&
                FindCardInfo(gift.definition)->multiplayerOnly == multi &&
                SameCard(offer.Confirm({A04}, 80, 80, last)->deck.back(), gift),
            "A04 单双人稀有池错误");
  }
}

/***************************************************************************
  函数名称：CheckStarterDecks
  功    能：验证初始牌组的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StarterDeck、Choose、Require。
 ***************************************************************************/
void CheckStarterDecks() {
  /***************************************************************************
    类型名称：Example
    功    能：保存示例相关的候选池、生命值、strikes。
    说    明：包含 pool、hp、strikes 字段。
   ***************************************************************************/
  struct Example {
    CardPool pool;
    int hp;
    std::size_t strikes, defends;
  };
  for (const auto& x : {Example{Ironclad, 80, 5, 4}, Example{Silent, 70, 5, 5},
                        Example{Ronin, 75, 4, 4}}) {
    const auto original = StarterDeck(x.pool);
    const auto copy = Choose({A06}, x.hp, x.hp, x.pool);
    Require(copy.deck.size() == 2 * original.size() && copy.hp == x.hp + 30 &&
                copy.maxHp == copy.hp &&
                std::equal(original.begin(), original.end(), copy.deck.begin(),
                           SameCard) &&
                std::equal(original.begin(), original.end(),
                           copy.deck.begin() + original.size(), SameCard) &&
                copy.HasPlayableDeck(),
            "A06 未保留完整可用的初始牌或生命错误");
    for (auto id : {A07, A08}) {
      const auto gift = Choose({id}, x.hp, x.hp, x.pool);
      Require(gift.deck.size() == original.size() + 1 &&
                  std::equal(original.begin(), original.end(),
                             gift.deck.begin(), SameCard) &&
                  SameCard(gift.deck.back(),
                           {CardId(Colorless, id == A07 ? 53 : 52), false}),
              "磨损的剑柄/盾牌只应新增对应未升级无色牌");
    }
    const auto basic = Choose({B08}, x.hp, x.hp, x.pool);
    Require(basic.hp == x.hp - 30 && basic.maxHp == x.hp &&
                basic.HasPlayableDeck() &&
                basic.deck.size() == x.strikes + x.defends,
            "B08 应保留全部打击防御并只扣当前生命");
    for (std::size_t i = 0; i < basic.deck.size(); ++i) {
      Require(SameCard(basic.deck[i],
                       {CardId(x.pool, i < x.strikes ? 1 : 2), true}),
              "B08 独特初始牌删除或升级不完整");
    }
  }
  Require(Choose({A06}, 50).hp == 80, "A06 不是回满");
}

/***************************************************************************
  函数名称：CheckTransforms
  功    能：验证变换的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StarterDeck、Offer、FindCardInfo。
 ***************************************************************************/
void CheckTransforms() {
  for (auto pool : {Ironclad, Silent, Ronin})
    for (bool multi : {false, true}) {
      const unsigned size = pool == Ronin ? 59 : multi ? 85 : 80;
      std::set<CardDefinitionId> drawn;
      const auto last = StarterDeck(pool).size() - 1;
      for (unsigned i = 0; i < size; ++i) {
        Rolls roll{i};
        auto result = Offer(B02, pool, multi)
                          .Confirm({B02, {last}}, 60, 60, roll)
                          .value();
        const auto& entry = result.deck.at(last);
        const auto* info = FindCardInfo(entry.definition);
        Require(roll.bounds == std::vector<std::uint32_t>{size} &&
                    drawn.insert(entry.definition).second && !entry.upgraded &&
                    info && info->pool == pool &&
                    info->IsCharacterReward(multi) && result.hp == 60 &&
                    result.maxHp == 60,
                "变化必须等概率覆盖对应模式完整角色奖励池");
      }
    }

  Rolls missing{1};
  Require(!AncientOffer::Draw(Ironclad, false, missing),
          "A02 无常规池时不能伪造遗物");
  for (auto invalid : {RelicDefinitionId{1}, A06, RelicDefinitionId{2052},
                       RelicDefinitionId{3018}}) {
    Rolls draw{1};
    Require(
        !AncientOffer::Draw(Ironclad, false, draw, {{invalid, Rarity::Common}}),
        "初始、先古、首领遗物不得混入普通遗物池");
  }
  Rolls random{1, 3, 3, 3, 0, 0};
  auto offer = AncientOffer::Draw(Ironclad, false, random, regular).value();
  Require(offer.preview().shownRelic == r4 && offer.preview().gifts.empty() &&
              random.bounds == std::vector<std::uint32_t>{8, 8, 8, 4},
          "只明示 A02，不预抽 B04 或 C04");
  for (const auto& choice :
       {AncientChoice{A07}, AncientChoice{B04, {0}}, AncientChoice{B04, {0, 0}},
        AncientChoice{B04, {0, 10}}, AncientChoice{B04, {0, 1}, {0}}}) {
    Require(!offer.Confirm(choice, 80, 80, random), "未展示或非法目标不得通过");
  }
  Require(!offer.Confirm({B04, {0, 1}}, 15, 80, random) &&
              random.bounds.size() == 4,
          "先验完两张和代价再抽取");
  auto result = offer.Confirm({B04, {0, 1}}, 80, 80, random).value();
  Require(result.hp == 65 && result.maxHp == 80 && result.deck.size() == 10 &&
              SameCard(result.deck[0], result.deck[1]) &&
              result.deck[0].definition != CardId(Ironclad, 1) &&
              !result.gainedRelic && !result.potionRequest &&
              offer.preview().shownRelic == r4 &&
              !offer.Confirm({A02}, 80, 80, random) &&
              random.bounds.size() == 6,
          "同名实例可变同名，未选奖励不得发放，重开不能再领取");
  Require(Choose({A02}).gainedRelic == r1, "A02 应发放明示的原遗物");
}

/***************************************************************************
  函数名称：CheckEdits
  功    能：验证编辑的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Choose、Require、removed.HasPlayableDeck。
 ***************************************************************************/
void CheckEdits() {
  auto removed = Choose({B01, {11}}, 70, 70, Silent);
  Require(removed.deck.size() == 11 && removed.HasPlayableDeck() &&
              std::none_of(removed.deck.begin(), removed.deck.end(),
                           [](const DeckEntry& entry) {
                             return entry.definition == CardId(Silent, 4);
                           }),
          "B01 可删独有初始生存者");
  auto both = Choose({B03, {1, 0}});
  Require(both.hp == 65 && both.maxHp == 65 && both.deck.size() == 8 &&
              both.deck[3].definition == CardId(Ironclad, 2) &&
              Choose({B03, {0, 9}}, 50).hp == 50,
          "B03 允许同名实例，降低上限不额外扣当前生命");
  auto revised = Choose({B05, {0, 9}}, 65);
  Require(revised.hp == 65 && revised.maxHp == 75 && revised.deck.size() == 9 &&
              FindCardInfo(revised.deck.back().definition)
                  ->IsCharacterReward(false) &&
              !revised.deck.back().upgraded,
          "B05 应使用删除前下标，变化不升级");
  auto one = Choose({B06, {9}});
  auto two = Choose({B07, {0, 1}});
  Require(one.deck.back().upgraded && one.hp == 80 && two.hp == 60 &&
              two.maxHp == 80 && two.deck[0].upgraded && two.deck[1].upgraded &&
              !two.deck[2].upgraded,
          "B06/B07 升级或扣血错误");
  Rolls random;
  for (auto id : {B03, B04, B05, B07}) {
    Require(!Offer(id).Confirm({id, {0, 0}}, 80, 80, random),
            "双目标必须按实例去重");
  }
  Require(!Offer(B08).Confirm({B08, {0}}, 80, 80, random) &&
              !Offer(B03).Confirm({B03, {0, 1}}, 10, 15, random) &&
              !Offer(C01).Confirm({C01}, 81, 80, random),
          "自动效果不收下标，生命必须有效");
}

/***************************************************************************
  函数名称：CheckEconomy
  功    能：验证经济的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、Choose、AncientEventBonus。
 ***************************************************************************/
void CheckEconomy() {
  Require(99 + Choose({C01}).goldBonus == 249 &&
              AncientEventBonus(C02, Event::EliteVictory).gold == 50 &&
              !AncientEventBonus(C02, Event::StageBossVictory).gold &&
              !AncientEventBonus(C02, Event::FinalBossVictory).gold,
          "C01/C02 金币来源有误");
  Rolls chest{59, 1, 0, 0};
  auto pair = DrawC03Chest(regular, chest).value();
  Require(pair[0] == r2 && pair[1] == r1 &&
              chest.bounds == std::vector<std::uint32_t>{100, 2, 100, 1},
          "C03 同品质应无放回");
  Rolls rare{60, 0, 60, 0};  // 罕见耗尽后，只剩普通 60、稀有 10。
  pair = DrawC03Chest(regular, rare).value();
  Require(pair[0] == r3 && pair[1] == r4 && rare.bounds[2] == 70,
          "C03 缺品质时未重分配权重");
  pair = DrawC03Chest({regular[0]}, rare).value();
  Require(pair[0] == r1 && pair[1] == kRelicPlaceholder,
          "C03 最后一件取出后应补占位");
  Require(Choose({C04}).potionRequest == Rarity::Uncommon &&
              3 * AncientEventBonus(C04, Event::RegularChest).gold == 105,
          "C04 罕见药水和开箱金币错误");
  for (int i = 0; i < 3; ++i) {
    Require(AncientRemovalPrice(C05, i) == 25 + 25 * i &&
                AncientRemovalPrice(B01, i) == 75 + 25 * i,
            "C05 只降低商店删牌基础价格");
  }
  Require(!AncientRemovalPrice(C05, -1) &&
              !AncientRemovalPrice(C05, std::numeric_limits<int>::max()),
          "非法删牌计数");
  Require(80 + 2 * AncientEventBonus(C07, Event::Rest).maxHp == 94 &&
              !AncientEventBonus(C07, Event::Other).maxHp &&
              !AncientEventBonus(C07, Event::StageBossVictory).maxHp,
          "C07 只在休息时增加最大生命");
  auto kit = Choose({C08});
  Require(kit.extraPotionSlots == 1 && !kit.potionRequest &&
              !AncientMapPotion(C08, 4, true),
          "C08 扩容与地图入口补给必须分开");
  for (int i = 1; i <= 3; ++i) {
    Require(AncientMapPotion(C08, i, true) == Rarity::Common &&
                !AncientMapPotion(C08, i, false),
            "重复打开地图不应补给");
  }
}

/***************************************************************************
  函数名称：CheckNotes
  功    能：验证备注的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、PrepareAncientReward、Require。
 ***************************************************************************/
void CheckNotes() {
  const std::vector<DeckEntry> cards{{CardId(Ironclad, 401)},
                                     {CardId(CardPool::Special, 7)}};
  auto first = PrepareAncientReward(C06, Event::NormalVictory, false, cards);
  auto boss = PrepareAncientReward(C06, Event::StageBossVictory,
                                   first.pendingOnSkip, cards);
  auto next = PrepareAncientReward(C06, Event::NormalVictory,
                                   boss.pendingOnTake, cards);
  auto elite =
      PrepareAncientReward(C06, Event::EliteVictory, next.pendingOnSkip, cards);
  auto last = PrepareAncientReward(C06, Event::NormalVictory,
                                   elite.pendingOnTake, cards);
  Require(!first.cards[0].upgraded && !boss.cards[0].upgraded &&
              next.cards[0].upgraded && elite.cards[0].upgraded &&
              !elite.cards[1].upgraded && !last.cards[0].upgraded,
          "C06 跳过保留、Boss 隔离、仅升级可升级设计形态、领取后清除");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行先古遗物相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckOffers();
    CheckPreview();
    CheckStarterDecks();
    CheckTransforms();
    CheckEdits();
    CheckEconomy();
    CheckNotes();
    std::cout << "[PASS] 先古遗物预览、初始牌组、代价与节点收益\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
