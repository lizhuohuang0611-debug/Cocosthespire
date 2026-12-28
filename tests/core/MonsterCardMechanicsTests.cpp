/***************************************************************************
  文件名称：MonsterCardMechanicsTests.cpp
  功    能：验证怪物牌Mechanics相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 ActionExecutor、DamageAction、DrawCardsAction 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <iterator>
#include <numeric>
#include <stdexcept>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/ChoiceSystem.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/EnemyCards.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/BattleSystem.h"
#include "EventTestRegistry.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::battle;
namespace f = cts::test::event_fixture;
constexpr EntityId kActor{101}, kAlly{102}, kEnemy{201};

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

/***************************************************************************
  类型名称：Game
  功    能：保存游戏相关的注册表、状态、执行器。
  说    明：通过 Add、Card、Events 提供相关操作。
 ***************************************************************************/
struct Game {
  f::Registry registry;
  BattleState state;
  ActionExecutor executor{state};

  /***************************************************************************
    函数名称：Game
    功    能：初始化 Game 对象，接收机制、双人。
    输入参数：mechanic：需要判断的特殊机制；duo：是否双人，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 state.events.Enable、addPlayer。
   ***************************************************************************/
  explicit Game(MonsterMechanic mechanic, bool duo = false) {
    state.stamp = {f::kBattle, 1, 0};
    state.phase = BattlePhase::PlayerAction;
    state.content = &registry;
    state.events.Enable(registry);
    auto addPlayer = [&](PlayerId id, EntityId entity, unsigned seat) {
      auto& player = state.players.emplace_back();
      player.player = id;
      player.entity = entity;
      player.hp = player.maxHp = 50;
      player.energy = 3;
      DrawSystem::SeedShuffleRandom(player, 2026, seat);
    };
    addPlayer(f::kA, kActor, 0);
    if (duo) addPlayer(f::kB, kAlly, 1);
    auto& enemy = state.enemies.emplace_back();
    enemy.entity = kEnemy;
    enemy.monster = mechanic;
    enemy.hp = enemy.maxHp = 300;
  }

  /***************************************************************************
    函数名称：Add
    功    能：向游戏添加卡牌实例编号列表。
    输入参数：zone：指定的牌区；owner：玩家身份，默认为 f::kA；definition：卡牌定义编号，
              默认为 f::kStrike。
    返 回 值：对应的卡牌实例编号。
    说    明：由 Game 提供，使用当前实例的状态。
   ***************************************************************************/
  CardInstanceId Add(std::vector<CardInstanceId>& zone, PlayerId owner = f::kA,
                     CardDefinitionId definition = f::kStrike) {
    const auto id = CardInstanceId{state.nextCardInstanceId++};
    state.cardInstances.push_back({id, definition, owner});
    zone.push_back(id);
    return id;
  }

  /***************************************************************************
    函数名称：Card
    功    能：获取牌信息。
    输入参数：id：卡牌实例编号。
    返 回 值：卡牌实例的引用。
    说    明：处理过程中调用 Require。
   ***************************************************************************/
  CardInstance& Card(CardInstanceId id) {
    const auto it =
        std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                     [id](const auto& card) { return card.id == id; });
    Require(it != state.cardInstances.end(), "Missing test instance");
    return *it;
  }

  /***************************************************************************
    函数名称：Events
    功    能：获取事件信息。
    输入参数：无。
    返 回 值：事件列表。
    说    明：处理过程中调用 state.events.BuildBatch。
   ***************************************************************************/
  template <class Event>
  std::vector<Event> Events() const {
    std::vector<Event> found;
    for (const auto& entry : state.events.BuildBatch(state.stamp)) {
      if (auto* event = std::get_if<Event>(&entry.data))
        found.push_back(*event);
    }
    return found;
  }

  /***************************************************************************
    函数名称：Run
    功    能：验证怪物牌Mechanics的行为。
    输入参数：action：待执行的行为，按值移交所有权。
    返 回 值：无。
    说    明：处理过程中调用 Require、executor.runUntilBlocked、executor.lastFault。
   ***************************************************************************/
  void Run(std::unique_ptr<GameAction> action) {
    executor.begin(std::move(action));
    Require(executor.runUntilBlocked() == ExecutorState::Idle &&
                !executor.lastFault(),
            "Expected successful action chain");
  }

  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：id：卡牌实例编号；targets：按选择顺序提供的目标集合。
    返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
    说    明：处理过程中调用 PlayCardSystem::TryPlay、registry.findCard、Card。
   ***************************************************************************/
  PlayCardResult Play(CardInstanceId id, std::vector<EntityId> targets) {
    return PlayCardSystem::TryPlay(executor, f::kA, id,
                                   *registry.findCard(Card(id).definition),
                                   targets, &registry);
  }
};

