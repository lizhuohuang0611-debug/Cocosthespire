/***************************************************************************
  文件名称：CardCostTests.cpp
  功    能：验证牌费用相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 CardCostSystem、CardMutationSystem、EventTestRegistry 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <variant>
#include <vector>

#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "EventTestRegistry.h"
#include "Model/BattleState.h"

namespace {
namespace b = cts::battle;
namespace f = cts::test::event_fixture;
/***************************************************************************
  类型名称：Cost
  功    能：为费用定义类型别名。
  说    明：对应 b::CardCostSystem，用于测试中的费用。
 ***************************************************************************/
using Cost = b::CardCostSystem;
/***************************************************************************
  类型名称：Set
  功    能：为集合定义类型别名。
  说    明：对应 b::CardSet，用于测试中的集合。
 ***************************************************************************/
using Set = b::CardSet;
/***************************************************************************
  类型名称：Change
  功    能：为变化定义类型别名。
  说    明：对应 b::CardChange，用于测试中的变化。
 ***************************************************************************/
using Change = b::CardChange;
/***************************************************************************
  类型名称：Duration
  功    能：为时长定义类型别名。
  说    明：对应 b::ChangeDuration，用于测试中的时长。
 ***************************************************************************/
using Duration = b::ChangeDuration;
constexpr b::EntityId kActor{101};
constexpr b::CardDefinitionId kFixed{701}, kX{702}, kLocked{703}, kZero{704};

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；reason：触发处理的原因。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool ok, const char* reason) {
  if (!ok) throw std::runtime_error(reason);
}

/***************************************************************************
  类型名称：Fixture
  功    能：保存测试环境相关的注册表、状态。
  说    明：通过 player、add、card 提供相关操作。
 ***************************************************************************/
struct Fixture {
  f::Registry registry;
  b::BattleState state;
  /***************************************************************************
    函数名称：Fixture
    功    能：初始化 Fixture 对象。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 state.players.resize、player、registry.findCard。
   ***************************************************************************/
  Fixture() {
    state.phase = b::BattlePhase::PlayerAction;
    state.players.resize(1);
    player().player = f::kA;
    player().entity = kActor;
    player().hp = player().maxHp = 50;
    player().energy = 2;
    auto def = *registry.findCard(f::kStrike);
    def.id = kFixed;
    def.base.energyCost = 3;
    def.upgraded->energyCost = 2;
    registry.cards.push_back(def);
    def.upgraded.reset();
    def.base.energyCost = 0;
    def.id = kZero;
    registry.cards.push_back(def);
    def.id = kX;
    def.base.xCost = true;
    registry.cards.push_back(def);
    def.id = kLocked;
    def.base.xCost = false;
    def.base.unplayable = true;
    registry.cards.push_back(def);
  }
  /***************************************************************************
    函数名称：player
    功    能：获取玩家信息。
    输入参数：无。
    返 回 值：b玩家状态的引用。
    说    明：以 state.players.front() 为依据。
   ***************************************************************************/
  b::PlayerState& player() { return state.players.front(); }
  /***************************************************************************
    函数名称：add
    功    能：获取添加信息。
    输入参数：def：定义，默认为 kFixed；upgraded：是否使用升级形态，默认为 false。
    返 回 值：对应的卡牌实例编号。
    说    明：处理过程中调用 player。
   ***************************************************************************/
  b::CardInstanceId add(b::CardDefinitionId def = kFixed,
                        bool upgraded = false) {
    const b::CardInstanceId id{state.nextCardInstanceId++};
    state.cardInstances.push_back({id, def, f::kA, upgraded});
    player().piles.hand.push_back(id);
    return id;
  }
  /***************************************************************************
    函数名称：card
    功    能：获取牌信息。
    输入参数：id：卡牌实例编号。
    返 回 值：b牌实例的引用。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  b::CardInstance& card(b::CardInstanceId id) {
    for (auto& item : state.cardInstances)
      if (item.id == id) return item;
    throw std::runtime_error("missing card");
  }
  /***************************************************************************
    函数名称：quote
    功    能：获取报价信息。
    输入参数：id：卡牌实例编号。
    返 回 值：报价。
    说    明：处理过程中调用 card、registry.findCard、Cost::Quote。
   ***************************************************************************/
  int quote(b::CardInstanceId id) {
    const auto& item = card(id);
    const auto& def = *registry.findCard(item.definition);
    return Cost::Quote(player(), item,
                       item.upgraded ? *def.upgraded : def.base);
  }
  /***************************************************************************
    函数名称：modify
    功    能：修改。
    输入参数：change：本次变化；duration：效果持续时间；amount：本次数值变化量，默认为 0；set：集合，
              默认为 Set::Hand。
    返 回 值：无。
    说    明：处理过程中调用 Require、Cost::Modify。
   ***************************************************************************/
  void modify(Change change, Duration duration, int amount = 0,
              Set set = Set::Hand) {
    Require(
        Cost::Modify(state, kActor, {set, change, duration, amount}, registry),
        "valid batch rejected");
  }
};

