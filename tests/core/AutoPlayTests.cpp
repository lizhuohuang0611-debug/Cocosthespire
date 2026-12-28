/***************************************************************************
  文件名称：AutoPlayTests.cpp
  功    能：验证自动出牌相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 ActionExecutor、AutoPlaySystem、DrawSystem 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
// 真实执行器和核心牌效的独立回归，不依赖 B 的卡牌目录。
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/AutoPlaySystem.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "EventTestRegistry.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::battle;
namespace f = cts::test::event_fixture;
constexpr EntityId kActor{101}, kEnemy{201};

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；reason：触发处理的原因。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool condition, const char* reason) {
  if (!condition) throw std::runtime_error(reason);
}

/***************************************************************************
  函数名称：Self
  功    能：获取自身信息。
  输入参数：effect：当前效果。
  返 回 值：可由核心解释的基础效果规格。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
PrimitiveEffectSpec Self(PrimitiveEffect effect) {
  return {TargetBinding::Actor, std::move(effect)};
}

/***************************************************************************
  函数名称：Attack
  功    能：获取攻击信息。
  输入参数：damage：本次伤害。
  返 回 值：对应形态的费用和效果配置。
  说    明：供自动出牌相关用例使用。
 ***************************************************************************/
CardForm Attack(int damage) {
  CardForm form;
  form.cardClass = CardClass::Attack;
  form.playTargets = {TargetDomain::LivingEnemies, 1, 1};
  form.effects = {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                      DealDamageSpec{damage}}};
  return form;
}

/***************************************************************************
  类型名称：Game
  功    能：保存游戏相关的注册表、状态、执行器。
  说    明：通过 Player、Add、Play 提供相关操作。
 ***************************************************************************/
struct Game {
  f::Registry registry;
  BattleState state;
  ActionExecutor executor{state};

  /***************************************************************************
    函数名称：Game
    功    能：初始化 Game 对象。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 state.events.Enable、DrawSystem::SeedShuffleRandom。
   ***************************************************************************/
  Game() {
    state.stamp = {f::kBattle, 1, 0};
    state.phase = BattlePhase::PlayerAction;
    state.content = &registry;
    state.events.Enable(registry);
    auto& p = state.players.emplace_back();
    p.player = f::kA;
    p.entity = kActor;
    p.hp = p.maxHp = 50;
    p.energy = 3;
    DrawSystem::SeedShuffleRandom(p, 2026, 0);
    auto& enemy = state.enemies.emplace_back();
    enemy.entity = kEnemy;
    enemy.hp = enemy.maxHp = 100;
  }

  /***************************************************************************
    函数名称：Player
    功    能：计算玩家状态中的玩家。
    输入参数：无。
    返 回 值：玩家状态的引用。
    说    明：以 state.players.front() 为依据。
   ***************************************************************************/
  PlayerState& Player() { return state.players.front(); }

