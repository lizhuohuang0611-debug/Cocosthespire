/***************************************************************************
  文件名称：ContentPlanningTests.cpp
  功    能：验证内容规划相关的行为和边界条件。
  调用关系：TestMain调用runContentPlanningTests。
  说    明：测试注册表与策略是独立夹具，不是B的正式内容库。
 ***************************************************************************/
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/ContentAssembly.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/EnemyPlanning.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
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
using battle::CharacterDefinition;
using battle::CharacterDefinitionId;
using battle::ContentAssembly;
using battle::ContentRegistry;
using battle::ContentRuleId;
using battle::DealDamageSpec;
using battle::DecisionRandom;
using battle::DecisionReason;
using battle::DrawSystem;
using battle::EnemyContentBinding;
using battle::EnemyDecisionView;
using battle::EnemyDefinition;
using battle::EnemyDefinitionId;
using battle::EnemyIntent;
using battle::EnemyPlan;
using battle::EnemyPlanning;
using battle::EnemyPolicyId;
using battle::EnemyState;
using battle::EnemyTargetPolicy;
using battle::EntityId;
using battle::ExecuteEnemyPlanAction;
using battle::ExecutorState;
using battle::GainBlockSpec;
using battle::HookPoint;
using battle::IContentRule;
using battle::IEnemyPolicy;
using battle::IntentKind;
using battle::PayHpSpec;
using battle::PlayCardResult;
using battle::PlayerId;
using battle::PlayerState;
using battle::PrimitiveEffectSpec;
using battle::RelicDefinition;
using battle::RelicDefinitionId;
using battle::StatusSystem;
using battle::TargetBinding;
using battle::TargetDomain;
using battle::TurnConfig;
using battle::TurnManager;
using battle::TurnResult;
using battle::kPoisonStatus;
using battle::kStrengthStatus;
constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kActorA{101};
constexpr EntityId kActorB{102};
constexpr EntityId kEnemyA{201};
constexpr EntityId kEnemyB{202};
constexpr CharacterDefinitionId kCharacter{1};
constexpr RelicDefinitionId kRelic{2};
constexpr EnemyDefinitionId kEnemyDefinition{3};
constexpr EnemyPolicyId kPolicy{4};
constexpr CardDefinitionId kCard{5};
constexpr CardInstanceId kCardA{11};
constexpr CardInstanceId kCardB{21};

/***************************************************************************
  类型名称：TestPolicy
  功    能：模拟B的可配置只读策略。
  说    明：可以观察策略调用次数与reason；真实策略不依赖可变计数器。
 ***************************************************************************/
class TestPolicy final : public IEnemyPolicy {
 public:
  EnemyTargetPolicy targetPolicy = EnemyTargetPolicy::LowestHp;
  std::vector<EntityId> preferred;
  bool invalid = false;
  bool invalid_random = false;
  bool only_block = false;
  bool choose_move_randomly = false;
  bool add_status = true;
  int attack = 6;
  mutable int calls = 0;
  mutable DecisionReason lastReason = DecisionReason::RoundPlanning;
  mutable std::optional<EnemyIntent> previous;

  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：view：只读视图；random：房主随机适配器。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
   ***************************************************************************/
  EnemyPlan plan(const EnemyDecisionView& view,
                 DecisionRandom& random) const override {
    ++calls;
    lastReason = view.reason;
    previous = view.previous;
    EnemyPlan result{};
    result.moveId = choose_move_randomly ? random.uniformIndex(10) : 77;
    if (invalid_random) random.uniformIndex(0);
    result.targetPolicy = targetPolicy;
    result.preferredTargets = preferred;
    if (!only_block) {
      result.effects.push_back(PrimitiveEffectSpec{
          TargetBinding::IntentTargets, DealDamageSpec{invalid ? -1 : attack}});
    }
    result.effects.push_back(
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{4}});
    if (!only_block && add_status) {
      result.effects.push_back(PrimitiveEffectSpec{
          TargetBinding::IntentTargets, ApplyStatusSpec{kPoisonStatus, 2}});
    }
    return result;
  }
};

