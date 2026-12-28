/***************************************************************************
  文件名称：EventBenefitTests.cpp
  功    能：验证事件收益相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 BattleContent、Dragon、EventBenefits 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Content/BattleContent.h"
#include "Content/Dragon.h"
#include "Content/Events/EventBenefits.h"
#include "Content/Monsters.h"
#include "Content/Relics/RelicCatalog.h"
#include "Content/Relics/RelicRegistry.h"
#include "Battle/Systems/DrawSystem.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/PlayerState.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 EventId，用于测试中的编号。
 ***************************************************************************/
using Id = EventId;
constexpr PlayerId kFirst{11}, kSecond{22};
constexpr std::uint64_t kSeed = 42;
constexpr auto kStrike = CardId(CardPool::Ironclad, 1);
constexpr auto kDefend = CardId(CardPool::Ironclad, 2);
constexpr auto kAutoplay = CardId(CardPool::Ironclad, 116);
constexpr auto kHeavySkill = CardId(CardPool::Ironclad, 115);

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
  函数名称：Benefit
  功    能：获取收益信息。
  输入参数：event：当前事件；option：选项下标；dragon：是否为巨龙战，默认为 false。
  返 回 值：遗物定义编号。
  说    明：处理过程中调用 EventBenefitRelic、Check。
 ***************************************************************************/
RelicDefinitionId Benefit(Id event, std::size_t option, bool dragon = false) {
  const auto id = EventBenefitRelic(event, option, dragon);
  Check(id.has_value(), "缺少可执行的事件收益");
  return *id;
}

/***************************************************************************
  函数名称：Warrior
  功    能：获取战士信息。
  输入参数：player：玩家身份；relics：遗物，默认为 {}。
  返 回 值：玩家入场配置。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
PlayerSetup Warrior(PlayerId player,
                    std::vector<RelicDefinitionId> relics = {}) {
  return {player,
          kIroncladCharacter,
          70,
          80,
          std::vector<DeckEntry>(20, {kStrike}),
          std::move(relics)};
}

// 用真实开场洗牌的逆置换布置牌序，不修改开战后的状态。
/***************************************************************************
  函数名称：OrderedWarrior
  功    能：取得有序战士。
  输入参数：player：玩家身份；topFirst：堆顶首个；relics：遗物，默认为 {}。
  返 回 值：玩家入场配置。
  说    明：处理过程中调用 DrawSystem::SeedShuffleRandom、DrawSystem::ShuffleInitialDeck、setup.permanentDeck.resize。
 ***************************************************************************/
PlayerSetup OrderedWarrior(PlayerId player, std::vector<DeckEntry> topFirst,
                           std::vector<RelicDefinitionId> relics = {}) {
  PlayerSetup setup{player, kIroncladCharacter, 70, 80, {}, std::move(relics)};
  PlayerState probe;
  for (std::size_t i = 0; i < topFirst.size(); ++i)
    probe.piles.draw.push_back(static_cast<CardInstanceId>(i));
  DrawSystem::SeedShuffleRandom(probe, kSeed, player == kFirst ? 0 : 1);
  DrawSystem::ShuffleInitialDeck(probe);
  setup.permanentDeck.resize(topFirst.size());
  auto top = probe.piles.draw.rbegin();
  for (const auto& entry : topFirst)
    setup.permanentDeck[static_cast<std::size_t>(*top++)] = entry;
  return setup;
}

/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的核心、状态、事件。
  说    明：通过 Submit、Next、Expect 提供相关操作。
 ***************************************************************************/
struct Fight {
  BattleSystem core{BattleContent()};
  BattleSnapshot state{};
  std::vector<BattleEvent> events;
  std::map<PlayerId, ClientSequence> sequences;

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收玩家、敌人。
    输入参数：players：参与本局的玩家列表；enemies：敌人，默认为 {}。
    返 回 值：无。
    说    明：处理过程中调用 BossLineup、core.start、Check。
   ***************************************************************************/
  explicit Fight(std::vector<PlayerSetup> players, EnemyLineup enemies = {}) {
    if (enemies.empty())
      enemies = BossLineup(StageBoss::Taotie, players.size());
    const auto start = core.start(
        {BattleId{1}, kSeed, std::move(players), std::move(enemies)});
    Check(!start.error && !start.update.stopped && start.update.frame,
          "事件遗物装配或开战失败");
    state = start.update.frame->snapshot;
    events = start.update.frame->events;
    Check(state.stamp.round == 1 && state.phase == BattlePhase::PlayerAction,
          "开战未进入首轮行动");
  }

  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：player：玩家身份；command：待提交的战斗操作；expected：预期结果，
              默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Submit(PlayerId player, BattleCommand command,
              CommandState expected = CommandState::Resolved) {
    const auto seq = ++sequences[player];
    const auto update = core.submit(
        player, {state.stamp, player, CommandId{seq}, seq, std::move(command)});
    if (update.stopped || update.results.empty() ||
        update.results.front().state != expected) {
      throw std::runtime_error(
          "战斗命令结果与预期不符：轮 " + std::to_string(state.stamp.round) +
          "，序号 " + std::to_string(seq) + "，回执 " +
          std::to_string(update.results.empty()
                             ? -1
                             : static_cast<int>(update.results.front().error)));
    }
    if (!update.frame) {
      Check(expected == CommandState::Rejected, "已结算命令缺少战斗帧");
      events.clear();
      return;
    }
    state = update.frame->snapshot;
    events = update.frame->events;
  }

  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Submit、Check。
   ***************************************************************************/
  void Next() {
    const auto round = state.stamp.round;
    Submit(kFirst, EndTurnCommand{});
    if (state.players.size() == 2) Submit(kSecond, EndTurnCommand{});
    Check(state.stamp.round == round + 1, "回合推进错误");
  }

  /***************************************************************************
    函数名称：Expect
    功    能：预期。
    输入参数：move：移动。
    返 回 值：无。
    说    明：处理过程中调用 Check。
   ***************************************************************************/
  void Expect(DragonMove move) const {
    const auto& intent = state.enemies.front().intent;
    Check(intent && intent->moveId == static_cast<unsigned>(move),
          "巨龙未预告预期招式");
  }

  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：seat：当前席位；definition：卡牌定义编号；targeted：是否标志参数，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 Check、Submit。
   ***************************************************************************/
  void Play(std::size_t seat, CardDefinitionId definition,
            bool targeted = false) {
    const auto& p = state.players.at(seat);
    const auto card =
        std::find_if(p.hand.begin(), p.hand.end(),
                     [=](const auto& c) { return c.definition == definition; });
    Check(card != p.hand.end(), "手牌中没有待测试的卡牌");
    Submit(
        p.player,
        PlayCardCommand{
            card->id, targeted ? std::vector{state.enemies.front().combatant.id}
                               : std::vector<EntityId>{}});
  }

