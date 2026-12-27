/***************************************************************************
  文件名称：Gap4Tests.cpp
  功    能：验证 P6-G4 新增真实行为与规则。
  调用关系：CTest 独立控制台测试，链接项目生产 cts_core。
  说    明：固定数值夹具并非 B 正式内容；失败返回非零，不受 NDEBUG 影响。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <variant>
#include <vector>
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/ChoiceSystem.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/EffectResolver.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"
namespace {
using namespace cts::battle;
constexpr EntityId kActor{101}, kPartner{102}, kEnemy{201}, kEnemy2{202};
constexpr PlayerId kA{1}, kB{2};
/***************************************************************************
  函数名称：Require / MakeState / Run
  功    能：建立固定双人战斗，推进真实动作并检查结果。
  输入参数：条件与描述；战斗状态及动作。
  返 回 值：无 / 战斗状态 / 执行结果。
  说    明：测试直接构造内部状态，仅公共入口测试另用正式 BattleSystem。
 ***************************************************************************/
void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
BattleState MakeState() {
  BattleState s;
  s.stamp = {BattleId{77}, 1, 1};
  s.phase = BattlePhase::PlayerAction;
  PlayerState a;
  a.player = kA;
  a.entity = kActor;
  a.hp = a.maxHp = 80;
  a.energy = 3;
  PlayerState b = a;
  b.player = kB;
  b.entity = kPartner;
  EnemyState e;
  e.entity = kEnemy;
  e.hp = e.maxHp = 40;
  EnemyState f = e;
  f.entity = kEnemy2;
  s.players = {a, b};
  s.enemies = {e, f};
  return s;
}
ExecutorState Run(BattleState& s, std::unique_ptr<GameAction> a) {
  ActionExecutor executor(s);
  executor.begin(std::move(a));
  return executor.runUntilBlocked();
}
/***************************************************************************
  函数名称：Check
  功    能：验证第一次 HP 归零后同场转换，第二次才正常胜利。
  输入参数：无。
  返 回 值：无；失败抛异常。
  说    明：使用真实 DamageAction 与 BattleLifecycle；不模拟实际 B 巨龙定义。
 ***************************************************************************/
void Check() {
  auto s = MakeState();
  s.enemies.resize(1);
  auto& dragon = s.enemies[0];
  dragon.hp = dragon.maxHp = 300;
  dragon.secondPhaseHp = 300;
  StatusSystem::Apply(s, kEnemy, kEnemy, kStrengthStatus, 4);
  StatusSystem::Apply(s, kEnemy, kEnemy, kTemporaryStrengthStatus, 3);
  Require(Run(s, std::make_unique<DamageAction>(kActor, kEnemy, 350)) ==
              ExecutorState::Idle,
          "first bar lethal");
  Require(s.stamp.battle == BattleId{77} && s.stamp.round == 1 &&
              dragon.entity == kEnemy && dragon.hp == 300 &&
              dragon.maxHp == 300 && dragon.phase == 2 &&
              dragon.phaseOpeningPending,
          "same fight phase");
  Require(s.phase == BattlePhase::PlayerAction && !s.outcome,
          "no first victory");
  Require(StatusSystem::Stacks(s, kEnemy, kStrengthStatus) == 4 &&
              StatusSystem::Stacks(s, kEnemy, kTemporaryStrengthStatus) == 0,
          "permanent only strength");
  Require(s.players[0].lastDamage && s.players[0].lastDamage->depletedHp &&
              !s.players[0].lastDamage->killed,
          "first depletion not kill");
  Require(Run(s, std::make_unique<DamageAction>(kActor, kEnemy, 300)) ==
              ExecutorState::Idle,
          "second bar lethal");
  Require(dragon.hp == 0 && dragon.phase == 2 &&
              s.phase == BattlePhase::VictorySettlement &&
              s.players[0].lastDamage->killed,
          "second depletion true kill");
  std::cout
      << "[PASS] G4 same battle/entity, no spill, temporary expiry, true final kill\n";
}
}  // namespace
/***************************************************************************
  函数名称：main
  功    能：执行本阶段所有测试。
  输入参数：无。
  返 回 值：成功 0，失败 1。
  说    明：打印实际断言失败原因。
 ***************************************************************************/
int main() {
  try {
    Check();
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
