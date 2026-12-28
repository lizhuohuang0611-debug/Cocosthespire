/***************************************************************************
  文件名称：EventTests.cpp
  功    能：验证事件相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 EventRun、Monsters、RelicCatalog 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <cstdint>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "Content/Events/EventRun.h"
#include "Content/Monsters.h"
#include "Content/Relics/RelicCatalog.h"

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
  类型名称：Party
  功    能：为队伍定义类型别名。
  说    明：对应 std::vector<EventPlayer>，用于测试中的队伍。
 ***************************************************************************/
using Party = std::vector<EventPlayer>;
constexpr PlayerId a{1}, b{2};
constexpr BattleId first{11}, second{12};
constexpr MapNodeId question = 5, exitNode = 6;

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
  函数名称：Player
  功    能：计算玩家冒险数据中的玩家。
  输入参数：id：玩家身份。
  返 回 值：玩家冒险数据。
  说    明：处理过程中调用 StarterDeck。
 ***************************************************************************/
EventPlayer Player(PlayerId id) {
  EventPlayer p;
  p.player = id;
  p.character = id == a ? CardPool::Ironclad : CardPool::Silent;
  p.maxHp = id == a ? 80 : 70;
  p.hp = 60;
  p.gold = 45;
  p.deck = StarterDeck(p.character);
  p.hasUncommonRelic = true;
  return p;
}

/***************************************************************************
  函数名称：Except
  功    能：获取除外信息。
  输入参数：target：效果作用的目标。
  返 回 值：集合编号。
  说    明：处理过程中调用 EventCatalog。
 ***************************************************************************/
std::set<Id> Except(Id target) {
  std::set<Id> seen;
  for (const auto& event : EventCatalog())
    if (event.id != target) seen.insert(event.id);
  return seen;
}

// 第六层才出现问号，前面不抽遭遇，便于对照进入前后的快照。
/***************************************************************************
  函数名称：Before
  功    能：获取之前信息。
  输入参数：stage：当前章节；seed：用于复现随机序列的种子；party：队伍；seen：已见过的条目；
            playableOnly：是否可执行仅，默认为 false。
  返 回 值：事件与房间进度。
  说    明：处理过程中调用 Check、run.Enter。
 ***************************************************************************/
EventRun Before(int stage, std::uint64_t seed, const Party& party,
                const std::set<Id>& seen, bool playableOnly = false) {
  StageMap map;
  map.stage = stage;
  map.nodes = {{1, 1, RoomType::Shop, {1}},  {1, 2, RoomType::Campfire, {2}},
               {1, 3, RoomType::Shop, {3}},  {1, 4, RoomType::Campfire, {4}},
               {1, 5, RoomType::Chest, {5}}, {1, 6, RoomType::Event, {6}},
               {1, 7, RoomType::Shop, {}}};
  EventRun run(map, seed, seen, playableOnly);
  for (MapNodeId i = 0; i < question; ++i)
    Check(run.Enter(i, party).has_value(), "测试路线断开");
  return run;
}

/***************************************************************************
  函数名称：Open
  功    能：打开测试对象。
  输入参数：target：效果作用的目标；party：队伍；stage：当前章节；seen：已见过的条目；
            playableOnly：是否可执行仅，默认为 false。
  返 回 值：事件与房间进度。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
EventRun Open(Id target, const Party& party, int stage,
              const std::set<Id>& seen, bool playableOnly = false) {
  for (int seed = 0; seed < 32; ++seed) {
    auto run = Before(stage, seed, party, seen, playableOnly);
    const auto room = run.Enter(question, party).value();
    if (room.type != RoomType::Event) {
      Check(!run.Current() && run.Seen() == seen,
            "问号直接转战斗或商店消耗事件");
      continue;
    }
    Check(run.Current() && run.Current()->id == target &&
              run.Seen().count(target) &&
              run.Seen().size() == seen.size() + 1 && !room.outcome,
          "正文或已见记录错误");
    return run;
  }
  throw std::runtime_error("未揭示目标正文");
}

/***************************************************************************
  函数名称：Open
  功    能：打开测试对象。
  输入参数：target：效果作用的目标；party：队伍；stage：当前章节，默认为 1。
  返 回 值：事件与房间进度。
  说    明：处理过程中调用 Open、Except。
 ***************************************************************************/
EventRun Open(Id target, const Party& party, int stage = 1) {
  return Open(target, party, stage, Except(target));
}

/***************************************************************************
  函数名称：Choose
  功    能：向被测流程提交选择结果。
  输入参数：run：所属的事件与房间进度；party：队伍；option：选项下标。
  返 回 值：无。
  说    明：处理过程中调用 Check、run.Choose。
 ***************************************************************************/
