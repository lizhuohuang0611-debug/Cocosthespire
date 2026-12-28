/***************************************************************************
  文件名称：AdvancedAttackTests.cpp
  功    能：验证高级攻击相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 ActionExecutor、AdvancedAttack、PlayCardSystem 中的声明。
  说    明：独立main，只连接cts_core；测试定义不进入正式内容库。
 ***************************************************************************/
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/AdvancedAttack.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/BattleSystem.h"
#include "Model/BattleState.h"
#include "EventTestRegistry.h"

namespace {
using namespace cts::battle;
namespace f = cts::test::event_fixture;
constexpr EntityId kActor{101}, kFirst{201}, kSecond{202}, kThird{203};
constexpr auto kSingle = TargetBinding::CommandTargets;
constexpr auto kAll = TargetBinding::AllLivingEnemies;
constexpr auto kRandom = TargetBinding::RandomLivingEnemy;
constexpr int kHuge = std::numeric_limits<int>::max();

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；reason：触发处理的原因。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool ok, const char* reason) {
  if (!ok) throw std::runtime_error(reason);
}

/***************************************************************************
  函数名称：Battle
  功    能：获取战斗信息。
  输入参数：无。
  返 回 值：战斗状态。
  说    明：供高级攻击相关用例使用。
 ***************************************************************************/
BattleState Battle() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  state.stamp.battle = f::kBattle;
  state.stamp.round = 1;
  auto& player = state.players.emplace_back();
  player.player = f::kA;
  player.entity = kActor;
  player.hp = player.maxHp = 50;
  player.energy = 3;
  for (auto id : {kFirst, kSecond, kThird}) {
    auto& enemy = state.enemies.emplace_back();
    enemy.entity = id;
    enemy.hp = enemy.maxHp = 100;
  }
  return state;
}

/***************************************************************************
  函数名称：Apply
  功    能：向测试对象应用指定变化。
  输入参数：state：战斗状态，通过引用传入；id：实体编号；type：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：无。
  说    明：处理过程中调用 Require、StatusSystem::Apply。
 ***************************************************************************/
void Apply(BattleState& state, EntityId id, StatusTypeId type, int stacks) {
  Require(StatusSystem::Apply(state, kActor, id, type, stacks) ==
              StatusResult::Changed,
          "status setup");
}

/***************************************************************************
  函数名称：Run
  功    能：验证高级攻击的行为。
  输入参数：state：战斗状态，通过引用传入；spec：待解释的效果规格；target：实体编号，默认为 kFirst。
  返 回 值：无。
  说    明：处理过程中调用 MakeAdvancedAttack、Require、executor.runUntilBlocked。
 ***************************************************************************/
void Run(BattleState& state, const PrimitiveEffectSpec& spec,
         EntityId target = kFirst) {
  std::vector<EntityId> targets;
  if (spec.targets == kSingle) targets.push_back(target);
  auto action = MakeAdvancedAttack(kActor, targets, spec);
  Require(action != nullptr, "valid action");
  ActionExecutor executor(state);
  executor.begin(std::move(action));
  Require(executor.runUntilBlocked() == ExecutorState::Idle,
          "action must finish normally");
}

/***************************************************************************
  函数名称：CheckPreflight
  功    能：验证预检的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、ValidAdvancedAttack、MakeAdvancedAttack。
 ***************************************************************************/
