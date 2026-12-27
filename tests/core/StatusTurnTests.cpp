/***************************************************************************
  文件名称：StatusTurnTests.cpp
  功    能：验证 P4 状态与四个钩子时机在真实 P3 回合链中的顺序。
  调用关系：TestMain 调用 runStatusTurnTests。
  说    明：配置为测试专用；使用真实 TurnManager、P1 出牌和 P2 抽牌。
 ***************************************************************************/
#include <cstdint>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using battle::ActionExecutor;
using battle::ApplyStatusSpec;
using battle::BattlePhase;
using battle::BattleState;
using battle::CardDefinition;
using battle::CardDefinitionId;
using battle::CardInstanceId;
using battle::DrawCardsSpec;
using battle::DrawSystem;
using battle::EnemyState;
using battle::EntityId;
using battle::GainBlockSpec;
using battle::HookPoint;
using battle::HookSpec;
using battle::PlayCardResult;
using battle::PlayerId;
using battle::PlayerState;
using battle::PrimitiveEffect;
using battle::PrimitiveEffectSpec;
using battle::StatusSystem;
using battle::TargetBinding;
using battle::TargetDomain;
using battle::TurnConfig;
using battle::TurnManager;
using battle::TurnResult;
using battle::kPoisonStatus;
using battle::kStrengthStatus;
using battle::kWeakStatus;
constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kActor{101};
constexpr EntityId kPartner{102};
constexpr EntityId kEnemy{201};
constexpr EntityId kEnemy2{202};
constexpr CardDefinitionId kCardDef{1};
constexpr CardInstanceId kCardA{11};
constexpr CardInstanceId kCardB{21};

/***************************************************************************
  函数名称：MakeBattle
  功    能：构造两席位、两敌人与各一张普通牌。
  输入参数：无。
  返 回 值：轮次 1 的玩家行动状态。
  说    明：初始随机流已独立初始化；HP 40，格挡 0。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  state.stamp.round = 1;
  PlayerState a;
  a.player = kA;
  a.entity = kActor;
  a.hp = a.maxHp = 40;
  a.energy = 1;
  a.piles.hand = {kCardA};
  PlayerState b = a;
  b.player = kB;
  b.entity = kPartner;
  b.piles.hand = {kCardB};
  DrawSystem::SeedShuffleRandom(a, 42, 0);
  DrawSystem::SeedShuffleRandom(b, 42, 1);
  state.players = {a, b};
  EnemyState enemy;
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = 40;
  EnemyState second = enemy;
  second.entity = kEnemy2;
  state.enemies = {enemy, second};
  state.cardInstances = {{kCardA, kCardDef, kA, false},
                         {kCardB, kCardDef, kB, false}};
  return state;
}

/***************************************************************************
  函数名称：MakeConfig
  功    能：创建两位玩家基础能量和固定敌人测试配置。
  输入参数：无。
  返 回 值：两敌人攻击 5/7、轮初抽牌 0、普通防御牌定义。
  说    明：独立用例可添加钩子或修改配置。
 ***************************************************************************/
TurnConfig MakeConfig() {
  TurnConfig config;
  config.seats = {{kA, 3, 0}, {kB, 4, 0}};
  config.enemies = {{kEnemy, 5}, {kEnemy2, 7}};
  CardDefinition card;
  card.id = kCardDef;
  card.base.energyCost = 1;
  card.base.playTargets = {TargetDomain::None, 0, 0};
  card.base.effects = {
      PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{1}}};
  config.cards = {card};
  return config;
}

/***************************************************************************
  函数名称：Register
  功    能：向测试配置添加一条指定时机的 Actor 效果钩子。
  输入参数：config、owner、point、effect：效果规格。
  返 回 值：无。
  说    明：测试统一使用优先级 0；排序测试由 StatusTests 完成。
 ***************************************************************************/
void Register(TurnConfig& config, EntityId owner, HookPoint point,
              PrimitiveEffect effect) {
  config.hooks.push_back(
      {owner,
       HookSpec{
           point, 0, {PrimitiveEffectSpec{TargetBinding::Actor, effect}}}});
}
}  // namespace

/***************************************************************************
  函数名称：runStatusTurnTests
  功    能：检查状态、死亡和四个触发点的完整回合时序。
  输入参数：无。
  返 回 值：全部通过时 true。
  说    明：不通过手动改阶段模拟动作结算；使用 TurnManager 入口。
 ***************************************************************************/
