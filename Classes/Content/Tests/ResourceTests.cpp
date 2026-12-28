/***************************************************************************
  文件名称：ResourceTests.cpp
  功    能：验证资源相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 AdventureResources 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <cstdint>
#include <iostream>
#include <optional>
#include <set>
#include <stdexcept>
#include <vector>

#include "Content/AdventureResources.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 EventId，用于测试中的编号。
 ***************************************************************************/
using Id = EventId;
/***************************************************************************
  类型名称：Act
  功    能：为行动定义类型别名。
  说    明：对应 CampAction，用于测试中的行动。
 ***************************************************************************/
using Act = CampAction;
constexpr PlayerId a{1}, b{2}, outsider{3};
constexpr auto hero = kIroncladCharacter;
const std::vector<AdventureSeat> duo{{a, hero, {}}, {b, hero, {}}};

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

// 固定 A06、B06 和指定的 C 项，使用真正确认后的开局结果。
/***************************************************************************
  函数名称：Confirmed
  功    能：取得已确认。
  输入参数：id：遗物定义编号；hp：当前生命值，默认为 80。
  返 回 值：先古遗物结果。
  说    明：处理过程中调用 AncientOffer::Draw、offer.Confirm。
 ***************************************************************************/
AncientResult Confirmed(RelicDefinitionId id, int hp = 80) {
  /***************************************************************************
    类型名称：Rolls
    功    能：保存随机抽取相关的回合。
    说    明：继承 DecisionRandom，实现 uniformIndex。
   ***************************************************************************/
  struct Rolls final : DecisionRandom {
    std::uint32_t turn = 0, c = 0;
    /***************************************************************************
      函数名称：uniformIndex
      功    能：在指定范围内均匀抽取索引。
      输入参数：未命名参数：32 位无符号整数。
      返 回 值：大于等于零且小于 count 的索引。
      说    明：覆写基类的 uniformIndex 接口。
     ***************************************************************************/
    std::uint32_t uniformIndex(std::uint32_t) override {
      return turn++ == 2 ? c : 5;
    }
  } rolls;
  rolls.c = static_cast<std::uint32_t>(id) % 100 - 1;
  auto offer = AncientOffer::Draw(CardPool::Ironclad, true, rolls).value();
  return offer.Confirm({id}, hp, 80, rolls).value();
}

/***************************************************************************
  函数名称：Rejected
  功    能：被拒绝。
  输入参数：seats：各席位的角色和初始资源。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 AdventureResources。
 ***************************************************************************/
bool Rejected(const std::vector<AdventureSeat>& seats) {
  try {
    (void)AdventureResources(seats);
  } catch (const std::invalid_argument&) {
    return true;
  }
  return false;
}

/***************************************************************************
  函数名称：Chosen
  功    能：获取已选信息。
  输入参数：r：冒险资源参数；id：待定位的编号；option：选项下标；stage：当前章节，默认为 1。
  返 回 值：事件与房间进度。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
EventRun Chosen(const AdventureResources& r, Id id, std::size_t option,
                int stage = 1) {
  std::set<Id> seen;
  for (const auto& event : EventCatalog())
    if (event.id != id) seen.insert(event.id);
  StageMap map;
  map.stage = stage;
  map.nodes = {{1, 1, RoomType::Shop, {1}}, {1, 2, RoomType::Event, {}}};
  for (int seed = 0; seed < 32; ++seed) {
    EventRun run(map, seed, seen);
    Check(run.Enter(0, r.Players()) && run.Enter(1, r.Players()),
          "事件路线断开");
    if (!run.Current()) continue;
    Check(run.Current()->id == id, "未命中目标事件");
    for (const auto& p : r.Players())
      Check(run.Choose(p.player, option, r.Players()), "确认选项失败");
    return run;
  }
  throw std::runtime_error("未揭示事件正文");
}

/***************************************************************************
  函数名称：Camps
  功    能：获取火堆信息。
  输入参数：r：冒险资源参数；stage：当前章节。
  返 回 值：事件与房间进度。
  说    明：处理过程中调用 Check、run.Enter、r.Players。
 ***************************************************************************/
EventRun Camps(const AdventureResources& r, int stage) {
  StageMap map;
  map.stage = stage;
  map.nodes = {{1, 1, RoomType::Shop, {1}},
               {1, 2, RoomType::Campfire, {2}},
               {1, 3, RoomType::Campfire, {}}};
  EventRun run(map, 0);
  Check(run.Enter(0, r.Players()) && run.Enter(1, r.Players()), "火堆路线断开");
  return run;
}

