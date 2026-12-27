/***************************************************************************
  文件名称：GapRuleTests.cpp
  功    能：测试资源、状态、牌堆和常规补牌扩展的真实规则行为。
  调用关系：由 GapTests.cpp 的 main 调用；使用生产 ActionExecutor。
  说    明：不依赖 B 未提交的卡牌或遗物定义，单独验证 A 提供的机制。
 ***************************************************************************/
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Actions/ResourceActions.h"
#include "Battle/Systems/ChoiceSystem.h"
#include "Battle/Systems/EffectResolver.h"
#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::battle;  // 仅测试匿名命名空间。
constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kActor{101};
constexpr EntityId kPartner{102};
constexpr EntityId kEnemy{201};
constexpr CardDefinitionId kCard{1};
constexpr ContentRuleId kRule{1};

/***************************************************************************
  函数名称：Require / MakeState / Run
  功    能：断言真实结果、创建双人战斗夹具并推进一条生产行为链。
  输入参数：检查条件、说明；战斗及待执行动作。
  返 回 值：无、BattleState、ExecutorState。
  说    明：错误不受 NDEBUG 影响；每次执行器由真实库提供。
 ***************************************************************************/
void Require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}
BattleState MakeState() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  state.stamp = {BattleId{1}, 1, 1};
  PlayerState a;
  a.player = kA;
  a.entity = kActor;
  a.hp = 78;
  a.maxHp = 80;
  a.energy = 3;
  PlayerState b = a;
  b.player = kB;
  b.entity = kPartner;
  b.hp = 70;
  EnemyState enemy;
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = 500;
  state.players = {a, b};
  state.enemies = {enemy};
  return state;
}
ExecutorState Run(BattleState& state, std::unique_ptr<GameAction> action) {
  ActionExecutor executor(state);
  executor.begin(std::move(action));
  return executor.runUntilBlocked();
}

/***************************************************************************
  函数名称：CheckResources
  功    能：验证真实行为边界、队友隔离和解析阶段拒绝。
  输入参数：无。
  返 回 值：无；失败抛异常。
  说    明：测试溢出、满血、死亡、终局及非法规格，不以界面模拟代替规则。
 ***************************************************************************/
void CheckResources() {
  auto state = MakeState();
  Require(Run(state, std::make_unique<HealAction>(kActor, 6)) ==
                  ExecutorState::Idle &&
              state.players[0].hp == 80 && state.players[1].hp == 70,
          "Heal cap/isolation");
  Require(Run(state, std::make_unique<HealAction>(kActor, 6)) ==
                  ExecutorState::Idle &&
              state.players[0].hp == 80,
          "Full HP heal");
  Require(Run(state, std::make_unique<GainEnergyAction>(kActor, 2)) ==
                  ExecutorState::Idle &&
              state.players[0].energy == 5 && state.players[1].energy == 3,
          "Energy isolation");
  Require(Run(state, std::make_unique<GainEnergyAction>(kActor, 0)) ==
                  ExecutorState::Idle &&
              state.players[0].energy == 5,
          "Zero energy");
  state.players[0].energy = std::numeric_limits<std::int32_t>::max();
  Require(
      Run(state, std::make_unique<GainEnergyAction>(kActor, 1)) ==
              ExecutorState::Stopped &&
          state.players[0].energy == std::numeric_limits<std::int32_t>::max(),
      "Energy overflow");
  state.players[0].hp = 0;
  Require(Run(state, std::make_unique<HealAction>(kActor, 6)) ==
                  ExecutorState::Idle &&
              state.players[0].hp == 0,
          "Ordinary heal cannot revive");
  Require(Run(state, std::make_unique<GainEnergyAction>(kEnemy, 1)) ==
              ExecutorState::Stopped,
          "Non-player resource target rejected");
  state.phase = BattlePhase::Victory;
  Require(Run(state, std::make_unique<HealAction>(kPartner, 6)) ==
                  ExecutorState::Idle &&
              state.players[1].hp == 70,
          "No ordinary heal after terminal");
  Require(std::holds_alternative<ActionFault>(EffectResolver::Resolve(
              {PrimitiveEffectSpec{TargetBinding::Actor, HealSpec{-1}}}, kActor,
              {})) &&
              std::holds_alternative<ActionFault>(EffectResolver::Resolve(
                  {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                       GainEnergySpec{2}}},
                  kActor, {kPartner})),
          "Invalid resource specs rejected before execution");
  std::cout
      << "[PASS] resources: cap, isolation, zero, overflow, death, terminal, validation\n";
}