  /***************************************************************************
    函数名称：Add
    功    能：向游戏添加卡牌形态。
    输入参数：form：卡牌当前形态，默认为 {}；zone：指定的牌区，默认为 CardZone::Hand；
              replay：回放，默认为 0。
    返 回 值：对应的卡牌实例编号。
    说    明：处理过程中调用 Player。
   ***************************************************************************/
  CardInstanceId Add(CardForm form = {}, CardZone zone = CardZone::Hand,
                     int replay = 0) {
    const auto id = CardInstanceId{state.nextCardInstanceId++};
    CardDefinition definition{};
    definition.id = CardDefinitionId{
        static_cast<std::uint32_t>(100 + registry.cards.size())};
    definition.base = std::move(form);
    state.cardInstances.push_back({id, definition.id, f::kA, false, replay});
    registry.cards.push_back(std::move(definition));
    auto& piles = Player().piles;
    auto& dest = zone == CardZone::Hand   ? piles.hand
                 : zone == CardZone::Draw ? piles.draw
                                          : piles.discard;
    dest.push_back(id);
    return id;
  }

  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：id：卡牌实例编号；targets：按选择顺序提供的目标集合，默认为 {}；after：变化后的数据，
              按值移交所有权，默认为 nullptr。
    返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
    说    明：处理过程中调用 Require、PlayCardSystem::TryPlay、registry.findCard。
   ***************************************************************************/
  PlayCardResult Play(CardInstanceId id, std::vector<EntityId> targets = {},
                      std::unique_ptr<GameAction> after = nullptr) {
    const auto it =
        std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                     [id](const auto& card) { return card.id == id; });
    Require(it != state.cardInstances.end(), "missing test card");
    return PlayCardSystem::TryPlay(executor, f::kA, id,
                                   *registry.findCard(it->definition), targets,
                                   &registry, std::move(after));
  }

  /***************************************************************************
    函数名称：Auto
    功    能：自动。
    输入参数：spec：待解释的效果规格，默认为 {}。
    返 回 值：无。
    说    明：处理过程中调用 MakeAutoPlayAction、Require、executor.runUntilBlocked。
   ***************************************************************************/
  void Auto(AutoPlaySpec spec = {}) {
    executor.begin(MakeAutoPlayAction(kActor, spec, registry));
    Require(executor.runUntilBlocked() == ExecutorState::Idle &&
                !executor.lastFault(),
            "auto root must finish in the original executor");
  }

  /***************************************************************************
    函数名称：Events
    功    能：获取事件信息。
    输入参数：无。
    返 回 值：E列表。
    说    明：处理过程中调用 state.events.BuildBatch。
   ***************************************************************************/
  template <class E>
  std::vector<E> Events() const {
    std::vector<E> result;
    for (const auto& event : state.events.BuildBatch(state.stamp)) {
      if (const auto* data = std::get_if<E>(&event.data))
        result.push_back(*data);
    }
    return result;
  }

  /***************************************************************************
    函数名称：CheckZones
    功    能：验证牌区的处理结果。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 pile->begin、pile->end、Require。
   ***************************************************************************/
  void CheckZones() const {
    std::vector<CardInstanceId> ids;
    for (const auto& player : state.players) {
      const auto& p = player.piles;
      for (const auto* pile :
           {&p.draw, &p.hand, &p.resolving, &p.discard, &p.exhaust}) {
        ids.insert(ids.end(), pile->begin(), pile->end());
      }
    }
    Require(ids.size() == state.cardInstances.size(), "orphaned zone entry");
    for (const auto& card : state.cardInstances) {
      Require(std::count(ids.begin(), ids.end(), card.id) == 1,
              "instance must have one zone");
    }
  }
};

/***************************************************************************
  函数名称：PaidReplay
  功    能：已支付回放。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、Self、game.Add。
 ***************************************************************************/
void PaidReplay() {
  Game game;
  auto& p = game.Player();
  p.freeAttacks = 1;
  p.replayAttacks = 2;
  CardTriggerSpec trigger{CardTiming::Played, CardResponse::Block, 2};
  trigger.filter = CardClass::Attack;
  trigger.interval = 2;
  p.triggers.push_back({trigger});
  CardForm form;
  form.cardClass = CardClass::Attack;
  form.xCost = true;
  form.effects = {Self(PayHpSpec{2}), Self(GainEnergySpec{1}),
                  PrimitiveEffectSpec{TargetBinding::RandomLivingEnemy,
                                      RepeatedAttackSpec{RepeatSource::X, 1}}};
  const auto id = game.Add(form, CardZone::Hand, 2);
  Require(game.Play(id) == PlayCardResult::Resolved, "X attack resolves");
  Require(p.energy == 4 && p.hp == 48 && p.block == 4 && p.replayAttacks == 1 &&
              p.freeAttacks == 1,
          "X paid once; single HP cost, class replay and trigger intervals");
  Require(game.state.enemies[0].hp == 88 && p.playDamage.size() == 3 &&
              p.roundHistory.attacksPlayed == 4 &&
              p.battleHistory.cardsPlayed == 4 &&
              p.battleHistory.attacksPlayed == 4 &&
              p.roundHistory.hpLossCount == 1,
          "four plays, twelve hits with original X; per-play hit history");
  const auto plays = game.Events<CardPlayedEvent>();
  Require(
      plays.size() == 4 && plays.front().card.energyCost == 3 &&
          std::all_of(plays.begin() + 1, plays.end(),
                      [id](const auto& event) {
                        return event.card.id == id &&
                               event.card.energyCost == 0;
                      }) &&
          game.Events<CardMovedEvent>().size() == 1 &&
          game.state.cardInstances[0].replay == 2 &&
          p.piles.discard == std::vector<CardInstanceId>{id},
      "one card move, one payment, persistent replay and four event records");
  game.CheckZones();
}