bool runStatusTurnTests() {
  bool passed = true;
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    state.phase = BattlePhase::Initialization;
    state.stamp.round = 0;
    for (auto& player : state.players) {
      player.piles.draw.swap(player.piles.hand);
    }
    Register(config, kActor, HookPoint::BattleStarted,
             ApplyStatusSpec{kStrengthStatus, 2});
    Register(config, kActor, HookPoint::TurnStarting, DrawCardsSpec{1});
    Register(config, kPartner, HookPoint::TurnStarting, GainBlockSpec{3});
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    passed =
        check(turns.StartFirstRound() == TurnResult::Advanced &&
                  state.stamp.round == 1 &&
                  state.phase == BattlePhase::PlayerAction &&
                  StatusSystem::Stacks(state, kActor, kStrengthStatus) == 2 &&
                  state.players[0].piles.hand ==
                      std::vector<CardInstanceId>{kCardA} &&
                  state.players[1].block == 3 && state.players[1].energy == 4,
              "P4 turn: battle-start and turn-start hooks run before open") &&
        passed;
  }
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    // A 原有 1 张手牌。结束钩子从 draw 抽一张，然后两张均须被弃置。
    const CardInstanceId extra{12};
    state.players[0].piles.draw.push_back(extra);
    state.cardInstances.push_back({extra, kCardDef, kA, false});
    Register(config, kActor, HookPoint::TurnEnding, DrawCardsSpec{1});
    StatusSystem::Apply(state, kEnemy, kActor, kWeakStatus, 1);
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    passed = check(turns.EndTurn(kA) == TurnResult::Applied &&
                       state.players[0].piles.hand.size() == 1 &&
                       state.players[0].piles.draw.size() == 1 &&
                       StatusSystem::Stacks(state, kActor, kWeakStatus) == 1,
                   "P4 turn: Ready does not trigger hooks or decay") &&
             passed;
    passed =
        check(
            turns.EndTurn(kB) == TurnResult::Advanced &&
                state.players[0].piles.hand.empty() &&
                state.players[0].piles.discard ==
                    std::vector<CardInstanceId>{kCardA, extra} &&
                StatusSystem::Stacks(state, kActor, kWeakStatus) == 0,
            "P4 turn: ending hook draw precedes discard; timed status decays") &&
        passed;
  }
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    state.enemies[0].hp = 2;
    state.enemies[0].block = 20;
    StatusSystem::Apply(state, kActor, kEnemy, kPoisonStatus, 3);
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    turns.EndTurn(kA);
    passed = check(turns.EndTurn(kB) == TurnResult::Advanced &&
                       state.enemies[0].hp == 0 && state.players[0].hp == 33 &&
                       state.enemies[1].hp == 40 && state.stamp.round == 2,
                   "P4 turn: poison kills first enemy; only second attacks") &&
             passed;
  }
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    state.enemies[0].hp = state.enemies[1].hp = 1;
    StatusSystem::Apply(state, kActor, kEnemy, kPoisonStatus, 1);
    StatusSystem::Apply(state, kPartner, kEnemy2, kPoisonStatus, 1);
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    turns.EndTurn(kA);
    passed = check(turns.EndTurn(kB) == TurnResult::VictoryLocked &&
                       state.phase == BattlePhase::VictorySettlement &&
                       state.stamp.round == 1 && state.players[0].hp == 40,
                   "P4 turn: poison victory cancels attacks and next round") &&
             passed;
  }
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    config.enemies[0].attack = config.enemies[1].attack = 0;
    config.seats[0].drawPerTurn = config.seats[1].drawPerTurn = 1;
    state.players[0].hp = 2;
    StatusSystem::Apply(state, kEnemy, kActor, kPoisonStatus, 3);
    Register(config, kActor, HookPoint::TurnStarting, GainBlockSpec{9});
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    turns.EndTurn(kA);
    passed =
        check(
            turns.EndTurn(kB) == TurnResult::Advanced &&
                state.players[0].hp == 0 && state.players[0].ready &&
                state.players[0].piles.hand.empty() &&
                state.players[0].block == 0 &&
                state.players[1].piles.hand ==
                    std::vector<CardInstanceId>{kCardB} &&
                state.players[1].energy == 4 && state.stamp.round == 2,
            "P4 turn: player poison death skips own preparation, partner continues") &&
        passed;
  }
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    config.enemies[0].attack = config.enemies[1].attack = 0;
    state.players[0].hp = state.players[1].hp = 1;
    StatusSystem::Apply(state, kEnemy, kActor, kPoisonStatus, 2);
    StatusSystem::Apply(state, kEnemy2, kPartner, kPoisonStatus, 2);
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    turns.EndTurn(kA);
    passed =
        check(
            turns.EndTurn(kB) == TurnResult::Defeat &&
                state.phase == BattlePhase::Defeat &&
                state.players[0].hp == 0 && state.players[1].hp == 0,
            "P4 turn: all players die in round-start poison, no open phase") &&
        passed;
  }
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    config.enemies[1].attack = 0;
    StatusSystem::Apply(state, kEnemy, kEnemy, kStrengthStatus, 3);
    StatusSystem::Apply(state, kActor, kEnemy, kWeakStatus, 1);
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    turns.EndTurn(kA);
    passed =
        check(turns.EndTurn(kB) == TurnResult::Advanced &&
                  state.players[0].hp == 34 &&
                  StatusSystem::Stacks(state, kEnemy, kStrengthStatus) == 3 &&
                  StatusSystem::Stacks(state, kEnemy, kWeakStatus) == 0,
              "P4 turn: enemy attack uses statuses then timed decay") &&
        passed;
  }
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    Register(config, kActor, HookPoint::CardResolved, DrawCardsSpec{1});
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    passed =
        check(turns.TryPlay(kA, kCardA, {}) == PlayCardResult::Resolved &&
                  state.players[0].energy == 0 && state.players[0].block == 1 &&
                  state.players[0].piles.hand ==
                      std::vector<CardInstanceId>{kCardA} &&
                  state.players[0].piles.resolving.empty() &&
                  state.players[0].piles.discard.empty(),
              "P4 turn: CardResolved sees card after finish, draws it back") &&
        passed;
    passed = check(turns.TryPlay(kA, kCardA, {}) ==
                           PlayCardResult::InsufficientEnergy &&
                       state.players[0].block == 1 &&
                       state.players[0].piles.hand.size() == 1,
                   "P4 turn: rejected play does not fire CardResolved") &&
             passed;
  }
  return passed;
}
}  // namespace cts::test
