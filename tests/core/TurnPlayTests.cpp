/***************************************************************************
  文件名称：TurnPlayTests.cpp
  功    能：用真实 P1 出牌入口测试回合门槛与防御卡。
  调用关系：TestMain 调用 runTurnPlayTests。
  说    明：必须在实际项目中运行；参考工程的 PlayCardSystem 只有替身。
 ***************************************************************************/
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/TurnManager.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using battle::ActionExecutor;
using battle::BattlePhase;
using battle::BattleState;
using battle::CardDefinition;
using battle::CardDefinitionId;
using battle::CardInstanceId;
using battle::EnemyState;
using battle::EntityId;
using battle::GainBlockSpec;
using battle::PayHpSpec;
using battle::PlayCardResult;
using battle::PlayerId;
using battle::PlayerState;
using battle::PrimitiveEffectSpec;
using battle::TargetBinding;
using battle::TurnConfig;
using battle::TurnManager;
using battle::TurnResult;
constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kEnemy{201};
constexpr CardInstanceId kCardA{11};
constexpr CardInstanceId kCardB{21};
constexpr CardDefinitionId kDefend{1};
constexpr CardDefinitionId kBurn{2};

/***************************************************************************
  函数名称：MakeBattle
  功    能：构造双方各有一张测试牌的战斗。
  输入参数：无。
  返 回 值：轮次 1 的双人战斗。
  说    明：A 有防御牌，B 有一张可烧血致死的牌。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  state.stamp.round = 1;
  PlayerState a;
  a.player = kA;
  a.entity = EntityId{101};
  a.hp = a.maxHp = 50;
  a.energy = 3;
  a.piles.hand = {kCardA};
  PlayerState b = a;
  b.player = kB;
  b.entity = EntityId{102};
  b.hp = 2;
  b.piles.hand = {kCardB};
  EnemyState enemy;
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = 40;
  state.players = {a, b};
  state.enemies = {enemy};
  state.cardInstances = {{kCardA, kDefend, kA, false},
                         {kCardB, kBurn, kB, false}};
  return state;
}

/***************************************************************************
  函数名称：MakeConfig
  功    能：定义防御牌、烧血牌与固定敌人攻击。
  输入参数：无。
  返 回 值：可信测试配置。
  说    明：本例不常规抽牌，便于观察出牌和回合清理。
 ***************************************************************************/
TurnConfig MakeConfig() {
  TurnConfig config;
  config.seats = {{kA, 3, 0}, {kB, 3, 0}};
  config.enemies = {{kEnemy, 6}};
  CardDefinition defend;
  defend.id = kDefend;
  defend.base.energyCost = 1;
  defend.base.effects = {
      PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{5}}};
  CardDefinition burn;
  burn.id = kBurn;
  burn.base.energyCost = 1;
  burn.base.effects = {
      PrimitiveEffectSpec{TargetBinding::Actor, PayHpSpec{2}}};
  config.cards = {defend, burn};
  return config;
}
}  // namespace

/***************************************************************************
  函数名称：runTurnPlayTests
  功    能：验证实际出牌与 P3 的回合门槛串联。
  输入参数：无。
  返 回 值：全部检查通过为 true。
  说    明：不以直接修改 ready 或 HP 来替代真实出牌链。
 ***************************************************************************/
bool runTurnPlayTests() {
  bool passed = true;
  {
    auto state = MakeBattle();
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig());
    passed = check(turns.TryPlay(kA, kCardA, {}) == PlayCardResult::Resolved &&
                       state.players[0].energy == 2 &&
                       state.players[0].block == 5 &&
                       state.players[0].piles.discard ==
                           std::vector<CardInstanceId>{kCardA} &&
                       state.stamp.round == 1,
                   "TurnPlay: defend pays cost and gains block") && passed;
    const auto ready = turns.EndTurn(kA);
    passed = check(ready == TurnResult::Applied &&
                       turns.TryPlay(kA, kCardA, {}) ==
                           PlayCardResult::AlreadyReady,
                   "TurnPlay: ready seat cannot play") && passed;
    passed = check(turns.TryPlay(kB, kCardB, {}) == PlayCardResult::ActorDied &&
                       state.players[1].hp == 0 &&
                       state.players[0].hp == 49 &&
                       state.players[0].block == 0 &&
                       state.players[0].energy == 3 &&
                       state.stamp.round == 2 &&
                       state.phase == BattlePhase::PlayerAction,
                   "TurnPlay: teammate death triggers ready gate automatically") && passed;
  }
  {
    auto state = MakeBattle();
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig());
    passed = check(turns.TryPlay(kB, kCardA, {}) == PlayCardResult::WrongOwner &&
                       state.players[0].energy == 3 &&
                       state.players[1].hp == 2 && state.stamp.round == 1,
                   "TurnPlay: wrong owner rejected before any transition") && passed;
  }
  return passed;
}
}  // namespace cts::test