/***************************************************************************
  函数名称：CheckShatter
  功    能：验证碎裂的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 build、DrawSystem::ShuffleInitialDeck、Require。
 ***************************************************************************/
void CheckShatter() {
  Game game(MonsterMechanic::Shatter, true);
  Game baseline(MonsterMechanic::None, true);
  auto build = [](Game& fixture) {
    auto& owner = fixture.state.players[0].piles;
    auto& ally = fixture.state.players[1].piles;
    const auto unique = fixture.Add(owner.hand, f::kA, f::kChoice);
    auto& enchanted = fixture.Card(unique);
    // 为复制的手牌使用另一个已注册的升级定义。
    fixture.registry.cards[2].upgraded = fixture.registry.cards[2].base;
    enchanted.upgraded = true;
    enchanted.replay = 2;
    enchanted.sly = true;
    enchanted.attackGrowth = 4;
    enchanted.costChanges = {
        {CardChange::CostReduce, ChangeDuration::Battle, 1},
        {CardChange::CostFree, ChangeDuration::NextPlay, 0},
        {CardChange::CostFree, ChangeDuration::Turn, 0}};
    for (int i = 0; i < 9; ++i)
      fixture.Add(i == 0 ? owner.draw : owner.discard);
    fixture.Add(owner.exhaust, f::kA, f::kKill);
    fixture.Add(owner.resolving, f::kA, f::kBurn);
    fixture.Add(ally.discard, f::kB);
    return unique;
  };
  const auto original = build(game);
  build(baseline);
  auto& player = game.state.players[0];
  auto& ally = game.state.players[1];
  const auto unchangedAlly = ally;
  DrawSystem::ShuffleInitialDeck(player);
  Require(game.Events<PileReshuffledEvent>().empty() &&
              game.state.cardInstances.size() == 13,
          "Opening shuffle does not copy or emit a reshuffle event");
  const auto firstCopyId = game.state.nextCardInstanceId;
  auto& draw = player.piles.draw;
  Require(DrawSystem::ShuffleDiscard(game.state, f::kA) ==
                  ShuffleResult::Shuffled &&
              DrawSystem::ShuffleDiscard(baseline.state, f::kA) ==
                  ShuffleResult::Shuffled,
          "Explicit shuffle mixes discard into an existing draw pile");
  std::vector<CardInstanceId> originalOrder;
  std::copy_if(draw.begin(), draw.end(), std::back_inserter(originalOrder),
               [firstCopyId](auto id) {
                 return static_cast<std::uint64_t>(id) < firstCopyId;
               });
  const auto copy = std::find_if(
      game.state.cardInstances.begin(), game.state.cardInstances.end(),
      [original](const auto& card) {
        return card.id != original && card.definition == f::kChoice;
      });
  Require(
      originalOrder == baseline.state.players[0].piles.draw &&
          draw.size() == 19 && game.state.cardInstances.size() == 23 &&
          copy != game.state.cardInstances.end() &&
          copy->id == CardInstanceId{firstCopyId} && copy->upgraded &&
          copy->replay == 2 && copy->sly && copy->attackGrowth == 4 &&
          copy->costChanges.size() == 1 &&
          copy->costChanges[0].duration == ChangeDuration::Battle,
      "Complete snapshot: preserve original order and persistent instance modifiers, omit temporary costs");
  copy->replay = 0;
  Require(
      game.Card(original).replay == 2 &&
          game.Card(original).costChanges.size() == 3 &&
          ally.piles.discard == unchangedAlly.piles.discard &&
          ally.shuffleRandom == unchangedAlly.shuffleRandom &&
          ally.effectRandom == unchangedAlly.effectRandom,
      "Copies must be independent and the partner's RNG and piles untouched");
  auto refill = [&] {
    player.piles.draw.swap(player.piles.discard);
    Require(DrawSystem::Reshuffle(game.state, f::kA) == ShuffleResult::Shuffled,
            "Ordinary reshuffle");
  };
  refill();
  Require(draw.size() == 39 && game.Events<PileReshuffledEvent>().size() == 2 &&
              StatusSystem::Stacks(game.state, kEnemy, kShatterStatus) == 2 &&
              StatusSystem::Stacks(game.state, kEnemy, kStrengthStatus) == 4 &&
              StatusSystem::AttackAmount(game.state, kActor, kEnemy, 10) == 20,
          "10 -> 20 -> 40 with exactly two Shatter and four Strength");
  Require(
      StatusSystem::Apply(game.state, kActor, kEnemy, kVulnerableStatus, 1) ==
              StatusResult::Changed &&
          StatusSystem::AttackAmount(game.state, kActor, kEnemy, 10) == 30 &&
          StatusSystem::Apply(game.state, kEnemy, kActor, kWeakStatus, 1) ==
              StatusResult::Changed &&
          StatusSystem::AttackAmount(game.state, kActor, kEnemy, 5) == 11,
      "Shatter multiplies with Vulnerable and Weak before any rounding");
  game.Run(std::make_unique<DamageAction>(kActor, kEnemy, 10,
                                          DamageKind::NonAttack));
  Require(game.state.enemies.front().hp == 290,
          "Non-attack damage does not use the Shatter multiplier");
  for (int i = 0; i < 8; ++i) refill();
  Require(draw.size() == 10239 && game.state.cardInstances.size() == 10243,
          "Repeated exponential growth includes every previous copy");
  ChoiceSession search(f::kBattle);
  const TargetRule rule{TargetDomain::OwnDraw, 1, 1};
  Require(search.Open(game.state, f::kA, rule) == ChoiceOpenResult::Opened,
          "The entire enlarged draw pile remains available to a search effect");
  const auto choice = search.pending();
  Require(
      choice && choice->options.size() == draw.size() &&
          std::is_sorted(choice->options.begin(), choice->options.end()),
      "Search publishes every candidate in ID order without revealing deck order");
  game.state.events.RecordChoiceRequested(
      game.state, {choice->request, f::kA, rule, choice->options});
  const auto published = game.Events<ChoiceRequestedEvent>();
  Require(
      published.size() == 1 &&
          published.front().choice.cardOptions.size() == draw.size() &&
          published.front().choice.cardOptions.back().id ==
              std::get<CardInstanceId>(choice->options.back()) &&
          search.Submit(game.state, f::kBattle, choice->request, f::kA,
                        {choice->options.back()})
                  .result == ChoiceReplyResult::Accepted,
      "Large public choice includes full card views and can resolve a trailing candidate");
  player.piles.draw.swap(player.piles.discard);
  const auto before = player;
  const auto nextId = game.state.nextCardInstanceId;
  Require(DrawSystem::Reshuffle(game.state, f::kA) == ShuffleResult::Fault &&
              draw.empty() && player.piles.discard == before.piles.discard &&
              player.shuffleRandom == before.shuffleRandom &&
              player.effectRandom == before.effectRandom &&
              game.state.nextCardInstanceId == nextId &&
              game.state.cardInstances.size() == 10243 &&
              StatusSystem::Stacks(game.state, kEnemy, kShatterStatus) == 10 &&
              game.Events<PileReshuffledEvent>().size() == 10,
          "Capacity failure leaves cards, statuses, RNG and events unchanged");
  Require(DrawSystem::ShuffleDiscard(game.state, f::kB) ==
                  ShuffleResult::Shuffled &&
              ally.piles.draw.size() == 2 &&
              StatusSystem::Stacks(game.state, kEnemy, kShatterStatus) == 11 &&
              player.piles.discard == before.piles.discard,
          "Partner shuffles only their own cards and shares Shatter stacks");
  Require(
      DrawSystem::ShuffleDiscard(game.state, f::kB) == ShuffleResult::Skipped &&
          game.Events<PileReshuffledEvent>().size() == 11,
      "An empty discard cannot trigger Shatter or another reshuffle event");
}

