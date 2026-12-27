/***************************************************************************
  文件名称：RuntimeEffectTests.cpp
  功    能：检查自定义规则的延迟求值、只读视图、内容验证及接入路径。
  调用关系：TestMain 调用 runRuntimeEffectTests。
  说    明：独立测试内容库，不修改 B 的正式内容实现。
 ***************************************************************************/
#include <stdexcept>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/ContentAssembly.h"
#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using namespace cts::battle;  // 仅限本测试匿名命名空间。
constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kActor{101};
constexpr EntityId kEnemy{201};
constexpr CardInstanceId kPlayed{11};
constexpr CardInstanceId kOther{12};
constexpr CardDefinitionId kCard{1};
constexpr CardDefinitionId kHandCard{2};
constexpr ContentRuleId kRule{1};
constexpr CharacterDefinitionId kCharacter{1};
constexpr EnemyDefinitionId kEnemyDef{1};
constexpr EnemyPolicyId kPolicy{1};
constexpr RelicDefinitionId kRelic{1};

/***************************************************************************
  类型名称：TestRule
  功    能：按最新视图计算格挡或生成故意非法的测试结果。
  说    明：测试用 mutable 仅记录观察值，不代表正式内容规则应保存战斗状态。
 ***************************************************************************/
class TestRule final : public IContentRule {
 public:
  mutable int calls = 0;
  mutable EffectReadView last{};
  /***************************************************************************
    函数名称：evaluate
    功    能：以当前格挡和输入参数产生新的基础效果。
    输入参数：view：值视图；args：测试模式。
    返 回 值：基础效果列表；特定模式模拟异常或非法输出。
    说    明：模式 0 按当前格挡加值；1 返回非法尾部；2 抛异常；
              3 产生自伤；4 返回过多效果；5 无效果；6 按目标状态攻击。
   ***************************************************************************/
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    ++calls;
    last = view;
    const int mode = args.empty() ? 0 : args.front();
    if (mode == 2) {
      throw std::runtime_error("test rule failure");
    }
    if (mode == 3) {
      return {{TargetBinding::Actor, PayHpSpec{1}}};
    }
    if (mode == 4) {
      return std::vector<PrimitiveEffectSpec>(
          129, {TargetBinding::Actor, GainBlockSpec{1}});
    }
    if (mode == 5) {
      return {};
    }
    if (mode == 6) {
      for (const auto& entity : view.combatants) {
        if (!view.targets.empty() && entity.id == view.targets.front()) {
          return {{TargetBinding::CommandTargets,
                   DealDamageSpec{entity.block + 1}}};
        }
      }
      return {};
    }
    if (mode == 1) {
      return {{TargetBinding::Actor, GainBlockSpec{5}},
              {TargetBinding::Actor, GainBlockSpec{-1}}};
    }
    for (const auto& entity : view.combatants) {
      if (entity.id == view.actor) {
        return {{TargetBinding::Actor, GainBlockSpec{entity.block}}};
      }
    }
    return {};
  }
};

/***************************************************************************
  类型名称：TestPolicy
  功    能：提供不攻击的稳定敌人计划。
  说    明：只用于验证内容装配及首轮 Hook。
 ***************************************************************************/
class TestPolicy final : public IEnemyPolicy {
 public:
  /***************************************************************************
    函数名称：plan
    功    能：生成无效果的合法测试计划。
    输入参数：只读决策视图与随机接口（本例不用）。
    返 回 值：空效果的固定计划。
    说    明：不消耗随机数。
   ***************************************************************************/
  EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const override {
    EnemyPlan result{};
    result.moveId = 1;
    result.targetPolicy = EnemyTargetPolicy::Fixed;
    result.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{0}}};
    return result;
  }
};

/***************************************************************************
  类型名称：Registry
  功    能：提供两种卡牌、一个角色、遗物和规则的稳定测试地址。
  说    明：实例生命周期覆盖执行器及所有行为。
 ***************************************************************************/