/***************************************************************************
  函数名称：CheckStatuses
  功    能：测试有符号力量、敏捷、脆弱、人工制品及显式移除。
  输入参数：无。
  返 回 值：无；失败抛异常。
  说    明：敏捷/脆弱只修正卡牌格挡，不修改遗物或普通动作的固定格挡。
 ***************************************************************************/
void CheckStatuses() {
  auto s = MakeState();
  Require(StatusSystem::Apply(s, kActor, kEnemy, kArtifactStatus, 1) ==
              StatusResult::Changed,
          "Artifact registration");
  Require(StatusSystem::Apply(s, kActor, kEnemy, kWeakStatus, 99) ==
                  StatusResult::Changed &&
              StatusSystem::Stacks(s, kEnemy, kWeakStatus) == 0 &&
              StatusSystem::Stacks(s, kEnemy, kArtifactStatus) == 0,
          "Artifact consumes exactly one");
  Require(StatusSystem::Apply(s, kActor, kEnemy, kVulnerableStatus, 2) ==
                  StatusResult::Changed &&
              StatusSystem::Stacks(s, kEnemy, kVulnerableStatus) == 2,
          "Following debuff applies");
  Require(StatusSystem::Apply(s, kActor, kActor, kStrengthStatus, -9) ==
                  StatusResult::Changed &&
              StatusSystem::AttackAmount(s, kActor, kEnemy, 6) == 0,
          "Signed strength floors damage");
  Require(StatusSystem::Apply(s, kActor, kActor, kStrengthStatus, 4) ==
                  StatusResult::Changed &&
              StatusSystem::Stacks(s, kActor, kStrengthStatus) == -5,
          "Signed addition");
  Require(Run(s, std::make_unique<RemoveStatusAction>(
                     kActor, kStrengthStatus, 2)) == ExecutorState::Idle &&
              StatusSystem::Stacks(s, kActor, kStrengthStatus) == -3,
          "Negative stat removal approaches zero");
  Require(Run(s, std::make_unique<RemoveStatusAction>(kActor, kStrengthStatus,
                                                      std::nullopt)) ==
                  ExecutorState::Idle &&
              StatusSystem::Stacks(s, kActor, kStrengthStatus) == 0,
          "Clear stat");
  Require(StatusSystem::Apply(s, kActor, kActor, kDexterityStatus, 2) ==
                  StatusResult::Changed &&
              StatusSystem::Apply(s, kActor, kActor, kFrailStatus, 1) ==
                  StatusResult::Changed,
          "Dexterity/frail apply");
  Require(Run(s, std::make_unique<GainBlockAction>(kActor, 6, true)) ==
                  ExecutorState::Idle &&
              s.players[0].block == 6,
          "Card block (6+2)*3/4");
  Require(Run(s, std::make_unique<GainBlockAction>(kActor, 6)) ==
                  ExecutorState::Idle &&
              s.players[0].block == 12,
          "Non-card block is not modified");
  Require(
      StatusSystem::Decay(s, kActor, kFrailStatus) == StatusResult::Changed &&
          StatusSystem::Stacks(s, kActor, kFrailStatus) == 0,
      "Timed frail expiry");
  Require(StatusSystem::Apply(s, kActor, kActor, kStrengthStatus,
                              std::numeric_limits<std::int32_t>::min()) ==
                  StatusResult::Changed &&
              StatusSystem::Apply(s, kActor, kActor, kStrengthStatus, -1) ==
                  StatusResult::Fault &&
              StatusSystem::Remove(s, kActor, kStrengthStatus, std::nullopt) ==
                  StatusResult::Changed,
          "Signed overflow and INT32_MIN removal");
  std::cout
      << "[PASS] status: artifact, signed stats, removal, card-only block, overflow\n";
}