/***************************************************************************
  函数名称：CheckStart
  功    能：验证开始的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Confirmed、r.Players、Check。
 ***************************************************************************/
void CheckStart() {
  AdventureResources r({{a, hero, Confirmed(ancient::C01)},
                        {b, hero, Confirmed(ancient::A06, 70)}});
  const auto& p = r.Players();
  Check(r.Ready() && p[0].gold == 249 && p[1].gold == 99 && p[1].hp == 100 &&
            p[1].maxHp == 110 && p[1].deck.size() == 20 &&
            r.Assets(a)->relics.count(kBurningBlood) &&
            r.Assets(a)->relics.count(ancient::C01) && !r.Assets(outsider),
        "开局金币、生命、牌组或遗物错误");
  AdventureResources items(
      {{a, hero, Confirmed(ancient::C04)}, {b, hero, Confirmed(ancient::C08)}});
  Check(items.Assets(a)->startingPotion == Rarity::Uncommon &&
            items.Assets(a)->potionSlots == 3 &&
            !items.Assets(b)->startingPotion &&
            items.Assets(b)->potionSlots == 4,
        "开局药水或栏位串席");
  auto bad = Confirmed(ancient::C01);
  bad.hp = 0;
  AdventureResources ronin({{a, kRoninCharacter, {}}});
  const auto& starter = ronin.Players().front();
  Check(starter.hp == 75 && starter.maxHp == 75 && starter.gold == 99 &&
            starter.deck.size() == 10 &&
            ronin.Assets(a)->relics.count(kMindsEye),
        "浪人起始资源或心眼未装配");
  Check(Rejected({}) && Rejected({duo[0], duo[0]}) &&
            Rejected({{a, CharacterDefinitionId{999}, {}}}) &&
            Rejected({{a, hero, bad}}),
        "非法开局未拒绝");
}

/***************************************************************************
  函数名称：CheckEvents
  功    能：验证事件的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Chosen、Check、salvage.SettleEvent。
 ***************************************************************************/
void CheckEvents() {
  for (int option : {0, 1}) {
    AdventureResources salvage({duo[0]});
    auto room = Chosen(salvage, Id::Y08, option);
    Check(salvage.SettleEvent(room) && !salvage.SettleEvent(room),
          "渗水夹层应只结算一次");
    const auto& player = salvage.Players().front();
    Check(player.hp == (option == 0 ? 76 : 68) &&
              player.gold == (option == 0 ? 159 : 199),
          "渗水夹层的生命与金币没有同时入账");
  }

  AdventureResources solo({duo[0]});
  auto fee = Chosen(solo, Id::T13, 0), snapshot = fee;
  const auto& s = solo.Players();
  Check(!solo.ArriveCampfire(fee) && !solo.SettleEvent(fee, {{a, {10}}}) &&
            !fee.Receipt(1) && s[0].gold == 99 && s[0].deck.size() == 10,
        "无效目标提前扣款或提交房间");
  Check(solo.SettleEvent(fee, {{a, {9}}}) &&
            !solo.SettleEvent(snapshot, {{a, {0}}}) && s[0].gold == 54 &&
            s[0].deck.size() == 9 &&
            s[0].deck.back().definition == CardId(CardPool::Ironclad, 2),
        "支付重试、指定删牌或旧快照防重错误");

  AdventureResources r(duo);
  const auto& p = r.Players();
  auto rescue = Chosen(r, Id::T15, 1);
  Check(!r.SettleEvent(rescue, {{a, {0}}}) && !p[0].deck[0].upgraded &&
            p[0].hp == 80 && rescue.Current()->phase == EventPhase::Chosen,
        "缺少队友目标时未整队回滚");
  Check(r.SettleEvent(rescue, {{a, {0}}, {b, {5}}}) && p[0].deck[0].upgraded &&
            !p[0].deck[5].upgraded && p[1].deck[5].upgraded &&
            !p[1].deck[0].upgraded && p[0].hp == 70 && p[1].hp == 70,
        "抢救目标串席");
  auto grow = Chosen(r, Id::T01, 1), potion = Chosen(r, Id::T04, 1);
  Check(r.SettleEvent(grow) && r.SettleEvent(potion), "事件资源结算失败");
  for (const auto& player : p) {
    const auto& pending = r.Assets(player.player)->pending;
    Check(player.hp == 74 && player.maxHp == 84 && pending.size() == 1 &&
              pending[0].event == Id::T04 && pending[0].option == 1 &&
              pending[0].request == EventRequest::Potion,
          "生命或待领资源错误");
  }
}