class Registry final : public ContentRegistry {
 public:
  CardDefinition card{};
  CardDefinition hand{};
  CharacterDefinition character{};
  RelicDefinition relic{};
  EnemyDefinition enemy{};
  TestRule rule;
  TestPolicy policy;

  /***************************************************************************
    函数名称：Registry
    功    能：初始化测试内容。
    输入参数：无。
    返 回 值：无。
    说    明：卡牌先获得 3 格挡，再按实时格挡求值；手牌升级费用 2。
   ***************************************************************************/
  Registry() {
    card.id = kCard;
    card.base.energyCost = 1;
    card.base.playTargets = {TargetDomain::None, 0, 0};
    card.base.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{3}},
        CustomEffectSpec{kRule, {0}}};
    hand.id = kHandCard;
    hand.base.energyCost = 1;
    hand.base.playTargets = {TargetDomain::None, 0, 0};
    hand.upgraded = hand.base;
    hand.upgraded->energyCost = 2;
    character.id = kCharacter;
    character.baseMaxHp = 50;
    character.baseEnergy = 3;
    character.drawPerTurn = 0;
    relic.id = kRelic;
    enemy.id = kEnemyDef;
    enemy.maxHp = 40;
    enemy.policy = kPolicy;
  }
  /***************************************************************************
    函数名称：findCard / findCharacter / findRelic / findEnemy / findEnemyPolicy / findRule
    功    能：按 ID 返回可信定义、策略或规则地址。
    输入参数：对应 ID。
    返 回 值：匹配对象或 nullptr。
    说    明：不修改内容对象。
   ***************************************************************************/
  const CardDefinition* findCard(CardDefinitionId id) const override {
    if (id == kCard) return &card;
    return id == kHandCard ? &hand : nullptr;
  }
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    return id == kCharacter ? &character : nullptr;
  }
  const RelicDefinition* findRelic(RelicDefinitionId id) const override {
    return id == kRelic ? &relic : nullptr;
  }
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return id == kEnemyDef ? &enemy : nullptr;
  }
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return id == kPolicy ? &policy : nullptr;
  }
  const IContentRule* findRule(ContentRuleId id) const override {
    return id == kRule ? &rule : nullptr;
  }
};

/***************************************************************************
  函数名称：MakeBattle
  功    能：构造双人、一个敌人和合法手牌实例。
  输入参数：无。
  返 回 值：玩家行动阶段战斗。
  说    明：队友另有一张牌；规则视图不能将其混入 ownHand。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  state.stamp.round = 1;
  PlayerState a;
  a.player = kA;
  a.entity = kActor;
  a.hp = a.maxHp = 50;
  a.energy = 3;
  a.block = 2;
  a.piles.hand = {kPlayed, kOther};
  PlayerState b = a;
  b.player = kB;
  b.entity = EntityId{102};
  b.piles.hand = {CardInstanceId{21}};
  state.players = {a, b};
  EnemyState e;
  e.entity = kEnemy;
  e.hp = e.maxHp = 40;
  state.enemies = {e};
  state.cardInstances = {{kPlayed, kCard, kA, false},
                         {kOther, kHandCard, kA, true},
                         {CardInstanceId{21}, kHandCard, kB, false}};
  return state;
}

/***************************************************************************
  函数名称：Execute
  功    能：直接运行已准备的单个自定义行为。
  输入参数：state、registry、mode、hook。
  返 回 值：执行器最终状态。
  说    明：用于隔离验证规则边界，不模拟完整出牌扣费。
 ***************************************************************************/
ExecutorState Execute(BattleState& state, Registry& registry, int mode,
                      std::optional<HookPoint> hook = std::nullopt) {
  auto result = RuntimeEffectSystem::Resolve({CustomEffectSpec{kRule, {mode}}},
                                             kActor, {}, &registry, hook);
  auto* actions =
      std::get_if<std::vector<std::unique_ptr<GameAction>>>(&result);
  if (!actions || actions->size() != 1) {
    return ExecutorState::Stopped;
  }
  ActionExecutor executor(state);
  executor.begin(std::move(actions->front()));
  return executor.runUntilBlocked();
}
}  // namespace