/***************************************************************************
  类型名称：TestRegistry
  功    能：为测试提供稳定定义与策略地址。
  说    明：所有查找严格按ID；未知返回nullptr。
 ***************************************************************************/
class TestRegistry final : public ContentRegistry {
 public:
  CharacterDefinition character{};
  RelicDefinition relic{};
  EnemyDefinition enemy{};
  CardDefinition card{};
  TestPolicy policy;
  /***************************************************************************
    函数名称：TestRegistry
    功    能：建立最小内容集合。
    输入参数：无。
    返 回 值：无。
    说    明：角色开战+2力量，遗物轮初+3格挡。
   ***************************************************************************/
  TestRegistry() {
    character.id = kCharacter;
    character.baseMaxHp = 50;
    character.baseEnergy = 4;
    character.drawPerTurn = 1;
    character.hooks.push_back(
        {HookPoint::BattleStarted,
         0,
         {PrimitiveEffectSpec{TargetBinding::Actor,
                              ApplyStatusSpec{kStrengthStatus, 2}}}});
    relic.id = kRelic;
    relic.hooks.push_back(
        {HookPoint::TurnStarting,
         0,
         {PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{3}}}});
    enemy.id = kEnemyDefinition;
    enemy.maxHp = 40;
    enemy.policy = kPolicy;
    card.id = kCard;
    card.base.energyCost = 1;
    card.base.playTargets = {TargetDomain::None, 0, 0};
    card.base.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{5}}};
  }
  /***************************************************************************
    函数名称：findCard
    功    能：按定义编号查找牌。
    输入参数：id：卡牌定义编号。
    返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findCard 接口。
   ***************************************************************************/
  const CardDefinition* findCard(CardDefinitionId id) const override {
    return id == kCard ? &card : nullptr;
  }
  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：id：待定位的角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findCharacter 接口。
   ***************************************************************************/
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    return id == kCharacter ? &character : nullptr;
  }
  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：id：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findRelic 接口。
   ***************************************************************************/
  const RelicDefinition* findRelic(RelicDefinitionId id) const override {
    return id == kRelic ? &relic : nullptr;
  }
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：id：待定位的敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return id == kEnemyDefinition ? &enemy : nullptr;
  }
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：id：待定位的敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findEnemyPolicy 接口。
   ***************************************************************************/
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return id == kPolicy ? &policy : nullptr;
  }
  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：未命名参数：内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：以 nullptr 为依据。
   ***************************************************************************/
  const IContentRule* findRule(ContentRuleId) const override { return nullptr; }
};

/***************************************************************************
  函数名称：MakeBattle
  功    能：创建已建堆但未开始的两席位战斗。
  输入参数：two_enemies：是否加入第二个敌人，默认为 false。
  返 回 值：初始化阶段状态。
  说    明：A/B共用同一静态定义，实例、随机流、生命值独立。
 ***************************************************************************/
BattleState MakeBattle(bool two_enemies = false) {
  BattleState state;
  state.phase = BattlePhase::Initialization;
  state.stamp.round = 0;
  PlayerState a;
  a.player = kA;
  a.entity = kActorA;
  a.hp = a.maxHp = 50;
  a.piles.draw = {kCardA};
  PlayerState b = a;
  b.player = kB;
  b.entity = kActorB;
  b.hp = 30;
  b.piles.draw = {kCardB};
  DrawSystem::SeedShuffleRandom(a, 42, 0);
  DrawSystem::SeedShuffleRandom(b, 42, 1);
  state.players = {a, b};
  state.cardInstances = {{kCardA, kCard, kA, false},
                         {kCardB, kCard, kB, false}};
  EnemyState enemy;
  enemy.entity = kEnemyA;
  enemy.hp = enemy.maxHp = 40;
  state.enemies.push_back(enemy);
  if (two_enemies) {
    enemy.entity = kEnemyB;
    state.enemies.push_back(enemy);
  }
  return state;
}