/***************************************************************************
  函数名称：CheckPersonalTrades
  功    能：验证个人交易的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Chosen、Check、bag.SettleEvent。
 ***************************************************************************/
void CheckPersonalTrades() {
  AdventureResources bag(duo);
  auto backpack = Chosen(bag, Id::T08, 0);
  Check(bag.SettleEvent(backpack), "遗落的背囊不能发放普通遗物");
  for (const auto seat : {a, b}) {
    const auto& holder = *bag.Assets(seat);
    const auto& reward = holder.relicOffers.at({1, 1}).slots.at(0);
    Check(reward.taken && holder.relics.count(reward.id) &&
              holder.pool.Seen(reward.id) &&
              FindRelicInfo(reward.id)->rarity == Rarity::Common &&
              holder.pending.empty(),
          "普通遗物未入账或遗留临时请求");
  }

  auto skilled = Confirmed(ancient::C01);
  skilled.deck.push_back({CardId(CardPool::Ironclad, 202), true});
  skilled.deck.push_back({CardId(CardPool::Ironclad, 301)});
  AdventureResources sales({{a, hero, skilled}, {b, hero, skilled}});
  auto sell = Chosen(sales, Id::T25, 0);
  const auto original = sell;
  const auto& players = sales.Players();
  Check(!sales.SettleEvent(sell, {{a, {10}}, {b, {0}}}) && !sell.Receipt(1) &&
            players[0].deck.size() == 12 && players[0].gold == 249,
        "队友错卖基础牌未回滚整队");
  Check(sales.SettleEvent(sell, {{a, {10}}, {b, {11}}}) &&
            players[0].gold == 294 && players[1].gold == 329 &&
            players[0].deck.size() == 11 && players[1].deck.size() == 11 &&
            players[0].deck.back().definition ==
                CardId(CardPool::Ironclad, 301) &&
            players[1].deck.back().definition ==
                CardId(CardPool::Ironclad, 202) &&
            players[1].deck.back().upgraded &&
            sales.Assets(a)->removalShops.empty(),
        "卡牌出售错位或改动了删牌价");
  auto snapshot = original;
  Check(!sales.SettleEvent(snapshot, {{a, {10}}, {b, {10}}}), "旧快照重复售卡");

  AdventureResources pact(
      {{a, hero, Confirmed(ancient::C01, 20)}, {b, hero, {}}});
  auto sign = Chosen(pact, Id::T26, 0);
  Check(pact.SettleEvent(sign), "血契结算失败");
  for (const auto& p : pact.Players()) {
    const auto& assets = *pact.Assets(p.player);
    const auto& reward = assets.relicOffers.at({1, 1}).slots.front();
    Check(FindRelicInfo(reward.id)->rarity == Rarity::Uncommon &&
              assets.relics.count(reward.id) &&
              p.maxHp == 74 + (reward.id == UncommonRelic(20) ? 10 : 0) &&
              p.hp == (p.player == a ? 20 : 74),
          "血契应先降上限并截断当前生命，再处理遗物拾取");
  }

  AncientResult anchor{ancient::A02, StarterDeck(CardPool::Ironclad), 80, 80};
  anchor.shownRelic = anchor.gainedRelic = CommonRelic(1);
  AdventureResources swap({{a, hero, anchor}, {b, hero, {}}});
  auto room = Chosen(swap, Id::T27, 1);
  Check(!room.Choose(b, 0, swap.Players()) && room.Choose(a, 0, swap.Players()),
        "换物资格未按持有人检查");
  Check(!swap.SettleEvent(room) &&
            !swap.SettleEvent(room, {}, {{a, CommonRelic(2)}}) &&
            !swap.SettleEvent(room, {},
                              {{a, CommonRelic(1)}, {b, CommonRelic(1)}}) &&
            !swap.SettleEvent(room, {}, {{outsider, CommonRelic(1)}}) &&
            !room.Receipt(1) && swap.Assets(a)->relics.count(CommonRelic(1)) &&
            swap.Assets(a)->relicOffers.empty(),
        "缺失或跨席位换出目标不应改变库存、回执或遗物池");
  Check(swap.SettleEvent(room, {}, {{a, CommonRelic(1)}}) &&
            !swap.SettleEvent(room),
        "旧物置换应仅结算一次");
  const auto& assets = *swap.Assets(a);
  const auto id = assets.relicOffers.at({1, 1}).slots.front().id;
  Check(!assets.relics.count(CommonRelic(1)) &&
            assets.pool.Seen(CommonRelic(1)) &&
            !swap.Players()[0].tradeableRelics.count(CommonRelic(1)) &&
            assets.relics.count(id) &&
            FindRelicInfo(id)->rarity == Rarity::Uncommon &&
            assets.pool.Seen(id) &&
            room.Receipt(1)->changes[0].tradedRelic == CommonRelic(1) &&
            swap.Assets(b)->relics.size() == 1 &&
            !swap.Assets(b)->pool.Seen(CommonRelic(1)),
        "置换没有保留已见、错发品质或影响了离开的队友");
}