void Choose(EventRun& run, const Party& party, std::size_t option) {
  for (const auto& p : party)
    Check(run.Choose(p.player, option, party), "有效选项确认失败");
}

/***************************************************************************
  函数名称：Claim
  功    能：获取领取信息。
  输入参数：run：所属的事件与房间进度；party：队伍；targets：按选择顺序提供的目标集合，默认为 {}。
  返 回 值：事件结果。
  说    明：处理过程中调用 run.Settle、Check、run.Current。
 ***************************************************************************/
EventResult Claim(EventRun& run, const Party& party,
                  const EventTargets& targets = {}) {
  auto result = run.Settle(party, targets);
  Check(result && result->id == run.Current()->id &&
            result->changes.size() == party.size() &&
            run.Current()->phase == EventPhase::Done &&
            !run.Settle(party, targets),
        "结算失败或重复领奖");
  for (std::size_t i = 0; i < party.size(); ++i)
    Check(result->changes[i].player == party[i].player, "奖励席位错误");
  return *result;
}

/***************************************************************************
  函数名称：CheckVotesAndTravel
  功    能：验证投票与移动的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、Except、Open。
 ***************************************************************************/
void CheckVotesAndTravel() {
  const Party duo{Player(a), Player(b)};
  auto seen = Except(Id::T01);
  seen.erase(Id::Z01);
  seen.erase(Id::F01);
  auto run = Open(Id::T01, duo, 1, seen);
  Check(!run.Enter(exitNode, duo) && !run.Enter(question, {duo[1], duo[0]}) &&
            !run.Choose(PlayerId{3}, 0, duo) && !run.Choose(a, 2, duo) &&
            !run.Choose(a, 0, {duo[0], duo[0]}) && run.Current()->votes.empty(),
        "非法输入改变投票");
  Check(run.Choose(a, 0, duo) && !run.Settle(duo) && run.Enter(question, duo) &&
            run.Current()->votes.at(a) == 0 && !run.Current()->choice,
        "重复进入丢失首票或提前结算");
  auto tie = run, replay = run;
  Check(tie.Choose(b, 1, duo) && replay.Choose(b, 1, duo) &&
            tie.Current()->choice &&
            tie.Current()->choice == replay.Current()->choice &&
            *tie.Current()->choice <= 1,
        "平票未在两票中确定唯一可复现的选择");
  const auto vote = Claim(tie, duo);
  Check(vote.option == replay.Current()->choice &&
            vote.changes[0].hpDelta == (vote.option == 1 ? 4 : 14),
        "结算结果与平票选中项不符");
  auto grow = run;
  Choose(grow, duo, 1);
  for (const auto& c : Claim(grow, duo).changes)
    Check(c.hpDelta == 4 && c.maxHpDelta == 4, "调养未同步增加当前与最大生命");
  Check(run.Choose(b, 0, duo) && !run.Enter(exitNode, duo) &&
            !run.Choose(a, 1, duo) && !run.BeginBattle(first),
        "已选正文允许跳过结算、改票或开战");
  const auto heal = Claim(run, duo);
  Check(heal.option == 0 && heal.changes[0].hpDelta == 14 &&
            heal.changes[1].hpDelta == 10 &&
            run.Enter(question, duo)->outcome == QuestionOutcome::General &&
            !run.Settle(duo) && run.Rooms().QuestionBattleChance() == 30,
        "包扎未逐人封顶或重复结算");
  Check(run.Enter(exitNode, duo) && !run.Current() &&
            run.Visited(question)->phase == EventPhase::Done &&
            run.Receipt(question) &&
            run.Receipt(question)->changes[1].hpDelta == 10 &&
            !run.Receipt(exitNode) && !run.Enter(question, duo),
        "完成后门禁或历史记录错误");

  auto next = Open(Id::Z01, duo, 2, run.Seen());
  Choose(next, duo, 0);
  Check(Claim(next, duo).changes[0].eventRelic == RelicDefinitionId{4004} &&
            next.Seen().count(Id::T01),
        "换图丢失已见记录或事件遗物");
  EventRun final(GenerateStageMap(4, 1).value(), 1, next.Seen());
  Check(final.Enter(2, duo)->type == RoomType::Event &&
            final.Current()->id == Id::F01 && !final.Enter(3, duo),
        "最终图正文或门禁错误");
  Choose(final, duo, 1);
  for (const auto& c : Claim(final, duo).changes)
    Check(c.request == EventRequest::DragonPreparation, "巨龙准备未按席位提交");
  Check(final.Rooms().QuestionBattleChance() == 20 &&
            final.Enter(3, duo)->type == RoomType::Dragon,
        "最终图改变问号概率或未解锁巨龙");
}

