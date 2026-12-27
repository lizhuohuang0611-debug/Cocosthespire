/***************************************************************************
  文件名称：AdvancedAttackTests.cpp
  功    能：验证真实出牌、选择恢复、逐段派生、随机目标与全链步数限制。
  说    明：独立 main，只连接 cts_core；测试定义不进入正式内容库。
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

void Require(bool ok, const char* reason) {
  if (!ok) throw std::runtime_error(reason);
}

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

void Apply(BattleState& state, EntityId id, StatusTypeId type, int stacks) {
  Require(StatusSystem::Apply(state, kActor, id, type, stacks) ==
              StatusResult::Changed,
          "status setup");
}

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
class VolleyRegistry final : public ContentRegistry, public IContentRule {
 public:
  VolleyRegistry() {
    data_.character.baseEnergy = 128;
    data_.enemy.maxHp = 200;
    auto& form = data_.cards.front().base;
    form.energyCost = 0;
    form.xCost = true;
    form.cardClass = CardClass::Attack;
    form.effects = {CustomEffectSpec{ContentRuleId{1}, {}}};
  }
  const CardDefinition* findCard(CardDefinitionId id) const override {
    return data_.findCard(id);
  }
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    return data_.findCharacter(id);
  }
  const RelicDefinition* findRelic(RelicDefinitionId) const override {
    return nullptr;
  }
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return data_.findEnemy(id);
  }
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return data_.findEnemyPolicy(id);
  }
  const IContentRule* findRule(ContentRuleId id) const override {
    return id == ContentRuleId{1} ? this : nullptr;
  }
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView&, const std::vector<std::int32_t>&) const override {
    return {{kSingle, RepeatedAttackSpec{RepeatSource::X, 1, 1}}};
  }

 private:
  f::Registry data_;
};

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