/***************************************************************************
  函数名称：FreeAndExhaust
  功    能：免费与消耗。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、Self、game.Add。
 ***************************************************************************/
void FreeAndExhaust() {
  Game game;
  auto& p = game.Player();
  p.energy = 0;
  p.freeSkills = p.replaySkills = 2;
  p.triggers.push_back(
      {CardTriggerSpec{CardTiming::Exhausted, CardResponse::Block, 3}});
  CardForm skill;
  skill.cardClass = CardClass::Skill;
  skill.energyCost = 4;
  skill.energyOnExhaust = 2;
  skill.effects = {Self(GainBlockSpec{2})};
  const auto card = game.Add(skill);
  auto& instance = game.state.cardInstances.front();
  instance.exhaustOnPlay = true;
  instance.costChanges.push_back(
      {CardChange::CostFree, ChangeDuration::NextPlay, 0});
  Require(game.Play(card, {kEnemy}) == PlayCardResult::InvalidTarget &&
              p.freeSkills == 2 && p.replaySkills == 2 &&
              !instance.costChanges.empty(),
          "failed preflight must not spend free or replay grants");
  Require(game.Play(card) == PlayCardResult::Resolved && p.block == 7 &&
              p.energy == 2 && p.freeSkills == 1 && p.replaySkills == 1 &&
              instance.costChanges.empty() &&
              p.roundHistory.skillsPlayed == 2 &&
              p.battleHistory.skillsPlayed == 2 &&
              p.roundHistory.cardsExhausted == 1 &&
              p.piles.exhaust == std::vector<CardInstanceId>{card},
          "free skill replays once, then exhausts and triggers exactly once");
  game.CheckZones();
}

/***************************************************************************
  函数名称：DeadTarget
  功    能：死亡目标。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、random.discard、game.Add。
 ***************************************************************************/
void DeadTarget() {
  Game game;
  auto& p = game.Player();
  game.state.enemies[0].hp = 3;
  auto second = game.state.enemies.front();
  second.entity = EntityId{202};
  game.state.enemies.push_back(second);
  auto random = p.effectRandom;
  random.discard(1);  // 两个候选只在首次选敌时取一次。
  for (int i = 0; i < 3; ++i) game.Add({}, CardZone::Draw);
  auto attack = Attack(3);
  attack.energyCost = 9;
  attack.effects.push_back(Self(DrawCardsSpec{1}));
  attack.effects.push_back(Self(GainBlockSpec{1}));
  game.Add(attack, CardZone::Draw, 2);
  game.Auto();
  Require(
      p.effectRandom == random &&
          game.state.enemies[0].hp + game.state.enemies[1].hp == 3 &&
          p.block == 3 && p.energy == 3 && p.piles.hand.size() == 3 &&
          p.roundHistory.cardsPlayed == 3 && p.roundHistory.extraDrawn == 3 &&
          game.Events<CardDrawnEvent>().size() == 3 &&
          game.Events<PileReshuffledEvent>().empty(),
      "dead target is not replaced; independent draws and block still run on every replay");
  game.CheckZones();
}

/***************************************************************************
  函数名称：AutoChoiceAndParentX
  功    能：自动选择与父级X值。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、game.Add、Self。
 ***************************************************************************/
