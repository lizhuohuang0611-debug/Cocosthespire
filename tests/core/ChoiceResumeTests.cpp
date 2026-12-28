/***************************************************************************
  文件名称：ChoiceResumeTests.cpp
  功    能：验证选择恢复相关的行为和边界条件。
  调用关系：TestMain调用runChoiceResumeTests。
  说    明：每个场景独立构造权威状态，不使用执行器或出牌替身。
 ***************************************************************************/
#include <memory>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/TurnManager.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using battle::ActionExecutor;
using battle::ActionFaultCode;
using battle::BattleId;
using battle::BattlePhase;
using battle::BattleState;
using battle::CardDefinition;
using battle::CardDefinitionId;
using battle::CardInstanceId;
using battle::CardZone;
using battle::ChoiceOption;
using battle::ChoiceReplyResult;
using battle::DealDamageSpec;
using battle::DrawCardsSpec;
using battle::EnemyState;
using battle::EntityId;
using battle::ExecutorState;
using battle::GainBlockSpec;
using battle::HookPoint;
using battle::HookSpec;
using battle::MoveChosenCardsSpec;
using battle::PayHpSpec;
using battle::PlayCardResult;
using battle::PlayerId;
using battle::PlayerState;
using battle::PrimitiveEffectSpec;
using battle::RequestChoiceSpec;
using battle::TargetBinding;
using battle::TargetDomain;
using battle::TurnConfig;
using battle::TurnManager;
using battle::TurnResult;
constexpr BattleId kBattle{7};
constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kActor{101};
constexpr EntityId kEnemy{201};
constexpr CardInstanceId kPlayed{99};
constexpr CardInstanceId kOne{11};
constexpr CardInstanceId kTwo{12};
constexpr CardInstanceId kOther{21};
constexpr CardDefinitionId kDef{1};

/***************************************************************************
  函数名称：MakeState
  功    能：创建双人及可抽取的测试手牌。
  输入参数：无。
  返 回 值：真实模型的独立战斗。
  说    明：A手牌仅有出牌对象，抽牌堆有两张；B独立持牌。
 ***************************************************************************/
BattleState MakeState() {
  BattleState state;
  state.stamp.battle = kBattle;
  state.stamp.round = 1;
  state.phase = BattlePhase::PlayerAction;
  PlayerState a;
  a.player = kA;
  a.entity = kActor;
  a.hp = a.maxHp = 50;
  a.energy = 3;
  a.piles.hand = {kPlayed};
  a.piles.draw = {kOne, kTwo};
  PlayerState b;
  b.player = kB;
  b.entity = EntityId{102};
  b.hp = b.maxHp = 50;
  b.energy = 3;
  b.piles.hand = {kOther};
  state.players = {a, b};
  EnemyState enemy;
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = 40;
  state.enemies = {enemy};
  state.cardInstances = {{kPlayed, kDef, kA, false},
                         {kOne, kDef, kA, false},
                         {kTwo, kDef, kA, false},
                         {kOther, kDef, kB, false}};
  return state;
}

/***************************************************************************
  函数名称：MakeCard
  功    能：建立抽二、选一消耗、加五格挡的定义。
  输入参数：无。
  返 回 值：可信静态定义。
  说    明：选择与移牌紧邻；请求在抽牌之后生成候选。
 ***************************************************************************/
CardDefinition MakeCard() {
  CardDefinition card;
  card.id = kDef;
  card.base.energyCost = 1;
  card.base.effects = {
      PrimitiveEffectSpec{TargetBinding::Actor, DrawCardsSpec{2}},
      PrimitiveEffectSpec{TargetBinding::Actor,
                          RequestChoiceSpec{{TargetDomain::OwnHand, 1, 1}}},
      PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                          MoveChosenCardsSpec{CardZone::Exhaust}},
      PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{5}}};
  return card;
}

/***************************************************************************
  函数名称：MakeConfig
  功    能：提供角色、敌人及可选CardResolved钩子。
  输入参数：card：卡牌定义；hook：是否登记钩子，默认为 true。
  返 回 值：可信回合配置。
  说    明：钩子增加七点格挡，方便观察只执行一次。
 ***************************************************************************/
TurnConfig MakeConfig(CardDefinition card, bool hook = true) {
  TurnConfig config;
  config.seats = {{kA, 3, 0}, {kB, 3, 0}};
  config.enemies = {{kEnemy, 6}};
  config.cards = {card};
  if (hook) {
    HookSpec spec;
    spec.point = HookPoint::CardResolved;
    spec.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{7}}};
    config.hooks.push_back({kActor, spec});
  }
  return config;
}
}  // namespace

/***************************************************************************
  函数名称：runChoiceResumeTests
  功    能：执行选择恢复测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：失败也继续执行独立场景，不跳过后续检查。
 ***************************************************************************/