/***************************************************************************
  函数名称：CheckInfection
  功    能：验证感染的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Add、game.Card、Require。
 ***************************************************************************/
void CheckInfection() {
  Game game(MonsterMechanic::Infection, true);
  auto& player = game.state.players[0];
  auto& ally = game.state.players[1];
  const auto a = game.Add(player.piles.hand);
  const auto b = game.Add(player.piles.hand);
  const auto c = game.Add(player.piles.hand);
  const auto other = game.Add(ally.piles.hand, f::kB);
  game.Card(b).infection = 2;
  game.Card(b).replay = 1;
  game.Card(c).infection = 1;
  player.block = 20;
  Require(game.Play(b, {}) == PlayCardResult::InvalidTarget &&
              game.Card(b).infection == 2 && player.hp == 50 &&
              player.energy == 3 && game.Card(a).infection == 0,
          "Illegal play must not spend energy, HP, or infection");
  player.energy = 0;
  Require(game.Play(b, {kEnemy}) == PlayCardResult::InsufficientEnergy &&
              player.hp == 50 && game.Card(b).infection == 2,
          "Unaffordable play cannot infect or cost HP");
  player.energy = 3;
  Require(
      game.Play(b, {kEnemy}) == PlayCardResult::Resolved && player.hp == 50 &&
          player.block == 18 && player.energy == 2 &&
          game.Card(a).infection == 1 && game.Card(c).infection == 2 &&
          game.Card(b).infection == 0 && game.Card(other).infection == 0 &&
          game.Events<CardPlayedEvent>().size() == 2 &&
          player.roundHistory.hpLossCount == 0,
      "[0,2,1] -> [1,2]; full block, both neighbors, replay without reinfection");
  const auto damage = game.Events<DamageAppliedEvent>();
  Require(std::count_if(damage.begin(), damage.end(),
                        [](const auto& hit) {
                          return hit.kind == DamageKind::NonAttack &&
                                 hit.hpLost == 0 && hit.blockAbsorbed == 2;
                        }) == 1,
          "Infection damage is one blockable non-attack hit");

  const auto fresh = game.Add(player.piles.hand);
  game.Run(EnemyCards::AfterNormalDraw(f::kA));
  Require(
      game.Card(fresh).infection == 1 &&
          game.Card(a).infection + game.Card(c).infection == 4,
      "Always pick the only uninfected card, then a distinct infected card");
  game.Run(EnemyCards::AfterNormalDraw(f::kB));
  Require(game.Card(other).infection == 1, "A one-card hand is infected once");
  const auto drawn = game.Add(player.piles.draw);
  game.Run(std::make_unique<DrawCardsAction>(kActor, 1));
  Require(game.Card(drawn).infection == 0,
          "An extra draw cannot reapply the source effect");

  game.state.enemies.front().hp = 0;
  const auto before = player.effectRandom;
  game.Run(EnemyCards::AfterNormalDraw(f::kA));
  Require(
      game.Card(drawn).infection == 0 && game.Card(fresh).infection == 1 &&
          player.effectRandom == before,
      "Doctor death stops new active infection but does not clean old cards");

  ChoiceSelection choice{f::kBattle,
                         ChoiceRequestId{1},
                         f::kA,
                         {TargetDomain::OwnHand, 1, 1},
                         {c}};
  Require(
      MoveSelectedHandCards(game.state, choice, CardZone::Exhaust) ==
              ChoiceMoveResult::Moved &&
          game.Card(c).infection == 0 && player.piles.exhaust.back() == c,
      "Selected movement commits the same leaving-hand cleanup without a play penalty");
}

