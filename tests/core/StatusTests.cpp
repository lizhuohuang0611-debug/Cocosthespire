/***************************************************************************
  文件名称：StatusTests.cpp
  功    能：验证状态存储、叠加、伤害修正、中毒和钩子排序。
  调用关系：由 TestMain 调用 runStatusTests，使用真实 P4 行为与规则层。
  说    明：每组独立构造战斗；不依赖 B 的正式卡牌或遗物定义。
 ***************************************************************************/
#include <limits>
#include <memory>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/EffectResolver.h"
#include "Battle/Systems/HookSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using battle::ActionExecutor;
using battle::ActionFault;
using battle::ApplyStatusAction;
using battle::ApplyStatusSpec;
using battle::BattlePhase;
using battle::BattleState;
using battle::DealDamageSpec;
using battle::DecayTimedStatusesAction;
using battle::EffectResolver;
using battle::EffectSpec;
using battle::EnemyState;
using battle::EntityId;
using battle::ExecutorState;
using battle::GainBlockSpec;
using battle::GameAction;
using battle::HookDispatchAction;
using battle::HookPoint;
using battle::HookSpec;
using battle::HookSystem;
using battle::PayHpSpec;
using battle::PlayerId;
using battle::PlayerState;
using battle::PoisonTickAction;
using battle::PrimitiveEffectSpec;
using battle::RegisteredHook;
using battle::StatusDamageAction;
using battle::StatusResult;
using battle::StatusSystem;
using battle::StatusTypeId;
using battle::TargetBinding;
using battle::kPoisonStatus;
using battle::kStrengthStatus;
using battle::kVulnerableStatus;
using battle::kWeakStatus;

constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kActor{101};
constexpr EntityId kPartner{102};
constexpr EntityId kEnemy{201};
constexpr EntityId kEnemy2{202};

/***************************************************************************
  函数名称：MakeBattle
  功    能：构造两个玩家及两个敌人的独立测试状态。
  输入参数：无。
  返 回 值：轮次 1 的 PlayerAction 战斗。
  说    明：默认 HP 40、无格挡、无状态，便于独立观察变化。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  state.stamp.round = 1;
  PlayerState a;
  a.player = kA;
  a.entity = kActor;
  a.hp = a.maxHp = 40;
  a.energy = 3;
  PlayerState b = a;
  b.player = kB;
  b.entity = kPartner;
  state.players = {a, b};
  EnemyState enemy;
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = 40;
  EnemyState second = enemy;
  second.entity = kEnemy2;
  state.enemies = {enemy, second};
  return state;
}

/***************************************************************************
  函数名称：Run
  功    能：使用正式执行器运行一条根行为。
  输入参数：state：真实战斗；action：根行为所有权。
  返 回 值：执行器最终状态。
  说    明：不调用 advance 来绕过子行为调度。
 ***************************************************************************/
ExecutorState Run(BattleState& state, std::unique_ptr<GameAction> action) {
  ActionExecutor executor(state);
  executor.begin(std::move(action));
  return executor.runUntilBlocked();
}

/***************************************************************************
  函数名称：Hook
  功    能：创建一条测试钩子。
  输入参数：owner：所属实体；priority：优先级；amount：格挡量。
  返 回 值：CardResolved 时机的 Actor 格挡注册项。
  说    明：使用整数边界构造可观察的顺序测试。
 ***************************************************************************/
RegisteredHook Hook(EntityId owner, int priority, int amount) {
  return {owner, HookSpec{HookPoint::CardResolved, priority,
                          {PrimitiveEffectSpec{TargetBinding::Actor,
                                               GainBlockSpec{amount}}}}};
}
}  // namespace

/***************************************************************************
  函数名称：runStatusTests
  功    能：执行基础状态及钩子行为检查。
  输入参数：无。
  返 回 值：全部通过时 true。
  说    明：每次 check 均先执行，失败不会跳过后续检查。
 ***************************************************************************/