void CheckPreflight() {
  const RepeatedAttackSpec repeat{RepeatSource::Fixed, 1, 2};
  Require(!ValidAdvancedAttack({TargetBinding::Actor, repeat}) &&
              !ValidAdvancedAttack({kSingle, DealDamageSpec{1}}) &&
              !ValidAdvancedAttack({kAll, ClearBlockSpec{}}) &&
              !ValidAdvancedAttack({kRandom, TriggerPoisonSpec{}}),
          "effect bindings");
  Require(
      !ValidAdvancedAttack(
          {kAll, RepeatedAttackSpec{RepeatSource::X, -1, 1}}) &&
          !ValidAdvancedAttack(
              {kAll, RepeatedAttackSpec{RepeatSource::Fixed, 1, -1}}) &&
          !ValidAdvancedAttack(
              {kAll,
               RepeatedAttackSpec{static_cast<RepeatSource>(99), 1, 1}}) &&
          !ValidAdvancedAttack(
              {kAll, RepeatedAttackSpec{RepeatSource::X, 1, 1,
                                        ApplyStatusSpec{kPoisonStatus, -1}}}) &&
          !ValidAdvancedAttack(
              {kAll,
               RepeatedAttackSpec{
                   RepeatSource::X, 1, 1, {}, StatusTypeId{999}}}),
      "invalid attack parameters");
  for (const auto& spec : {PrimitiveEffectSpec{kSingle, repeat},
                           PrimitiveEffectSpec{kSingle, ClearBlockSpec{}},
                           PrimitiveEffectSpec{kSingle, TriggerPoisonSpec{}}}) {
    Require(!MakeAdvancedAttack(kActor, {}, spec) &&
                !MakeAdvancedAttack(kActor, {kActor}, spec) &&
                !MakeAdvancedAttack(kActor, {kFirst, kSecond}, spec),
            "one enemy target required");
    Require(std::holds_alternative<ActionFault>(RuntimeEffectSystem::Resolve(
                {spec}, kActor, {kFirst}, nullptr, HookPoint::CardResolved)),
            "no legacy hooks");
  }
}

// 真实规则只派生一个规格；128 是规则返回列表的上限，不是攻击次数上限。
/***************************************************************************
  类型名称：VolleyRegistry
  功    能：保存齐射注册表相关的数据。
  说    明：继承 ContentRegistry, public IContentRule，
            实现 findCard、findCharacter、findRelic。
 ***************************************************************************/
class VolleyRegistry final : public ContentRegistry, public IContentRule {
 public:
  /***************************************************************************
    函数名称：VolleyRegistry
    功    能：初始化 VolleyRegistry 对象。
    输入参数：无。
    返 回 值：无。
    说    明：由 VolleyRegistry 提供，使用当前实例的状态。
   ***************************************************************************/
  VolleyRegistry() {
    data_.character.baseEnergy = 128;
    data_.enemy.maxHp = 200;
    auto& form = data_.cards.front().base;
    form.energyCost = 0;
    form.xCost = true;
    form.cardClass = CardClass::Attack;
    form.effects = {CustomEffectSpec{ContentRuleId{1}, {}}};
  }
  /***************************************************************************
    函数名称：findCard
    功    能：按定义编号查找牌。
    输入参数：id：卡牌定义编号。
    返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
    说    明：以 data_.findCard(id) 为依据。
   ***************************************************************************/
  const CardDefinition* findCard(CardDefinitionId id) const override {
    return data_.findCard(id);
  }
  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：id：待定位的角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：以 data_.findCharacter(id) 为依据。
   ***************************************************************************/
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    return data_.findCharacter(id);
  }
  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：未命名参数：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：以 nullptr 为依据。
   ***************************************************************************/
  const RelicDefinition* findRelic(RelicDefinitionId) const override {
    return nullptr;
  }
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：id：待定位的敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return data_.findEnemy(id);
  }
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：id：待定位的敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：以 data_.findEnemyPolicy(id) 为依据。
   ***************************************************************************/
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return data_.findEnemyPolicy(id);
  }
  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：id：待定位的内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findRule 接口。
   ***************************************************************************/
  const IContentRule* findRule(ContentRuleId id) const override {
    return id == ContentRuleId{1} ? this : nullptr;
  }
  /***************************************************************************
    函数名称：evaluate
    功    能：根据效果上下文计算基础效果序列。
    输入参数：未命名参数：求值时可读取的战斗信息；未命名参数：32 位有符号整数列表对象。
    返 回 值：按执行顺序组织的效果规格列表。
    说    明：由调用方解释生成的规格并执行实际结算。
   ***************************************************************************/
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView&, const std::vector<std::int32_t>&) const override {
    return {{kSingle, RepeatedAttackSpec{RepeatSource::X, 1, 1}}};
  }

 private:
  f::Registry data_;
};