void AutoChoiceAndParentX() {
  Game game;
  auto& p = game.Player();
  p.energy = 2;
  const auto first = game.Add();
  const auto second = game.Add();
  CardForm root;
  root.xCost = true;
  root.cardClass = CardClass::Skill;
  root.effects = {Self(GainEnergySpec{3}), Self(AutoPlaySpec{1, true, true}),
                  PrimitiveEffectSpec{TargetBinding::AllLivingEnemies,
                                      RepeatedAttackSpec{RepeatSource::X, 10}}};
  const auto parent = game.Add(root);
  const auto untouched = game.Add({}, CardZone::Draw);
  CardForm block;
  block.effects = {Self(GainBlockSpec{4})};
  const auto last = game.Add(block, CardZone::Draw);
  block.cardClass = CardClass::Power;
  game.Add(block, CardZone::Draw);
  CardForm choose;
  choose.cardClass = CardClass::Attack;
  choose.xCost = true;
  choose.effects = {
      Self(PayHpSpec{1}),
      Self(RequestChoiceSpec{{TargetDomain::OwnHand, 1, 1}}),
      PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                          MoveChosenCardsSpec{CardZone::Discard}},
      Self(GainEnergySpec{1}),
      PrimitiveEffectSpec{TargetBinding::AllLivingEnemies,
                          RepeatedAttackSpec{RepeatSource::X, 1}}};
  const auto child = game.Add(choose, CardZone::Draw, 1);
  Require(game.Play(parent) == PlayCardResult::WaitingForChoice &&
              game.executor.hasPlayContinuation() &&
              p.piles.resolving == std::vector<CardInstanceId>{parent, child} &&
              !p.resolvingHandIndex && p.xValue == 3 && p.paidEnergy == 0 &&
              p.energy == 3 && p.hp == 49,
          "auto child suspends with its own X and no fake hand index");
  game.CheckZones();
  const auto request = game.executor.pendingChoice().value().request;
  const auto invalid = PlayCardSystem::Resume(game.executor, f::kBattle,
                                              request, f::kA, {parent});
  Require(invalid.reply == ChoiceReplyResult::InvalidOption && !invalid.play &&
              p.hp == 49,
          "invalid choice leaves child suspended without repaying");
  const auto reply = PlayCardSystem::Resume(game.executor, f::kBattle, request,
                                            f::kA, {first});
  Require(reply.play == PlayCardResult::WaitingForChoice && p.xValue == 3 &&
              p.energy == 4 && p.playDamage.empty() && p.hp == 49,
          "replay reopens choice with fixed X and fresh damage");
  const auto next = game.executor.pendingChoice().value().request;
  Require(next != request &&
              PlayCardSystem::Resume(game.executor, f::kBattle, next, f::kA,
                                     {second})
                      .play == PlayCardResult::Resolved &&
              game.executor.canBegin(),
          "resume completes original root");
  Require(
      game.state.enemies[0].hp == 74 && p.block == 8 && p.energy == 5 &&
          p.piles.draw == std::vector<CardInstanceId>{untouched} &&
          p.piles.resolving.empty() &&
          p.piles.exhaust == std::vector<CardInstanceId>{child, last} &&
          p.piles.discard ==
              std::vector<CardInstanceId>{first, second, parent} &&
          p.roundHistory.cardsPlayed == 5 && p.roundHistory.powersPlayed == 1 &&
          p.roundHistory.cardsExhausted == 2 &&
          p.roundHistory.cardsDiscarded == 2 &&
          game.Events<CardDrawnEvent>().empty(),
      "auto uses X+1, restores parent X, consumes only actual cards and leaves powers out");
  game.CheckZones();
}

/***************************************************************************
  函数名称：IllegalAttempts
  功    能：非法尝试。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、game.Add、Attack。
 ***************************************************************************/