/***************************************************************************
  函数名称：OrderedCosts
  功    能：有序费用。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 a.add、b1.add、c.add。
 ***************************************************************************/
void OrderedCosts() {
  Fixture a, b1, c;
  const auto id = a.add();
  b1.add();
  c.add();
  a.modify(Change::CostReduce, Duration::Turn, 1);
  a.modify(Change::CostCap, Duration::Battle, 1);
  b1.modify(Change::CostCap, Duration::Turn, 1);
  b1.modify(Change::CostReduce, Duration::Battle, 1);
  c.modify(Change::CostReduce, Duration::Turn, 2);
  c.modify(Change::CostCap, Duration::Battle, 1);
  Require(a.quote(id) == 1 && b1.quote(id) == 0,
          "cap and reduction do not commute");
  Cost::EndRound(a.state, f::kA);
  Cost::EndRound(b1.state, f::kA);
  Cost::EndRound(c.state, f::kA);
  Require(
      a.quote(id) == 1 && b1.quote(id) == 2 && c.quote(id) == 3,
      "expire only turn changes; a non-qualifying cap must not appear later");
  b1.player().lastSelection =
      b::CardSelectionRecord{b::CardZone::Hand, b::CardZone::Draw, {id}};
  b1.player().piles.hand.clear();
  b1.player().piles.draw.push_back(id);
  b1.modify(Change::CostFree, Duration::NextPlay, 0, Set::LastSelection);
  Cost::EndRound(b1.state, f::kA);
  Require(b1.quote(id) == 0 && b1.quote(id) == 0,
          "quotation and cleanup do not spend free play");
  Cost::Paid(b1.card(id));
  const auto& before = b1.player().lastSelection->viewsBeforeMutation;
  Require(
      b1.quote(id) == 2 && before && before->size() == 1 &&
          before->front().energyCost == 2,
      "payment restores older price; selection recorded the original quote");
  a.modify(Change::CostReduce, Duration::Turn, std::numeric_limits<int>::max());
  Require(a.quote(id) == 0, "large reduction floors at zero");
}

/***************************************************************************
  函数名称：DynamicCosts
  功    能：动态费用。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 t.add、t.registry.findCard、t.player。
 ***************************************************************************/
void DynamicCosts() {
  Fixture t;
  const auto id = t.add();
  auto form = t.registry.findCard(kFixed)->base;
  auto& p = t.player();
  auto quote = [&] { return Cost::Quote(p, t.card(id), form); };
  form.cardClass = b::CardClass::Attack;
  form.reduction = b::CostReduction::AttacksThisRound;
  p.roundHistory.attacksPlayed = 1;
  p.roundHistory.skillsPlayed = 2;
  Require(quote() == 2, "only prior attacks reduce this form");
  form.reduction = b::CostReduction::SkillsThisRound;
  Require(quote() == 1, "skill counter independent");
  p.freeSkills = 1;
  Require(quote() == 1, "next skill does not waive attack cost");
  p.freeAttacks = 1;
  Require(quote() == 0 && p.freeAttacks == 1,
          "quote does not spend player free play");
  p.freeAttacks = p.freeSkills = 0;
  form.reduction = b::CostReduction::AttacksThisRound;
  t.modify(Change::CostCap, Duration::Battle, 1);
  Require(quote() == 1, "previous attack discount applied before the cap");
  ++p.roundHistory.attacksPlayed;
  Require(quote() == 0, "later attack can reduce the capped cost");
  Cost::EndRound(t.state, f::kA);
  p.roundHistory = {};
  Require(quote() == 1, "battle cap survives new round");
  p.roundHistory.attacksPlayed = std::numeric_limits<std::uint64_t>::max();
  Require(quote() == 0, "wide counts never wrap the price");
}

/***************************************************************************
  函数名称：RandomPools
  功    能：随机候选池。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 t.add、t.modify、t.player。
 ***************************************************************************/
