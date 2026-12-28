/***************************************************************************
  文件名称：StatusTests.cpp
  功    能：验证状态相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 ActionExecutor、DamageAction、StatusActions 中的声明。
  说    明：每组独立构造战斗；不依赖B的正式卡牌或遗物定义。
 ***************************************************************************/
#include <limits>
#include <memory>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/DamageAction.h"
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
using battle::BossMechanic;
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
using battle::kArtifactStatus;
using battle::kFocusStatus;
using battle::kPoisonStatus;
using battle::kRendStatus;
using battle::kSleepingStatus;
using battle::kStrengthStatus;
using battle::kTemporaryStrengthStatus;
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
  返 回 值：轮次1的PlayerAction战斗。
  说    明：供状态相关用例使用。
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
  说    明：不调用advance来绕过子行为调度。
 ***************************************************************************/
ExecutorState Run(BattleState& state, std::unique_ptr<GameAction> action) {
  ActionExecutor executor(state);
  executor.begin(std::move(action));
  return executor.runUntilBlocked();
}

/***************************************************************************
  函数名称：Hook
  功    能：创建一条测试钩子。
  输入参数：owner：所属实体；priority：优先级；amount：本次数值变化量。
  返 回 值：CardResolved时机的Actor格挡注册项。
  说    明：使用整数边界构造可观察的顺序测试。
 ***************************************************************************/
RegisteredHook Hook(EntityId owner, int priority, int amount) {
  return {owner, HookSpec{HookPoint::CardResolved,
                          priority,
                          {PrimitiveEffectSpec{TargetBinding::Actor,
                                               GainBlockSpec{amount}}}}};
}
}  // namespace

/***************************************************************************
  函数名称：runStatusTests
  功    能：执行状态测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：每次check均先执行，失败不会跳过后续检查。
 ***************************************************************************/