/***************************************************************************
  函数名称：CheckPaymentAndSalvage
  功    能：验证支付与回收的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、Open、Check。
 ***************************************************************************/
void CheckPaymentAndSalvage() {
  const Party solo{Player(a)};
  auto poor = solo;
  poor[0].gold = 44;
  auto run = Open(Id::T13, solo);
  Check(!run.CanChoose(0, poor) && run.CanChoose(1, poor),
        "金币变化后未重验价格");
  Choose(run, solo, 0);
  const auto last = solo[0].deck.size() - 1;
  Check(!run.Settle(poor, {{a, {last}}}) && !run.Settle(solo) &&
            !run.Settle(solo, {{b, {0}}}) &&
            !run.Settle(solo, {{a, {last + 1}}}) &&
            !run.Settle(solo, {{a, {0, 1}}}) &&
            !run.Rooms().Visited(question)->outcome,
        "无效支付或删牌目标提前提交");
  auto changed = run;
  Check(!changed.CanChoose(1, solo) && changed.Choose(a, 1, poor) &&
            !Claim(changed, poor).changes[0].goldDelta,
        "确认后付款条件失效，应允许原地改选离开");
  const auto removed = Claim(run, solo, {{a, {last}}}).changes[0];
  Check(removed.goldDelta == -45 && removed.changedDeck &&
            removed.changedDeck->size() == last &&
            removed.changedDeck->back().definition ==
                solo[0].deck[last - 1].definition,
        "支付或删除目标错误");

  auto valid = solo, low = solo;
  valid[0].hp = 17;
  low[0].hp = 16;
  auto blocked = valid;
  blocked[0].canGainGold = false;
  const auto seen = Except(Id::Y08);
  int opened = 0;
  for (int seed = 0; seed < 16; ++seed) {
    auto before = Before(1, seed, valid, seen);
    auto clean = before;
    if (clean.Enter(question, valid)->type != RoomType::Event) continue;
    ++opened;
    Check(!before.Enter(question, low) &&
              before.Rooms().Current() == question - 1 &&
              !before.Rooms().Visited(question) && before.Seen() == seen &&
              before.Enter(question, valid) && before.Current() &&
              before.Current()->id == Id::Y08,
          "空池失败仍消耗揭示或已见记录");
    for (int option : {0, 1}) {
      auto trial = before;
      Check(!trial.Choose(a, option, low) && trial.Enter(question, valid) &&
                trial.CanChoose(option, valid),
            "渗水夹层未重验生命门槛");
      Choose(trial, valid, option);
      Check(!trial.Settle(low) && !trial.Settle(blocked),
            "渗水夹层未重验生命或金币限制");
      const auto c = Claim(trial, valid).changes[0];
      Check(c.hpDelta == (option == 0 ? -4 : -12) &&
                c.goldDelta == (option == 0 ? 60 : 100),
            "渗水夹层应同时扣除固定生命并发放固定金币");
      Check(trial.Rooms().Visited(question)->outcome ==
                    QuestionOutcome::ForcedLoss &&
                trial.Rooms().QuestionBattleChance() ==
                    before.Rooms().QuestionBattleChance(),
            "渗水夹层应按强制战损保持问号战斗率");
    }
  }
  Check(opened > 1, "渗水夹层未覆盖多个种子");
}

/***************************************************************************
  函数名称：CheckPermanentRewards
  功    能：验证永久奖励的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、CardId、Open。
 ***************************************************************************/