/***************************************************************************
  函数名称：CheckPotionClaims
  功    能：验证药水领取的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Confirmed、Chosen、Check。
 ***************************************************************************/
void CheckPotionClaims() {
  AdventureResources r({{a, hero, Confirmed(ancient::C04)}, {b, hero, {}}});
  auto event = Chosen(r, Id::T04, 1);
  Check(r.SettleEvent(event) && r.NextPotion(a) == Rarity::Uncommon &&
            r.NextPotion(b) == Rarity::Common &&
            !r.OfferPotion(outsider, PotionId::BloodPotion) &&
            !r.OfferPotion(a, PotionId::BloodPotion) &&
            !r.OfferPotion(a, PotionId::CunningPotion) &&
            r.OfferPotion(a, PotionId::Ashwater),
        "药水未核对席位、角色、开局品质或发放顺序");
  Check(!r.ResolvePotion(a, true, 0) && !r.OfferPotion(a, PotionId::Ashwater) &&
            r.ResolvePotion(a, true) && !r.ResolvePotion(a, true) &&
            r.NextPotion(a) == Rarity::Common,
        "开局药水重领或错误覆盖");
  for (int i = 0; i < 2; ++i) {
    Check(r.OfferPotion(a, PotionId::BloodPotion) && r.ResolvePotion(a, true),
          "常备品缺少第二瓶");
  }
  Check(!r.NextPotion(a) && r.Assets(a)->pending.empty() &&
            r.Assets(a)->potions.full() &&
            r.Assets(b)->pending.front().remaining == 2 &&
            r.Assets(b)->potions.held().empty(),
        "双人同一奖励串位或未核销");
  Check(!r.Assets(a)->startingPotion && r.NextPotion(b) == Rarity::Common &&
            r.OfferPotion(b, PotionId::BloodPotion) &&
            r.ResolvePotion(b, false) &&
            r.Assets(b)->pending.front().remaining == 1,
        "放弃一瓶不应核销另一瓶");
  AdventureResources solo({{a, hero, Confirmed(ancient::C04)}});
  auto bottles = Chosen(solo, Id::T04, 1);
  auto trade = Chosen(solo, Id::T14, 0);
  Check(solo.SettleEvent(bottles) && solo.SettleEvent(trade),
        "准备满栏场景失败");
  for (auto id :
       {PotionId::Ashwater, PotionId::BloodPotion, PotionId::BloodPotion}) {
    Check(solo.OfferPotion(a, id) && solo.ResolvePotion(a, true),
          "药水入栏失败");
  }
  Check(solo.OfferPotion(a, PotionId::SoldiersStew) && !solo.Ready() &&
            !solo.ResolvePotion(a, true) && !solo.ResolvePotion(a, true, 3) &&
            solo.ResolvePotion(a, true, 1) &&
            solo.Assets(a)->potions.held()[1] == PotionId::SoldiersStew &&
            !solo.NextPotion(a) && solo.Ready(),
        "满栏替换失败或重复发放");
}

/***************************************************************************
  函数名称：CheckCards
  功    能：验证卡牌的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Chosen、Check、r.SettleEvent。
 ***************************************************************************/
