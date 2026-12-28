/***************************************************************************
  文件名称：BattleEventTests.cpp
  功    能：验证战斗事件相关的行为和边界条件。
  调用关系：TestMain调用runBattleEventTests。
  说    明：不以最终快照差分替代动作事件。
 ***************************************************************************/
#include <algorithm>
#include <memory>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Actions/PlayCardAction.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/ChoiceSystem.h"
#include "Battle/Systems/EnemyPlanning.h"
#include "Battle/Systems/StatusSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "EventTestRegistry.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using namespace battle;
using namespace event_fixture;
constexpr EntityId kActor{101};
constexpr EntityId kMonster{201};
constexpr CardInstanceId kPlayed{99};
constexpr CardInstanceId kFirst{11};
constexpr CardInstanceId kSecond{12};
constexpr CardInstanceId kThird{13};

/***************************************************************************
  函数名称：MakeState
  功    能：构造一张在手、一张在抽牌堆、两张在弃牌堆的真实战斗。
  输入参数：registry：测试内容；enable：是否开启事件，默认为 true。
  返 回 值：战斗状态。
  说    明：玩家与敌人实际使用正式状态模型。
 ***************************************************************************/
BattleState MakeState(const Registry& registry, bool enable = true) {
  BattleState state;
  state.stamp = {kBattle, 1, 0};
  state.phase = BattlePhase::PlayerAction;
  PlayerState player;
  player.player = kA;
  player.entity = kActor;
  player.hp = player.maxHp = 50;
  player.energy = 3;
  player.piles.hand = {kPlayed};
  player.piles.draw = {kFirst};
  player.piles.discard = {kSecond, kThird};
  state.players.push_back(player);
  EnemyState enemy;
  enemy.entity = kMonster;
  enemy.hp = enemy.maxHp = 40;
  enemy.block = 2;
  state.enemies.push_back(enemy);
  state.cardInstances = {{kPlayed, kDraw, kA, false},
                         {kFirst, kStrike, kA, true},
                         {kSecond, kStrike, kA, false},
                         {kThird, kStrike, kA, false}};
  if (enable) state.events.Enable(registry);
  return state;
}

/***************************************************************************
  函数名称：At
  功    能：获取位于信息。
  输入参数：events：本次发布的事件列表；index：目标索引。
  返 回 值：T指针。
  说    明：供战斗事件相关用例使用。
 ***************************************************************************/
template <typename T>
const T* At(const std::vector<BattleEvent>& events, std::size_t index) {
  return index < events.size() ? std::get_if<T>(&events[index].data) : nullptr;
}
/***************************************************************************
  函数名称：Count
  功    能：获取数量信息。
  输入参数：events：本次发布的事件列表。
  返 回 值：数量。
  说    明：供战斗事件相关用例使用。
 ***************************************************************************/
template <typename T>
std::size_t Count(const std::vector<BattleEvent>& events) {
  return static_cast<std::size_t>(std::count_if(
      events.begin(), events.end(),
      [](const auto& e) { return std::holds_alternative<T>(e.data); }));
}
}  // namespace

/***************************************************************************
  函数名称：runBattleEventTests
  功    能：执行战斗事件测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：事件在实际行为后检查，而不是手工制造测试通过数据。
 ***************************************************************************/