void IllegalAttempts() {
  Game game;
  auto& p = game.Player();
  p.hp = 1;
  p.freeAttacks = p.replayAttacks = 1;
  const auto random = p.effectRandom;
  auto enemy = game.state.enemies.front();
  enemy.entity = EntityId{202};
  game.state.enemies.push_back(enemy);
  const auto bottom = game.Add({}, CardZone::Draw);
  CardForm form;
  form.playTargets = {TargetDomain::OtherLivingPlayers, 1, 1};
  const auto no_target = game.Add(form, CardZone::Draw);
  form = Attack(7);
  form.playCondition = PlayCondition::OwnDrawEmpty;
  const auto condition = game.Add(form, CardZone::Draw);
  form = Attack(9);
  form.effects.insert(form.effects.begin(), Self(PayHpSpec{2}));
  const auto costly = game.Add(form, CardZone::Draw);
  form = {};
  form.unplayable = true;
  const auto unplayable = game.Add(form, CardZone::Draw);
  game.Auto({4, false, true});
  Require(
      p.piles.draw == std::vector<CardInstanceId>{bottom} &&
          p.piles.discard == std::vector<CardInstanceId>{unplayable, costly,
                                                         condition,
                                                         no_target} &&
          !p.roundHistory.cardsPlayed && p.hp == 1 && p.piles.exhaust.empty() &&
          p.freeAttacks == 1 && p.replayAttacks == 1 &&
          p.effectRandom == random && game.Events<CardPlayedEvent>().empty() &&
          game.Events<CardDrawnEvent>().empty(),
      "failed attempts discard in top order without RNG, payments, replacement or force exhaust");
  game.CheckZones();
}

/***************************************************************************
  函数名称：ShuffleAndFullHand
  功    能：洗牌与已满手牌。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、game.Add、Self。
 ***************************************************************************/
void ShuffleAndFullHand() {
  Game game;
  auto& p = game.Player();
  game.state.phase = BattlePhase::NextRound;
  for (std::size_t i = 0; i < CardPiles::kMaxHandSize; ++i) game.Add();
  p.triggers.push_back(
      {CardTriggerSpec{CardTiming::Shuffled, CardResponse::Energy, 1}});
  CardForm card;
  card.energyCost = 9;
  card.effects = {Self(GainBlockSpec{1})};
  const auto id = game.Add(card, CardZone::Draw);
  game.Auto({2, false, false});
  Require(
      p.block == 2 && p.energy == 4 &&
          p.piles.hand.size() == CardPiles::kMaxHandSize &&
          p.piles.draw.empty() &&
          p.piles.discard == std::vector<CardInstanceId>{id} &&
          p.roundHistory.cardsPlayed == 2 && !p.roundHistory.normalDrawn &&
          !p.roundHistory.extraDrawn && game.Events<CardDrawnEvent>().empty() &&
          game.Events<PileReshuffledEvent>().size() == 1,
      "full hand does not block auto at round start; exactly one on-demand shuffle and trigger");
  const auto other = game.Add({}, CardZone::Draw);
  Require(DrawSystem::ShuffleDiscard(game.state, f::kA) ==
                  ShuffleResult::Shuffled &&
              p.piles.discard.empty() && p.piles.draw.size() == 2 &&
              std::find(p.piles.draw.begin(), p.piles.draw.end(), other) !=
                  p.piles.draw.end() &&
              game.Events<PileReshuffledEvent>().back().count == 1,
          "mix existing draw and discard");
  const auto random = p.shuffleRandom;
  Require(
      DrawSystem::ShuffleDiscard(game.state, f::kA) == ShuffleResult::Skipped &&
          p.shuffleRandom == random &&
          game.Events<PileReshuffledEvent>().size() == 2,
      "empty discard does not reshuffle");
  game.CheckZones();
}

/***************************************************************************
  函数名称：RoundAutoPlay
  功    能：轮次自动出牌。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、game.Add、Self。
 ***************************************************************************/
