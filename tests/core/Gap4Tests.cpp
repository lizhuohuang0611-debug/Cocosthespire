/***************************************************************************
  文件名称：Gap4Tests.cpp
  功    能：检查敌人双阶段转换及终局判定。
  调用关系：CTest独立控制台测试，链接项目生产cts_core。
  说    明：固定数值夹具并非B正式内容；失败返回非零，不受NDEBUG影响。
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
  函数名称：MakeState
  功    能：计算战斗状态中的构造状态。
  输入参数：无。
  返 回 值：战斗状态。
  说    明：供缺口4相关用例使用。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：Run
  功    能：验证缺口4的行为。
  输入参数：s：战斗状态参数；a：战斗行为对象参数 a，按值移交所有权。
  返 回 值：执行器状态。
  说    明：以 executor.runUntilBlocked() 为依据。
 ***************************************************************************/
ExecutorState Run(BattleState& s, std::unique_ptr<GameAction> a) {
  ActionExecutor executor(s);
  executor.begin(std::move(a));
  return executor.runUntilBlocked();
}
/***************************************************************************
  函数名称：Check
  功    能：检查敌人双阶段转换及终局判定。
  输入参数：无。
  返 回 值：无。
  说    明：使用真实DamageAction与BattleLifecycle；不模拟实际B巨龙定义。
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
  功    能：检查敌人双阶段转换及终局判定。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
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