void CheckPermanentRewards() {
  Party solo{Player(a)};
  auto& p = solo.front();
  p.hasCommonRelic = true;
  p.deck.push_back({CardId(CardPool::Ironclad, 106)});
  p.deck.push_back({CardId(CardPool::Ironclad, 113)});
  const auto basic = Open(Id::T02, solo);
  auto upgrade = basic;
  Choose(upgrade, solo, 0);
  Check(!upgrade.Settle(solo, {{a, {10}}}), "发条盒基础升级不能升级普通牌");
  const auto up = Claim(upgrade, solo, {{a, {0}}}).changes[0];
  Check(up.changedDeck && up.changedDeck->front().upgraded && !up.request,
        "发条盒应直接升级基础牌");
  for (const auto id : {Id::T02, Id::Z05}) {
    auto transform = Open(id, solo, id == Id::Z05 ? 2 : 1);
    Choose(transform, solo, 1);
    const auto result = Claim(transform, solo, {{a, {0}}}).changes[0];
    const auto card = result.changedDeck->at(0);
    Check(!result.request && card.definition != p.deck[0].definition &&
              FindCardInfo(card.definition)->pool == p.character &&
              card.upgraded == (id == Id::Z05) &&
              FindCardInfo(card.definition)->CanPlayForm(card.upgraded),
          "变化牌色、升级或可执行性错误");
  }
  auto bell = Open(Id::Z05, solo, 2);
  Choose(bell, solo, 0);
  Check(!bell.Settle(solo, {{a, {0}}}) && !bell.Settle(solo, {{a, {10, 10}}}),
        "换班铃接受非普通牌或重复目标");
  const auto two = Claim(bell, solo, {{a, {10, 11}}}).changes[0];
  Check(two.changedDeck && two.changedDeck->at(10).upgraded &&
            two.changedDeck->at(11).upgraded && !two.request,
        "换班铃应升级两张普通牌而非发放下场收益");
  auto ladder = Open(Id::Y04, solo), climb = ladder;
  Choose(ladder, solo, 1);
  Check(!ladder.Settle(solo, {{a, {0}}}), "绳梯不能升级攻击牌");
  const auto skill = Claim(ladder, solo, {{a, {5}}}).changes[0];
  Check(
      skill.changedDeck && skill.changedDeck->at(5).upgraded && !skill.request,
      "绳梯升级技能牌失效");
  Choose(climb, solo, 0);
  Check(Claim(climb, solo).changes[0].request == EventRequest::NextBattle,
        "绳梯原有首轮能量丢失");
  auto advanced = solo;
  advanced.front().deck.push_back({CardId(CardPool::Event, 12)});
  auto skillTest = Open(Id::T05, advanced);
  Choose(skillTest, advanced, 0);
  Check(Claim(skillTest, advanced, {{a, {12}}})
                .changes[0]
                .changedDeck->back()
                .definition == CardId(CardPool::Event, 13),
        "可升级攻击牌的事件应保留 T21 逐阶升级");
  auto bag = Open(Id::T08, solo);
  Choose(bag, solo, 0);
  Check(Claim(bag, solo).changes[0].request == EventRequest::CommonRelic,
        "背囊不是普通遗物");
  auto hall = Open(Id::D06, solo, 3);
  Choose(hall, solo, 1);
  Check(Claim(hall, solo).changes[0].request == EventRequest::NextBattle,
        "回廊首攻重放丢失");

  const auto verify = [](Id id, int stage, std::size_t option, Party party,
                         Rarity rarity, bool upgraded,
                         std::optional<CardKind> kind) {
    auto run = Open(id, party, stage);
    Choose(run, party, option);
    const auto result = Claim(run, party);
    for (const auto& c : result.changes) {
      Check(!c.request && c.cardOffers.size() == 1, "新奖励不得残留下场强化");
      std::set<CardDefinitionId> unique;
      for (const auto& e : c.cardOffers.front()) {
        const auto* info = FindCardInfo(e.definition);
        Check(info && info->rarity == rarity &&
                  info->pool == party.front().character &&
                  (!kind || info->kind == kind) && e.upgraded == upgraded &&
                  info->CanPlayForm(upgraded),
              "新选牌奖励品质、牌型或升级不符");
        unique.insert(e.definition);
      }
      Check(unique.size() == 3, "须提供三个不同的合法候选");
    }
  };
  verify(Id::T08, 1, 1, solo, Rarity::Common, true, std::nullopt);
  verify(Id::T09, 1, 0, solo, Rarity::Uncommon, false, CardKind::Attack);
  verify(Id::T09, 1, 1, {Player(b)}, Rarity::Uncommon, false, CardKind::Skill);
  verify(Id::D06, 3, 0, solo, Rarity::Rare, false, std::nullopt);
  p.canAddCard = p.hasCommonRelic = false;
  auto empty = Open(Id::T08, solo);
  Check(!empty.CanChoose(0, solo) && !empty.CanChoose(1, solo) &&
            empty.CanChoose(2, solo),
        "背囊空池时只能离开");
  Choose(empty, solo, 2);
  const auto left = Claim(empty, solo).changes[0];
  Check(!left.request && !left.changedDeck && left.cardOffers.empty(),
        "离开不应发奖");
}

/***************************************************************************
  函数名称：CheckIndividualChoices
  功    能：验证个人选择的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、Open、Check。
 ***************************************************************************/