/***************************************************************************
  函数名称：runRuntimeEffectTests
  功    能：测试静态校验、运行时读取、派生效果和装配衔接。
  输入参数：无。
  返 回 值：全部检查通过时 true。
  说    明：每个错误场景重新创建独立战斗与注册表。
 ***************************************************************************/
bool runRuntimeEffectTests() {
  bool passed = true;
  {
    Registry registry;
    auto state = MakeBattle();
    auto result = RuntimeEffectSystem::Resolve(registry.card.base.effects,
                                               kActor, {}, &registry);
    const auto* actions =
        std::get_if<std::vector<std::unique_ptr<GameAction>>>(&result);
    passed = check(actions && actions->size() == 2 &&
                       registry.rule.calls == 0 && state.players[0].block == 2,
                   "Custom: preparation never evaluates rule") &&
             passed;
    ActionExecutor executor(state);
    const auto play = PlayCardSystem::TryPlay(executor, kA, kPlayed,
                                              registry.card, {}, &registry);
    passed =
        check(play == PlayCardResult::Resolved && registry.rule.calls == 1 &&
                  state.players[0].block == 10 && state.players[0].energy == 2,
              "Custom: actual earlier effect visible to rule") &&
        passed;
    const auto& view = registry.rule.last;
    passed =
        check(view.actor == kActor && view.stamp.round == 1 &&
                  view.phase == BattlePhase::PlayerAction && !view.hook &&
                  view.combatants.size() == 3 && view.ownHand.size() == 1 &&
                  view.ownHand[0].id == kOther && view.ownHand[0].upgraded &&
                  view.ownHand[0].energyCost == 2,
              "Custom: snapshot excludes resolving and partner hand") &&
        passed;
    passed = check(state.players[1].block == 2 &&
                       state.players[0].piles.discard ==
                           std::vector<CardInstanceId>{kPlayed},
                   "Custom: normal card finish and partner isolation") &&
             passed;
  }
  {
    Registry registry;
    auto state = MakeBattle();
    registry.card.base.effects.push_back(
        CustomEffectSpec{ContentRuleId{99}, {}});
    ActionExecutor executor(state);
    passed = check(PlayCardSystem::TryPlay(executor, kA, kPlayed, registry.card,
                                           {}, &registry) ==
                           PlayCardResult::InvalidContent &&
                       state.players[0].energy == 3 &&
                       state.players[0].block == 2 && registry.rule.calls == 0,
                   "Custom: unknown later rule rejected before cost") &&
             passed;
    passed =
        check(std::holds_alternative<ActionFault>(RuntimeEffectSystem::Resolve(
                  {CustomEffectSpec{kRule, {}}}, kActor, {})),
              "Custom: no trusted registry rejects custom") &&
        passed;
    passed =
        check(std::holds_alternative<ActionFault>(RuntimeEffectSystem::Resolve(
                  {CustomEffectSpec{kRule, std::vector<std::int32_t>(129)}},
                  kActor, {}, &registry)),
              "Custom: oversized arguments rejected") &&
        passed;
  }
  {
    Registry registry;
    auto state = MakeBattle();
    passed = check(Execute(state, registry, 1) == ExecutorState::Stopped &&
                       state.players[0].block == 2,
                   "Custom: invalid returned tail prevents whole expansion") &&
             passed;
  }
  {
    Registry registry;
    auto state = MakeBattle();
    passed = check(Execute(state, registry, 2) == ExecutorState::Stopped &&
                       state.players[0].block == 2,
                   "Custom: throwing rule becomes fault") &&
             passed;
  }
  {
    Registry registry;
    auto state = MakeBattle();
    passed = check(Execute(state, registry, 3, HookPoint::TurnStarting) ==
                           ExecutorState::Stopped &&
                       state.players[0].hp == 50,
                   "Custom: hook cannot bypass self-damage restriction") &&
             passed;
  }
  {
    Registry registry;
    auto state = MakeBattle();
    passed = check(Execute(state, registry, 4) == ExecutorState::Stopped &&
                       state.players[0].block == 2,
                   "Custom: expansion size bounded") &&
             passed;
  }
  {
    Registry registry;
    auto state = MakeBattle();
    passed = check(Execute(state, registry, 5) == ExecutorState::Idle &&
                       state.players[0].block == 2,
                   "Custom: empty expansion completes normally") &&
             passed;
  }
  {
    Registry registry;
    auto state = MakeBattle();
    state.phase = BattlePhase::VictorySettlement;
    passed = check(Execute(state, registry, 0) == ExecutorState::Idle &&
                       registry.rule.calls == 0,
                   "Custom: terminal chain never evaluates") &&
             passed;
  }
  {
    Registry registry;
    auto state = MakeBattle();
    state.phase = BattlePhase::Initialization;
    state.stamp.round = 0;
    for (auto& player : state.players) {
      player.piles.draw.swap(player.piles.hand);
    }
    registry.relic.hooks = {
        {HookPoint::BattleStarted,
         0,
         {PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{3}},
          CustomEffectSpec{kRule, {0}}}}};
    const auto config = ContentAssembly::Build(
        state, registry, {{kA, kCharacter, {kRelic}}, {kB, kCharacter, {}}},
        {{kEnemy, kEnemyDef}}, 42);
    passed = check(config && registry.rule.calls == 0,
                   "Custom: assembly registers rule without evaluation") &&
             passed;
    if (config) {
      ActionExecutor executor(state);
      TurnManager turns(executor, *config);
      passed = check(turns.StartFirstRound() == TurnResult::Advanced &&
                         registry.rule.calls == 1 &&
                         registry.rule.last.hook == HookPoint::BattleStarted &&
                         registry.rule.last.combatants[0].block == 5,
                     "Custom: assembled relic sees actual hook timing") &&
               passed;
    } else {
      passed = check(false, "Custom: assembled relic unavailable") && passed;
    }
  }
  {
    Registry registry;
    auto state = MakeBattle();
    TurnConfig config;
    config.registry = &registry;
    config.cards = {registry.card, registry.hand};
    config.seats = {{kA, 3, 0}, {kB, 3, 0}};
    config.enemies = {{kEnemy, 0}};
    config.hooks = {
        {kActor,
         {HookPoint::CardResolved, 0, {CustomEffectSpec{kRule, {0}}}},
         &registry}};
    ActionExecutor executor(state);
    TurnManager turns(executor, config);
    passed =
        check(turns.TryPlay(kA, kPlayed, {}) == PlayCardResult::Resolved &&
                  state.players[0].block == 20 && registry.rule.calls == 2 &&
                  registry.rule.last.hook == HookPoint::CardResolved &&
                  registry.rule.last.ownHand.size() == 1 &&
                  state.players[0].piles.resolving.empty(),
              "Custom: turn entry and post-card hook use registry") &&
        passed;
  }
  {
    Registry registry;
    auto state = MakeBattle();
    state.enemies[0].block = 4;
    registry.card.base.playTargets = {TargetDomain::LivingEnemies, 1, 1};
    registry.card.base.effects = {CustomEffectSpec{kRule, {6}}};
    ActionExecutor executor(state);
    passed =
        check(PlayCardSystem::TryPlay(executor, kA, kPlayed, registry.card,
                                      {kEnemy},
                                      &registry) == PlayCardResult::Resolved &&
                  registry.rule.last.targets == std::vector<EntityId>{kEnemy} &&
                  state.enemies[0].hp == 39 && state.enemies[0].block == 0,
              "Custom: command target read and damage delegated") &&
        passed;
  }
  return passed;
}
}  // namespace cts::test