bool runStatusTests() {
  bool passed = true;
  {
    using namespace battle;
    auto state = MakeBattle();
    auto& swordsman = state.enemies[0];
    auto& mirror = state.enemies[1];
    swordsman.monster = MonsterMechanic::Swordsman;
    mirror.monster = MonsterMechanic::Mirror;
    mirror.hp = 3;
    state.players[0].extraPoisonTicks = 2;
    state.players[1].extraPoisonTicks = 10;
    state.players[1].hp = 0;
    StatusSystem::Apply(state, kActor, kEnemy, kPoisonStatus, 8);
    const auto rng = state.enemyDecisionRandom;
    const int preview = PreviewPoisonDamage(state, kEnemy);
    passed =
        check(
            preview == 18 && PreviewPoisonDamage(state, kEnemy) == preview &&
                swordsman.hp == 40 && mirror.hp == 3 &&
                state.enemyDecisionRandom == rng &&
                StatusSystem::Stacks(state, kEnemy, kPoisonStatus) == 8,
            "Poison forecast uses living catalysts, decrement and mirror HP without changing state") &&
        passed;
    passed = check(Run(state, std::make_unique<PoisonTickAction>(kEnemy)) ==
                           ExecutorState::Idle &&
                       swordsman.hp == 40 - preview && !mirror.hp &&
                       StatusSystem::Stacks(state, kEnemy, kPoisonStatus) == 5,
                   "Real poison loss matches the mirror-aware forecast") &&
             passed;
  }
  {
    using namespace battle;
    auto state = MakeBattle();
    auto& enemy = state.enemies[0];
    state.players[0].extraPoisonTicks = 2;
    StatusSystem::Apply(state, kActor, kEnemy, kPoisonStatus, 30);
    StatusSystem::Apply(state, kEnemy, kEnemy, kIntangibleStatus, 1);
    StatusSystem::Apply(state, kEnemy, kActor, kPoisonStatus, 10);
    StatusSystem::Apply(state, kActor, kActor, kCardIntangibleStatus, 1);
    passed =
        check(
            PreviewPoisonDamage(state, kEnemy) == 3 &&
                PreviewPoisonDamage(state, kActor) == 1,
            "Per-hit intangible caps apply to forecast; player poison ignores catalysts") &&
        passed;
    enemy.dragonTransitionGuard = true;
    passed =
        check(
            PreviewPoisonDamage(state, kEnemy) == 0 &&
                Run(state, std::make_unique<DamageAction>(
                               kActor, kEnemy, 20, DamageKind::HpLoss)) ==
                    ExecutorState::Idle &&
                enemy.hp == 40 && enemy.isAlive(),
            "Phase guard stops damage and poison without changing liveness") &&
        passed;
    enemy.dragonTransitionGuard = false;
    StatusSystem::Remove(state, kEnemy, kIntangibleStatus, std::nullopt);
    enemy.monster = MonsterMechanic::Champion;
    enemy.monsterChampionPending = true;
    passed =
        check(PreviewPoisonDamage(state, kEnemy) == 0,
              "Champion pending threshold also suppresses poison forecast") &&
        passed;
    enemy.monster = MonsterMechanic::None;
    enemy.mechanic = BossMechanic::Giant;
    StatusSystem::Apply(state, kEnemy, kEnemy, kSleepingStatus, 1);
    passed = check(PreviewPoisonDamage(state, kEnemy) == 0,
                   "Sleeping Giant shows no effective poison damage") &&
             passed;
  }
  {
    using namespace battle;
    auto state = MakeBattle();
    auto& enemy = state.enemies[0];
    StatusSystem::Apply(state, kEnemy, kEnemy, kDormantStatus, 1);
    StatusSystem::Apply(state, kActor, kEnemy, kPoisonStatus, 5);
    StatusSystem::Apply(state, kActor, kEnemy, kVulnerableStatus, 2);
    StatusSystem::Apply(state, kActor, kEnemy, kShatterStatus, 1);
    StatusSystem::Apply(state, kEnemy, kEnemy, kTemporaryStrengthStatus, 3);
    StatusSystem::Apply(state, kActor, kEnemy, kTemporaryStrengthStatus, -3);
    state.players[0].extraPoisonTicks = 1;
    passed =
        check(
            StatusSystem::AttackAmount(state, kActor, kEnemy, 8) == 8 &&
                StatusSystem::Stacks(state, kEnemy, kTemporaryStrengthStatus) ==
                    0 &&
                StatusSystem::AttackAmount(state, kEnemy, kActor, 8) == 11 &&
                PreviewPoisonDamage(state, kEnemy) == 0 &&
                Run(state, std::make_unique<PoisonTickAction>(
                               kEnemy, PoisonTickAction::Trigger::Extra)) ==
                    ExecutorState::Idle &&
                enemy.hp == 40 &&
                StatusSystem::Stacks(state, kEnemy, kPoisonStatus) == 5 &&
                Run(state, std::make_unique<PoisonTickAction>(kEnemy)) ==
                    ExecutorState::Idle &&
                enemy.hp == 40 &&
                StatusSystem::Stacks(state, kEnemy, kPoisonStatus) == 4,
            "Dormancy keeps debuffs but prevents attack modifiers and extra poison; natural poison still decays") &&
        passed;
    StatusSystem::Remove(state, kEnemy, kDormantStatus, std::nullopt);
    passed =
        check(
            StatusSystem::AttackAmount(state, kActor, kEnemy, 8) == 18 &&
                StatusSystem::AttackAmount(state, kEnemy, kActor, 8) == 8 &&
                PreviewPoisonDamage(state, kEnemy) == 7,
            "Removing dormancy immediately restores the remaining debuff effects") &&
        passed;
  }
  {
    using namespace battle;
    auto state = MakeBattle();
    auto& dragon = state.enemies[0];
    dragon.mechanic = BossMechanic::Dragon;
    StatusSystem::Apply(state, kEnemy, kEnemy, kStrengthStatus, 9);
    StatusSystem::Apply(state, kActor, kEnemy, kStrengthStatus, -4);
    StatusSystem::Apply(state, kEnemy, kEnemy, kDexterityStatus, 3);
    StatusSystem::Apply(state, kActor, kEnemy, kDexterityStatus, -3);
    StatusSystem::Apply(state, kActor, kEnemy, kTemporaryStrengthStatus, -4);
    StatusSystem::Apply(state, kActor, kEnemy, kShatterStatus, 2);
    StatusSystem::Apply(state, kActor, kEnemy, kWeakStatus, 1);
    StatusSystem::Apply(state, kEnemy, kEnemy, kRegenerationStatus, 1);
    StatusSystem::Apply(state, kEnemy, kEnemy, kArtifactStatus, 2);
    dragon.dragonTransitionGuard = true;
    passed =
        check(
            StatusSystem::CleanseDragon(state, kEnemy) ==
                    StatusResult::Changed &&
                StatusSystem::Stacks(state, kEnemy, kStrengthStatus) == 9 &&
                StatusSystem::Stacks(state, kEnemy, kDexterityStatus) == 3 &&
                StatusSystem::Stacks(state, kEnemy, kTemporaryStrengthStatus) ==
                    0 &&
                StatusSystem::Stacks(state, kEnemy, kShatterStatus) == 0 &&
                StatusSystem::Stacks(state, kEnemy, kWeakStatus) == 0 &&
                StatusSystem::Stacks(state, kEnemy, kRegenerationStatus) == 1 &&
                StatusSystem::Apply(state, kActor, kEnemy, kPoisonStatus, 10) ==
                    StatusResult::Skipped &&
                StatusSystem::Stacks(state, kEnemy, kArtifactStatus) == 2,
            "Dragon cleanse restores positive contributions and guard does not spend Artifact") &&
        passed;
  }
  {
    auto state = MakeBattle();
    passed = check(Run(state, std::make_unique<ApplyStatusAction>(
                                  kActor, kEnemy, kPoisonStatus, 3)) ==
                           ExecutorState::Idle &&
                       StatusSystem::Stacks(state, kEnemy, kPoisonStatus) == 3,
                   "Status: apply creates one poison record") &&
             passed;
    passed =
        check(StatusSystem::Apply(state, kPartner, kEnemy, kPoisonStatus, 2) ==
                      StatusResult::Changed &&
                  state.enemies[0].statuses.size() == 1 &&
                  state.enemies[0].statuses.front().source == kPartner &&
                  StatusSystem::Stacks(state, kEnemy, kPoisonStatus) == 5 &&
                  StatusSystem::Stacks(state, kEnemy2, kPoisonStatus) == 0 &&
                  StatusSystem::Stacks(state, kActor, kPoisonStatus) == 0,
              "Status: stacks merge and stay on one entity") &&
        passed;
    passed = check(StatusSystem::Apply(state, kActor, kActor, kWeakStatus, 0) ==
                           StatusResult::Skipped &&
                       state.players[0].statuses.empty(),
                   "Status: zero stacks do not create a record") &&
             passed;
    passed =
        check(StatusSystem::Apply(state, kActor, kActor, kWeakStatus, -1) ==
                      StatusResult::Fault &&
                  StatusSystem::Apply(state, kActor, kActor, StatusTypeId{999},
                                      1) == StatusResult::Fault &&
                  state.players[0].statuses.empty(),
              "Status: negative or unknown type rejected without mutation") &&
        passed;
    state.players[1].hp = 0;
    passed = check(StatusSystem::Apply(state, kActor, kPartner, kPoisonStatus,
                                       4) == StatusResult::Skipped &&
                       state.players[1].statuses.empty(),
                   "Status: dead target does not gain status") &&
             passed;
  }
  {
    auto state = MakeBattle();
    const auto max = std::numeric_limits<std::int32_t>::max();
    StatusSystem::Apply(state, kActor, kActor, kStrengthStatus, max);
    passed =
        check(StatusSystem::Apply(state, kActor, kActor, kStrengthStatus, 1) ==
                      StatusResult::Fault &&
                  StatusSystem::Stacks(state, kActor, kStrengthStatus) == max,
              "Status: stack overflow leaves old value") &&
        passed;
    passed = check(!StatusSystem::AttackAmount(state, kActor, kEnemy, 1),
                   "Status: attack overflow is rejected") &&
             passed;
  }
  {
    auto state = MakeBattle();
    StatusSystem::Apply(state, kActor, kEnemy, kPoisonStatus, 2);
    state.enemies[0].block = 20;
    passed =
        check(Run(state, std::make_unique<PoisonTickAction>(kEnemy)) ==
                      ExecutorState::Idle &&
                  state.enemies[0].hp == 38 && state.enemies[0].block == 20 &&
                  StatusSystem::Stacks(state, kEnemy, kPoisonStatus) == 1,
              "Poison: bypass block and decay after damage") &&
        passed;
    passed = check(Run(state, std::make_unique<PoisonTickAction>(kEnemy)) ==
                           ExecutorState::Idle &&
                       state.enemies[0].hp == 37 &&
                       state.enemies[0].statuses.empty(),
                   "Poison: last stack removed after second tick") &&
             passed;
    passed = check(Run(state, std::make_unique<PoisonTickAction>(kEnemy)) ==
                           ExecutorState::Idle &&
                       state.enemies[0].hp == 37,
                   "Poison: no stack is a no-op") &&
             passed;
  }
  {
    auto state = MakeBattle();
    StatusSystem::Apply(state, kActor, kActor, kStrengthStatus, 2);
    StatusSystem::Apply(state, kEnemy, kActor, kWeakStatus, 2);
    StatusSystem::Apply(state, kActor, kEnemy, kVulnerableStatus, 1);
    state.enemies[0].block = 4;
    passed =
        check(StatusSystem::AttackAmount(state, kActor, kEnemy, 10) == 13 &&
                  Run(state, std::make_unique<StatusDamageAction>(
                                 kActor, kEnemy, 10)) == ExecutorState::Idle &&
                  state.enemies[0].block == 0 && state.enemies[0].hp == 31,
              "Attack: strength, weak, vulnerable then existing block rule") &&
        passed;
    passed =
        check(Run(state, std::make_unique<DecayTimedStatusesAction>(kActor)) ==
                      ExecutorState::Idle &&
                  StatusSystem::Stacks(state, kActor, kWeakStatus) == 1 &&
                  StatusSystem::Stacks(state, kActor, kStrengthStatus) == 2 &&
                  state.players[0].statuses.back().remainingTurns == 1,
              "Status: timed decay preserves permanent strength") &&
        passed;
    passed =
        check(Run(state, std::make_unique<DecayTimedStatusesAction>(kEnemy)) ==
                      ExecutorState::Idle &&
                  StatusSystem::Stacks(state, kEnemy, kVulnerableStatus) == 0 &&
                  state.enemies[0].statuses.empty(),
              "Status: timed zero removes record") &&
        passed;
  }
  {
    auto state = MakeBattle();
    StatusSystem::Apply(state, EntityId{999}, kEnemy, kWeakStatus, 1);
    StatusSystem::Apply(state, kActor, kEnemy, kWeakStatus, 2);
    StatusSystem::Apply(state, kPartner, kEnemy, kWeakStatus, 2);
    const auto aid = [&](EntityId defender) {
      return StatusSystem::TeammateAttackAid(state, kEnemy, defender, 20, 1);
    };
    passed =
        check(
            !aid(kActor) && !aid(kPartner),
            "Attack aid: unknown oldest Weak layer gives neither seat credit") &&
        passed;
    StatusSystem::Decay(state, kEnemy, kWeakStatus);
    const auto first = aid(kPartner);
    passed =
        check(
            first && first->player == kA && first->prevented == 5 &&
                !aid(kActor),
            "Attack aid: oldest Weak layer wins over refreshes without self-credit") &&
        passed;
    StatusSystem::Remove(state, kEnemy, kWeakStatus, 2);
    const auto second = aid(kActor);
    passed =
        check(second && second->player == kB && second->prevented == 5 &&
                  !aid(kPartner),
              "Attack aid: consuming older Weak layers transfers ownership") &&
        passed;
    StatusSystem::Remove(state, kEnemy, kWeakStatus, std::nullopt);
    passed = check(!aid(kActor) && !aid(kPartner),
                   "Attack aid: cleared Weak gives no credit") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].mechanic = BossMechanic::Giant;
    state.players[0].block = 100;
    StatusSystem::Apply(state, kEnemy, kActor, kVulnerableStatus, 1);
    StatusSystem::Apply(state, kEnemy, kEnemy, kArtifactStatus, 2);
    StatusSystem::Apply(state, kPartner, kEnemy, kWeakStatus, 1);
    StatusSystem::Apply(state, kPartner, kEnemy, kStrengthStatus, -3);
    const auto aid = [&] {
      return StatusSystem::TeammateAttackAid(state, kEnemy, kActor, 20, 1);
    };
    passed =
        check(!aid(),
              "Attack aid: Artifact-blocked effects do not enter provenance") &&
        passed;
    StatusSystem::Apply(state, kPartner, kEnemy, kWeakStatus, 1);
    StatusSystem::Apply(state, kPartner, kEnemy, kStrengthStatus, -3);
    StatusSystem::Apply(state, kPartner, kEnemy, kTemporaryStrengthStatus, -2);
    StatusSystem::Apply(state, kEnemy, kEnemy, kSleepingStatus, 1);
    passed =
        check(
            !aid(),
            "Attack aid: sleeping Giant's suppressed debuffs give no credit") &&
        passed;
    StatusSystem::Remove(state, kEnemy, kSleepingStatus, std::nullopt);
    const auto awake = aid();
    passed =
        check(
            awake && awake->player == kB && awake->prevented == 14 &&
                awake->bonus == 0,
            "Attack aid: jointly compare Weak and both Strength types before Block") &&
        passed;
  }
  {
    auto state = MakeBattle();
    StatusSystem::Apply(state, kEnemy, kEnemy, kStrengthStatus, 5);
    StatusSystem::Apply(state, kPartner, kEnemy, kStrengthStatus, -3);
    StatusSystem::Apply(state, kActor, kEnemy, kStrengthStatus, -1);
    StatusSystem::Apply(state, kPartner, kEnemy, kTemporaryStrengthStatus, 2);
    const auto aid =
        StatusSystem::TeammateAttackAid(state, kEnemy, kActor, 20, 1);
    passed =
        check(
            aid && aid->player == kB && aid->prevented == 3,
            "Attack aid: negative Strength reduces an enemy's positive net Strength") &&
        passed;
    StatusSystem::Apply(state, kPartner, kEnemy, kStrengthStatus, 3);
    passed =
        check(!StatusSystem::TeammateAttackAid(state, kEnemy, kActor, 20, 1),
              "Attack aid: opposite applications by one source cancel") &&
        passed;
  }
  {
    auto state = MakeBattle();
    StatusSystem::Apply(state, kPartner, kActor, kTemporaryStrengthStatus, 3);
    StatusSystem::Apply(state, kActor, kActor, kTemporaryStrengthStatus, -3);
    passed =
        check(
            state.players[0].statuses.empty(),
            "Attack aid: exactly offset sources do not expose a zero status") &&
        passed;
    StatusSystem::Apply(state, kPartner, kActor, kStrengthStatus, 1);
    StatusSystem::Apply(state, kActor, kActor, kStrengthStatus, 4);
    StatusSystem::Apply(state, kActor, kActor, kFocusStatus, 1);
    StatusSystem::Apply(state, kActor, kEnemy, kRendStatus, 1);
    StatusSystem::Apply(state, kActor, kEnemy, kVulnerableStatus, 1);
    state.players[1].hp = 0;
    auto staged = state;
    state.players[0].statuses.clear();
    const auto aid = [&] {
      return StatusSystem::TeammateAttackAid(state, kActor, kEnemy, 4, 3);
    };
    passed =
        check(!aid(),
              "Attack aid: clearing a collection also clears attribution") &&
        passed;
    state.players[0].statuses.swap(staged.players[0].statuses);
    const auto before = aid();
    passed =
        check(
            before && before->player == kB && before->bonus == 6 &&
                before->prevented == 0,
            "Attack aid: zero-net offsets and dead teammate buffs survive copy and swap") &&
        passed;
    StatusSystem::Remove(state, kActor, kTemporaryStrengthStatus, std::nullopt);
    const auto after = aid();
    passed =
        check(
            after && after->bonus == 1,
            "Attack aid: expiry drops zero-net temporary Strength, not permanent Strength") &&
        passed;
    StatusSystem::Remove(state, kActor, kStrengthStatus, 1);
    passed =
        check(
            !aid(),
            "Attack aid: partial removal consumes the oldest same-sign source first") &&
        passed;
  }
  {
    auto state = MakeBattle();
    const std::vector<EffectSpec> effects = {
        PrimitiveEffectSpec{TargetBinding::CommandTargets,
                            ApplyStatusSpec{kVulnerableStatus, 1}},
        PrimitiveEffectSpec{TargetBinding::CommandTargets, DealDamageSpec{10}}};
    auto result = EffectResolver::Resolve(effects, kActor, {kEnemy});
    auto* actions =
        std::get_if<std::vector<std::unique_ptr<GameAction>>>(&result);
    bool ok =
        actions && actions->size() == 2 && state.enemies[0].statuses.empty();
    if (ok) {
      ok = Run(state, std::move((*actions)[0])) == ExecutorState::Idle &&
           Run(state, std::move((*actions)[1])) == ExecutorState::Idle &&
           state.enemies[0].hp == 25;
    }
    passed =
        check(ok, "Effect: parsed attack reads status at execution time") &&
        passed;
    passed =
        check(std::holds_alternative<ActionFault>(EffectResolver::Resolve(
                  {PrimitiveEffectSpec{TargetBinding::Actor,
                                       ApplyStatusSpec{StatusTypeId{999}, 1}}},
                  kActor, {})),
              "Effect: unknown status rejected before cost") &&
        passed;
    passed = check(std::holds_alternative<ActionFault>(EffectResolver::Resolve(
                       {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                            ApplyStatusSpec{kPoisonStatus, 2}}},
                       kActor, {})),
                   "Effect: status missing command target rejected") &&
             passed;
  }
  {
    auto state = MakeBattle();
    const auto max = std::numeric_limits<int>::max();
    // 登记顺序与优先级相反。先执行 priority -1 的 +2，再尝试 +max。
    auto hooks = std::make_shared<const std::vector<RegisteredHook>>(
        std::vector<RegisteredHook>{Hook(kActor, 10, max),
                                    Hook(kActor, -1, 2)});
    passed = check(Run(state, std::make_unique<HookDispatchAction>(
                                  hooks, HookPoint::CardResolved, kActor)) ==
                           ExecutorState::Stopped &&
                       state.players[0].block == 2,
                   "Hook: lower priority runs first and child completes") &&
             passed;
    state = MakeBattle();
    hooks = std::make_shared<const std::vector<RegisteredHook>>(
        std::vector<RegisteredHook>{Hook(kActor, 0, 2), Hook(kActor, 0, max)});
    passed = check(Run(state, std::make_unique<HookDispatchAction>(
                                  hooks, HookPoint::CardResolved, kActor)) ==
                           ExecutorState::Stopped &&
                       state.players[0].block == 2,
                   "Hook: equal priority preserves registration order") &&
             passed;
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
    passed =
        check(Run(state, std::make_unique<HookDispatchAction>(
                             hooks, HookPoint::BattleStarted, std::nullopt)) ==
                      ExecutorState::Stopped &&
                  state.players[0].block == 2 && state.players[1].block == 1,
              "Hook: global equal priority uses fixed seat order") &&
        passed;
    passed =
        check(!HookSystem::Valid(
                  state, {RegisteredHook{
                             kActor,
                             HookSpec{HookPoint::TurnStarting,
                                      0,
                                      {PrimitiveEffectSpec{TargetBinding::Actor,
                                                           PayHpSpec{1}}}}}}),
              "Hook: unsupported self-damage rejected at config validation") &&
        passed;
  }
  return passed;
}
}  // namespace cts::test