/***************************************************************************
  函数名称：CheckTopDeck
  功    能：核对已验证手牌移动、顺序、随机流和非法批量回应保护。
  输入参数：无。
  返 回 值：无；失败抛异常。
  说    明：抽牌堆末端为堆顶，最后提交的卡牌先被抽到。
 ***************************************************************************/
void CheckTopDeck() {
  auto s = MakeState();
  const CardInstanceId a{11}, b{12}, other{21};
  s.players[0].piles.hand = {a, b};
  s.players[1].piles.hand = {other};
  s.cardInstances = {
      {a, kCard, kA, false}, {b, kCard, kA, false}, {other, kCard, kB, false}};
  ChoiceSession session(s.stamp.battle);
  Require(session.Open(s, kA, {TargetDomain::OwnHand, 1, 2}) ==
              ChoiceOpenResult::Opened,
          "Open choice");
  const auto request = session.pending()->request;
  Require(session.Submit(s, s.stamp.battle, request, kA, {a, other}).result ==
              ChoiceReplyResult::InvalidOption,
          "Reject partner card");
  const auto accepted = session.Submit(s, s.stamp.battle, request, kA, {a, b});
  Require(accepted.selection.has_value(), "Accept choice");
  auto invalid = *accepted.selection;
  invalid.values = {a, other};
  Require(MoveSelectedHandCards(s, invalid, CardZone::Draw) ==
                  ChoiceMoveResult::InvalidSelection &&
              s.players[0].piles.hand.size() == 2,
          "Atomic rejection");
  const auto random = s.players[0].shuffleRandom;
  Require(MoveSelectedHandCards(s, *accepted.selection, CardZone::Draw) ==
                  ChoiceMoveResult::Moved &&
              s.players[0].piles.draw == std::vector<CardInstanceId>{a, b} &&
              s.players[0].piles.hand.empty() &&
              s.players[0].shuffleRandom == random &&
              s.players[1].piles.hand == std::vector<CardInstanceId>{other},
          "Topdeck order, ownership and no RNG");
  std::cout
      << "[PASS] topdeck: actual selected instances, atomic rejection, deterministic order\n";
}

/***************************************************************************
  类型名称：RoundRegistry
  功    能：提供只读规则，观察轮初资源、旧盾、常规补牌前后和阵营。
  说    明：规则不保存或修改战斗对象；按视图返回实际基础规格。
 ***************************************************************************/
class RoundRegistry final : public ContentRegistry, public IContentRule {
 public:
  CardDefinition card{};
  RoundRegistry() { card.id = kCard; }
  const CardDefinition* findCard(CardDefinitionId id) const override {
    return id == kCard ? &card : nullptr;
  }
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId) const override {
    return nullptr;
  }
  const RelicDefinition* findRelic(RelicDefinitionId) const override {
    return nullptr;
  }
  const EnemyDefinition* findEnemy(EnemyDefinitionId) const override {
    return nullptr;
  }
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId) const override {
    return nullptr;
  }
  const IContentRule* findRule(ContentRuleId id) const override {
    return id == kRule ? this : nullptr;
  }
  /***************************************************************************
    函数名称：evaluate
    功    能：首轮少抽 1，之后多抽 2；旧盾达到 5 时回能；补牌后按手牌给盾。
    输入参数：view、未使用的参数。
    返 回 值：基础效果规格。
    说    明：只读取公开的内容视图，不保存任何可变计数。
   ***************************************************************************/
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>&) const override {
    Require(view.players.size() == 1 && view.enemies.size() == 1 &&
                view.players.front().id == view.actor &&
                view.enemies.front().id == kEnemy,
            "Separated combatant factions");
    if (view.hook == HookPoint::TurnStarting) {
      Require(view.normalDrawPending == 5 && view.ownEnergy == 3,
              "Base resources before normal draw");
      std::vector<PrimitiveEffectSpec> effects{
          {TargetBinding::Actor,
           AdjustNormalDrawSpec{view.stamp.round == 1 ? -1 : 2}}};
      if (view.stamp.round >= 2 && view.blockBeforeTurn >= 5) {
        effects.push_back({TargetBinding::Actor, GainEnergySpec{1}});
      }
      return effects;
    }
    Require(view.hook == HookPoint::AfterNormalDraw && !view.normalDrawPending,
            "Post-normal-draw hook consumed pending count");
    return {{TargetBinding::Actor,
             GainBlockSpec{static_cast<std::int32_t>(view.ownHand.size())}}};
  }
};