/***************************************************************************
  函数名称：CheckLimits
  功    能：验证限制的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 core.start、f::Setup、Require。
 ***************************************************************************/
void CheckLimits() {
  VolleyRegistry registry;
  BattleSystem core(registry);
  const auto start = core.start(f::Setup({{f::kStrike, false}}));
  Require(!start.error && start.update.frame && !start.update.stopped,
          "start X card battle");
  const auto before = core.snapshot();
  const auto target = before.enemies.at(0).combatant.id;
  const auto update = core.submit(
      f::kA, {before.stamp, f::kA, CommandId{1}, 1,
              PlayCardCommand{before.players.at(0).hand.at(0).id, {target}}});
  Require(!update.stopped && update.frame &&
              update.results.at(0).state == CommandState::Resolved,
          "X + 1 resolves through real custom rule");
  int hits = 0;
  for (const auto& event : update.frame->events) {
    if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data)) {
      Require(hit->target == target &&
                  hit->source == before.players[0].combatant.id &&
                  hit->kind == DamageKind::Attack && hit->hpLost == 1,
              "one real attack per hit");
      ++hits;
    }
  }
  Require(hits == 129 && update.frame->snapshot.enemies[0].combatant.hp == 71 &&
              update.frame->snapshot.players[0].energy == 0,
          "129 independent hits, X paid once");

  auto state = Battle();
  state.enemies[0].hp = state.enemies[0].maxHp = 5000;
  state.players[0].battleHistory.hpLossCount =
      std::numeric_limits<std::uint64_t>::max();
  ActionExecutor executor(state);
  executor.begin(MakeAdvancedAttack(
      kActor, {kFirst},
      {kSingle, RepeatedAttackSpec{RepeatSource::TimesHurt, 1, 1}}));
  // 无附加状态和触发时，每次命中恰好三步：续步、状态修正、实际伤害。
  Require(
      executor.runUntilBlocked() == ExecutorState::Stopped &&
          executor.lastFault() == ActionFaultCode::StepLimit &&
          state.enemies[0].hp == 5000 - 1024 / 3,
      "huge history plus extra must not wrap or bypass the original 1024-step chain");
}

/***************************************************************************
  函数名称：CheckHistoryAndSelection
  功    能：验证历史与选择结果的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Battle、Require、PlayCardSystem::TryPlay。
 ***************************************************************************/
void CheckHistoryAndSelection() {
  auto state = Battle();
  auto& player = state.players[0];
  player.roundHistory.attacksPlayed = 2;
  player.battleHistory.attacksPlayed = 7;
  player.battleHistory.hpLossCount = 1;
  player.battleHistory.hpLost = 12;
  constexpr CardInstanceId played{1}, a{2}, b{3};
  player.piles.hand = {played, a, b};
  state.cardInstances = {
      {played, f::kStrike, f::kA}, {a, f::kDraw, f::kA}, {b, f::kDraw, f::kA}};
  f::Registry registry;
  auto& card = registry.cards.front();
  card.base.cardClass = CardClass::Attack;
  card.base.effects = {
      PrimitiveEffectSpec{
          kSingle, RepeatedAttackSpec{RepeatSource::AttacksBefore, 2, 1}},
      PrimitiveEffectSpec{TargetBinding::Actor, PayHpSpec{5}},
      PrimitiveEffectSpec{kSingle,
                          RepeatedAttackSpec{RepeatSource::TimesHurt, 5, 1}},
      PrimitiveEffectSpec{TargetBinding::Actor,
                          RequestChoiceSpec{{TargetDomain::OwnHand, 0, 2}}},
      PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                          MoveChosenCardsSpec{CardZone::Exhaust}},
      PrimitiveEffectSpec{kSingle,
                          RepeatedAttackSpec{RepeatSource::Selected, 3, 1}},
      PrimitiveEffectSpec{
          TargetBinding::Actor,
          AutomaticCardSelectionSpec{TargetDomain::OwnDraw,
                                     CardSelectionMode::All, std::nullopt}},
      PrimitiveEffectSpec{kSingle,
                          RepeatedAttackSpec{RepeatSource::Selected, 50, 0}}};
  ActionExecutor executor(state);
  Require(
      PlayCardSystem::TryPlay(executor, f::kA, played, card, {kFirst},
                              &registry) == PlayCardResult::WaitingForChoice &&
          state.enemies[0].hp == 79 && player.hp == 45,
      "prior attacks exclude this card; actual HP loss increments count, not amount");
  const auto pending = executor.pendingChoice();
  Require(pending && pending->options.size() == 2, "real selection candidates");
  const auto result = PlayCardSystem::Resume(executor, f::kBattle,
                                             pending->request, f::kA, {a});
  Require(
      result.play == PlayCardResult::Resolved && state.enemies[0].hp == 73 &&
          player.piles.exhaust == std::vector<CardInstanceId>{a},
      "one actual pick plus one; next empty selection replaces that result");
}