void CheckCards() {
  constexpr auto book = Id::T07;
  AdventureResources r(duo);
  auto run = Chosen(r, book, 1), other = Chosen(r, Id::T03, 0);
  Check(r.SettleEvent(run) && !r.Ready() && !r.SettleEvent(other) &&
            !r.ArriveCampfire(Camps(r, 1)),
        "待选牌时允许继续结算");
  for (auto owner : {a, b})
    for (auto group : {0, 1}) {
      const auto* cards = r.EventOffer(book, owner, group);
      Check(cards && cards->size() == 3, "每人应有两组三选一");
    }
  const auto left = r.EventOffer(book, a, 1)->at(2),
             right = r.EventOffer(book, b, 0)->at(0);
  Check(!r.ChooseEventCard(Id::T03, a, 1, 0) &&
            !r.ChooseEventCard(book, outsider, 1, 0) &&
            !r.ChooseEventCard(book, a, 2, 0) &&
            !r.ChooseEventCard(book, a, 1, 3),
        "非法选牌未拒绝");
  Check(r.ChooseEventCard(book, a, 1, 2) && !r.EventOffer(book, a, 1) &&
            !r.ChooseEventCard(book, a, 1, 0) &&
            r.ChooseEventCard(book, b, 1, std::nullopt) &&
            r.ChooseEventCard(book, b, 0, 0) && !r.Ready() &&
            r.ChooseEventCard(book, a, 0, std::nullopt) && r.Ready(),
        "独立跳过、重复领取或完成状态错误");
  const auto& p = r.Players();
  Check(p[0].deck.size() == 11 &&
            p[0].deck.back().definition == left.definition &&
            p[1].deck.size() == 11 &&
            p[1].deck.back().definition == right.definition,
        "选牌未按席位入组");
  Check(r.SettleEvent(other) && p[0].gold == 124 && p[1].gold == 124,
        "选牌结束后未能逐人领取金币");

  auto start = Confirmed(ancient::C01);
  const auto filler = start.deck.front();
  start.deck.resize(4095, filler);
  AdventureResources full({{a, hero, start}});
  auto last = Chosen(full, book, 1);
  Check(full.SettleEvent(last) && full.ChooseEventCard(book, a, 0, 0) &&
            !full.Players()[0].canAddCard &&
            !full.ChooseEventCard(book, a, 1, 0) &&
            full.ChooseEventCard(book, a, 1, std::nullopt) && full.Ready() &&
            full.Players()[0].deck.size() == 4096,
        "满牌组应拒绝领取但允许跳过");
  auto fire = Camps(full, 1);
  Check(full.ArriveCampfire(fire) &&
            full.UseCampfire(fire, a, Act::Remove, 0) &&
            full.Players()[0].canAddCard,
        "删牌后未恢复容量");
  start.deck.resize(4097, filler);
  Check(Rejected({{a, hero, start}}), "超限牌组未拒绝");
}

/***************************************************************************
  函数名称：CheckCampfires
  功    能：验证火堆的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Confirmed、r.Players、Camps。
 ***************************************************************************/
void CheckCampfires() {
  AdventureResources r({{a, hero, Confirmed(ancient::C01, 20)},
                        {b, hero, Confirmed(ancient::C07, 20)}});
  const auto& p = r.Players();
  auto fire = Camps(r, 1), next = Camps(r, 2);
  Check(!r.UseCampfire(fire, a, Act::Rest) && r.ArriveCampfire(fire) &&
            !r.Ready() && !r.UseCampfire(next, a, Act::Rest) &&
            !r.UseCampfire(fire, outsider, Act::Rest) &&
            !r.UseCampfire(fire, a, Act::Rest, 0),
        "未到场、错房或非法休息未拒绝");
  Check(r.UseCampfire(fire, a, Act::Rest) &&
            !r.UseCampfire(fire, a, Act::Remove, 0) && !r.Ready() &&
            r.UseCampfire(fire, b, Act::Rest) && r.Ready() &&
            !r.ArriveCampfire(fire) && p[0].hp == 40 && p[0].maxHp == 80 &&
            p[1].hp == 40 && p[1].maxHp == 87,
        "休息或余温石结算顺序错误");
  Check(fire.Enter(2, p) && r.ArriveCampfire(fire) &&
            !r.UseCampfire(fire, a, Act::Upgrade) &&
            !r.UseCampfire(fire, b, Act::Remove, 10) &&
            r.UseCampfire(fire, a, Act::Upgrade, 5) &&
            r.UseCampfire(fire, b, Act::Remove, 9) && p[0].deck[5].upgraded &&
            p[1].deck.size() == 9 && p[1].maxHp == 87 && r.Ready(),
        "升级、删牌与休息未独立三选一");
  Check(r.ArriveCampfire(next) && !r.UseCampfire(next, a, Act::Upgrade, 5) &&
            r.UseCampfire(next, a, Act::Rest) &&
            r.UseCampfire(next, b, Act::Rest) && p[1].hp == 61 &&
            p[1].maxHp == 94,
        "重复升级或余温石累计错误");
}

