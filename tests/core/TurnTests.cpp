/***************************************************************************
  文件名称：TurnTests.cpp
  功    能：验证格挡、首轮、Ready/撤销、统一清理、敌人顺序和新一轮。
  调用关系：由 TestMain 调用 runTurnTests；所有用例使用独立状态。
  说    明：不依赖正式内容库；测试的敌人配置只用于固定攻击原型。
 ***************************************************************************/
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/EffectResolver.h"
#include "Battle/Systems/TurnManager.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using battle::ActionExecutor;
using battle::ActionFault;
using battle::ActionFaultCode;
using battle::BattleOutcome;
using battle::BattlePhase;
using battle::BattleState;
using battle::CardDefinition;
using battle::CardDefinitionId;
using battle::CardInstanceId;
using battle::EffectResolver;
using battle::EffectSpec;
using battle::EnemyState;
using battle::EntityId;
using battle::ExecutorState;
using battle::GainBlockAction;
using battle::GainBlockSpec;
using battle::GameAction;
using battle::PlayerId;
using battle::PlayerState;
using battle::PrimitiveEffectSpec;
using battle::TargetBinding;
using battle::TurnConfig;
using battle::TurnManager;
using battle::TurnResult;

constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kActor{101};
constexpr EntityId kPartner{102};
constexpr EntityId kEnemy{201};
constexpr EntityId kEnemy2{202};
constexpr CardDefinitionId kNormal{1};
constexpr CardDefinitionId kRetain{2};
constexpr CardInstanceId kNormalA{11};
constexpr CardInstanceId kRetainA{12};
constexpr CardInstanceId kNormalB{21};

/***************************************************************************
  函数名称：MakeBattle
  功    能：创建两名玩家、两个敌人及三张测试手牌。
  输入参数：无。
  返 回 值：轮次 1 的 PlayerAction 状态。
  说    明：A 的普通牌、升级保留牌及 B 的普通牌归属独立。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  state.stamp.round = 1;
  PlayerState a;
  a.player = kA;
  a.entity = kActor;
  a.hp = a.maxHp = 50;
  a.energy = 1;
  a.block = 3;
  a.piles.hand = {kNormalA, kRetainA};
  PlayerState b = a;
  b.player = kB;
  b.entity = kPartner;
  b.block = 2;
  b.piles.hand = {kNormalB};
  battle::DrawSystem::SeedShuffleRandom(a, 2026, 0);
  battle::DrawSystem::SeedShuffleRandom(b, 2026, 1);
  state.players = {a, b};
  EnemyState enemy;
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = 40;
  enemy.block = 4;
  EnemyState second = enemy;
  second.entity = kEnemy2;
  state.enemies = {enemy, second};
  state.cardInstances = {{kNormalA, kNormal, kA, false},
                         {kRetainA, kRetain, kA, true},
                         {kNormalB, kNormal, kB, false}};
  return state;
}

/***************************************************************************
  函数名称：MakeConfig
  功    能：创建固定回合配置。
  输入参数：无。
  返 回 值：A/B 的基础能量为 3/4，常规抽牌均为 0；敌人攻击 5/7。
  说    明：关闭常规抽牌以便直接观察回合末弃牌；其他用例另行开启。
 ***************************************************************************/
TurnConfig MakeConfig() {
  TurnConfig config;
  config.seats = {{kA, 3, 0}, {kB, 4, 0}};
  config.enemies = {{kEnemy, 5}, {kEnemy2, 7}};
  CardDefinition normal;
  normal.id = kNormal;
  CardDefinition retain;
  retain.id = kRetain;
  retain.upgraded = retain.base;
  retain.upgraded->retain = true;
  config.cards = {normal, retain};
  return config;
}

/***************************************************************************
  函数名称：AddDrawCards
  功    能：为指定席位添加合法的测试抽牌实例。
  输入参数：state：战斗；index：席位下标；first：起始 ID；count：张数。
  返 回 值：无。
  说    明：只用于测试夹具；不代替正式建堆系统。
 ***************************************************************************/