void RandomPools() {
  Fixture t;
  const auto x = t.add(kX), locked = t.add(kLocked), zero = t.add(kZero);
  const auto free = t.add();
  t.modify(Change::CostFree, Duration::Turn);
  const auto full = t.add();
  auto& p = t.player();
  const auto rng = p.effectRandom;
  t.modify(Change::CostFree, Duration::Battle, 0, Set::RandomPositiveHand);
  t.modify(Change::CostFree, Duration::Battle, 0, Set::RandomPositiveHand);
  Require(
      t.quote(x) == p.energy && t.quote(locked) == 0 && t.quote(zero) == 0 &&
          t.quote(full) == 0 && p.effectRandom == rng,
      "only positive fixed prices qualify; one or no candidates consume no RNG");
  Cost::EndRound(t.state, f::kA);
  Require(t.quote(free) == 3 && t.quote(full) == 0 &&
              t.card(x).costChanges.empty() &&
              t.card(locked).costChanges.empty(),
          "zero quote, X and unplayable excluded");
  p.energy = 0;
  Require(t.quote(x) == 0, "zero X");
  p.piles.hand = {zero, free};
  p.piles.draw = {locked, full, x};
  t.card(full).replay = 1;
  t.modify(Change::Replay, Duration::Battle, 3, Set::RandomDrawNoReplay);
  Require(t.card(x).replay == 3 && t.card(full).replay == 1 &&
              !t.card(locked).replay && p.effectRandom == rng,
          "eligible X can replay; no duplicate grants or blocked cards");
  p.piles.draw.swap(p.piles.hand);
  const auto before = p.piles.draw;
  const auto shuffle = p.shuffleRandom;
  const auto enemy = t.state.enemyDecisionRandom;
  t.modify(Change::Replay, Duration::Battle, 2, Set::RandomDrawNoReplay);
  Require(t.card(zero).replay + t.card(free).replay == 2 &&
              p.piles.draw == before && p.effectRandom != rng &&
              p.shuffleRandom == shuffle &&
              t.state.enemyDecisionRandom == enemy,
          "choose exactly one with the effect stream without moving it");
}

/***************************************************************************
  函数名称：KeywordsAndIdentity
  功    能：关键词与身份。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 t.add、t.player、t.modify。
 ***************************************************************************/
void KeywordsAndIdentity() {
  Fixture t;
  const auto id = t.add(), native = t.add(kFixed, true),
             baseOnly = t.add(kZero);
  auto& p = t.player();
  p.lastDrawn = {id, native, baseOnly};
  p.lastSelection =
      b::CardSelectionRecord{b::CardZone::Hand, std::nullopt, {id}};
  t.modify(Change::Upgrade, Duration::Turn, 0, Set::LastDrawn);
  t.modify(Change::RetainTurn, Duration::Turn);
  t.modify(Change::Ethereal, Duration::Turn);
  t.modify(Change::ExhaustOnPlay, Duration::Turn);
  t.modify(Change::Sly, Duration::Turn, 0, Set::LastSelection);
  t.modify(Change::Replay, Duration::Battle, 2);
  t.modify(Change::CostFree, Duration::NextPlay);
  const auto& form = t.registry.findCard(kFixed)->base;
  const auto view = Cost::Project(t.card(id), form, t.quote(id));
  Require(view.replay == 2 &&
              view.addedKeywords == (b::kAddedEthereal | b::kAddedExhaust |
                                     b::kAddedRetain | b::kAddedSly),
          "live card view advertises gained keywords and extra executions");
  auto printed = form;
  printed.ethereal = printed.exhaustOnPlay = printed.retain = printed.sly =
      true;
  Require(Cost::Project(t.card(id), printed, t.quote(id)).addedKeywords == 0,
          "printed keywords are not repeated by instance badges");
  Require(t.card(id).upgraded && !t.card(baseOnly).upgraded &&
              Cost::Retained(t.card(id), form) &&
              Cost::Ethereal(t.card(id), form) && t.card(id).exhaustOnPlay,
          "turn modifiers combine without inventing missing forms");
  Require(p.lastDrawnBeforeMutation && p.lastDrawnBeforeMutation->size() == 3 &&
              p.lastDrawnBeforeMutation->front().energyCost == 3 &&
              p.lastSelection->viewsBeforeMutation &&
              p.lastSelection->viewsBeforeMutation->size() == 1 &&
              !p.lastSelection->viewsBeforeMutation->front().upgraded,
          "history frozen before upgrade and subsequent cost changes");
  Require(b::CardMutationSystem::Copy(
              t.state, t.registry, f::kA,
              {b::CardCopySource::LastSelection, 1, b::CardZone::Discard}),
          "copy");
  const auto copy = p.piles.discard.front();
  Require(copy != id && t.quote(copy) == 3 && t.card(copy).replay == 0 &&
              !t.card(copy).exhaustOnPlay &&
              !Cost::Ethereal(t.card(copy), form) &&
              !Cost::Retained(t.card(copy), form),
          "copy is a fresh independent instance");
  t.modify(Change::Upgrade, Duration::Battle, 0, Set::LastSelection);
  t.modify(Change::Ethereal, Duration::Battle, 0, Set::LastSelection);
  Cost::EndRound(t.state, f::kB);
  Require(t.card(native).exhaustOnPlay, "other seat cleanup is independent");
  Cost::EndRound(t.state, f::kA);
  Require(t.card(native).upgraded && t.card(id).upgraded &&
              !t.card(native).ethereal && !t.card(native).exhaustOnPlay &&
              !t.card(id).retainTurn && t.card(id).ethereal &&
              t.card(id).replay == 2 && t.quote(id) == 0,
          "expire only turn keywords");
  const auto after_round = Cost::Project(t.card(id), form, t.quote(id));
  Require(
      after_round.addedKeywords == b::kAddedEthereal && after_round.replay == 2,
      "expired keywords disappear without clearing battle-long labels");
  Require(b::CardMutationSystem::Transform(t.state, t.registry, f::kA,
                                           {{f::kDraw, false}}),
          "transform");
  const auto transformed = Cost::Project(
      t.card(id), t.registry.findCard(f::kDraw)->base, t.quote(id));
  Require(transformed.addedKeywords == 0 && transformed.replay == 0,
          "the replacement view loses the original instance modifiers");
  Require(p.piles.hand.front() == id && !t.card(id).upgraded &&
              !t.card(id).ethereal && !t.card(id).replay && t.quote(id) == 1 &&
              t.card(id).definition == f::kDraw &&
              p.lastDrawnBeforeMutation->front().definition == kFixed,
          "replacement resets old modifiers");
}