void CheckIndividualChoices() {
  Party duo{Player(a), Player(b)};
  duo[0].hasCommonRelic = true;
  duo[0].gold = 65;
  duo[1].gold = 110;
  auto run = Open(Id::T24, duo);
  Check(!run.CanChoose(0, duo) && run.CanChoose(a, 0, duo) &&
            !run.CanChoose(b, 0, duo) && !run.Choose(PlayerId{3}, 0, duo) &&
            run.Choose(b, 1, duo) && !run.Settle(duo) &&
            run.Choose(a, 0, duo) && !run.Current()->choice &&
            !run.BeginBattle(first),
        "交易的资格、席位、确认或开战限制错误");
  auto stale = duo;
  stale[1].gold = 109;
  auto retry = run;
  Check(!retry.Settle(stale) && !retry.Receipt(question) &&
            !retry.Rooms().Visited(question)->outcome &&
            retry.Choose(b, 2, stale),
        "重新检查失败后无法修改个人交易");
  const auto one = Claim(retry, stale);
  Check(!one.option && one.changes[0].goldDelta == -65 &&
            one.changes[0].option == 0 &&
            one.changes[0].request == EventRequest::CommonRelic &&
            one.changes[1].option == 2 && !one.changes[1].request &&
            !one.changes[1].goldDelta,
        "个人离开不能代替另一人付钱");
  const auto two = Claim(run, duo);
  Check(two.changes[0].goldDelta == -65 && two.changes[1].goldDelta == -110 &&
            two.changes[1].request == EventRequest::UncommonRelic &&
            run.Rooms().QuestionBattleChance() == 30 &&
            run.Receipt(question)->changes[1].option == 1,
        "双人购买不得抽签或重复更新战斗率");
  auto leave = Open(Id::T24, duo);
  Choose(leave, duo, 2);
  const auto skipped = Claim(leave, duo);
  for (const auto& c : skipped.changes)
    Check(c.option == 2 && !c.request && !c.goldDelta && !c.hpDelta &&
              !c.changedDeck,
          "都离开交易应保留所有资源");
  auto pact = Open(Id::T26, duo);
  Choose(pact, duo, 0);
  auto empty = duo;
  empty[0].hasUncommonRelic = false;
  Check(!pact.Settle(empty) && !pact.Rooms().Visited(question)->outcome,
        "血契空池仍然扣费");
  const auto result = Claim(pact, duo);
  for (const auto& c : result.changes)
    Check(c.maxHpDelta == -6 && !c.hpDelta &&
              c.request == EventRequest::UncommonRelic,
          "血契不应在低于新上限时额外扣血");
}

/***************************************************************************
  函数名称：CheckTogetherAndCards
  功    能：验证一起与卡牌的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、Open、Check。
 ***************************************************************************/
void CheckTogetherAndCards() {
  Party duo{Player(a), Player(b)};
  duo[0].hp = duo[1].hp = 16;
  auto run = Open(Id::T15, duo);
  Check(run.Choose(a, 0, duo) && run.Choose(b, 1, duo) &&
            !run.Current()->choice && !run.Settle(duo) &&
            !run.Enter(exitNode, duo),
        "共同选项分歧时不应推进");
  auto clear = run;
  Check(clear.Choose(b, 0, duo), "共同选择无法改票");
  for (const auto& c : Claim(clear, duo).changes)
    Check(c.hpDelta == -6 && c.request == EventRequest::NextBattle,
          "清路效果错误");
  Check(run.Choose(a, 1, duo) && !run.Settle(duo, {{a, {0}}}),
        "抢救物资不能缺少队友目标");
  auto low = duo;
  low[1].hp = 15;
  const EventTargets targets{{a, {0}}, {b, {5}}};
  Check(!run.Settle(low, targets), "未按最低生命重验强制战损");
  const auto rescue = Claim(run, duo, targets);
  for (const auto& c : rescue.changes)
    Check(c.hpDelta == -10 && c.changedDeck &&
              c.changedDeck->at(targets.at(c.player)[0]).upgraded,
          "升级未使用各自的牌组目标");
  Check(run.Rooms().Visited(question)->outcome == QuestionOutcome::ForcedLoss &&
            run.Rooms().QuestionBattleChance() == 20,
        "强制战损被归为一般事件");

  auto offer = Open(Id::T07, duo);
  Choose(offer, duo, 1);
  auto clean = offer;
  // 第一人抽牌后第二人目标非法，整次结算（含随机数）必须回滚。
  Check(!offer.Settle(duo, {{b, {0}}}), "无目标选项接受了牌组下标");
  const auto result = Claim(offer, duo), reference = Claim(clean, duo);
  for (std::size_t i = 0; i < duo.size(); ++i) {
    const auto& groups = result.changes[i].cardOffers;
    Check(groups.size() == 2, "书摊未生成两组独立选牌");
    for (std::size_t j = 0; j < groups.size(); ++j) {
      std::set<CardDefinitionId> ids;
      const auto& expected = reference.changes[i].cardOffers.at(j);
      Check(groups[j].size() == 3, "书摊每组应有三张牌");
      for (std::size_t k = 0; k < groups[j].size(); ++k) {
        const auto& card = groups[j][k];
        const auto* info = FindCardInfo(card.definition);
        Check(info && info->pool == duo[i].character &&
                  info->rarity == Rarity::Common && !card.upgraded &&
                  card.definition == expected.at(k).definition &&
                  ids.insert(card.definition).second,
              "选牌串角色、重复或失败耗随机数");
      }
    }
  }
}