/***************************************************************************
  函数名称：CheckNewCards
  功    能：验证新建卡牌的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CommonRelic、UncommonRelic、StarterDeck。
 ***************************************************************************/
void CheckNewCards() {
  for (auto relic : {CommonRelic(23), UncommonRelic(13), CommonRelic(29),
                     UncommonRelic(26)}) {
    AncientResult start{ancient::A02, StarterDeck(CardPool::Ironclad), 40, 80};
    start.gainedRelic = start.shownRelic = relic;
    AdventureResources r({{a, hero, start}});
    int added = 0;
    for (auto id : {Id::T07, Id::T03, Id::T10, Id::Y07}) {
      const std::size_t option = id == Id::Y07 ? 0 : 1;
      auto run = Chosen(r, id, option);
      Check(r.SettleEvent(run), "事件赠牌预览失败");
      for (int group = 0; group < (id == Id::T07 ? 2 : 1); ++group) {
        auto cards = r.EventOffer(id, a, group);
        Check(cards != nullptr, "领取前必须存在本组候选");
        const auto card = cards->front();
        const bool skill =
            FindCardInfo(card.definition)->kind == CardKind::Skill;
        Check(r.ChooseEventCard(id, a, group, 0) &&
                  !r.ChooseEventCard(id, a, group, 0),
              "每组只能触发一次");
        ++added;
        const auto& p = r.Players()[0];
        Check(
            p.deck.back().upgraded ==
                    (card.upgraded || (skill && relic == UncommonRelic(13))) &&
                p.hp == (relic == CommonRelic(23) && added == 5 ? 60 : 40) &&
                p.gold == 99 + added * (relic == CommonRelic(29)     ? 9
                                        : relic == UncommonRelic(26) ? 15
                                                                     : 0),
            "技能升级、跨房间五轮书或入组金币错误");
      }
    }
    Check(added == 5 && !r.Assets(a)->newCards, "五张入组后应重新开始计数");
  }
}

/***************************************************************************
  函数名称：CheckLunchbox
  功    能：验证饭盒的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Confirmed、Chosen、Camps。
 ***************************************************************************/
void CheckLunchbox() {
  AdventureResources r({{a, hero, Confirmed(ancient::C01, 20)}}), late = r;
  auto box = Chosen(r, Id::Z03, 0, 2), later = box;
  auto fire = Camps(r, 2);
  Check(r.SettleEvent(box) &&
            r.Assets(a)->relics.count(RelicDefinitionId{4006}) &&
            r.ArriveCampfire(fire) && r.Players()[0].hp == 30 &&
            r.UseCampfire(fire, a, Act::Upgrade, 0),
        "铜饭盒未在首次抵达时回血");
  Check(late.ArriveCampfire(fire) &&
            late.UseCampfire(fire, a, Act::Upgrade, 0) &&
            late.SettleEvent(later) && late.Players()[0].hp == 20,
        "首次火堆后取得饭盒不应追溯回血");
  Check(fire.Enter(2, r.Players()) && r.ArriveCampfire(fire) &&
            late.ArriveCampfire(fire) && r.Players()[0].hp == 30 &&
            late.Players()[0].hp == 20,
        "同图第二处火堆触发饭盒");
  for (auto* party : {&r, &late}) {
    const int hp = party->Players()[0].hp;
    auto third = Camps(*party, 3);
    EventRun final(GenerateStageMap(4, 0).value(), 0);
    Check(party->UseCampfire(fire, a, Act::Remove, 0) &&
              party->ArriveCampfire(third) &&
              party->Players()[0].hp == hp + 10 &&
              party->UseCampfire(third, a, Act::Remove, 0) &&
              final.Enter(1, party->Players()) &&
              party->ArriveCampfire(final) && party->Players()[0].hp == hp + 10,
          "饭盒应在下张常规图重新生效，最终图不触发");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行资源相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckStart();
    CheckEvents();
    CheckPersonalTrades();
    CheckPotionClaims();
    CheckCards();
    CheckCampfires();
    CheckNewCards();
    CheckLunchbox();
    std::cout << "[PASS] 开局资源、事件结算、独立选牌与跨图火堆\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