/***************************************************************************
  函数名称：CheckRoundHooks
  功    能：通过真实 TurnManager 验证常规补牌 4/7/7/7 和旧盾回能阈值。
  输入参数：无。
  返 回 值：无；失败抛异常。
  说    明：测试敌人攻击为 0，保证观察值来自真正的轮初顺序。
 ***************************************************************************/
void CheckRoundHooks() {
  auto s = MakeState();
  s.phase = BattlePhase::Initialization;
  s.stamp.round = 0;
  s.players.resize(1);
  RoundRegistry registry;
  for (std::uint64_t i = 1; i <= 30; ++i) {
    const CardInstanceId id{i};
    s.cardInstances.push_back({id, kCard, kA, false});
    s.players[0].piles.draw.push_back(id);
  }
  TurnConfig config;
  config.seats = {{kA, 3, 5}};
  config.enemies = {{kEnemy, 0}};
  config.cards = {registry.card};
  config.registry = &registry;
  config.hooks = {
      {kActor,
       {HookPoint::TurnStarting, 0, {CustomEffectSpec{kRule, {}}}},
       &registry},
      {kActor,
       {HookPoint::AfterNormalDraw, 0, {CustomEffectSpec{kRule, {}}}},
       &registry}};
  ActionExecutor executor(s);
  TurnManager turns(executor, config);
  Require(turns.StartFirstRound() == TurnResult::Advanced &&
              s.players[0].piles.hand.size() == 4 && s.players[0].energy == 3 &&
              s.players[0].block == 4,
          "Round one: 4 cards, no bonus energy");
  for (int round = 2; round <= 4; ++round) {
    Require(turns.EndTurn(kA) == TurnResult::Advanced &&
                s.stamp.round == static_cast<unsigned>(round) &&
                s.players[0].piles.hand.size() == 7 &&
                s.players[0].block == 7 &&
                s.players[0].energy == (round == 2 ? 3 : 4),
            "Later rounds and previous block threshold");
  }
  Require(
      std::holds_alternative<ActionFault>(RuntimeEffectSystem::Resolve(
          {PrimitiveEffectSpec{TargetBinding::Actor, AdjustNormalDrawSpec{1}}},
          kActor, {}, &registry, std::nullopt)),
      "Normal draw modifier rejected outside TurnStarting");
  std::cout
      << "[PASS] turn hooks: 4/7/7/7 normal draw, previous block threshold and post-draw context\n";
}
}  // namespace

/***************************************************************************
  函数名称：RunGapRuleTests
  功    能：运行全部机制级检查。
  输入参数：无。
  返 回 值：无；失败由调用者报告并返回非零。
  说    明：与公共入口和协议测试分开，方便定位规则故障。
 ***************************************************************************/
void RunGapRuleTests() {
  CheckResources();
  CheckStatuses();
  CheckTopDeck();
  CheckRoundHooks();
}
