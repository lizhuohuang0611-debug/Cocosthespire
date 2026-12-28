/***************************************************************************
  文件名称：Gap2Tests.cpp
  功    能：检查行为执行与战斗规则的边界情况。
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
  说    明：供缺口2相关用例使用。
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
  功    能：验证缺口2的行为。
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
  函数名称：Apply
  功    能：向测试对象应用指定变化。
  输入参数：s：战斗状态参数；target：实体编号；type：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：无。
  说    明：处理过程中调用 Require、StatusSystem::Apply。
 ***************************************************************************/
void Apply(BattleState& s, EntityId target, StatusTypeId type, int stacks) {
  Require(StatusSystem::Apply(s, kActor, target, type, stacks) !=
              StatusResult::Fault,
          "apply failed");
}
/***************************************************************************
  函数名称：ResolveOne
  功    能：结算单个。
  输入参数：s：战斗状态参数；binding：绑定；effect：当前效果；targets：按选择顺序提供的目标集合，
            默认为 {}。
  返 回 值：无。
  说    明：处理过程中调用 EffectResolver::Resolve、Require、Run。
 ***************************************************************************/
void ResolveOne(BattleState& s, TargetBinding binding, PrimitiveEffect effect,
                std::vector<EntityId> targets = {}) {
  auto resolved = EffectResolver::Resolve(
      {PrimitiveEffectSpec{binding, std::move(effect)}}, kActor, targets);
  Require(std::holds_alternative<std::vector<std::unique_ptr<GameAction>>>(
              resolved),
          "resolve failed");
  auto& actions = std::get<std::vector<std::unique_ptr<GameAction>>>(resolved);
  Require(actions.size() == 1 &&
              Run(s, std::move(actions.front())) == ExecutorState::Idle,
          "execution failed");
}
/***************************************************************************
  函数名称：Check
  功    能：检查行为执行与战斗规则的边界情况。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MakeState、Apply、Require。
 ***************************************************************************/