/***************************************************************************
  函数名称：CheckEdgeAndFatalInfection
  功    能：验证边与致命感染的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 guarded.Add、guarded.Card、Require。
 ***************************************************************************/
void CheckEdgeAndFatalInfection() {
  Game guarded(MonsterMechanic::None);
  auto& player = guarded.state.players.front();
  const auto first = guarded.Add(player.piles.hand);
  const auto second = guarded.Add(player.piles.hand);
  const auto last = guarded.Add(player.piles.hand);
  guarded.Card(first).infection = 3;
  player.block = 1;
  Require(
      StatusSystem::Apply(guarded.state, kActor, kActor, kCardIntangibleStatus,
                          1) == StatusResult::Changed &&
          guarded.Play(first, {kEnemy}) == PlayCardResult::Resolved &&
          player.hp == 49 && player.block == 0 &&
          guarded.Card(second).infection == 1 &&
          guarded.Card(last).infection == 0,
      "Ghost Form caps unblocked infection damage; edge spread never wraps even after the Doctor dies");

  Game fatal(MonsterMechanic::Infection, true);
  auto& dying = fatal.state.players.front();
  const auto lethal = fatal.Add(dying.piles.hand);
  fatal.Add(dying.piles.hand);
  const auto ally = fatal.Add(fatal.state.players.back().piles.hand, f::kB);
  dying.hp = 1;
  fatal.Card(lethal).infection = 2;
  fatal.Card(lethal).replay = 1;
  fatal.Play(lethal, {kEnemy});
  Require(
      dying.hp == 0 && fatal.state.players.back().isAlive() &&
          dying.piles.hand.empty() && fatal.state.enemies.front().hp == 300 &&
          fatal.Events<CardPlayedEvent>().size() == 1 &&
          fatal.Card(ally).infection == 0 &&
          fatal.Events<PlayerDiedEvent>().size() == 1,
      "Lethal infection cuts the original effect and replay without ending the survivor's fight");
}

