/***************************************************************************
  文件名称：RuntimeEffectTests.cpp
  功    能：验证运行时效果相关的行为和边界条件。
  调用关系：TestMain调用runRuntimeEffectTests。
  说    明：独立测试内容库，不修改B的正式内容实现。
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
  说    明：测试用mutable仅记录观察值，不代表正式内容规则应保存战斗状态。
 ***************************************************************************/
class TestRule final : public IContentRule {
 public:
  mutable int calls = 0;
  mutable EffectReadView last{};
  /***************************************************************************
    函数名称：evaluate
    功    能：根据效果上下文计算基础效果序列。
    输入参数：view：待补充的公开视图；args：测试模式。
    返 回 值：按执行顺序组织的效果规格列表。
    说    明：由调用方解释生成的规格并执行实际结算。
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
  说    明：只用于验证内容装配及首轮Hook。
 ***************************************************************************/
class TestPolicy final : public IEnemyPolicy {
 public:
  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：未命名参数：用于规划的只读敌方决策视图；未命名参数：由核心提供的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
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
    说    明：卡牌先获得3格挡，再按实时格挡求值；手牌升级费用2。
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
    函数名称：findCard
    功    能：按定义编号查找牌。
    输入参数：id：卡牌定义编号。
    返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findCard 接口。
   ***************************************************************************/
  const CardDefinition* findCard(CardDefinitionId id) const override {
    if (id == kCard) return &card;
    return id == kHandCard ? &hand : nullptr;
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
    return id == kEnemyDef ? &enemy : nullptr;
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
    输入参数：id：待定位的内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findRule 接口。
   ***************************************************************************/
  const IContentRule* findRule(ContentRuleId id) const override {
    return id == kRule ? &rule : nullptr;
  }
};

/***************************************************************************
  函数名称：MakeBattle
  功    能：构造双人、一个敌人和合法手牌实例。
  输入参数：无。
  返 回 值：玩家行动阶段战斗。
  说    明：队友另有一张牌；规则视图不能将其混入ownHand。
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
  输入参数：state：战斗状态，通过引用传入；registry：供查找定义和规则的内容注册表；mode：运行模式；
            hook：当前触发的钩子，默认为 std::nullopt。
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
  功    能：执行运行时效果测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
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