void Check() {
  auto s = MakeState();
  Apply(s, kActor, kStrengthStatus, 4);
  Apply(s, kActor, kTemporaryStrengthStatus, 3);
  Require(StatusSystem::AttackAmount(s, kActor, kEnemy, 10) == 17,
          "temporary strength");
  Require(Run(s, std::make_unique<DecayTimedStatusesAction>(kActor)) ==
              ExecutorState::Idle,
          "decay");
  Require(StatusSystem::AttackAmount(s, kActor, kEnemy, 10) == 14,
          "permanent strength preserved");
  Apply(s, kActor, kTemporaryStrengthStatus, -9);
  Require(StatusSystem::AttackAmount(s, kActor, kEnemy, 1) == 0,
          "negative temporary floor");
  Run(s, std::make_unique<DecayTimedStatusesAction>(kActor));
  Apply(s, kActor, kFocusStatus, 2);
  Apply(s, kEnemy, kRendStatus, 1);
  Require(StatusSystem::AttackAmount(s, kActor, kEnemy, 10) == 18,
          "focus 2 gives +4 on rend");
  Require(StatusSystem::AttackAmount(s, kActor, kEnemy2, 10) == 16,
          "focus 2 gives +2 without rend");
  s.players[0].block = 5;
  Run(s, std::make_unique<DamageAction>(kEnemy, kActor, 5));
  Require(StatusSystem::Stacks(s, kActor, kFocusStatus) == 2,
          "full block preserves focus");
  Run(s, std::make_unique<DamageAction>(kEnemy, kActor, 1, DamageKind::Poison));
  Require(StatusSystem::Stacks(s, kActor, kFocusStatus) == 2,
          "poison preserves focus");
  Run(s, std::make_unique<DamageAction>(kEnemy, kActor, 1));
  Require(StatusSystem::Stacks(s, kActor, kFocusStatus) == 0,
          "actual enemy attack loss clears focus");
  Apply(s, kEnemy, kArtifactStatus, 1);
  Apply(s, kEnemy, kTemporaryStrengthStatus, -9);
  Require(StatusSystem::Stacks(s, kEnemy, kTemporaryStrengthStatus) == 0 &&
              StatusSystem::Stacks(s, kEnemy, kArtifactStatus) == 0,
          "artifact blocks whole negative application");
  std::cout << "[PASS] G2 temporary, focus, rend, artifact, actual loss\n";
  s = MakeState();
  ResolveOne(s, TargetBinding::AllLivingEnemies, DealDamageSpec{6});
  Require(
      s.enemies[0].hp == 34 && s.enemies[1].hp == 34 && s.players[0].hp == 80,
      "AOE enemy only");
  ResolveOne(s, TargetBinding::OtherLivingEnemies, DealDamageSpec{3}, {kEnemy});
  Require(s.enemies[0].hp == 34 && s.enemies[1].hp == 31,
          "exclude selected enemy");
  ResolveOne(s, TargetBinding::AllLivingPlayers, GainBlockSpec{5});
  Require(s.players[0].block == 5 && s.players[1].block == 5, "team block");
  ResolveOne(s, TargetBinding::CommandPlayer, GainEnergySpec{2}, {kPartner});
  Require(s.players[0].energy == 3 && s.players[1].energy == 5,
          "selected player only");
  DrawSystem::SeedShuffleRandom(s.players[0], 77, 0);
  DrawSystem::SeedShuffleRandom(s.players[1], 77, 1);
  const auto enemy_rng = s.enemyDecisionRandom,
             partner_rng = s.players[1].effectRandom,
             shuffle_rng = s.players[0].shuffleRandom;
  auto replay = s;
  ResolveOne(s, TargetBinding::RandomLivingEnemy, DealDamageSpec{1});
  ResolveOne(replay, TargetBinding::RandomLivingEnemy, DealDamageSpec{1});
  Require(s.enemies[0].hp == replay.enemies[0].hp &&
              s.enemies[1].hp == replay.enemies[1].hp,
          "deterministic random");
  Require(s.enemyDecisionRandom == enemy_rng &&
              s.players[1].effectRandom == partner_rng &&
              s.players[0].shuffleRandom == shuffle_rng,
          "random isolation");
  s.enemies[0].hp = 0;
  const auto single_rng = s.players[0].effectRandom;
  const auto hp = s.enemies[1].hp;
  ResolveOne(s, TargetBinding::RandomLivingEnemy, DealDamageSpec{1});
  Require(s.enemies[1].hp == hp - 1 && s.players[0].effectRandom == single_rng,
          "single surviving target");
  std::cout << "[PASS] G2 group effects, target and RNG isolation\n";
  s = MakeState();
  const CardInstanceId a{1}, b{2}, c{3}, d{4};
  const CardDefinitionId def{7};
  s.cardInstances = {{a, def, kA, false},
                     {b, def, kA, false},
                     {c, def, kA, false},
                     {d, def, kB, false}};
  s.players[0].piles.draw = {c, a};
  s.players[0].piles.discard = {b};
  s.players[1].piles.discard = {d};
  ChoiceSession session(s.stamp.battle);
  Require(session.Open(s, kA, {TargetDomain::OwnDiscard, 1, 1}) ==
              ChoiceOpenResult::Opened,
          "discard candidates");
  auto pending = session.pending();
  Require(pending && pending->options.size() == 1 &&
              std::get<CardInstanceId>(pending->options[0]) == b,
          "own discard only");
  auto reply = session.Submit(s, s.stamp.battle, pending->request, kA, {b});
  Require(reply.result == ChoiceReplyResult::Accepted &&
              reply.selection.has_value(),
          "discard choice accepted");
  Require(MoveSelectedHandCards(s, *reply.selection, CardZone::Hand) ==
                  ChoiceMoveResult::Moved &&
              s.players[0].piles.hand == std::vector<CardInstanceId>{b},
          "retrieve discard");
  Require(session.Open(s, kA, {TargetDomain::OwnDraw, 1, 1}) ==
              ChoiceOpenResult::Opened,
          "draw search");
  pending = session.pending();
  Require(pending && std::get<CardInstanceId>(pending->options.front()) == a,
          "sorted IDs not draw order");
  reply = session.Submit(s, s.stamp.battle, pending->request, kA, {c});
  Require(reply.selection &&
              MoveSelectedHandCards(s, *reply.selection, CardZone::Hand) ==
                  ChoiceMoveResult::Moved &&
              s.players[0].piles.draw == std::vector<CardInstanceId>{a},
          "search exact draw instance");
  std::cout << "[PASS] G2 other pile choice / retrieval / owner isolation\n";
}
}  // namespace
/***************************************************************************
  函数名称：main
  功    能：检查行为执行与战斗规则的边界情况。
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