  /***************************************************************************
    函数名称：Payments
    功    能：获取支付信息。
    输入参数：player：玩家身份；definition：卡牌定义编号。
    返 回 值：数值列表。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  std::vector<int> Payments(PlayerId player,
                            CardDefinitionId definition) const {
    std::vector<int> result;
    for (const auto& event : events) {
      if (const auto* play = std::get_if<CardPlayedEvent>(&event.data);
          play && play->player == player && play->card.definition == definition)
        result.push_back(play->card.energyCost);
    }
    return result;
  }

  /***************************************************************************
    函数名称：DrawTrace
    功    能：计算文本列表中的抽牌跟踪。
    输入参数：player：玩家身份。
    返 回 值：文本列表。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  std::vector<char> DrawTrace(PlayerId player) const {
    std::vector<char> trace;
    for (const auto& event : events) {
      if (const auto* draw = std::get_if<CardDrawnEvent>(&event.data);
          draw && draw->player == player)
        trace.push_back('d');
      if (const auto* shuffle = std::get_if<PileReshuffledEvent>(&event.data);
          shuffle && shuffle->player == player)
        trace.push_back('s');
    }
    return trace;
  }

  /***************************************************************************
    函数名称：Damage
    功    能：获取伤害信息。
    输入参数：seat：当前席位；kind：本次操作的类别。
    返 回 值：伤害已应用事件列表。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  std::vector<DamageAppliedEvent> Damage(std::size_t seat,
                                         DamageKind kind) const {
    std::vector<DamageAppliedEvent> hits;
    for (const auto& event : events) {
      if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
          hit && hit->target == state.players.at(seat).combatant.id &&
          hit->kind == kind)
        hits.push_back(*hit);
    }
    return hits;
  }
};

/***************************************************************************
  函数名称：Stacks
  功    能：查询指定状态的层数。
  输入参数：who：参战实体视图参数；type：状态类型编号。
  返 回 值：该状态的层数。
  说    明：供事件收益相关用例使用。
 ***************************************************************************/
int Stacks(const CombatantView& who, StatusTypeId type) {
  for (const auto& status : who.statuses) {
    if (status.type == type) return status.stacks;
  }
  return 0;
}

/***************************************************************************
  函数名称：ScopeAndUnsupported
  功    能：范围与不支持。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 EventCatalog、EventBenefitRelic、Check。
 ***************************************************************************/
void ScopeAndUnsupported() {
  std::set<RelicDefinitionId> ids;
  for (const auto& event : EventCatalog()) {
    for (std::size_t option = 0; option < event.options.size(); ++option) {
      const auto normal = EventBenefitRelic(event.id, option, false);
      const auto dragon = EventBenefitRelic(event.id, option, true);
      Check(event.id >= Id::F01 ? !normal && dragon.has_value()
                                : normal == dragon,
            "巨龙两个分支应全部开放且仅限巨龙，其他收益仍适用普通下场战斗");
      if (!dragon) continue;
      const auto* item = FindEventBenefit(*dragon);
      const auto effect =
          event.id == Id::F01 && option == 1   ? DragonRelicEffect::G2Shield
          : event.id == Id::F02 && option == 1 ? DragonRelicEffect::Seal
          : event.id == Id::F03 && option == 0 ? DragonRelicEffect::W1Shield
          : event.id == Id::F03 && option == 1 ? DragonRelicEffect::EndHandGuard
                                               : DragonRelicEffect::None;
      Check(ids.insert(*dragon).second && item && item->id == *dragon &&
                item->dragonEffect == effect &&
                item->hooks.empty() == (effect != DragonRelicEffect::None) &&
                BattleContent().findRelic(*dragon) == item &&
                !LookupRelic(*dragon),
            "合成遗物编号冲突、触发方式错误或进入了普通目录");
    }
    Check(!EventBenefitRelic(event.id, event.options.size(), true),
          "越界选项发放了收益");
  }
  Check(ids.size() == 27 && !FindEventBenefit(CommonRelic(1)) &&
            !FindEventBenefit(RelicDefinitionId{4001}) &&
            !FindEventBenefitRule(ContentRuleId{5001}) &&
            !FindEventBenefitRule(ContentRuleId{}),
        "合成遗物或规则覆盖了既有编号");
  Check(!EventBenefitRelic(Id::T12, 1, true), "胜利后治疗应只在外层结算");
}

/***************************************************************************
  函数名称：PlayableEventChoices
  功    能：可执行事件选择。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StarterDeck、EventCatalog、Check。
 ***************************************************************************/
void PlayableEventChoices() {
  const std::vector<EventPlayer> party{{kFirst, 70, 80, 99, CardPool::Ironclad,
                                        StarterDeck(CardPool::Ironclad)}};
  for (const auto& [target, stage] :
       {std::pair{Id::T11, 1}, std::pair{Id::Y07, 1}, std::pair{Id::Z07, 2},
        std::pair{Id::D06, 3}}) {
    std::set<Id> seen;
    for (const auto& event : EventCatalog())
      if (event.id != target) seen.insert(event.id);
    StageMap map;
    map.stage = stage;
    map.nodes = {{1, 1, RoomType::Shop, {1}}, {1, 2, RoomType::Event, {}}};
    bool found = false;
    for (std::uint64_t seed = 0; seed < 32 && !found; ++seed) {
      EventRun run(map, seed, seen, true);
      Check(run.Enter(0, party).has_value(), "事件测试路线未开始");
      const auto room = run.Enter(1, party);
      if (!room || room->type != RoomType::Event) continue;
      Check(run.Current() && run.Current()->id == target &&
                run.Choose(kFirst, 1, party),
            "正式模式未解锁本次新增的下战选项");
      const auto result = run.Settle(party);
      Check(result && result->changes.size() == 1 &&
                result->changes.front().option == 1 &&
                result->changes.front().request == EventRequest::NextBattle &&
                !run.Settle(party),
            "新选项应且只应结算一次下战收益");
      found = true;
    }
    Check(found, "未进入待测事件");
  }
}

/***************************************************************************
  函数名称：OpeningBlock
  功    能：开场格挡。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Benefit、Check。
 ***************************************************************************/
void OpeningBlock() {
  /***************************************************************************
    类型名称：Case
    功    能：保存用例相关的事件、选项、数值。
    说    明：包含 event、option、amount 字段。
   ***************************************************************************/
  struct Case {
    Id event;
    std::size_t option;
    int amount;
  };
  for (const auto test :
       {Case{Id::T04, 2, 8}, Case{Id::T05, 2, 10}, Case{Id::T22, 1, 6},
        Case{Id::Y05, 1, 5}, Case{Id::D02, 1, 8}}) {
    Fight fight({Warrior(kFirst),
                 Warrior(kSecond, {Benefit(test.event, test.option)})});
    const auto& seats = fight.state.players;
    Check(seats[0].combatant.block == 0 &&
              seats[1].combatant.block == test.amount,
          "首轮清盾后应仅给持有者对应格挡");
    fight.Next();
    Check(seats[0].combatant.hp == 60 &&
              seats[1].combatant.hp == 60 + std::min(10, test.amount) &&
              seats[1].combatant.block == 0,
          "首轮格挡未实际抵伤或次轮重复发放");
  }
  // 同值、不同来源不能互相覆盖，也不能干扰已有的第二、三轮补给。
  Fight stacked({Warrior(kFirst, {Benefit(Id::T04, 2), Benefit(Id::D02, 1),
                                  UncommonRelic(2), RareRelic(13)})});
  for (const int expected : {16, 14, 18, 0}) {
    Check(stacked.state.players[0].combatant.block == expected,
          "格挡叠加或后续轮次有误");
    if (expected) stacked.Next();
  }
}

/***************************************************************************
  函数名称：EnergyAndDraw
  功    能：能量与抽牌。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Benefit、Check。
 ***************************************************************************/
void EnergyAndDraw() {
  Fight fight({Warrior(kFirst, {Benefit(Id::Y04, 0), Benefit(Id::Z01, 1),
                                Benefit(Id::T20, 1)}),
               Warrior(kSecond, {Benefit(Id::Z07, 0)})});
  const auto& seats = fight.state.players;
  Check(seats[0].energy == 5 && seats[1].energy == 3 &&
            seats[0].hand.size() == 7 && seats[1].hand.size() == 8 &&
            seats[0].piles.draw == 13 && seats[1].piles.draw == 12,
        "首轮回能、额外抽牌或席位隔离错误");
  fight.Next();
  Check(seats[0].energy == 4 && seats[1].energy == 3 &&
            seats[0].hand.size() == 5 && seats[1].hand.size() == 5,
        "第二轮只应保留 Z01 的 1 点回能");
  fight.Next();
  Check(seats[0].energy == 3 && seats[1].energy == 3, "第三轮 Z01 应失效");

  Fight dragon(
      {Warrior(kFirst, {Benefit(Id::F01, 0, true), Benefit(Id::T20, 1, true),
                        Benefit(Id::Z07, 0, true), CommonRelic(2)})},
      {DragonDefinition(1)->id});
  Check(dragon.state.players[0].energy == 5 &&
            dragon.state.players[0].hand.size() == 10 &&
            dragon.state.players[0].piles.draw == 10,
        "F01 首轮回能或叠加抽牌上限错误");
  dragon.Next();
  Check(dragon.state.players[0].energy == 3 &&
            dragon.state.players[0].hand.size() == 5,
        "首轮收益改变了后续轮次的基础资源");
}

/***************************************************************************
  函数名称：FirstActualReshuffle
  功    能：首个实际重洗。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Benefit、first.permanentDeck.resize。
 ***************************************************************************/
void FirstActualReshuffle() {
  auto first = Warrior(kFirst, {Benefit(Id::T11, 1)});
  auto second = Warrior(kSecond);
  first.permanentDeck.resize(8);
  second.permanentDeck.resize(8);
  Fight refill({first, second});
  Check(refill.DrawTrace(kFirst) == std::vector<char>(5, 'd') &&
            refill.state.players[0].hand.size() == 5,
        "初始洗牌不应触发 T11");
  refill.Next();
  Check(refill.DrawTrace(kFirst) ==
                std::vector<char>({'d', 'd', 'd', 's', 'd', 'd', 'd', 'd'}) &&
            refill.DrawTrace(kSecond) ==
                std::vector<char>({'d', 'd', 'd', 's', 'd', 'd'}) &&
            refill.state.players[0].hand.size() == 7 &&
            refill.state.players[1].hand.size() == 5,
        "实际洗回后应只给持有者额外抽两张，继续原正常抽牌请求");
  refill.Next();
  const auto next = refill.DrawTrace(kFirst);
  Check(std::count(next.begin(), next.end(), 's') == 1 &&
            std::count(next.begin(), next.end(), 'd') == 5,
        "第二次实际洗牌不能再次兑现 T11");

  constexpr auto breath = CardId(CardPool::Colorless, 21);
  std::vector<DeckEntry> deck{
      {breath}, {breath}, {kStrike}, {kStrike}, {kDefend}};
  deck.resize(15, {kStrike});
  Fight active({OrderedWarrior(kFirst, deck, {Benefit(Id::T11, 1)})});
  active.Play(0, breath);
  Check(active.DrawTrace(kFirst) == std::vector<char>{'d'},
        "空弃牌堆不能消耗 T11");
  active.Play(0, kStrike, true);
  active.Play(0, kStrike, true);
  active.Play(0, breath);
  Check(active.DrawTrace(kFirst) == std::vector<char>({'s', 'd', 'd', 'd'}),
        "主动实际洗回同样应触发 T11 的两张额外抽牌");

  // 灵光一现只退还它自己所抽的 2 费技能和 0 费攻击，洗牌前那张不能被额外抽牌覆盖。
  constexpr auto flash = CardId(CardPool::Ronin, 306);
  constexpr auto swift = CardId(CardPool::Colorless, 27);
  Fight crossed({OrderedWarrior(
      kFirst, {{flash}, {swift}, {swift}, {swift}, {kStrike}, {kHeavySkill}},
      {Benefit(Id::T11, 1)})});
  for (int i = 0; i < 3; ++i) crossed.Play(0, swift, true);
  crossed.Play(0, flash);
  Check(crossed.DrawTrace(kFirst) ==
                std::vector<char>({'d', 's', 'd', 'd', 'd'}) &&
            crossed.state.players[0].energy == 3,
        "T11 不得覆盖原抽牌动作在洗牌前已记录的卡面");
}

/***************************************************************************
  函数名称：FirstRoundSkillFetch
  功    能：首个轮次技能读取。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 OrderedWarrior、Benefit、Warrior。
 ***************************************************************************/
void FirstRoundSkillFetch() {
  std::vector<DeckEntry> deck(20, {kStrike});
  deck[11] = deck[17] = {kDefend, true};
  Fight normal(
      {OrderedWarrior(kFirst, deck, {Benefit(Id::Y07, 1)}), Warrior(kSecond)});
  const auto check_fetch = [](const Fight& fight, CardZone destination,
                              int draws) {
    const auto trace = fight.DrawTrace(kFirst);
    const CardMovedEvent* fetched = nullptr;
    int drawn = 0;
    for (const auto& event : fight.events) {
      if (const auto* draw = std::get_if<CardDrawnEvent>(&event.data);
          draw && draw->player == kFirst)
        ++drawn;
      if (const auto* moved = std::get_if<CardMovedEvent>(&event.data);
          moved && moved->player == kFirst && moved->from == CardZone::Draw &&
          moved->to == destination) {
        Check(!fetched && drawn == draws, "Y07 必须只在常规补牌结束后检索一次");
        fetched = moved;
      }
    }
    Check(fetched && fetched->card.definition == kDefend &&
              fetched->card.upgraded && !fight.state.pendingChoice &&
              trace == std::vector<char>(draws, 'd'),
          "Y07 应检索原技能实例和形态，不计实抽也不挂起选牌");
    const auto pile = fight.core.pileCards(kFirst, destination);
    Check(std::any_of(
              pile.begin(), pile.end(),
              [&](const auto& card) { return card.id == fetched->card.id; }),
          "检索后未移动原技能牌实例");
  };
  check_fetch(normal, CardZone::Hand, 5);
  Check(normal.state.players[0].hand.size() == 6 &&
            normal.state.players[0].piles.draw == 14 &&
            normal.state.players[1].hand.size() == 5,
        "Y07 检索数量或席位归属错误");
  normal.Next();
  Check(normal.state.players[0].hand.size() == 5, "Y07 次轮不能再次检索");

  // 前十张全是攻击，较早登记的两个补牌后收益可将手牌占满。
  Fight full({OrderedWarrior(
      kFirst, deck,
      {Benefit(Id::T20, 1), Benefit(Id::Z07, 0), Benefit(Id::Y07, 1)})});
  check_fetch(full, CardZone::Discard, 10);
  Check(full.state.players[0].hand.size() == 10 &&
            full.state.players[0].piles.discard == 1,
        "满手的检索牌应进入弃牌堆");
  Fight noSkill({Warrior(kFirst, {Benefit(Id::Y07, 1)})});
  Check(noSkill.state.players[0].hand.size() == 5 &&
            noSkill.state.players[0].piles.draw == 15,
        "抽牌堆无技能时不应取牌");
}

/***************************************************************************
  函数名称：RefundFirstPaidFixedCard
  功    能：返还首个已支付固定牌。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、deck.resize、OrderedWarrior。
 ***************************************************************************/
void RefundFirstPaidFixedCard() {
  constexpr auto cap = CardId(CardPool::Colorless, 22);
  constexpr auto whirlwind = CardId(CardPool::Ironclad, 214);
  constexpr auto blood = CardId(CardPool::Ironclad, 216);
  std::vector<DeckEntry> deck{
      {cap}, {kHeavySkill}, {whirlwind}, {kAutoplay}, {blood}};
  deck.resize(20, {kHeavySkill});
  Fight fight(
      {OrderedWarrior(kFirst, deck, {Benefit(Id::Z07, 1)}),
       OrderedWarrior(kSecond, std::vector<DeckEntry>(20, {kHeavySkill}))});
  const auto& seats = fight.state.players;
  const auto skill = std::find_if(
      seats[0].hand.begin(), seats[0].hand.end(),
      [](const auto& card) { return card.definition == kHeavySkill; });
  Check(skill != seats[0].hand.end(), "试图拒绝的固定费技能不在起手");
  fight.Submit(
      kFirst,
      PlayCardCommand{skill->id, {fight.state.enemies.front().combatant.id}},
      CommandState::Rejected);
  fight.Play(1, kHeavySkill);
  Check(fight.state.players[1].energy == 1, "Z07 不应影响其他席位");
  fight.Play(0, kAutoplay);
  Check(fight.Payments(kFirst, kHeavySkill) == std::vector{0} &&
            seats[0].energy == 2,
        "自动打出固定费牌不实付，不得触发返能");
  fight.Play(0, cap);
  fight.Play(0, kHeavySkill);
  Check(fight.Payments(kFirst, kHeavySkill) == std::vector{1} &&
            seats[0].energy == 1,
        "固定费用减到实付一费时不得返能");
  fight.Play(0, blood);
  fight.Play(0, whirlwind);
  Check(fight.Payments(kFirst, whirlwind) == std::vector{3} &&
            seats[0].energy == 0,
        "X 牌即使实付三费也不得返能");
  fight.Next();
  fight.Play(0, kHeavySkill);
  Check(fight.Payments(kFirst, kHeavySkill) == std::vector{2} &&
            seats[0].energy == 3,
        "首次符合条件的固定费用牌结算后应返两能，并能跨轮等待");
  const auto refund = std::find_if(
      fight.events.begin(), fight.events.end(), [](const auto& event) {
        const auto* energy = std::get_if<EnergyGainedEvent>(&event.data);
        return energy && energy->player == kFirst && energy->amount == 2;
      });
  Check(refund != fight.events.end() &&
            std::any_of(fight.events.begin(), refund,
                        [](const auto& event) {
                          const auto* moved =
                              std::get_if<CardMovedEvent>(&event.data);
                          return moved && moved->player == kFirst &&
                                 moved->card.definition == kHeavySkill &&
                                 moved->from == CardZone::Resolving &&
                                 moved->to == CardZone::Discard;
                        }),
        "Z07 应在原牌结算完成后再返还能量");
  fight.Play(0, kHeavySkill);
  Check(fight.Payments(kFirst, kHeavySkill) == std::vector{2} &&
            seats[0].energy == 1,
        "首次兑现后，第二张符合条件的牌不应再返能");
}

/***************************************************************************
  函数名称：ReplayFirstRoundAttack
  功    能：回放首个轮次攻击。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、deck.resize、OrderedWarrior。
 ***************************************************************************/
void ReplayFirstRoundAttack() {
  constexpr auto chain = CardId(CardPool::Ironclad, 314);
  std::vector<DeckEntry> deck{
      {chain}, {kStrike}, {kStrike}, {kDefend}, {kDefend}};
  deck.resize(20, {kStrike});
  Fight fight(
      {OrderedWarrior(kFirst, deck, {Benefit(Id::D06, 1)}), Warrior(kSecond)});
  const auto& seats = fight.state.players;
  Check(seats[0].hand[1].definition == kStrike, "试图拒绝的攻击不在起手");
  fight.Submit(kFirst, PlayCardCommand{seats[0].hand[1].id, {}},
               CommandState::Rejected);
  fight.Play(1, kStrike, true);
  Check(fight.Payments(kSecond, kStrike) == std::vector{1},
        "队友不应获得或消耗 D06");
  fight.Play(0, chain);
  Check(fight.Payments(kFirst, chain) == std::vector{1}, "技能不应被 D06 重放");
  const auto hp = fight.state.enemies.front().combatant.hp;
  fight.Play(0, kStrike, true);
  Check(fight.Payments(kFirst, kStrike) == std::vector({1, 0, 0}) &&
            seats[0].energy == 1 && seats[0].piles.discard == 2 &&
            fight.state.enemies.front().combatant.hp == hp - 18,
        "首个真实攻击须与连环拳叠加，同一实例重放且只付一次能量和归堆一次");
  fight.Play(0, kStrike, true);
  Check(fight.Payments(kFirst, kStrike) == std::vector{1},
        "后续攻击不得重复享受 D06");

  deck[0] = {kAutoplay};
  Fight automatic({OrderedWarrior(kFirst, deck, {Benefit(Id::D06, 1)})});
  automatic.Play(0, kAutoplay);
  Check(automatic.Payments(kFirst, kStrike) == std::vector({0, 0}) &&
            automatic.state.players[0].piles.exhaust == 1,
        "首个自动攻击也须实际重放，只消耗一次");
  automatic.Play(0, kStrike, true);
  Check(automatic.Payments(kFirst, kStrike) == std::vector{1},
        "自动首攻已使用 D06 资格");

  Fight expired({Warrior(kFirst, {Benefit(Id::D06, 1)})});
  expired.Next();
  expired.Play(0, kStrike, true);
  Check(expired.Payments(kFirst, kStrike) == std::vector{1},
        "首轮未攻击，D06 应在次轮失效");
}

/***************************************************************************
  函数名称：OpeningStatuses
  功    能：开场状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Benefit、DragonDefinition。
 ***************************************************************************/
void OpeningStatuses() {
  Fight fight(
      {Warrior(kFirst, {Benefit(Id::T15, 0), Benefit(Id::Z06, 1)}),
       Warrior(kSecond, {Benefit(Id::F04, 1, true), Benefit(Id::D07, 1)})},
      {DragonDefinition(2)->id});
  const auto& seats = fight.state.players;
  const auto enemy = fight.state.enemies.front().combatant;
  Check(Stacks(seats[0].combatant, kStrengthStatus) == 1 &&
            Stacks(seats[1].combatant, kStrengthStatus) == 2 &&
            Stacks(seats[0].combatant, kArtifactStatus) == 1 &&
            Stacks(seats[1].combatant, kArtifactStatus) == 2,
        "开战力量或人工制品层数错误");
  const auto hp = enemy.hp;
  fight.Submit(kSecond, PlayCardCommand{seats[1].hand.front().id, {enemy.id}});
  Check(fight.state.enemies.front().combatant.hp == hp - 8,
        "F04 刻刃未加到实际打击伤害");
  fight.Next();
  Check(Stacks(seats[0].combatant, kStrengthStatus) == 1 &&
            Stacks(seats[1].combatant, kArtifactStatus) == 2,
        "开战状态不应每轮重发");

  // S06 的毒液在双人战命中双方；互换遗物持有者，确认人工制品只保护持有者。
  const auto leech = ResolveEncounter({EncounterPool::Strong, 2, 2}, 2).value();
  Fight shield({Warrior(kFirst, {Benefit(Id::Z06, 1)}), Warrior(kSecond)},
               leech);
  Fight exposed({Warrior(kFirst), Warrior(kSecond, {Benefit(Id::Z06, 1)})},
                leech);
  shield.Next();
  exposed.Next();
  for (std::size_t seat = 0; seat < 2; ++seat) {
    const auto& guarded =
        (seat == 0 ? shield : exposed).state.players[seat].combatant;
    const auto& poisoned =
        (seat == 0 ? exposed : shield).state.players[seat].combatant;
    Check(!Stacks(guarded, kArtifactStatus) &&
              !Stacks(guarded, kPoisonStatus) && guarded.hp == 59 &&
              !Stacks(poisoned, kArtifactStatus) &&
              Stacks(poisoned, kPoisonStatus) == 2 && poisoned.hp == 56,
          "人工制品未正确消耗或保护了错误席位");
  }

  Fight group({Warrior(kFirst), Warrior(kSecond, {Benefit(Id::D05, 1)})},
              ResolveEncounter({EncounterPool::Weak, 1, 3}, 2).value());
  Check(group.state.enemies.size() == 2 &&
            group.state.players[0].combatant.statuses.empty() &&
            group.state.players[1].combatant.statuses.empty(),
        "D05 敌方群体效果影响了玩家");
  for (const auto& target : group.state.enemies) {
    Check(Stacks(target.combatant, kWeakStatus) == 1,
          "D05 应给每个敌人施加一次虚弱");
  }
}

constexpr auto kCoin = CardId(CardPool::Special, 3);
constexpr auto kMetal = CardId(CardPool::Special, 4);
constexpr auto kBurn = CardId(CardPool::Special, 5);
constexpr auto kBreak = CardId(CardPool::Ironclad, 501);

/***************************************************************************
  函数名称：DragonSeat
  功    能：取得巨龙席位。
  输入参数：player：玩家身份；relics：遗物，默认为 {}；card：牌组条目，默认为 {kBreak, true}。
  返 回 值：玩家入场配置。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
PlayerSetup DragonSeat(PlayerId player,
                       std::vector<RelicDefinitionId> relics = {},
                       DeckEntry card = {kBreak, true}) {
  // 已知牌序构成的 Core 夹具；全程由真实出牌击穿第一条生命，不修改阶段或运行时状态。
  return {player,
          kIroncladCharacter,
          1000,
          1000,
          std::vector<DeckEntry>(65, card),
          std::move(relics)};
}

/***************************************************************************
  函数名称：AttackGreed
  功    能：攻击贪婪。
  输入参数：fight：关联的战斗记录；seat：当前席位；count：本次处理的数量，默认为 3。
  返 回 值：无。
  说    明：处理过程中调用 fight.Play。
 ***************************************************************************/
void AttackGreed(Fight& fight, std::size_t seat, int count = 3) {
  for (int i = 0; i < count && fight.state.enemies.front().phase == 1; ++i)
    fight.Play(seat, kBreak, true);
}

/***************************************************************************
  函数名称：CheckDragonHit
  功    能：验证巨龙命中的行为。
  输入参数：fight：关联的战斗记录；seat：当前席位；base：修正前的基础值；block：格挡值。
  返 回 值：无。
  说    明：处理过程中调用 fight.Damage、Stacks、Check。
 ***************************************************************************/
void CheckDragonHit(const Fight& fight, std::size_t seat, int base, int block) {
  const auto hits = fight.Damage(seat, DamageKind::Attack);
  const auto& boss = fight.state.enemies.front().combatant;
  const int raw = base + Stacks(boss, kStrengthStatus);
  Check(hits.size() == 1 && hits.front().source == boss.id &&
            hits.front().blockAbsorbed == block &&
            hits.front().hpLost == raw - block,
        "巨龙单段攻击未按指定席位的格挡实际结算");
}

/***************************************************************************
  函数名称：CheckDragonW1
  功    能：验证巨龙W1的行为。
  输入参数：fight：关联的战斗记录。
  返 回 值：无。
  说    明：处理过程中调用 fight.Expect、fight.Next、Check。
 ***************************************************************************/
void CheckDragonW1(Fight& fight) {
  fight.Expect(DragonMove::W1);
  std::vector<int> hp;
  for (const auto& p : fight.state.players) hp.push_back(p.combatant.hp);
  fight.Next();
  fight.Expect(DragonMove::W2);
  for (std::size_t i = 0; i < hp.size(); ++i) {
    const auto& p = fight.state.players[i].combatant;
    Check(fight.Damage(i, DamageKind::Attack).empty() && p.hp == hp[i] &&
              p.block == 0 && Stacks(p, kWeakStatus) == 99 &&
              Stacks(p, kVulnerableStatus) == 99,
          "W1 应只施加减益和转化金币，无攻击或护盾");
  }
}

/***************************************************************************
  函数名称：CheckDragonW2
  功    能：验证巨龙W2的行为。
  输入参数：fight：关联的战斗记录；seat：当前席位；block：格挡值。
  返 回 值：无。
  说    明：处理过程中调用 fight.Damage、Stacks、Check。
 ***************************************************************************/
void CheckDragonW2(const Fight& fight, std::size_t seat, int block) {
  const auto hits = fight.Damage(seat, DamageKind::Attack);
  const auto& boss = fight.state.enemies.front().combatant;
  const int raw = (15 + Stacks(boss, kStrengthStatus)) * 3 / 2;
  const int absorbed = std::min(block, raw);
  Check(hits.size() == 1 && hits.front().source == boss.id &&
            hits.front().blockAbsorbed == absorbed &&
            hits.front().hpLost == raw - absorbed && absorbed == block,
        "W2 单段攻击没有按预期格挡或结算易伤");
}

/***************************************************************************
  函数名称：G2ShieldAndArtifact
  功    能：G2护盾与人工制品。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 DragonSeat、Benefit、DragonDefinition。
 ***************************************************************************/
void G2ShieldAndArtifact() {
  Fight fight({DragonSeat(kFirst, {Benefit(Id::F01, 1, true),
                                   Benefit(Id::F04, 0, true)}),
               DragonSeat(kSecond, {Benefit(Id::F03, 0, true)})},
              {DragonDefinition(2)->id});
  Check(fight.state.players[0].combatant.block == 0 &&
            Stacks(fight.state.players[0].combatant, kArtifactStatus) == 1,
        "F01 不应在首轮提前发盾；F04 刻盾缺失");
  AttackGreed(fight, 0,
              1);  // 留 2 能量使 G2 穿盾，精确区分 18 盾与只挡基础伤害。
  AttackGreed(fight, 1);
  fight.Expect(DragonMove::G1);
  fight.Next();
  fight.Expect(DragonMove::G2);
  AttackGreed(fight, 0);  // 保留一阶段，记录 G2 的实际格挡并测试后续 W2。
  fight.Next();
  CheckDragonHit(fight, 0, 15, 18);
  CheckDragonHit(fight, 1, 15, 0);
  Check(!Stacks(fight.state.players[0].combatant, kArtifactStatus) &&
            !Stacks(fight.state.players[0].combatant, kFrailStatus) &&
            Stacks(fight.state.players[1].combatant, kFrailStatus) == 1,
        "F04 刻盾应仅消耗自身人工制品，抵消 G2 的脆弱");

  fight.Expect(DragonMove::G3);
  fight.Next();
  fight.Expect(DragonMove::G4);
  fight.Next();
  fight.Expect(DragonMove::G2);
  fight.Next();
  CheckDragonHit(fight, 0, 15, 0);
  CheckDragonHit(fight, 1, 15, 0);
  AttackGreed(fight, 0);
  AttackGreed(fight, 1,
              1);  // 开场人工制品与沉睡减弱首轮进攻，留到此轮补足伤害。
  CheckDragonW1(fight);
  fight.Next();
  fight.Expect(DragonMove::W3);
  CheckDragonW2(fight, 0, 0);  // F01 已用于 G2。
  CheckDragonW2(fight, 1, 20);
  for (const auto next : {DragonMove::W4, DragonMove::W5, DragonMove::W2}) {
    fight.Next();
    fight.Expect(next);
    if (next == DragonMove::W5) {
      for (std::size_t seat = 0; seat < 2; ++seat) {
        const auto hits = fight.Damage(seat, DamageKind::Attack);
        Check(hits.size() == 2 && std::all_of(hits.begin(), hits.end(),
                                              [](const auto& hit) {
                                                return hit.blockAbsorbed == 0 &&
                                                       hit.hpLost == 16;
                                              }),
              "F03 的首个 W2 护盾不应在 W4 多段攻击重复触发");
      }
    }
  }
  fight.Next();
  CheckDragonW2(fight, 0, 0);
  CheckDragonW2(fight, 1, 0);  // F03 仅保护首个 W2。
}

/***************************************************************************
  函数名称：PileCopies
  功    能：取得牌堆副本。
  输入参数：fight：关联的战斗记录；player：玩家身份；definition：卡牌定义编号。
  返 回 值：卡牌控件列表。
  说    明：处理过程中调用 fight.core.pileCards。
 ***************************************************************************/
std::vector<CardView> PileCopies(const Fight& fight, PlayerId player,
                                 CardDefinitionId definition) {
  std::vector<CardView> cards;
  for (const auto zone : {CardZone::Hand, CardZone::Draw, CardZone::Discard}) {
    for (const auto& card : fight.core.pileCards(player, zone)) {
      if (card.definition == definition) cards.push_back(card);
    }
  }
  return cards;
}

/***************************************************************************
  函数名称：W2FallbackAndW1Seal
  功    能：W2备用与W1封印。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 DragonSeat、Benefit、DragonDefinition。
 ***************************************************************************/
void W2FallbackAndW1Seal() {
  // 同时装备同一事件的两个收益只为构造对照；用净化+真正消耗金币。
  Fight fight({DragonSeat(kFirst, {Benefit(Id::F01, 0, true),
                                   Benefit(Id::F01, 1, true)}),
               DragonSeat(kSecond,
                          {Benefit(Id::F02, 0, true), Benefit(Id::F02, 1, true),
                           Benefit(Id::F05, 0, true)})},
              {DragonDefinition(2)->id});
  const auto coin = fight.state.players[1].hand.back();
  const auto purify = fight.state.players[1].hand.front();
  Check(coin.definition == kCoin &&
            purify.definition == CardId(CardPool::Colorless, 10),
        "夹具缺少金币或净化");
  fight.Submit(kSecond, PlayCardCommand{purify.id, {}},
               CommandState::WaitingForInput);
  Check(fight.state.pendingChoice.has_value(), "净化未请求选牌");
  fight.Submit(kSecond, ChooseCardsCommand{fight.state.pendingChoice->request,
                                           {coin.id}});
  AttackGreed(fight, 0, 4);
  AttackGreed(fight, 1);
  fight.Next();
  fight.Expect(DragonMove::G2);
  AttackGreed(fight, 0);
  AttackGreed(fight, 1);
  fight.Expect(
      DragonMove::W1);  // G2 尚未执行，第一条生命归零不提前转换或移出金币。
  const auto untouched = PileCopies(fight, kFirst, kCoin);
  const auto sealed = PileCopies(fight, kSecond, kCoin);
  Check(untouched.size() == 3 && sealed.size() == 3 &&
            PileCopies(fight, kSecond, kMetal).empty(),
        "W1 执行前两席应各保留 G1 实际发放的三枚金币");
  CheckDragonW1(fight);
  const auto metal = PileCopies(fight, kFirst, kMetal);
  const auto remaining = PileCopies(fight, kSecond, kMetal);
  const auto exhausted = fight.core.pileCards(kSecond, CardZone::Exhaust);
  Check(
      metal.size() == untouched.size() && remaining.size() == 1 &&
          remaining.front().id == sealed.back().id &&
          std::equal(
              metal.begin(), metal.end(), untouched.begin(),
              [](const auto& a, const auto& b) { return a.id == b.id; }) &&
          PileCopies(fight, kFirst, kCoin).empty() &&
          PileCopies(fight, kSecond, kCoin).empty() && exhausted.size() == 2 &&
          std::any_of(exhausted.begin(), exhausted.end(),
                      [&](const auto& c) {
                        return c.id == coin.id && c.definition == kCoin;
                      }),
      "封住浇口只移出持有者前两枚金币而不触发消耗，其余原位转化，已消耗金币不变");
  fight.Next();
  fight.Expect(DragonMove::W3);
  CheckDragonW2(fight, 0, 18);  // G2 被换阶段跳过，F01 留到首个 W2。
  CheckDragonW2(fight, 1, 0);
}

/***************************************************************************
  函数名称：EndHandGuard
  功    能：结束手牌保护。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 DragonSeat、Benefit、DragonDefinition。
 ***************************************************************************/
void EndHandGuard() {
  Fight fight(
      {DragonSeat(kFirst),
       DragonSeat(kSecond, {Benefit(Id::F03, 1, true)}, {kMetal, false})},
      {DragonDefinition(2)->id});
  const auto endHand = [&](int expectedBlock) {
    std::vector<int> damage;
    std::vector<CardInstanceId> metals;
    for (const auto& card : fight.state.players[1].hand) {
      if (card.definition == kMetal) {
        metals.push_back(card.id);
        damage.push_back(2);
      }
      if (card.definition == kBurn) damage.push_back(2);
    }
    Check(damage.size() >= 2, "夹具未留下足够状态牌验证逐张扣盾");
    fight.Next();
    const auto hits = fight.Damage(1, DamageKind::NonAttack);
    Check(hits.size() == damage.size(), "愤怒手牌伤害应逐张结算");
    for (std::size_t i = 0; i < hits.size(); ++i) {
      const auto absorbed = std::min(expectedBlock, damage[i]);
      Check(hits[i].blockAbsorbed == absorbed &&
                hits[i].hpLost == damage[i] - absorbed,
            "薄衬应在手牌伤害前给足 7 盾，且只在愤怒的前三次结算发放");
      expectedBlock -= absorbed;
    }
    Check(expectedBlock == 0, "手牌伤害未用尽预期格挡");
    const auto exhausted = fight.core.pileCards(kSecond, CardZone::Exhaust);
    for (const auto id : metals) {
      Check(std::any_of(exhausted.begin(), exhausted.end(),
                        [=](const auto& card) {
                          return card.id == id && card.definition == kMetal;
                        }),
            "薄衬格挡不应阻止熔化金属的虚无消耗");
    }
  };
  for (int i = 0; i < 8 && fight.state.enemies.front().phase == 1; ++i) {
    AttackGreed(fight, 0);
    if (fight.state.enemies.front().phase == 1) endHand(0);
  }
  fight.Expect(DragonMove::W1);
  for (int expected : {7, 7, 7, 0}) endHand(expected);
}

/***************************************************************************
  函数名称：HollowCrown
  功    能：空洞王冠。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 DragonSeat、DragonDefinition、fight.Play。
 ***************************************************************************/
void HollowCrown() {
  // 破击+ 单段 30；首轮两次打击均穿盾，但仅首段达标触发空冠。
  Fight fight(
      {DragonSeat(kFirst, {RelicDefinitionId{4008}}), DragonSeat(kSecond)},
      {DragonDefinition(2)->id});
  fight.Play(0, kBreak, true);
  Check(!Stacks(fight.state.enemies.front().combatant,
                kTemporaryStrengthStatus) &&
            fight.state.players[0].hand.size() == 6 &&
            fight.state.players[1].hand.size() == 5,
        "空冠仅给持有者真实额外抽两张，不再增加贪婪的临时力量");
  fight.Play(0, kBreak, true);
  Check(!Stacks(fight.state.enemies.front().combatant,
                kTemporaryStrengthStatus) &&
            fight.state.players[0].hand.size() == 5,
        "空冠只能触发一次");
}

/***************************************************************************
  函数名称：TemporaryOpeningCards
  功    能：临时开场卡牌。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、DragonSeat、Benefit。
 ***************************************************************************/
void TemporaryOpeningCards() {
  /***************************************************************************
    类型名称：Case
    功    能：保存用例相关的事件、选项、牌。
    说    明：包含 event、option、card 字段。
   ***************************************************************************/
  struct Case {
    Id event;
    std::size_t option;
    DeckEntry card;
  };
  for (const auto test :
       {Case{Id::F02, 0, {kCoin, false}},
        Case{Id::F05, 0, {CardId(CardPool::Colorless, 10), true}},
        Case{Id::F05, 1, {CardId(CardPool::Colorless, 12), false}}}) {
    Fight fight({DragonSeat(kFirst, {Benefit(test.event, test.option, true)}),
                 DragonSeat(kSecond)},
                {DragonDefinition(2)->id});
    const auto& hand = fight.state.players[0].hand;
    Check(hand.size() == 6 && fight.state.players[1].hand.size() == 5,
          "临时牌只能加入持有者的手牌一次");
    const auto& granted = test.event == Id::F02 ? hand.back() : hand.front();
    Check(
        granted.definition == test.card.definition &&
            granted.upgraded == test.card.upgraded &&
            granted.energyCost == (test.event == Id::F02 ? 2 : 0) &&
            fight.state.players[0].piles.draw == 60 &&
            !Stacks(fight.state.enemies.front().combatant,
                    kTemporaryStrengthStatus),
        "应只生成一张正确形态的临时牌，F05 在正常抽牌前、F02 在正常抽牌后入手");
    int drawn = 0;
    for (const auto& event : fight.events) {
      if (const auto* draw = std::get_if<CardDrawnEvent>(&event.data);
          draw && draw->player == kFirst) {
        Check(draw->card.id != granted.id, "事件生成牌不算抽牌");
        ++drawn;
      }
    }
    Check(drawn == 5, "生成牌不改变首轮正常抽牌");
    if (test.event == Id::F02) {
      const auto id = granted.id;
      Check(fight.state.players[0].energy == 3,
            "事件直接加入手牌的金币不算实抽，不得回能");
      fight.Play(0, kCoin);
      const auto exhaust = fight.core.pileCards(kFirst, CardZone::Exhaust);
      Check(fight.Payments(kFirst, kCoin) == std::vector{2} &&
                fight.state.players[0].energy == 1 &&
                fight.DrawTrace(kFirst).empty() &&
                PileCopies(fight, kFirst, kCoin).empty() &&
                exhaust.size() == 1 && exhaust.front().id == id &&
                exhaust.front().definition == kCoin,
            "首轮金币应支付两能并消耗原实例，打出时不回能或抽牌");
    } else if (!test.card.upgraded) {
      fight.Play(0, test.card.definition);
      Check(fight.state.players[0].energy == 3 &&
                fight.state.players[0].hand.size() == 8 &&
                fight.state.players[0].piles.exhaust == 1 &&
                !Stacks(fight.state.enemies.front().combatant,
                        kTemporaryStrengthStatus),
            "临时战略大师应实际零费抽三张并消耗，不再为贪婪增加临时力量");
    }
    fight.Next();
    Check(
        fight.state.players[0].hand.size() == (test.card.upgraded ? 6u : 5u) &&
            std::count_if(fight.state.players[0].hand.begin(),
                          fight.state.players[0].hand.end(),
                          [&](const auto& card) {
                            return card.definition == test.card.definition;
                          }) == (test.card.upgraded ? 1 : 0),
        "临时牌次轮不得重发；未打出的净化+应按自身保留规则留手");
  }

  Fight full({DragonSeat(kFirst, {Benefit(Id::T20, 1), Benefit(Id::Z07, 0),
                                  Benefit(Id::F02, 0, true)}),
              DragonSeat(kSecond)},
             {DragonDefinition(2)->id});
  const auto& owner = full.state.players[0];
  const auto overflow = full.core.pileCards(kFirst, CardZone::Discard);
  Check(owner.hand.size() == 10 && owner.energy == 3 &&
            owner.piles.draw == 55 &&
            full.DrawTrace(kFirst) == std::vector<char>(10, 'd') &&
            overflow.size() == 1 && overflow.front().definition == kCoin &&
            overflow.front().energyCost == 2,
        "满手时事件生成的金币进入弃牌堆，不得作为实抽或回能");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行事件收益相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    ScopeAndUnsupported();
    PlayableEventChoices();
    OpeningBlock();
    EnergyAndDraw();
    FirstActualReshuffle();
    FirstRoundSkillFetch();
    RefundFirstPaidFixedCard();
    ReplayFirstRoundAttack();
    OpeningStatuses();
    G2ShieldAndArtifact();
    W2FallbackAndW1Seal();
    EndHandGuard();
    HollowCrown();
    TemporaryOpeningCards();
    std::cout << "Event benefit tests passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