/***************************************************************************
  函数名称：CheckPublicInfection
  功    能：验证公开感染的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 f::Setup、battle.start、Require。
 ***************************************************************************/
void CheckPublicInfection() {
  f::Registry registry;
  registry.enemy.monster = MonsterMechanic::Infection;
  registry.character.drawPerTurn = 3;
  registry.cards[0].base.retain = true;
  const auto setup =
      f::Setup({{f::kStrike, false}, {f::kStrike, false}, {f::kStrike, false}});
  BattleSystem battle(registry);
  const auto start = battle.start(setup);
  Require(!start.error && start.update.frame, "Public doctor opening");
  auto snapshot = start.update.frame->snapshot;
  const auto total = [](const auto& hand) {
    return std::accumulate(
        hand.begin(), hand.end(), 0,
        [](int sum, const auto& card) { return sum + card.infection; });
  };
  const auto& initial = snapshot.players[0].hand;
  Require(initial.size() == 3 && total(initial) == 2 &&
              battle.pileCards(f::kA, CardZone::Draw).empty(),
          "Host opening snapshot exposes exactly two infected instances");
  const auto zero =
      std::find_if(initial.begin(), initial.end(),
                   [](const auto& c) { return c.infection == 0; });
  Require(zero != initial.end(), "Expected one clean opening card");
  const auto end = battle.submit(
      f::kA, {snapshot.stamp, f::kA, CommandId{1}, 1, EndTurnCommand{}});
  Require(end.frame && !end.stopped, "Public normal draw completion");
  const auto& retained = end.frame->snapshot.players[0].hand;
  Require(
      retained.size() == 3 && total(retained) == 4 &&
          std::any_of(retained.begin(), retained.end(),
                      [zero](const auto& c) {
                        return c.id == zero->id && c.infection == 1;
                      }),
      "Retained infection persists across rounds and normal draw selects the last clean card");

  BattleSystem selecting(registry);
  const auto selectionStart = selecting.start(f::Setup(
      {{f::kChoice, false}, {f::kStrike, false}, {f::kStrike, false}}));
  Require(!selectionStart.error && selectionStart.update.frame,
          "Infection choice fixture starts");
  const auto& opening = selectionStart.update.frame->snapshot;
  const auto& hand = opening.players.front().hand;
  const auto action = std::find_if(
      hand.begin(), hand.end(),
      [](const auto& card) { return card.definition == f::kChoice; });
  Require(action != hand.end(), "Choice card in opening hand");
  const auto wait = selecting.submit(
      f::kA,
      {opening.stamp, f::kA, CommandId{1}, 1, PlayCardCommand{action->id, {}}});
  Require(wait.frame && wait.frame->snapshot.pendingChoice,
          "Infected hand choice suspends");
  const auto& choice = *wait.frame->snapshot.pendingChoice;
  const auto event = std::find_if(
      wait.frame->events.begin(), wait.frame->events.end(),
      [](const auto& item) {
        return std::holds_alternative<ChoiceRequestedEvent>(item.data);
      });
  Require(event != wait.frame->events.end(), "Missing public choice event");
  const auto& eventCards =
      std::get<ChoiceRequestedEvent>(event->data).choice.cardOptions;
  const auto& current = wait.frame->snapshot.players.front().hand;
  Require(current.size() == 2 && eventCards.size() == 2 &&
              choice.cardOptions.size() == 2,
          "Both public choices list the remaining hand");
  for (std::size_t i = 0; i < current.size(); ++i) {
    Require(current[i].id == eventCards[i].id &&
                current[i].id == choice.cardOptions[i].id &&
                current[i].infection == eventCards[i].infection &&
                current[i].infection == choice.cardOptions[i].infection,
            "Both public choices preserve exact current infection");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行怪物牌Mechanics相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckShatter();
    CheckInfection();
    CheckEdgeAndFatalInfection();
    CheckPublicInfection();
    std::cout << "[PASS] E05/E06 shuffle, Shatter, infection and public hand\n";
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] E05/E06: " << error.what() << '\n';
    return 1;
  }
  return 0;
}