void RoundAutoPlay() {
  // 首席位洗牌时先检索再自动打出。付血致死只结束本人的子计划，队友仍须完成准备。
  Game game;
  game.state.phase = BattlePhase::Initialization;
  game.state.stamp.round = 0;
  auto& ally = game.state.players.emplace_back();
  ally.player = f::kB;
  ally.entity = EntityId{102};
  ally.hp = ally.maxHp = 20;
  auto& p = game.Player();
  p.hp = 1;
  p.triggers.push_back(
      {CardTriggerSpec{CardTiming::AfterDraw, CardResponse::AutoPlay, 2}});
  p.triggers.push_back(
      {CardTriggerSpec{CardTiming::Shuffled, CardResponse::DrawOnShuffle, 1}});
  const auto picked = game.Add({}, CardZone::Discard);
  CardForm burn;
  burn.effects = {Self(PayHpSpec{1}), Self(GainBlockSpec{8})};
  const auto played = game.Add(burn, CardZone::Discard);
  TurnConfig config;
  config.seats = {{f::kA, 3, 0}, {f::kB, 5, 0}};
  config.enemies = {{kEnemy, 0}};
  config.cards = game.registry.cards;
  config.registry = &game.registry;
  TurnManager turns(game.executor, std::move(config));
  Require(turns.StartFirstRound() == TurnResult::WaitingForInput &&
              !game.executor.hasPlayContinuation() &&
              !p.roundHistory.cardsPlayed,
          "shuffle choice suspends round before consuming first attempt");
  const auto request = game.executor.pendingChoice().value().request;
  const auto reply = turns.ResumePlay(f::kBattle, request, f::kA, {picked});
  const auto events = game.Events<CardPlayedEvent>();
  Require(reply.play == PlayCardResult::Resolved &&
              game.state.phase == BattlePhase::PlayerAction && p.hp == 0 &&
              p.block == 0 && ally.energy == 5 && events.size() == 1 &&
              events.front().card.id == played &&
              game.Events<CardDrawnEvent>().empty() && game.executor.canBegin(),
          "round resumes at new top, then survives death of first seat");
  game.CheckZones();
}

/***************************************************************************
  函数名称：NestedTriggers
  功    能：嵌套触发器。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、Self、game.Add。
 ***************************************************************************/
void NestedTriggers() {
  Game game;
  auto& p = game.Player();
  p.triggers.push_back(
      {CardTriggerSpec{CardTiming::Played, CardResponse::Block, 1}});
  CardForm parent;
  parent.effects = {
      Self(CardTriggerSpec{CardTiming::Played, CardResponse::Block, 2}),
      Self(AutoPlaySpec{})};
  CardForm child;
  child.cardClass = CardClass::Power;
  child.effects = {
      Self(CardTriggerSpec{CardTiming::Played, CardResponse::Block, 5})};
  const auto outer = game.Add(parent);
  game.Add(child, CardZone::Draw);
  Require(
      game.Play(outer) == PlayCardResult::Resolved && p.executionNumber == 0 &&
          p.battleHistory.cardsPlayed == 2 && p.block == 4,
      "preexisting trigger sees two plays; parent grant sees child only; child grant sees neither");
  const auto next = game.Add();
  Require(
      game.Play(next) == PlayCardResult::Resolved && p.block == 12 &&
          p.executionNumber == 0,
      "nested grants count subsequent plays and leave no active execution number");
  game.CheckZones();
}

/***************************************************************************
  函数名称：PowerAndVictory
  功    能：能力与胜利。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、Self、game.Add。
 ***************************************************************************/