/***************************************************************************
  函数名称：EventsAndAtomicity
  功    能：事件与原子性。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 t.add、t.player、t.card。
 ***************************************************************************/
void EventsAndAtomicity() {
  Fixture t;
  const auto first = t.add(), second = t.add();
  auto& p = t.player();
  t.card(second).replay = 31;
  const auto rng = p.effectRandom;
  const b::ModifyCardsSpec replay{Set::Hand, Change::Replay, Duration::Battle,
                                  2};
  Require(!Cost::Modify(t.state, kActor, replay, t.registry) &&
              t.card(first).replay == 0 && t.card(second).replay == 31 &&
              p.effectRandom == rng,
          "replay cap rejects whole batch");
  Require(!Cost::Valid({Set::Hand, Change::CostReduce, Duration::Turn, -1}) &&
              !Cost::Valid({Set::Hand, Change::Replay, Duration::Battle, 33}) &&
              !Cost::Valid({Set::Hand, Change::Upgrade, Duration::NextPlay}) &&
              !Cost::Valid({static_cast<Set>(99)}),
          "bad specifications rejected");
  t.card(second).owner = f::kB;
  Require(
      !Cost::Modify(t.state, kActor, {}, t.registry) && !t.card(first).upgraded,
      "wrong ownership cannot partly upgrade");
  t.card(second).owner = f::kA;
  p.piles.discard.push_back(second);
  Require(!Cost::Modify(t.state, kActor, {}, t.registry),
          "ambiguous pile rejected");
  p.piles.discard.clear();
  t.state.events.Enable(t.registry);
  t.modify(Change::CostReduce, Duration::Turn, 2);
  t.state.events.RecordCardMove(t.state, f::kA, first, b::CardZone::Draw,
                                b::CardZone::Hand);
  b::ChoiceView choice{};
  choice.owner = f::kA;
  choice.options.emplace_back(first);
  t.state.events.RecordChoiceRequested(t.state, choice);
  p.piles.hand.erase(p.piles.hand.begin());
  p.piles.resolving.push_back(first);
  p.resolvingCard = first;
  t.modify(Change::CostFree, Duration::NextPlay, 0, Set::Resolving);
  Require(t.quote(first) == 0 && t.quote(second) == 1,
          "only resolving instance changed");
  Cost::Paid(t.card(first));
  t.state.events.RecordCardPlayed(t.state, f::kA, first, 0);
  const auto events = t.state.events.BuildBatch(t.state.stamp);
  Require(
      events.size() == 3 &&
          std::get<b::CardDrawnEvent>(events[0].data).card.energyCost == 1 &&
          std::get<b::ChoiceRequestedEvent>(events[1].data)
                  .choice.cardOptions.front()
                  .energyCost == 1 &&
          std::get<b::CardPlayedEvent>(events[2].data).card.energyCost == 0 &&
          t.quote(first) == 1,
      "draw/choice freeze quotes, played event keeps paid amount");
  t.state.phase = b::BattlePhase::VictorySettlement;
  Require(!Cost::Modify(t.state, kActor, {}, t.registry),
          "no changes after battle lock");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行牌费用相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    OrderedCosts();
    DynamicCosts();
    RandomPools();
    KeywordsAndIdentity();
    EventsAndAtomicity();
    std::cout
        << "[PASS] E2/K2 instance prices, durations, history, RNG and identity\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