/***************************************************************************
  函数名称：CheckDeckOffersAndLimits
  功    能：验证牌组候选奖励与限制的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、Open、Check。
 ***************************************************************************/
void CheckDeckOffersAndLimits() {
  Party solo{Player(a)};
  auto& p = solo.front();
  auto merchant = Open(Id::T21, solo);
  Check(!merchant.CanChoose(0, solo) && merchant.CanChoose(1, solo),
        "45 金币只能购买超级痛击");
  auto purchase = merchant;
  Choose(purchase, solo, 1);
  const auto card = Claim(purchase, solo).changes.front();
  Check(
      card.goldDelta == -25 && card.changedDeck &&
          card.changedDeck->size() == p.deck.size() + 1 &&
          card.changedDeck->back().definition == CardId(CardPool::Event, 21) &&
          !card.changedDeck->back().upgraded,
      "超级痛击价格或初始阶错误");
  p.gold = 50;
  auto expensive = merchant;
  Choose(expensive, solo, 0);
  auto full = solo;
  full[0].canAddCard = false;
  Check(!expensive.Settle(full) && !expensive.Receipt(question),
        "确认前满牌组不能扣费或发牌");
  const auto wave = Claim(expensive, solo).changes.front();
  Check(wave.goldDelta == -50 &&
            wave.changedDeck->back().definition == CardId(CardPool::Event, 11),
        "超级铁斩波购买失败");
  p.gold = 45;
  Choose(merchant, solo, 2);
  const auto left = Claim(merchant, solo).changes.front();
  Check(!left.changedDeck && !left.goldDelta, "离开卡牌商人不应扣费或发牌");

  auto repair = Open(Id::D08, solo, 3);
  Choose(repair, solo, 0);
  const auto changed = Claim(repair, solo, {{a, {0}}}).changes.front();
  const auto replacement = changed.changedDeck.value().front();
  Check(changed.hpDelta == -12 &&
            replacement.definition != p.deck[0].definition &&
            replacement.upgraded &&
            FindCardInfo(replacement.definition)->CanPlayForm(true),
        "修复应变化一张角色牌，且只发已实现的升级形态");

  auto tools = Open(Id::Y06, solo);
  Choose(tools, solo, 0);
  const auto cards = Claim(tools, solo).changes.front().cardOffers.at(0);
  Check(cards.size() == 3, "攻击牌奖励应为三选一");
  for (const auto card : cards) {
    const auto* info = FindCardInfo(card.definition);
    Check(card.upgraded && info && info->kind == CardKind::Attack &&
              info->rarity == Rarity::Common && info->pool == p.character &&
              info->CanPlayForm(true),
          "风镐零件混入不合格的候选");
  }
  Check(tools.Receipt(question)->changes.front().cardOffers[0][0].definition ==
            cards[0].definition,
        "重开卡牌奖励应使用相同的回执");

  p.canAddCard = false;
  p.canGainGold = false;
  auto invoice = Open(Id::T03, solo);
  Check(!invoice.CanChoose(0, solo) && !invoice.CanChoose(1, solo) &&
            invoice.CanChoose(2, solo),
        "无法收取的收益不应成为可选项");
  auto blocked = Before(1, 0, solo, Except(Id::T07));
  for (int seed = 0; seed < 32; ++seed) {
    blocked = Before(1, seed, solo, Except(Id::T07));
    if (!blocked.Enter(question, solo)) break;
  }
  Check(!blocked.Rooms().Visited(question) && !blocked.Seen().count(Id::T07),
        "所有分支都无法领取时不能消耗正文或困在该节点");
}

/***************************************************************************
  函数名称：CheckPursuit
  功    能：验证追击的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、Open、Choose。
 ***************************************************************************/