bool runStatusTests() {
  bool passed = true;
  {
    auto state = MakeBattle();
    passed = check(Run(state, std::make_unique<ApplyStatusAction>(
                                 kActor, kEnemy, kPoisonStatus, 3)) ==
                       ExecutorState::Idle &&
                       StatusSystem::Stacks(state, kEnemy, kPoisonStatus) == 3,
                   "Status: apply creates one poison record") && passed;
    passed = check(StatusSystem::Apply(state, kPartner, kEnemy, kPoisonStatus, 2) ==
                       StatusResult::Changed && state.enemies[0].statuses.size() == 1 &&
                       state.enemies[0].statuses.front().source == kPartner &&
                       StatusSystem::Stacks(state, kEnemy, kPoisonStatus) == 5 &&
                       StatusSystem::Stacks(state, kEnemy2, kPoisonStatus) == 0 &&
                       StatusSystem::Stacks(state, kActor, kPoisonStatus) == 0,
                   "Status: stacks merge and stay on one entity") && passed;
    passed = check(StatusSystem::Apply(state, kActor, kActor, kWeakStatus, 0) ==
                       StatusResult::Skipped && state.players[0].statuses.empty(),
                   "Status: zero stacks do not create a record") && passed;
    passed = check(StatusSystem::Apply(state, kActor, kActor, kWeakStatus, -1) ==
                       StatusResult::Fault &&
                       StatusSystem::Apply(state, kActor, kActor,
                                           StatusTypeId{999}, 1) == StatusResult::Fault &&
                       state.players[0].statuses.empty(),
                   "Status: negative or unknown type rejected without mutation") && passed;
    state.players[1].hp = 0;
    passed = check(StatusSystem::Apply(state, kActor, kPartner, kPoisonStatus, 4) ==
                       StatusResult::Skipped && state.players[1].statuses.empty(),
                   "Status: dead target does not gain status") && passed;
  }
  {
    auto state = MakeBattle();
    const auto max = std::numeric_limits<std::int32_t>::max();
    StatusSystem::Apply(state, kActor, kActor, kStrengthStatus, max);
    passed = check(StatusSystem::Apply(state, kActor, kActor, kStrengthStatus, 1) ==
                       StatusResult::Fault &&
                       StatusSystem::Stacks(state, kActor, kStrengthStatus) == max,
                   "Status: stack overflow leaves old value") && passed;
    passed = check(!StatusSystem::AttackAmount(state, kActor, kEnemy, 1),
                   "Status: attack overflow is rejected") && passed;
  }
  {
    auto state = MakeBattle();
    StatusSystem::Apply(state, kActor, kEnemy, kPoisonStatus, 2);
    state.enemies[0].block = 20;
    passed = check(Run(state, std::make_unique<PoisonTickAction>(kEnemy)) ==
                       ExecutorState::Idle && state.enemies[0].hp == 38 &&
                       state.enemies[0].block == 20 &&
                       StatusSystem::Stacks(state, kEnemy, kPoisonStatus) == 1,
                   "Poison: bypass block and decay after damage") && passed;
    passed = check(Run(state, std::make_unique<PoisonTickAction>(kEnemy)) ==
                       ExecutorState::Idle && state.enemies[0].hp == 37 &&
                       state.enemies[0].statuses.empty(),
                   "Poison: last stack removed after second tick") && passed;
    passed = check(Run(state, std::make_unique<PoisonTickAction>(kEnemy)) ==
                       ExecutorState::Idle && state.enemies[0].hp == 37,
                   "Poison: no stack is a no-op") && passed;
  }
  {
    auto state = MakeBattle();
    StatusSystem::Apply(state, kActor, kActor, kStrengthStatus, 2);
    StatusSystem::Apply(state, kEnemy, kActor, kWeakStatus, 2);
    StatusSystem::Apply(state, kActor, kEnemy, kVulnerableStatus, 1);
    state.enemies[0].block = 4;
    passed = check(StatusSystem::AttackAmount(state, kActor, kEnemy, 10) == 13 &&
                       Run(state, std::make_unique<StatusDamageAction>(
                                      kActor, kEnemy, 10)) == ExecutorState::Idle &&
                       state.enemies[0].block == 0 && state.enemies[0].hp == 31,
                   "Attack: strength, weak, vulnerable then existing block rule") && passed;
    passed = check(Run(state, std::make_unique<DecayTimedStatusesAction>(kActor)) ==
                       ExecutorState::Idle &&
                       StatusSystem::Stacks(state, kActor, kWeakStatus) == 1 &&
                       StatusSystem::Stacks(state, kActor, kStrengthStatus) == 2 &&
                       state.players[0].statuses.back().remainingTurns == 1,
                   "Status: timed decay preserves permanent strength") && passed;
    passed = check(Run(state, std::make_unique<DecayTimedStatusesAction>(kEnemy)) ==
                       ExecutorState::Idle &&
                       StatusSystem::Stacks(state, kEnemy, kVulnerableStatus) == 0 &&
                       state.enemies[0].statuses.empty(),
                   "Status: timed zero removes record") && passed;
  }
  {
    auto state = MakeBattle();
    const std::vector<EffectSpec> effects = {
        PrimitiveEffectSpec{TargetBinding::CommandTargets,
                            ApplyStatusSpec{kVulnerableStatus, 1}},
        PrimitiveEffectSpec{TargetBinding::CommandTargets, DealDamageSpec{10}}};
    auto result = EffectResolver::Resolve(effects, kActor, {kEnemy});
    auto* actions = std::get_if<std::vector<std::unique_ptr<GameAction>>>(&result);
    bool ok = actions && actions->size() == 2 && state.enemies[0].statuses.empty();
    if (ok) {
      ok = Run(state, std::move((*actions)[0])) == ExecutorState::Idle &&
           Run(state, std::move((*actions)[1])) == ExecutorState::Idle &&
           state.enemies[0].hp == 25;
    }
    passed = check(ok, "Effect: parsed attack reads status at execution time") && passed;
    passed = check(std::holds_alternative<ActionFault>(EffectResolver::Resolve(
                       {PrimitiveEffectSpec{TargetBinding::Actor,
                                            ApplyStatusSpec{StatusTypeId{999}, 1}}},
                       kActor, {})),
                   "Effect: unknown status rejected before cost") && passed;
    passed = check(std::holds_alternative<ActionFault>(EffectResolver::Resolve(
                       {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                            ApplyStatusSpec{kPoisonStatus, 2}}},
                       kActor, {})),
                   "Effect: status missing command target rejected") && passed;
  }
  {
    auto state = MakeBattle();
    const auto max = std::numeric_limits<int>::max();
    // 登记顺序与优先级相反。先执行 priority -1 的 +2，再尝试 +max。
    auto hooks = std::make_shared<const std::vector<RegisteredHook>>(
        std::vector<RegisteredHook>{Hook(kActor, 10, max), Hook(kActor, -1, 2)});
    passed = check(Run(state, std::make_unique<HookDispatchAction>(
                                 hooks, HookPoint::CardResolved, kActor)) ==
                       ExecutorState::Stopped && state.players[0].block == 2,
                   "Hook: lower priority runs first and child completes") && passed;
    state = MakeBattle();
    hooks = std::make_shared<const std::vector<RegisteredHook>>(
        std::vector<RegisteredHook>{Hook(kActor, 0, 2), Hook(kActor, 0, max)});
    passed = check(Run(state, std::make_unique<HookDispatchAction>(
                                 hooks, HookPoint::CardResolved, kActor)) ==
                       ExecutorState::Stopped && state.players[0].block == 2,
                   "Hook: equal priority preserves registration order") && passed;
  }
  {
    auto state = MakeBattle();
    const auto max = std::numeric_limits<int>::max();
    state.players[1].block = 1;
    auto b = Hook(kPartner, 0, max);
    auto a = Hook(kActor, 0, 2);
    a.hook.point = b.hook.point = HookPoint::BattleStarted;
    auto hooks = std::make_shared<const std::vector<RegisteredHook>>(
        std::vector<RegisteredHook>{b, a});
    passed = check(Run(state, std::make_unique<HookDispatchAction>(
                                 hooks, HookPoint::BattleStarted, std::nullopt)) ==
                       ExecutorState::Stopped && state.players[0].block == 2 &&
                       state.players[1].block == 1,
                   "Hook: global equal priority uses fixed seat order") && passed;
    passed = check(!HookSystem::Valid(state, {RegisteredHook{kActor, HookSpec{
                       HookPoint::TurnStarting, 0,
                       {PrimitiveEffectSpec{TargetBinding::Actor, PayHpSpec{1}}}}}}),
                   "Hook: unsupported self-damage rejected at config validation") && passed;
  }
  return passed;
}
}  // namespace cts::test