bool runChoiceResumeTests() {
  bool ok = true;
  {
    auto state = MakeState();
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig(MakeCard()));
    ok = check(
             turns.TryPlay(kA, kPlayed, {}) == PlayCardResult::WaitingForChoice,
             "Resume: play stops at choice") &&
         ok;
    const auto pending = executor.pendingChoice();
    ok = check(pending && pending->battle == kBattle && pending->owner == kA &&
                   pending->options == std::vector<ChoiceOption>{kTwo, kOne},
               "Resume: candidates generated after draw") &&
         ok;
    ok = check(state.players[0].energy == 2 && state.players[0].block == 0 &&
                   state.players[0].piles.resolving ==
                       std::vector<CardInstanceId>{kPlayed} &&
                   state.players[0].piles.discard.empty(),
               "Resume: paid once; finish and hook have not run") &&
         ok;
    ok =
        check(!executor.canBegin() && turns.EndTurn(kB) == TurnResult::Busy &&
                  turns.TryPlay(kB, kOther, {}) == PlayCardResult::Busy &&
                  executor.runUntilBlocked() == ExecutorState::WaitingForChoice,
              "Resume: both seats and repeated pump blocked") &&
        ok;
    if (pending) {
      const auto id = pending->request;
      ok = check(turns.ResumePlay(kBattle, id, kB, {kOther}).reply ==
                         ChoiceReplyResult::WrongOwner &&
                     turns.ResumePlay(kBattle, id, kA, {kPlayed}).reply ==
                         ChoiceReplyResult::InvalidOption &&
                     executor.pendingChoice().has_value(),
                 "Resume: invalid replies preserve waiting") &&
           ok;
      const auto result = turns.ResumePlay(kBattle, id, kA, {kTwo});
      ok = check(result.reply == ChoiceReplyResult::Accepted &&
                     result.play == PlayCardResult::Resolved &&
                     executor.canBegin() && !executor.pendingChoice(),
                 "Resume: accepted finishes root") &&
           ok;
      ok = check(state.players[0].energy == 2 && state.players[0].block == 12 &&
                     state.players[0].piles.hand ==
                         std::vector<CardInstanceId>{kOne} &&
                     state.players[0].piles.exhaust ==
                         std::vector<CardInstanceId>{kTwo} &&
                     state.players[0].piles.discard ==
                         std::vector<CardInstanceId>{kPlayed} &&
                     state.players[0].piles.resolving.empty() &&
                     state.players[1].piles.hand ==
                         std::vector<CardInstanceId>{kOther},
                 "Resume: move, block, finish and hook exactly once") &&
           ok;
      ok = check(turns.ResumePlay(kBattle, id, kA, {kTwo}).reply ==
                         ChoiceReplyResult::NoPending &&
                     state.players[0].block == 12,
                 "Resume: replay cannot repeat effects") &&
           ok;
    }
  }
  {
    auto state = MakeState();
    auto card = MakeCard();
    card.base.effects.insert(
        card.base.effects.end() - 1,
        {PrimitiveEffectSpec{TargetBinding::Actor,
                             RequestChoiceSpec{{TargetDomain::OwnHand, 1, 1}}},
         PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                             MoveChosenCardsSpec{CardZone::Discard}}});
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig(card));
    const auto started = turns.TryPlay(kA, kPlayed, {});
    const auto first = executor.pendingChoice();
    ok = check(started == PlayCardResult::WaitingForChoice && first.has_value(),
               "Resume: first of two requests") &&
         ok;
    if (first) {
      const auto r = turns.ResumePlay(kBattle, first->request, kA, {kTwo});
      const auto second = executor.pendingChoice();
      ok = check(r.play == PlayCardResult::WaitingForChoice && second &&
                     second->request != first->request &&
                     second->options == std::vector<ChoiceOption>{kOne},
                 "Resume: next wait has fresh id and current hand") &&
           ok;
      if (second) {
        ok =
            check(turns.ResumePlay(kBattle, first->request, kA, {kOne}).reply ==
                      ChoiceReplyResult::WrongRequest,
                  "Resume: earlier request cannot resume later request") &&
            ok;
        ok =
            check(turns.ResumePlay(kBattle, second->request, kA, {kOne}).play ==
                          PlayCardResult::Resolved &&
                      state.players[0].block == 12 &&
                      state.players[0].energy == 2,
                  "Resume: two requests share one play and one hook") &&
            ok;
      }
    }
  }
  {
    auto state = MakeState();
    auto card = MakeCard();
    std::get<RequestChoiceSpec>(
        std::get<PrimitiveEffectSpec>(card.base.effects[1]).effect)
        .rule.minCount = 3;
    std::get<RequestChoiceSpec>(
        std::get<PrimitiveEffectSpec>(card.base.effects[1]).effect)
        .rule.maxCount = 3;
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig(card));
    ok =
        check(
            turns.TryPlay(kA, kPlayed, {}) == PlayCardResult::Resolved &&
                !executor.pendingChoice() &&
                state.players[0].piles.hand.size() == 2 &&
                state.players[0].piles.exhaust.empty() &&
                state.players[0].block == 12,
            "Resume: insufficient candidates skip pair, later effects continue") &&
        ok;
  }
  {
    auto state = MakeState();
    auto card = MakeCard();
    card.base.effects.erase(card.base.effects.begin() + 2);
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig(card));
    ok = check(
             turns.TryPlay(kA, kPlayed, {}) == PlayCardResult::InvalidContent &&
                 state.players[0].energy == 3 &&
                 state.players[0].piles.hand ==
                     std::vector<CardInstanceId>{kPlayed},
             "Resume: unmatched request rejected before cost") &&
         ok;
  }
  {
    auto state = MakeState();
    ActionExecutor executor(state,
                            6);  // 根行为、抽两张、抽一张、等待、恢复、移动
    TurnManager turns(executor, MakeConfig(MakeCard()));
    const auto started = turns.TryPlay(kA, kPlayed, {});
    const auto pending = executor.pendingChoice();
    ok = check(started == PlayCardResult::WaitingForChoice && pending,
               "Resume: limited root can reach waiting") &&
         ok;
    if (pending) {
      ok = check(turns.ResumePlay(kBattle, pending->request, kA, {kTwo}).play ==
                         PlayCardResult::InternalFault &&
                     executor.lastFault() == ActionFaultCode::StepLimit &&
                     !executor.pendingChoice(),
                 "Resume: budget is cumulative across pause") &&
           ok;
    }
  }
  {
    auto state = MakeState();
    auto card = MakeCard();
    card.base.playTargets = {TargetDomain::LivingEnemies, 1, 1};
    card.base.effects.push_back(PrimitiveEffectSpec{
        TargetBinding::CommandTargets, DealDamageSpec{100}});
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig(card));
    turns.TryPlay(kA, kPlayed, {kEnemy});
    const auto pending = executor.pendingChoice();
    ok =
        check(
            pending &&
                turns.ResumePlay(kBattle, pending->request, kA, {kTwo}).play ==
                    PlayCardResult::VictoryLocked &&
                state.phase == BattlePhase::VictorySettlement &&
                state.players[0].block == 5 &&
                state.players[0].piles.resolving.empty() &&
                state.players[0].piles.discard ==
                    std::vector<CardInstanceId>{kPlayed},
            "Resume: lethal resumed effect finalizes card, skips normal hook") &&
        ok;
  }
  {
    auto state = MakeState();
    auto card = MakeCard();
    state.players[0].hp = 1;
    card.base.effects.push_back(
        PrimitiveEffectSpec{TargetBinding::Actor, PayHpSpec{1}});
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig(card));
    turns.EndTurn(kB);
    turns.TryPlay(kA, kPlayed, {});
    const auto pending = executor.pendingChoice();
    ok = check(
             pending &&
                 turns.ResumePlay(kBattle, pending->request, kA, {kTwo}).play ==
                     PlayCardResult::ActorDied &&
                 !state.players[0].isAlive() && state.players[1].isAlive() &&
                 state.stamp.round == 2 &&
                 state.phase == BattlePhase::PlayerAction,
             "Resume: actor death triggers ready gate after final resume") &&
         ok;
  }
  {
    auto state = MakeState();
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig(MakeCard()));
    turns.TryPlay(kA, kPlayed, {});
    const auto pending = executor.pendingChoice();
    executor.stopForFault(ActionFaultCode::StateInvariant);
    ok =
        check(
            pending && !executor.pendingChoice() &&
                turns.ResumePlay(kBattle, pending->request, kA, {kTwo}).reply ==
                    ChoiceReplyResult::NoPending &&
                executor.runUntilBlocked() == ExecutorState::Stopped &&
                state.players[0].block == 0,
            "Resume: stop releases wait and prevents continuation") &&
        ok;
  }
  {
    auto state = MakeState();
    auto card = MakeCard();
    auto& rule = std::get<RequestChoiceSpec>(
                     std::get<PrimitiveEffectSpec>(card.base.effects[1]).effect)
                     .rule;
    rule.minCount = 0;
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig(card));
    turns.TryPlay(kA, kPlayed, {});
    const auto pending = executor.pendingChoice();
    ok = check(pending &&
                   turns.ResumePlay(BattleId{8}, pending->request, kA, {kOne})
                           .reply == ChoiceReplyResult::WrongBattle &&
                   executor.pendingChoice(),
               "Resume: wrong battle preserves the original wait") &&
         ok;
    ok = check(pending &&
                   turns.ResumePlay(kBattle, pending->request, kA, {}).play ==
                       PlayCardResult::Resolved &&
                   state.players[0].piles.hand.size() == 2 &&
                   state.players[0].piles.exhaust.empty() &&
                   state.players[0].block == 12,
               "Resume: optional empty reply continues without moving cards") &&
         ok;
  }
  {
    auto state = MakeState();
    auto card = MakeCard();
    std::get<PrimitiveEffectSpec>(card.base.effects[2]).targets =
        TargetBinding::Actor;
    ActionExecutor executor(state);
    TurnManager turns(executor, MakeConfig(card));
    ok = check(
             turns.TryPlay(kA, kPlayed, {}) == PlayCardResult::InvalidContent &&
                 state.players[0].energy == 3 && executor.canBegin(),
             "Resume: invalid choice binding rejected before cost") &&
         ok;
  }
  return ok;
}
}  // namespace cts::test