void CheckPursuit() {
  Party solo{Player(a)};
  auto run = Open(Id::T22, solo);
  auto avoid = run;
  Choose(avoid, solo, 1);
  Check(!avoid.BeginBattle(first) &&
            Claim(avoid, solo).changes[0].request == EventRequest::NextBattle &&
            avoid.Rooms().Visited(question)->outcome ==
                QuestionOutcome::Avoided &&
            !avoid.Rooms().NormalBattles(),
        "撕下存根不应开战");
  Choose(run, solo, 0);
  Check(!run.Settle(solo), "普通战斗未开战即可领奖");
  const auto fight = run.BeginBattle(first).value();
  Check(
      fight.normal && fight.normal->pool == EncounterPool::Weak &&
          fight.monsters.empty() &&
          run.Enter(question, solo)->outcome == QuestionOutcome::NormalBattle &&
          !run.Enter(exitNode, solo) && run.RetryBattle(first) &&
          !run.BeginBattle(first),
      "追捕遭遇或重试门禁错误");
  const auto retry = run.BeginBattle(second).value();
  Check(retry.normal && retry.normal->group == fight.normal->group &&
            retry.normal->pool == fight.normal->pool &&
            run.Rooms().NormalBattles() == 1,
        "重试重复抽取普通组");
  auto late = run;
  Check(run.EndBattle(second, BattleOutcome::Victory, 3) &&
            !run.Enter(exitNode, solo) &&
            late.EndBattle(second, BattleOutcome::Victory, 4),
        "追捕胜利或领奖门禁错误");
  auto skip = run;
  Check(!Claim(skip, solo).changes[0].changedDeck, "限时升级不能放弃");
  const auto rewardIndex = solo[0].deck.size();
  solo[0].deck.push_back({CardId(CardPool::Ironclad, 106)});
  const EventTargets target{{a, {rewardIndex}}};
  const auto upgraded = Claim(run, solo, target).changes[0];
  Check(upgraded.changedDeck &&
            upgraded.changedDeck->at(rewardIndex).upgraded &&
            !late.Settle(solo, target) &&
            !Claim(late, solo).changes[0].changedDeck,
        "追捕未读取战利品牌组或第三回合截止错误");
}

/***************************************************************************
  函数名称：StartSpecified
  功    能：开始指定。
  输入参数：run：所属的事件与房间进度；key：查找条目使用的键；cancelled：战斗场次参数；active：活跃。
  返 回 值：无。
  说    明：处理过程中调用 FindMonsterEncounter、run.BeginBattle、Check。
 ***************************************************************************/
void StartSpecified(EventRun& run, EncounterGroup key, BattleId cancelled,
                    BattleId active) {
  const auto* expected = FindMonsterEncounter(key);
  const auto fight = run.BeginBattle(cancelled);
  Check(expected && fight && !fight->normal && !fight->monsters.empty() &&
            fight->monsters == expected->lineup,
        "指定战斗未按目标怪物组顺序开战");
  std::string names;
  std::string previewNames;
  for (const auto code : fight->monsters) {
    const auto* monster = FindMonster(code);
    Check(monster != nullptr, "指定阵容出现未知怪物");
    if (!names.empty()) {
      names += "＋";
      previewNames += "和";
    }
    names += monster->name;
    previewNames += monster->name;
  }
  Check(names == expected->name, "指定战斗的实际出场顺序与阵容名称不符");
  const auto* event = run.Current();
  if (event->id != Id::T23) {
    const auto preview = FindEvent(event->id)->options[0];
    Check(preview.find(previewNames) != std::string_view::npos &&
              preview.find(expected->tag) == std::string_view::npos,
          "预览须按实际出场顺序显示对手，但不显示阵容编号");
  }
  Check(run.RetryBattle(cancelled) && !run.BeginBattle(cancelled),
        "取消后复用战斗编号");
  const auto retry = run.BeginBattle(active);
  const auto room = run.Rooms().Visited(question);
  Check(retry && !retry->normal && retry->monsters == fight->monsters &&
            !run.EndBattle(cancelled, BattleOutcome::Victory, 1) && room &&
            !room->encounter &&
            room->outcome == QuestionOutcome::SpecifiedBattle &&
            !run.Rooms().NormalBattles() &&
            run.Rooms().QuestionBattleChance() == 20,
        "指定战斗重试更换阵容、接受旧回报或消耗普通池");
}

/***************************************************************************
  函数名称：CheckArena
  功    能：验证竞技场的行为。
  输入参数：stage：当前章节；rematchGroup：重赛分组。
  返 回 值：无。
  说    明：处理过程中调用 Player、Open、Except。
 ***************************************************************************/