/***************************************************************************
  函数名称：CheckSnapshotAndModifiers
  功    能：验证快照与修正的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Battle、MakeAdvancedAttack、Apply。
 ***************************************************************************/
void CheckSnapshotAndModifiers() {
  auto state = Battle();
  auto action = MakeAdvancedAttack(
      kActor, {kFirst},
      {kSingle, RepeatedAttackSpec{RepeatSource::Focus, 2, 1}});
  Apply(state, kActor, kFocusStatus, 2);
  Apply(state, kFirst, kRendStatus, 1);
  state.players[0].triggers.push_back(
      {CardTriggerSpec{CardTiming::EnemyHit, CardResponse::Focus, 1}});
  ActionExecutor executor(state);
  executor.begin(std::move(action));
  Require(
      executor.runUntilBlocked() == ExecutorState::Idle &&
          state.enemies[0].hp == 76 &&
          StatusSystem::Stacks(state, kActor, kFocusStatus) == 5,
      "freeze 2+1 hits at execution, read focus per hit (6+8+10), do not consume focus");

  state = Battle();
  Apply(state, kActor, kStrengthStatus, 2);
  Apply(state, kActor, kWeakStatus, 1);
  Apply(state, kFirst, kRendStatus, 1);
  Apply(state, kSecond, kRendStatus, 1);
  state.enemies[0].block = 6;
  f::Registry registry;
  state.events.Enable(registry);
  Run(state, {kAll, RepeatedAttackSpec{RepeatSource::Fixed, 6, 2,
                                       ApplyStatusSpec{kVulnerableStatus, 1},
                                       kRendStatus}});
  std::vector<EntityId> order;
  for (const auto& event : state.events.BuildBatch(state.stamp)) {
    if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data))
      order.push_back(hit->target);
  }
  Require(
      order == std::vector<EntityId>{kFirst, kSecond, kFirst, kSecond} &&
          state.enemies[0].hp == 91 && state.enemies[1].hp == 85 &&
          state.enemies[2].hp == 100 &&
          StatusSystem::Stacks(state, kFirst, kVulnerableStatus) == 2 &&
          state.enemies[2].statuses.empty(),
      "filtered sweeps, blocked hit still applies vulnerability before next sweep");
}

/***************************************************************************
  函数名称：CheckTargets
  功    能：验证目标集合的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Battle、Apply、expected。
 ***************************************************************************/