/***************************************************************************
  函数名称：Assemble
  功    能：获取装配信息。
  输入参数：state：战斗状态；registry：供查找定义和规则的内容注册表。
  返 回 值：配置或nullopt。
  说    明：故意逆序传入绑定，检查实际顺序由权威状态确定。
 ***************************************************************************/
std::optional<TurnConfig> Assemble(const BattleState& state,
                                   const TestRegistry& registry) {
  std::vector<EnemyContentBinding> enemies{{kEnemyA, kEnemyDefinition}};
  if (state.enemies.size() == 2)
    enemies.insert(enemies.begin(), {kEnemyB, kEnemyDefinition});
  return ContentAssembly::Build(
      state, registry, {{kB, kCharacter, {}}, {kA, kCharacter, {kRelic}}},
      enemies, 1234);
}
}  // namespace

/***************************************************************************
  函数名称：runContentPlanningTests
  功    能：执行内容规划测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：所有用例采用独立状态；参考工程的旧模块仍是替身。
 ***************************************************************************/
bool runContentPlanningTests() {
  bool passed = true;
  {
    TestRegistry registry;
    auto state = MakeBattle();
    const auto a_rng = state.players[0].shuffleRandom;
    const auto b_rng = state.players[1].shuffleRandom;
    auto config = Assemble(state, registry);
    passed =
        check(
            config && config->cards.size() == 1 &&
                config->seats[0].player == kA &&
                config->seats[0].baseEnergy == 4 && config->hooks.size() == 3 &&
                config->hooks[0].owner == kActorA &&
                config->hooks[1].owner == kActorA &&
                config->hooks[2].owner == kActorB &&
                config->enemies[0].policy == &registry.policy &&
                state.players[0].piles.draw ==
                    std::vector<CardInstanceId>{kCardA} &&
                state.players[0].shuffleRandom == a_rng,
            "Content: registry assembly, stable seats, deduplicated cards and no mutation") &&
        passed;
    if (!config) return false;
    ActionExecutor executor(state);
    TurnManager turns(executor, *config);
    passed =
        check(turns.StartFirstRound() == TurnResult::Advanced &&
                  state.players[0].energy == 4 &&
                  state.players[1].energy == 4 && state.players[0].block == 3 &&
                  state.players[1].block == 0 &&
                  StatusSystem::Stacks(state, kActorA, kStrengthStatus) == 2 &&
                  state.players[0].piles.hand ==
                      std::vector<CardInstanceId>{kCardA},
              "Content: automatic character/relic hooks before normal draw") &&
        passed;
    const auto& intent = state.enemies[0].intent;
    passed = check(intent && intent->moveId == 77 &&
                       intent->targets == std::vector<EntityId>{kActorB} &&
                       intent->previews.size() == 3 &&
                       intent->previews[0].kind == IntentKind::Attack &&
                       intent->previews[1].kind == IntentKind::Block &&
                       intent->previews[2].status == kPoisonStatus,
                   "Intent: lowest HP and attack/block/status preview") &&
             passed;
    const auto decision_rng = state.enemyDecisionRandom;
    passed =
        check(
            EnemyPlanning::Refresh(state, *config,
                                   DecisionReason::BoardChanged) &&
                state.enemyDecisionRandom == decision_rng &&
                registry.policy.calls == 1 &&
                state.players[0].shuffleRandom == a_rng &&
                state.players[1].shuffleRandom == b_rng,
            "Intent: unchanged valid target does not replan or consume RNG") &&
        passed;
    const auto play = turns.TryPlay(kA, kCardA, {});
    passed =
        check(play == PlayCardResult::Resolved && registry.policy.calls == 1 &&
                  state.players[0].energy == 3 && state.players[0].block == 8,
              "Intent: successful play preserves legal target") &&
        passed;
    turns.EndTurn(kA);
    passed =
        check(
            turns.EndTurn(kB) == TurnResult::Advanced &&
                state.stamp.round == 2 && state.players[1].hp == 22 &&
                state.enemies[0].block == 4 &&
                StatusSystem::Stacks(state, kActorB, kPoisonStatus) == 1 &&
                registry.policy.calls == 2,
            "Enemy: attack, self block and poison execute; next round replans") &&
        passed;
  }
  {
    TestRegistry registry;
    auto state = MakeBattle();
    state.cardInstances[0].upgraded = true;
    passed = check(!Assemble(state, registry),
                   "Content: missing upgraded form rejected") &&
             passed;
    state.cardInstances[0].upgraded = false;
    registry.enemy.policy = EnemyPolicyId{99};
    passed =
        check(!Assemble(state, registry), "Content: missing policy rejected") &&
        passed;
    registry.enemy.policy = kPolicy;
    passed = check(!ContentAssembly::Build(
                       state, registry,
                       {{kA, kCharacter, {RelicDefinitionId{99}}},
                        {kB, kCharacter, {}}},
                       {{kEnemyA, kEnemyDefinition}}, 1),
                   "Content: unknown relic rejected") &&
             passed;
    passed =
        check(!ContentAssembly::Build(
                  state, registry, {{kA, kCharacter, {}}, {kA, kCharacter, {}}},
                  {{kEnemyA, kEnemyDefinition}}, 1),
              "Content: duplicate seat rejected") &&
        passed;
    registry.card.base.energyCost = -1;
    passed = check(!Assemble(state, registry),
                   "Content: invalid card fee rejected") &&
             passed;
  }
  {
    TestRegistry registry;
    registry.policy.targetPolicy = EnemyTargetPolicy::RandomLiving;
    registry.policy.choose_move_randomly = true;
    auto a = MakeBattle();
    auto b = a;
    auto config = Assemble(a, registry);
    if (!config) return false;
    a.enemyDecisionRandom.seed(100);
    b.enemyDecisionRandom.seed(100);
    // 有意推进 B 的洗牌随机流两次，只验证随机流隔离，不使用采样值。
    static_cast<void>(b.players[0].shuffleRandom());
    static_cast<void>(b.players[0].shuffleRandom());
    const auto shuffle = a.players[0].shuffleRandom;
    passed =
        check(
            EnemyPlanning::Refresh(a, *config, DecisionReason::RoundPlanning) &&
                EnemyPlanning::Refresh(b, *config,
                                       DecisionReason::RoundPlanning) &&
                a.enemies[0].intent->targets == b.enemies[0].intent->targets &&
                a.enemies[0].intent->moveId == b.enemies[0].intent->moveId &&
                a.enemyDecisionRandom == b.enemyDecisionRandom &&
                a.players[0].shuffleRandom == shuffle,
            "Random: identical decision seed is independent of shuffle usage") &&
        passed;
  }
  {
    TestRegistry registry;
    registry.policy.targetPolicy = EnemyTargetPolicy::LowestHp;
    auto state = MakeBattle(true);
    state.players[1].hp = 1;
    registry.policy.add_status = false;
    auto config = Assemble(state, registry);
    if (!config) return false;
    ActionExecutor executor(state);
    TurnManager turns(executor, *config);
    passed = check(turns.StartFirstRound() == TurnResult::Advanced &&
                       state.enemies[0].intent->targets ==
                           std::vector<EntityId>{kActorB} &&
                       state.enemies[1].intent->targets ==
                           std::vector<EntityId>{kActorB},
                   "Enemy: both enemies initially plan against lower HP B") &&
             passed;
    turns.EndTurn(kA);
    passed =
        check(turns.EndTurn(kB) == TurnResult::Advanced &&
                  state.players[1].hp == 0 && state.players[0].hp == 47 &&
                  state.enemies[1].intent->targets ==
                      std::vector<EntityId>{kActorA} &&
                  registry.policy.calls == 5,
              "Enemy: later enemy replans after first enemy kills target") &&
        passed;
  }
  {
    TestRegistry registry;
    registry.policy.targetPolicy = EnemyTargetPolicy::Specified;
    registry.policy.preferred = {kActorB, kActorA};
    registry.policy.add_status = false;
    auto state = MakeBattle();
    auto config = Assemble(state, registry);
    if (!config) return false;
    state.phase = BattlePhase::EnemyAction;
    ActionExecutor executor(state);
    executor.begin(std::make_unique<ExecuteEnemyPlanAction>(
        kEnemyA, std::make_shared<const TurnConfig>(*config)));
    passed =
        check(
            executor.runUntilBlocked() == ExecutorState::Idle &&
                state.players[0].hp == 44 && state.players[1].hp == 24 &&
                state.enemies[0].intent->targets ==
                    std::vector<EntityId>{kActorB, kActorA},
            "Enemy: specified multi-target effects preserve declared target order") &&
        passed;
  }
  {
    TestRegistry registry;
    registry.policy.targetPolicy = EnemyTargetPolicy::Specified;
    registry.policy.preferred = {kActorB};
    auto state = MakeBattle();
    auto config = Assemble(state, registry);
    if (!config) return false;
    state.players[1].hp = 0;
    state.phase = BattlePhase::EnemyAction;
    ActionExecutor executor(state);
    executor.begin(std::make_unique<ExecuteEnemyPlanAction>(
        kEnemyA, std::make_shared<const TurnConfig>(*config)));
    passed =
        check(
            executor.runUntilBlocked() == ExecutorState::Idle &&
                state.players[0].hp == 50 && state.enemies[0].block == 4 &&
                state.enemies[0].intent->targets.empty() &&
                state.enemies[0].intent->previews.size() == 1,
            "Enemy: no legal preferred target skips target effects but retains actor block") &&
        passed;
  }
  {
    TestRegistry registry;
    registry.policy.targetPolicy = EnemyTargetPolicy::RandomLiving;
    registry.policy.only_block = true;
    auto state = MakeBattle();
    auto config = Assemble(state, registry);
    if (!config) return false;
    const auto rng = state.enemyDecisionRandom;
    passed = check(EnemyPlanning::Refresh(state, *config,
                                          DecisionReason::RoundPlanning) &&
                       state.enemies[0].intent->targets.empty() &&
                       state.enemyDecisionRandom == rng,
                   "Intent: self-only plan does not randomly choose targets") &&
             passed;
    state.enemies[0].hp = 0;
    passed =
        check(EnemyPlanning::Refresh(state, *config,
                                     DecisionReason::BoardChanged) &&
                  !state.enemies[0].intent && !state.enemies[0].plannedMove,
              "Intent: death clears plan and preview") &&
        passed;
  }
  {
    TestRegistry registry;
    registry.policy.choose_move_randomly = true;
    registry.policy.invalid = true;
    auto state = MakeBattle();
    auto config = Assemble(state, registry);
    if (!config) return false;
    const auto rng = state.enemyDecisionRandom;
    passed =
        check(!EnemyPlanning::Refresh(state, *config,
                                      DecisionReason::RoundPlanning) &&
                  !state.enemies[0].intent && state.enemyDecisionRandom == rng,
              "Intent: invalid plan cannot commit RNG or preview") &&
        passed;
    registry.policy.invalid = false;
    registry.policy.invalid_random = true;
    passed =
        check(!EnemyPlanning::Refresh(state, *config,
                                      DecisionReason::RoundPlanning) &&
                  state.enemyDecisionRandom == rng,
              "Intent: zero random domain faults without committing RNG") &&
        passed;
  }
  {
    TestRegistry registry;
    auto state = MakeBattle(true);
    auto config = Assemble(state, registry);
    if (!config) return false;
    state.enemies[0].hp = 1;
    StatusSystem::Apply(state, kActorA, kEnemyA, kPoisonStatus, 2);
    registry.policy.add_status = false;
    ActionExecutor executor(state);
    TurnManager turns(executor, *config);
    turns.StartFirstRound();
    turns.EndTurn(kA);
    passed =
        check(
            turns.EndTurn(kB) == TurnResult::Advanced &&
                state.enemies[0].hp == 0 && !state.enemies[0].intent &&
                state.players[1].hp == 24,
            "Enemy: poison kills planned enemy before attack; second still acts") &&
        passed;
  }
  {
    TestRegistry registry;
    auto state = MakeBattle();
    registry.policy.targetPolicy = EnemyTargetPolicy::Fixed;
    registry.policy.preferred = {kActorB, kActorA};
    auto config = Assemble(state, registry);
    if (!config) return false;
    const auto rng = state.enemyDecisionRandom;
    passed = check(EnemyPlanning::Refresh(state, *config,
                                          DecisionReason::RoundPlanning) &&
                       state.enemies[0].intent->targets ==
                           std::vector<EntityId>{kActorB} &&
                       state.enemyDecisionRandom == rng,
                   "Intent: fixed preferred order does not use RNG") &&
             passed;
    state.players[1].hp = 0;
    passed =
        check(
            EnemyPlanning::Refresh(state, *config,
                                   DecisionReason::BoardChanged) &&
                registry.policy.lastReason == DecisionReason::BoardChanged &&
                registry.policy.previous &&
                registry.policy.previous->targets ==
                    std::vector<EntityId>{kActorB} &&
                state.enemies[0].intent->targets ==
                    std::vector<EntityId>{kActorA},
            "Intent: board-change replans stale target with previous intent") &&
        passed;
  }
  {
    TestRegistry registry;
    auto state = MakeBattle();
    state.players[1].hp = state.players[0].hp;
    auto config = Assemble(state, registry);
    if (!config) return false;
    passed = check(EnemyPlanning::Refresh(state, *config,
                                          DecisionReason::RoundPlanning) &&
                       state.enemies[0].intent->targets ==
                           std::vector<EntityId>{kActorA},
                   "Intent: lowest HP ties use seat order") &&
             passed;
    registry.policy.targetPolicy = EnemyTargetPolicy::RandomLiving;
    state.players[1].hp = 0;
    const auto rng = state.enemyDecisionRandom;
    passed =
        check(EnemyPlanning::Refresh(state, *config,
                                     DecisionReason::RoundPlanning) &&
                  state.enemies[0].intent->targets ==
                      std::vector<EntityId>{kActorA} &&
                  state.enemyDecisionRandom == rng,
              "Random: one living target does not consume a random number") &&
        passed;
  }
  {
    TestRegistry registry;
    auto state = MakeBattle();
    state.players[1].hp = 2;
    registry.card.base.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, PayHpSpec{2}}};
    auto config = Assemble(state, registry);
    if (!config) return false;
    ActionExecutor executor(state);
    TurnManager turns(executor, *config);
    const auto started = turns.StartFirstRound();
    passed =
        check(started == TurnResult::Advanced &&
                  turns.TryPlay(kB, kCardB, {}) == PlayCardResult::ActorDied &&
                  state.phase == BattlePhase::PlayerAction &&
                  state.stamp.round == 1 && state.players[1].hp == 0 &&
                  registry.policy.lastReason == DecisionReason::BoardChanged &&
                  state.enemies[0].intent->targets ==
                      std::vector<EntityId>{kActorA},
              "Intent: real play entry refreshes target after actor death") &&
        passed;
  }
  return passed;
}
}  // namespace cts::test