void CheckArena(int stage, int rematchGroup) {
  const Party duo{Player(a), Player(b)};
  auto run = Open(Id::T23, duo, stage, Except(Id::T23), true);
  Choose(run, duo, 0);
  StartSpecified(run, {EncounterPool::Weak, stage, 1}, BattleId{13}, first);
  Check(run.EndBattle(first, BattleOutcome::Victory, 2) &&
            run.Current()->phase == EventPhase::Rematch &&
            run.Current()->votes.empty() && !run.Settle(duo) &&
            !run.Enter(exitNode, duo) && !run.BeginBattle(second),
        "擂台首胜应等待第二次共同决定");
  auto stop = run;
  Choose(stop, duo, 0);
  Check(!stop.BeginBattle(second), "收手仍可加赛");
  for (const auto& c : Claim(stop, duo).changes)
    Check(c.goldDelta == 45 && !c.request, "收手应只发首胜奖金");
  auto depleted = duo;
  depleted[1].hasUncommonRelic = false;
  Check(!run.CanChoose(1, depleted) && run.CanChoose(0, depleted) &&
            run.Choose(a, 1, duo) && run.Choose(b, 0, duo) &&
            run.Current()->phase == EventPhase::Rematch &&
            run.Choose(b, 1, duo) && run.Current()->rematch &&
            !run.BeginBattle(first),
        "加赛候选、分歧或战斗编号校验错误");
  StartSpecified(run, {EncounterPool::Strong, stage, rematchGroup},
                 BattleId{14}, second);
  auto saved = run;
  Check(saved.Enter(question, duo) && !saved.BeginBattle(BattleId{15}) &&
            saved.EndBattle(second, BattleOutcome::Victory, 4) &&
            !saved.Rooms().NormalBattles(),
        "加赛阵容、快照恢复或普通计数错误");
  for (const auto& c : Claim(saved, duo).changes)
    Check(!c.goldDelta && c.request == EventRequest::UncommonRelic,
          "连胜不应同时发首胜奖金");
  Check(run.EndBattle(second, BattleOutcome::Defeat, 1) && !run.Settle(duo),
        "加赛失败仍可收钱");
}

/***************************************************************************
  函数名称：CheckSpecified
  功    能：验证指定的行为。
  输入参数：id：待定位的编号；stage：当前章节；relic：遗物。
  返 回 值：无。
  说    明：处理过程中调用 Player、Open、Except。
 ***************************************************************************/
void CheckSpecified(Id id, int stage, RelicDefinitionId relic) {
  const Party duo{Player(a), Player(b)};
  auto playable = Open(id, duo, stage, Except(id), true);
  Check(playable.CanChoose(0, duo) && playable.CanChoose(1, duo),
        "正式冒险应开放已实装的接战和避战");
  Choose(playable, duo, 1);
  Check(!playable.BeginBattle(first) &&
            !Claim(playable, duo).changes[0].eventRelic &&
            playable.Rooms().Visited(question)->outcome ==
                QuestionOutcome::Avoided,
        "避战分支错误开战或发奖");

  auto run = Open(id, duo, stage, Except(id), true);
  Choose(run, duo, 0);
  StartSpecified(run, {EncounterPool::Weak, stage, 3}, first, second);
  Check(!run.BeginBattle(BattleId{13}) &&
            !run.EndBattle(second, BattleOutcome::Victory, 0) &&
            !run.EndBattle(second, static_cast<BattleOutcome>(99), 1) &&
            !run.RetryBattle(first) && run.Current()->battle == second &&
            !run.Settle(duo),
        "指定战斗接受非法回报或提前结算");
  auto lost = run;
  Check(lost.EndBattle(second, BattleOutcome::Defeat, 1) &&
            lost.Current()->phase == EventPhase::Defeat &&
            !lost.RetryBattle(second) && !lost.Settle(duo) &&
            !lost.Enter(exitNode, duo),
        "战败仍能领取或前进");
  Check(run.EndBattle(second, BattleOutcome::Victory, 2) &&
            !run.EndBattle(second, BattleOutcome::Victory, 2),
        "指定战斗胜利回报应只接受一次");
  for (const auto& c : Claim(run, duo).changes)
    Check(c.eventRelic == relic && !c.request && !c.goldDelta,
          "指定战斗未逐人发放专属遗物");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行事件相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckVotesAndTravel();
    CheckPaymentAndSalvage();
    CheckPermanentRewards();
    CheckIndividualChoices();
    CheckTogetherAndCards();
    CheckDeckOffersAndLimits();
    CheckPursuit();
    CheckArena(1, 1);
    CheckArena(2, 4);
    CheckArena(3, 1);
    CheckSpecified(Id::Y02, 1, RelicDefinitionId{4002});
    CheckSpecified(Id::Z02, 2, RelicDefinitionId{4005});
    CheckSpecified(Id::D02, 3, RelicDefinitionId{4008});
    std::cout << "[PASS] 事件流程、双人选择、牌组目标、战斗重试与奖励结算\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