void PowerAndVictory() {
  Game game;
  auto& p = game.Player();
  CardForm power;
  power.cardClass = CardClass::Power;
  power.effects = {
      Self(CardTriggerSpec{CardTiming::Played, CardResponse::Block, 2})};
  const auto id = game.Add(power, CardZone::Hand, 1);
  Require(game.Play(id) == PlayCardResult::Resolved && p.block == 2 &&
              p.battleHistory.powersPlayed == 2 &&
              game.state.cardInstances.empty() &&
              game.Events<CardMovedEvent>().empty(),
          "power applies twice then retires without a fake move");
  const auto ordinary = game.Add();
  Require(game.Play(ordinary) == PlayCardResult::Resolved && p.block == 6 &&
              !p.roundHistory.cardsDiscarded && !p.roundHistory.cardsExhausted,
          "installed powers survive original instance removal");
  game.CheckZones();

  for (bool inner_power : {true, false}) {
    Game win;
    auto& owner = win.Player();
    CardForm root;
    root.cardClass = inner_power ? CardClass::Skill : CardClass::Power;
    root.exhaustOnPlay = inner_power;
    root.effects = {Self(AutoPlaySpec{2}), Self(GainEnergySpec{10})};
    const auto outer = win.Add(root, CardZone::Hand, 2);
    const auto unused = win.Add({}, CardZone::Draw);
    auto kill = Attack(100);
    kill.cardClass = inner_power ? CardClass::Power : CardClass::Attack;
    kill.exhaustOnPlay = !inner_power;
    kill.energyOnExhaust = 4;
    const auto inner = win.Add(kill, CardZone::Draw, 2);
    Require(win.Play(outer) == PlayCardResult::VictoryLocked &&
                win.executor.canBegin() && owner.piles.resolving.empty() &&
                !owner.resolvingCard && owner.energy == 3 &&
                owner.piles.exhaust ==
                    std::vector<CardInstanceId>{inner_power ? outer : inner} &&
                owner.piles.draw == std::vector<CardInstanceId>{unused} &&
                owner.piles.discard.empty() &&
                owner.battleHistory.cardsPlayed == 2 &&
                owner.battleHistory.cardsExhausted == 1 &&
                win.state.cardInstances.size() == 2,
            "victory unwinds both cards without replay or triggers");
    win.CheckZones();
  }

  Game after;
  const auto finished = after.Add();
  auto kill = Attack(100);
  kill.cardClass = CardClass::Power;
  after.Add(kill, CardZone::Draw);
  Require(after.Play(finished, {},
                     MakeAutoPlayAction(kActor, {}, after.registry)) ==
                  PlayCardResult::VictoryLocked &&
              after.Player().piles.discard ==
                  std::vector<CardInstanceId>{finished} &&
              after.state.cardInstances.size() == 1,
          "victory in after-finish must not finalize root twice");
  after.CheckZones();
}

/***************************************************************************
  函数名称：DeathAndEmptyPiles
  功    能：死亡与空牌堆。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、Self、game.Add。
 ***************************************************************************/
void DeathAndEmptyPiles() {
  for (bool coop : {false, true}) {
    Game game;
    if (coop) {
      auto& ally = game.state.players.emplace_back();
      ally.player = f::kB;
      ally.entity = EntityId{102};
      ally.hp = ally.maxHp = 10;
    }
    auto& p = game.Player();
    p.hp = 2;
    CardForm root;
    root.effects = {Self(AutoPlaySpec{}), Self(GainBlockSpec{8})};
    const auto id = game.Add(root);
    auto child = Attack(50);
    child.effects.insert(child.effects.begin(), Self(PayHpSpec{2}));
    game.Add(child, CardZone::Draw, 1);
    Require(game.Play(id) == (coop ? PlayCardResult::ActorDied
                                   : PlayCardResult::Defeat) &&
                p.hp == 0 && p.block == 0 && p.piles.resolving.empty() &&
                !p.resolvingCard && game.state.cardInstances.empty() &&
                game.state.enemies[0].hp == 100 && game.executor.canBegin(),
            "lethal auto cost cancels child and parent without stale cleanup");
    game.CheckZones();
  }
  Game empty;
  empty.Auto({3});
  Require(empty.state.events.BuildBatch(empty.state.stamp).empty(),
          "both piles empty stops immediately");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行自动出牌相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    PaidReplay();
    FreeAndExhaust();
    DeadTarget();
    AutoChoiceAndParentX();
    IllegalAttempts();
    ShuffleAndFullHand();
    RoundAutoPlay();
    NestedTriggers();
    PowerAndVictory();
    DeathAndEmptyPiles();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "AutoPlayTests: " << error.what() << '\n';
    return 1;
  }
}