bool runBattleEventTests() {
  bool ok = true;
  Registry registry;
  {
    auto state = MakeState(registry);
    ActionExecutor executor(state);
    std::vector<std::unique_ptr<GameAction>> effects;
    effects.push_back(std::make_unique<DrawCardsAction>(kActor, 3));
    effects.push_back(std::make_unique<DamageAction>(kActor, kMonster, 6));
    effects.push_back(std::make_unique<DamageAction>(kActor, kMonster, 4));
    effects.push_back(std::make_unique<ApplyStatusAction>(kActor, kMonster,
                                                          kPoisonStatus, 2));
    executor.begin(std::make_unique<PlayCardAction>(
        kA, kPlayed, 1, CardZone::Discard, std::move(effects)));
    ok = check(executor.runUntilBlocked() == ExecutorState::Idle,
               "P5B event: actual play chain completes") &&
         ok;
    const auto batch = state.events.BuildBatch({kBattle, 1, 1});
    ok =
        check(
            batch.size() == 9 && At<CardPlayedEvent>(batch, 0) &&
                At<CardDrawnEvent>(batch, 1) &&
                At<PileReshuffledEvent>(batch, 2) &&
                At<CardDrawnEvent>(batch, 3) && At<CardDrawnEvent>(batch, 4) &&
                At<DamageAppliedEvent>(batch, 5) &&
                At<DamageAppliedEvent>(batch, 6) &&
                At<StatusChangedEvent>(batch, 7) &&
                At<CardMovedEvent>(batch, 8),
            "P5B event: played/draw/reshuffle/draw/draw/two hits/status/finish order") &&
        ok;
    const auto* played = At<CardPlayedEvent>(batch, 0);
    const auto* drawn = At<CardDrawnEvent>(batch, 1);
    const auto* shuffled = At<PileReshuffledEvent>(batch, 2);
    const auto* moved = At<CardMovedEvent>(batch, 8);
    ok =
        check(
            played && played->card.id == kPlayed &&
                played->card.energyCost == 1 && drawn &&
                drawn->card.id == kFirst && drawn->card.upgraded &&
                drawn->card.energyCost == 0 && shuffled &&
                shuffled->count == 2 && moved && moved->card.id == kPlayed &&
                moved->from == CardZone::Resolving &&
                moved->to == CardZone::Discard,
            "P5B event: card identity, upgrade, fee, shuffle count and final zone") &&
        ok;
    const auto* hit1 = At<DamageAppliedEvent>(batch, 5);
    const auto* hit2 = At<DamageAppliedEvent>(batch, 6);
    ok =
        check(hit1 && hit2 && hit1->source == kActor &&
                  hit1->target == kMonster && hit1->blockAbsorbed == 2 &&
                  hit1->hpLost == 4 && hit2->blockAbsorbed == 0 &&
                  hit2->hpLost == 4 && state.enemies[0].hp == 32,
              "P5B event: two real hits retain actual absorbed block and HP") &&
        ok;
    bool sequence = true;
    for (std::size_t i = 0; i < batch.size(); ++i) {
      sequence = sequence && batch[i].battle == kBattle &&
                 batch[i].version == 1 && batch[i].sequence == i + 1;
    }
    ok = check(sequence && state.events.lastPublished() == 0 &&
                   state.events.BuildBatch({kBattle, 1, 1}).size() ==
                       batch.size(),
               "P5B event: batch construction does not consume sequence") &&
         ok;
    state.events.CommitBatch();
    ok = check(state.events.lastPublished() == 9 &&
                   state.events.BuildBatch({kBattle, 1, 2}).empty(),
               "P5B event: commit clears only unpublished batch") &&
         ok;

    const auto prior =
        StatusSystem::Apply(state, kActor, kMonster, kPoisonStatus, 1);
    ChoiceSelection selection{kBattle,
                              ChoiceRequestId{1},
                              kA,
                              {TargetDomain::OwnHand, 2, 2},
                              {kFirst, kSecond}};
    auto invalid = selection;
    invalid.values = {kFirst, kFirst};
    ok = check(prior == StatusResult::Changed &&
                   MoveSelectedHandCards(state, invalid, CardZone::Exhaust) ==
                       ChoiceMoveResult::InvalidSelection &&
                   state.events.BuildBatch({kBattle, 1, 2}).size() == 1,
               "P5B event: rejected batch move emits nothing") &&
         ok;
    ok = check(MoveSelectedHandCards(state, selection, CardZone::Exhaust) ==
                   ChoiceMoveResult::Moved,
               "P5B event: real chosen cards move atomically") &&
         ok;
    const auto selected = state.events.BuildBatch({kBattle, 1, 2});
    const auto* m1 = At<CardMovedEvent>(selected, 1);
    const auto* m2 = At<CardMovedEvent>(selected, 2);
    ok =
        check(
            selected.size() == 3 && At<StatusChangedEvent>(selected, 0) && m1 &&
                m2 && m1->card.id == kFirst && m2->card.id == kSecond &&
                m1->to == CardZone::Exhaust && m2->to == CardZone::Exhaust &&
                selected.front().sequence == 10 &&
                selected.back().sequence == 12,
            "P5B event: staged move commits prior buffer once, chosen order preserved") &&
        ok;
    state.events.CommitBatch();
    StatusSystem::Decay(state, kMonster, kPoisonStatus);
    StatusSystem::Decay(state, kMonster, kPoisonStatus);
    StatusSystem::Decay(state, kMonster, kPoisonStatus);
    StatusSystem::Decay(state, kMonster, kPoisonStatus);
    const auto decay = state.events.BuildBatch({kBattle, 1, 3});
    const auto* d0 = At<StatusChangedEvent>(decay, 0);
    const auto* d1 = At<StatusChangedEvent>(decay, 1);
    const auto* d2 = At<StatusChangedEvent>(decay, 2);
    ok =
        check(
            decay.size() == 3 && d0 && d1 && d2 && d0->stacks == 2 &&
                d1->stacks == 1 && d2->stacks == 0,
            "P5B event: decay includes zero removal, absent status emits nothing") &&
        ok;
    state.events.Discard();
    ok = check(state.events.lastPublished() == 12 &&
                   state.events.BuildBatch({kBattle, 1, 3}).empty(),
               "P5B event: discard preserves previous event sequence") &&
         ok;

    StatusSystem::Apply(state, kActor, kMonster, kPoisonStatus, 1);
    executor.begin(std::make_unique<DamageAction>(kActor, kMonster, -1));
    ok = check(executor.runUntilBlocked() == ExecutorState::Stopped &&
                   state.events.lastPublished() == 12 &&
                   state.events.BuildBatch({kBattle, 1, 3}).empty(),
               "P5B event: executor fault discards entire unpublished batch") &&
         ok;
  }
  {
    auto state = MakeState(registry);
    state.enemies[0].intent = EnemyIntent{1, {kActor}, {}};
    ActionExecutor executor(state);
    executor.begin(std::make_unique<DamageAction>(kActor, kMonster, 100));
    const auto outcome = executor.runUntilBlocked();
    const auto events = state.events.BuildBatch({kBattle, 1, 1});
    const auto* phase = At<PhaseChangedEvent>(events, 3);
    ok =
        check(
            outcome == ExecutorState::Idle && events.size() == 4 &&
                At<DamageAppliedEvent>(events, 0) &&
                At<EnemyDiedEvent>(events, 1) &&
                At<EnemyIntentChangedEvent>(events, 2) && phase &&
                phase->phase == BattlePhase::VictorySettlement &&
                Count<BattleEndedEvent>(events) == 0,
            "P5B event: lethal enemy hit records death before victory lock, not premature end") &&
        ok;
  }
  {
    auto state = MakeState(registry);
    ActionExecutor executor(state);
    executor.begin(
        std::make_unique<DamageAction>(kActor, kActor, 50, DamageKind::HpCost));
    executor.runUntilBlocked();
    const auto events = state.events.BuildBatch({kBattle, 1, 1});
    const auto* end = At<BattleEndedEvent>(events, 4);
    ok =
        check(
            events.size() == 5 && At<DamageAppliedEvent>(events, 0) &&
                At<PlayerDiedEvent>(events, 1) &&
                At<ReadyChangedEvent>(events, 2) &&
                At<PhaseChangedEvent>(events, 3) && end &&
                end->outcome == BattleOutcome::Defeat &&
                state.cardInstances.empty() &&
                Count<CardMovedEvent>(events) == 0,
            "P5B event: player death clears cards without fake per-card moves, defeat last") &&
        ok;
  }
  {
    auto state = MakeState(registry, false);
    ActionExecutor executor(state);
    executor.begin(std::make_unique<DamageAction>(kActor, kMonster, 6));
    executor.runUntilBlocked();
    ok = check(
             state.enemies[0].hp == 36 &&
                 state.events.BuildBatch({kBattle, 1, 1}).empty(),
             "P5B event: disabled collector preserves standalone rule tests") &&
         ok;
  }
  {
    auto state = MakeState(registry);
    TurnConfig config;
    config.seats = {{kA, 3, 1}};
    config.cards = registry.cards;
    config.enemies = {{kMonster, 0, &registry.policy}};
    const bool first =
        EnemyPlanning::Refresh(state, config, DecisionReason::RoundPlanning);
    const bool second =
        EnemyPlanning::Refresh(state, config, DecisionReason::RoundPlanning);
    const auto events = state.events.BuildBatch({kBattle, 1, 1});
    ok = check(first && second && Count<EnemyIntentChangedEvent>(events) == 1,
               "P5B event: unchanged intent is not published again") &&
         ok;
  }
  return ok;
}
}  // namespace cts::test
