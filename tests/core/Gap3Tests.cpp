/***************************************************************************
  文件名称：Gap3Tests.cpp
  功    能：验证 P6-G3 新增真实行为与规则。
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
  功    能：验证非攻击伤害、真实抽牌结果与实际移牌计数。
  输入参数：无。
  返 回 值：无；失败抛异常。
  说    明：满手与空堆不产生实际抽牌记录；不以候选或请求数量冒充实际结果。
 ***************************************************************************/
void Check() {
  auto s = MakeState();
  s.players[0].block = 5;
  StatusSystem::Apply(s, kActor, kActor, kStrengthStatus, 20);
  auto resolved = EffectResolver::Resolve(
      {PrimitiveEffectSpec{TargetBinding::Actor, DirectDamageSpec{7}}}, kActor,
      {});
  auto& actions = std::get<std::vector<std::unique_ptr<GameAction>>>(resolved);
  Require(Run(s, std::move(actions.front())) == ExecutorState::Idle,
          "direct damage");
  Require(s.players[0].hp == 78 && s.players[0].block == 0,
          "nonattack shield no strength");
  Require(s.players[0].lastDamage && s.players[0].lastDamage->hpLost == 2 &&
              s.players[0].lastDamage->blockAbsorbed == 5,
          "actual damage result");
  s.players[0].block = 6;
  Run(s, std::make_unique<DamageAction>(kEnemy, kActor, 4, DamageKind::HpLoss));
  Require(s.players[0].hp == 74 && s.players[0].block == 6,
          "hp loss bypasses block");
  Run(s, std::make_unique<DamageAction>(kEnemy, kActor, 9));
  Require(s.players[0].roundHistory.enemyAttackHpLost == 3 &&
              s.players[0].roundHistory.hpLost == 9,
          "actual HP counters by source");
  Require(s.players[1].roundHistory.hpLost == 0, "teammate counter isolation");
  std::cout << "[PASS] G3 direct, HP loss, actual damage and source counters\n";
  s = MakeState();
  const CardDefinitionId def{7};
  for (std::uint64_t i = 1; i <= 4; ++i) {
    const CardInstanceId id{i};
    s.cardInstances.push_back({id, def, kA, false});
    if (i <= 2)
      s.players[0].piles.draw.push_back(id);
    else
      s.players[0].piles.discard.push_back(id);
  }
  Require(Run(s, std::make_unique<DrawCardsAction>(kActor, 3, true)) ==
              ExecutorState::Idle,
          "normal draw across shuffle");
  Require(s.players[0].lastDrawn.size() == 3 &&
              s.players[0].roundHistory.normalDrawn == 3 &&
              s.players[0].roundHistory.extraDrawn == 0,
          "normal draw actual list");
  Require(Run(s, std::make_unique<DrawCardsAction>(kActor, 8)) ==
              ExecutorState::Idle,
          "partial extra draw");
  Require(s.players[0].lastDrawn.size() == 1 &&
              s.players[0].roundHistory.extraDrawn == 1,
          "actual extra count");
  Run(s, std::make_unique<DrawCardsAction>(kActor, 1));
  Require(s.players[0].lastDrawn.empty() &&
              s.players[0].roundHistory.extraDrawn == 1,
          "empty draw clears old results");
  Run(s, std::make_unique<DrawCardsAction>(kActor, 0));
  Require(s.players[0].lastDrawn.empty(), "zero draw");
  const auto x = s.players[0].piles.hand.back();
  Require(CardPileSystem::Move(s, kA, x, CardZone::Hand, CardZone::Exhaust) ==
                  CardMoveResult::Moved &&
              s.players[0].roundHistory.cardsExhausted == 1,
          "actual exhaust");
  const auto y = s.players[0].piles.hand.back();
  Require(CardPileSystem::Move(s, kA, y, CardZone::Hand, CardZone::Discard) ==
                  CardMoveResult::Moved &&
              s.players[0].roundHistory.cardsDiscarded == 1,
          "actual discard");
  Require(s.players[0].battleHistory.normalDrawn == 3 &&
              s.players[0].battleHistory.extraDrawn == 1 &&
              s.players[1].battleHistory.normalDrawn == 0,
          "battle totals isolation");
  std::cout
      << "[PASS] G3 normal/extra, shuffle, empty, actual movement totals\n";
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