void CheckTargets() {
  auto state = Battle();
  auto& owner = state.players[0];
  auto expected = owner.effectRandom;
  const auto shuffle = owner.shuffleRandom;
  const auto decisions = state.enemyDecisionRandom;
  Apply(state, kFirst, kRendStatus, 1);
  Apply(state, kSecond, kRendStatus, 1);
  const auto chosen = expected() % 2;
  Run(state, {kRandom, RepeatedAttackSpec{RepeatSource::Fixed, 1, 1,
                                          ApplyStatusSpec{kPoisonStatus, 2},
                                          kRendStatus}});
  Require(state.enemies[chosen].hp == 99 && owner.effectRandom == expected &&
              StatusSystem::Stacks(state, state.enemies[chosen].entity,
                                   kPoisonStatus) == 2 &&
              StatusSystem::Stacks(state, state.enemies[1 - chosen].entity,
                                   kPoisonStatus) == 0,
          "one roll for attack and its attached status");
  expected.discard(1);
  Run(state, {kRandom, RepeatedAttackSpec{RepeatSource::Fixed, 100, kHuge,
                                          ApplyStatusSpec{kWeakStatus, 1},
                                          kRendStatus}});
  Require(!state.enemies[0].isAlive() && !state.enemies[1].isAlive() &&
              state.enemies[2].hp == 100 && owner.effectRandom == expected &&
              owner.shuffleRandom == shuffle &&
              state.enemyDecisionRandom == decisions,
          "refresh eligible enemies; 1/0 candidates cost no RNG");
  Run(state, {kAll, RepeatedAttackSpec{
                        RepeatSource::Fixed, 5, kHuge, {}, kRendStatus}});
  Require(state.enemies[2].hp == 100, "empty eligible set completes normally");

  auto single = Battle();
  single.players[0].xValue = 2;
  Run(single, {kSingle, RepeatedAttackSpec{RepeatSource::X, 1, 0}});
  Require(single.enemies[0].hp == 98, "X is not energy left or energy paid");
  Apply(single, kFirst, kStrengthStatus, 1);
  Run(single, {kSingle, RepeatedAttackSpec{RepeatSource::Fixed, 1, kHuge,
                                           ApplyStatusSpec{kStrengthStatus, -1},
                                           kStrengthStatus}});
  Require(single.enemies[0].hp == 97 && single.enemies[0].statuses.empty(),
          "required status is checked again after each hit");
  Run(single, {kSingle, RepeatedAttackSpec{RepeatSource::Fixed, 100, kHuge,
                                           ApplyStatusSpec{kPoisonStatus, 2}}});
  Require(
      single.enemies[0].hp == 0 && single.enemies[0].statuses.empty() &&
          single.enemies[1].hp == 100 && single.enemies[2].hp == 100,
      "dead command target gets no status and never redirects remaining hits");
}

/***************************************************************************
  函数名称：CheckBlockAndPoison
  功    能：验证格挡与中毒的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Battle、Apply、state.events.Enable。
 ***************************************************************************/
void CheckBlockAndPoison() {
  auto state = Battle();
  state.enemies[0].block = 10;
  state.enemies[1].block = 7;
  Apply(state, kFirst, kPoisonStatus, 4);
  Apply(state, kSecond, kPoisonStatus, 1);
  f::Registry registry;
  state.events.Enable(registry);
  Run(state, {kSingle, TriggerPoisonSpec{}});
  Run(state, {kAll, TriggerPoisonSpec{}});
  Require(state.enemies[0].hp == 93 && state.enemies[0].block == 10 &&
              state.enemies[1].hp == 99 && state.enemies[1].block == 7 &&
              StatusSystem::Stacks(state, kFirst, kPoisonStatus) == 2 &&
              StatusSystem::Stacks(state, kSecond, kPoisonStatus) == 0,
          "each poison tick bypasses block and decays surviving target once");
  Run(state, {kSingle, ClearBlockSpec{}}, kSecond);
  Require(state.enemies[1].block == 0 && state.enemies[0].block == 10,
          "only clear named shield");
  std::vector<int> losses;
  for (const auto& event : state.events.BuildBatch(state.stamp)) {
    if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data)) {
      Require(!hit->source && hit->kind == DamageKind::Poison &&
                  hit->blockAbsorbed == 0,
              "no replacement attacks or synthetic shield damage");
      losses.push_back(hit->hpLost);
    }
  }
  Require(losses == std::vector<int>{4, 3, 1},
          "real poison events, no event for unpoisoned enemy");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行高级攻击相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckPreflight();
    CheckLimits();
    CheckHistoryAndSelection();
    CheckSnapshotAndModifiers();
    CheckTargets();
    CheckBlockAndPoison();
    std::cout << "[PASS] advanced attack sequences, shields and poison\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