void AddDrawCards(BattleState& state, std::size_t index, std::uint64_t first,
                  std::uint32_t count) {
  auto& player = state.players[index];
  for (std::uint32_t i = 0; i < count; ++i) {
    const CardInstanceId id{first + i};
    player.piles.draw.push_back(id);
    state.cardInstances.push_back({id, kNormal, player.player, false});
  }
}
}  // namespace

/***************************************************************************
  函数名称：runTurnTests
  功    能：依次验证 P3 核心回合行为。
  输入参数：无。
  返 回 值：全部通过时 true。
  说    明：每次先调用 check 再累计结果，失败不会跳过后续用例。
 ***************************************************************************/
bool runTurnTests() {
  bool passed = true;
  {
    auto state = MakeBattle();
    ActionExecutor executor(state);
    executor.begin(std::make_unique<GainBlockAction>(kActor, 5));
    passed =
        check(executor.runUntilBlocked() == ExecutorState::Idle &&
                  state.players[0].block == 8 && state.players[1].block == 2,
              "Block: player gain is isolated") &&
        passed;
    executor.begin(std::make_unique<GainBlockAction>(kEnemy, 6));
    passed = check(executor.runUntilBlocked() == ExecutorState::Idle &&
                       state.enemies[0].block == 10,
                   "Block: same rule applies to enemies") &&
             passed;
    const std::vector<EffectSpec> specs = {
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{5}}};
    auto result = EffectResolver::Resolve(specs, kActor, {});
    auto* actions =
        std::get_if<std::vector<std::unique_ptr<GameAction>>>(&result);
    bool resolved = false;
    if (actions && actions->size() == 1 && state.players[0].block == 8) {
      executor.begin(std::move(actions->front()));
      resolved = executor.runUntilBlocked() == ExecutorState::Idle &&
                 state.players[0].block == 13;
    }
    passed =
        check(resolved, "Block: effect resolver defers actual gain") && passed;
    passed =
        check(
            std::holds_alternative<ActionFault>(EffectResolver::Resolve(
                {PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{-1}}},
                kActor, {})),
            "Block: negative definition rejected") &&
        passed;
    passed = check(std::holds_alternative<ActionFault>(EffectResolver::Resolve(
                       {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                            GainBlockSpec{5}}},
                       kActor, {kEnemy})),
                   "Block: unsupported target binding rejected") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].block = std::numeric_limits<int>::max();
    ActionExecutor executor(state);
    executor.begin(std::make_unique<GainBlockAction>(kActor, 1));
    passed =
        check(executor.runUntilBlocked() == ExecutorState::Stopped &&
                  state.players[0].block == std::numeric_limits<int>::max(),
              "Block: overflow stops before mutation") &&
        passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].hp = 0;
    state.players[0].block = 0;
    ActionExecutor executor(state);
    executor.begin(std::make_unique<GainBlockAction>(kActor, 5));
    passed = check(executor.runUntilBlocked() == ExecutorState::Idle &&
                       state.players[0].block == 0,
                   "Block: dead target skipped") &&
             passed;
  }
  {
    auto state = MakeBattle();
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig());
    const auto hand = state.players[0].piles.hand;
    const auto random = state.players[0].shuffleRandom;
    passed = check(turns.EndTurn(kA) == TurnResult::Applied &&
                       state.players[0].ready && !state.players[1].ready &&
                       state.phase == BattlePhase::PlayerAction &&
                       state.players[0].piles.hand == hand &&
                       state.players[0].energy == 1 &&
                       state.players[0].shuffleRandom == random &&
                       state.players[0].hp == 50,
                   "Ready: first seat changes only Ready") &&
             passed;
    passed = check(turns.EndTurn(kA) == TurnResult::AlreadyReady &&
                       turns.CancelEndTurn(kB) == TurnResult::NotReady,
                   "Ready: duplicate and invalid cancel rejected") &&
             passed;
    passed = check(turns.CancelEndTurn(kA) == TurnResult::Applied &&
                       !state.players[0].ready &&
                       state.players[0].piles.hand == hand,
                   "Ready: cancel leaves cards and energy unchanged") &&
             passed;
    passed = check(turns.EndTurn(kB) == TurnResult::Applied &&
                       state.players[1].ready && !state.players[0].ready &&
                       state.stamp.round == 1,
                   "Ready: A cancel then B ready does not advance") &&
             passed;
    passed = check(turns.EndTurn(kA) == TurnResult::Advanced &&
                       state.phase == BattlePhase::PlayerAction &&
                       state.stamp.round == 2 && !state.players[0].ready &&
                       !state.players[1].ready,
                   "Turn: last ready completes one full round") &&
             passed;
    passed =
        check(state.players[0].hp == 41 && state.players[1].hp == 50 &&
                  state.players[0].block == 0 && state.players[1].block == 0 &&
                  state.enemies[0].block == 0 && state.enemies[1].block == 0,
              "Turn: both enemies act, then living block clears") &&
        passed;
    passed =
        check(state.players[0].energy == 3 && state.players[1].energy == 4 &&
                  state.players[0].piles.hand ==
                      std::vector<CardInstanceId>{kRetainA} &&
                  state.players[0].piles.discard ==
                      std::vector<CardInstanceId>{kNormalA} &&
                  state.players[1].piles.discard ==
                      std::vector<CardInstanceId>{kNormalB},
              "Turn: per-seat energy and upgraded retain honored") &&
        passed;
    passed = check(turns.CancelEndTurn(kB) == TurnResult::NotReady &&
                       state.stamp.round == 2,
                   "Turn: previous ready cannot undo a completed round") &&
             passed;
    const auto next_a = turns.EndTurn(kA);
    const auto next_b = turns.EndTurn(kB);
    passed =
        check(next_a == TurnResult::Applied && next_b == TurnResult::Advanced &&
                  state.stamp.round == 3 && state.players[0].hp == 29 &&
                  state.players[0].energy == 3,
              "Turn: second complete cycle does not accumulate energy") &&
        passed;
  }
  {
    auto state = MakeBattle();
    state.phase = BattlePhase::Initialization;
    state.stamp.round = 0;
    auto config = MakeConfig();
    config.seats[0].drawPerTurn = 2;
    config.seats[1].drawPerTurn = 1;
    // 初始手牌为空；已建立的实例都在本人的抽牌堆中。
    for (auto& player : state.players) {
      player.piles.draw.swap(player.piles.hand);
    }
    AddDrawCards(state, 0, 100, 2);
    AddDrawCards(state, 1, 200, 2);
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    passed =
        check(turns.StartFirstRound() == TurnResult::Advanced &&
                  state.stamp.round == 1 &&
                  state.phase == BattlePhase::PlayerAction &&
                  state.players[0].piles.hand ==
                      std::vector<CardInstanceId>{CardInstanceId{101},
                                                  CardInstanceId{100}} &&
                  state.players[1].piles.hand.back() == CardInstanceId{201} &&
                  state.players[0].energy == 3 && state.players[1].energy == 4,
              "Start: per-seat first-round draw and energy") &&
        passed;
    passed = check(turns.StartFirstRound() == TurnResult::WrongPhase &&
                       state.stamp.round == 1,
                   "Start: cannot start same battle twice") &&
             passed;
  }
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    config.seats[0].drawPerTurn = 10;
    config.seats[1].drawPerTurn = 1;
    AddDrawCards(state, 0, 100, 12);
    AddDrawCards(state, 1, 200, 1);
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    turns.EndTurn(kA);
    passed = check(turns.EndTurn(kB) == TurnResult::Advanced &&
                       state.players[0].piles.hand.size() == 10 &&
                       state.players[0].piles.hand.front() == kRetainA &&
                       state.players[0].piles.draw.size() == 3 &&
                       state.players[1].piles.hand.size() == 1,
                   "Turn: retained card consumes next-round capacity") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].hp = 2;
    state.players[0].block = 0;
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig());
    turns.EndTurn(kA);
    passed = check(turns.EndTurn(kB) == TurnResult::Advanced &&
                       state.players[0].hp == 0 && state.players[0].ready &&
                       state.players[0].piles.hand.empty() &&
                       state.players[1].hp == 45 &&
                       state.phase == BattlePhase::PlayerAction &&
                       state.stamp.round == 2,
                   "Enemy: later enemy retargets surviving player") &&
             passed;
    passed = check(turns.EndTurn(kA) == TurnResult::PlayerDead &&
                       turns.EndTurn(kB) == TurnResult::Advanced &&
                       state.stamp.round == 3 && state.players[1].hp == 33,
                   "Turn: dead seat does not block living seat") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].hp = state.players[1].hp = 1;
    state.players[0].block = state.players[1].block = 0;
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig());
    turns.EndTurn(kA);
    passed = check(turns.EndTurn(kB) == TurnResult::Defeat &&
                       state.phase == BattlePhase::Defeat &&
                       state.outcome == BattleOutcome::Defeat &&
                       state.stamp.round == 1 && !executor.lastFault(),
                   "Enemy: defeat cancels next-round preparation") &&
             passed;
    passed = check(turns.CancelEndTurn(kA) == TurnResult::BattleClosed,
                   "Enemy: terminal state rejects ordinary requests") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].hp = 0;
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig());
    turns.EndTurn(kA);
    passed = check(turns.EndTurn(kB) == TurnResult::Advanced &&
                       state.players[0].hp == 46,
                   "Enemy: dead enemy does not attack") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.players.pop_back();
    state.cardInstances.pop_back();
    auto config = MakeConfig();
    config.seats.pop_back();
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    passed = check(turns.EndTurn(kA) == TurnResult::Advanced &&
                       state.stamp.round == 2,
                   "Turn: single player ready advances immediately") &&
             passed;
  }
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    config.seats[0].baseEnergy = -1;
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    passed = check(turns.EndTurn(kA) == TurnResult::InternalFault &&
                       !state.players[0].ready && executor.lastFault(),
                   "Turn: invalid trusted config stops before ready") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.phase = BattlePhase::EnemyAction;
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig());
    passed = check(turns.EndTurn(kA) == TurnResult::WrongPhase &&
                       turns.CancelEndTurn(kA) == TurnResult::WrongPhase,
                   "Turn: wrong phase rejects ready and cancel") &&
             passed;
  }
  {
    auto state = MakeBattle();
    auto config = MakeConfig();
    config.seats[0].drawPerTurn = 1;
    config.seats[1].drawPerTurn = 1;
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    turns.EndTurn(kA);
    passed = check(turns.EndTurn(kB) == TurnResult::Advanced &&
                       state.players[0].piles.hand ==
                           std::vector<CardInstanceId>{kRetainA, kNormalA} &&
                       state.players[1].piles.hand ==
                           std::vector<CardInstanceId>{kNormalB} &&
                       state.players[0].piles.discard.empty() &&
                       state.players[1].piles.discard.empty(),
                   "Turn: round draw reshuffles freshly discarded cards") &&
             passed;
  }
  {
    auto state = MakeBattle();
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig());
    executor.begin(std::make_unique<GainBlockAction>(kActor, 1));
    passed = check(turns.EndTurn(kA) == TurnResult::Busy &&
                       !state.players[0].ready &&
                       executor.runUntilBlocked() == ExecutorState::Idle &&
                       state.players[0].block == 4,
                   "Turn: busy rejects without replacing queued root") &&
             passed;
  }
  return passed;
}
}  // namespace cts::test
