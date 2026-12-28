/***************************************************************************
  文件名称：DrawTests.cpp
  功    能：验证抽牌相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 ActionContext、ActionExecutor、DrawCardsAction 中的声明。
  说    明：构造固定牌区，不依赖正式内容库、UI、网络或开战建堆。
 ***************************************************************************/
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/EffectResolver.h"
#include "EventTestRegistry.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using battle::ActionContext;
using battle::ActionExecutor;
using battle::ActionFault;
using battle::ActionFaultCode;
using battle::BattlePhase;
using battle::BattleState;
using battle::CardDefinitionId;
using battle::CardInstanceId;
using battle::CardMoveResult;
using battle::CardPileSystem;
using battle::CardPiles;
using battle::CardZone;
using battle::DrawCardsAction;
using battle::DrawCardsSpec;
using battle::DrawSystem;
using battle::EffectResolver;
using battle::EffectSpec;
using battle::EntityId;
using battle::ExecutorState;
using battle::GameAction;
using battle::PlayerId;
using battle::PlayerState;
using battle::PrimitiveEffectSpec;
using battle::ResumeInput;
using battle::StepCompleted;
using battle::StepResult;
using battle::TargetBinding;

constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kActorA{101};
constexpr EntityId kActorB{102};

/***************************************************************************
  函数名称：MakeBattle
  功    能：创建独立的双人测试状态及洗牌随机流。
  输入参数：无。
  返 回 值：两名玩家及空牌区的战斗。
  说    明：固定种子与固定席位确保测试可重复。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  PlayerState a;
  a.player = kA;
  a.entity = kActorA;
  a.hp = a.maxHp = 50;
  a.energy = 3;
  PlayerState b = a;
  b.player = kB;
  b.entity = kActorB;
  DrawSystem::SeedShuffleRandom(a, 0x123456789abcdef0ULL, 0);
  DrawSystem::SeedShuffleRandom(b, 0x123456789abcdef0ULL, 1);
  state.players = {a, b};
  return state;
}

/***************************************************************************
  函数名称：AddCards
  功    能：构造合法的实例表与指定牌区。
  输入参数：state：战斗状态，通过引用传入；owner：玩家身份；未命名参数：卡牌实例编号列表；first：首个条目；
            count：本次处理的数量。
  返 回 值：无。
  说    明：指向成员的指针用于统一构造不同的vector；测试ID不重复。
 ***************************************************************************/
void AddCards(BattleState& state, PlayerId owner,
              std::vector<CardInstanceId> CardPiles::* zone,
              std::uint64_t first, std::uint32_t count) {
  for (std::uint32_t i = 0; i < count; ++i) {
    const CardInstanceId id{first + i};
    state.cardInstances.push_back({id, CardDefinitionId{1}, owner, false});
    (state.findPlayer(owner)->piles.*zone).push_back(id);
  }
}

/***************************************************************************
  函数名称：RunDraw
  功    能：从根行为执行完整的一次抽牌请求。
  输入参数：state：战斗状态，通过引用传入；actor：发起效果的实体编号；count：本次处理的数量；
            normal_draw：是否常规抽牌，默认为 false。
  返 回 值：正常空闲且无故障时true。
  说    明：实际通过执行器推进所有续接步骤，不调用私有辅助函数模拟结果。
 ***************************************************************************/
bool RunDraw(BattleState& state, EntityId actor, std::uint32_t count,
             bool normal_draw = false) {
  ActionExecutor executor(state);
  executor.begin(std::make_unique<DrawCardsAction>(actor, count, normal_draw));
  return executor.runUntilBlocked() == ExecutorState::Idle &&
         !executor.lastFault();
}

/***************************************************************************
  函数名称：SamePiles
  功    能：比较五个牌区的顺序和内容。
  输入参数：a：第一个比较对象；b：第二个比较对象。
  返 回 值：完全相同则true。
  说    明：用于验证零抽、满手、终局和跨玩家隔离。
 ***************************************************************************/
bool SamePiles(const CardPiles& a, const CardPiles& b) {
  return a.draw == b.draw && a.hand == b.hand && a.resolving == b.resolving &&
         a.discard == b.discard && a.exhaust == b.exhaust;
}

/***************************************************************************
  函数名称：Conserved
  功    能：检查每张实例仍恰好出现一次且归属一致。
  输入参数：state：战斗状态。
  返 回 值：所有牌区和实例表均符合条件时true。
  说    明：用于测试，不作为生产逻辑的全场校验。
 ***************************************************************************/
bool Conserved(const BattleState& state) {
  std::size_t total = 0;
  for (const auto& player : state.players) {
    const auto& p = player.piles;
    for (const auto* zone :
         {&p.draw, &p.hand, &p.resolving, &p.discard, &p.exhaust}) {
      total += zone->size();
      for (const auto id : *zone) {
        const auto n =
            std::count_if(state.cardInstances.begin(),
                          state.cardInstances.end(), [&](const auto& card) {
                            return card.id == id && card.owner == player.player;
                          });
        if (n != 1) {
          return false;
        }
      }
    }
  }
  for (const auto& card : state.cardInstances) {
    std::size_t n = 0;
    for (const auto& player : state.players) {
      const auto& p = player.piles;
      for (const auto* zone :
           {&p.draw, &p.hand, &p.resolving, &p.discard, &p.exhaust}) {
        n += static_cast<std::size_t>(
            std::count(zone->begin(), zone->end(), card.id));
      }
    }
    if (n != 1) {
      return false;
    }
  }
  return total == state.cardInstances.size();
}

/***************************************************************************
  类型名称：FinishProbe
  功    能：观察抽牌子链是否全部完成，然后模拟普通出牌收尾。
  说    明：这是测试探针，不替代正式PlayCardSystem；在抽牌的兄弟步骤中运行。
 ***************************************************************************/
class FinishProbe final : public GameAction {
 public:
  /***************************************************************************
    函数名称：FinishProbe
    功    能：绑定测试输出标志。
    输入参数：observed：由测试持有的布尔值。
    返 回 值：无。
    说    明：测试变量比执行器活得更久。
   ***************************************************************************/
  explicit FinishProbe(bool& observed) : observed_(observed) {}

  /***************************************************************************
    函数名称：advance
    功    能：检查前一个抽牌效果的全部后续动作已经完成，再移牌。
    输入参数：context：权威状态；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成或故障。
    说    明：手牌应为10，抽牌堆余2，一张溢出已入弃牌堆，结算牌仍独立存在。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    const auto& p = state.findPlayer(kA)->piles;
    observed_ = p.hand.size() == 10 && p.draw.size() == 2 &&
                p.discard.size() == 1 &&
                p.resolving == std::vector<CardInstanceId>{CardInstanceId{99}};
    if (CardPileSystem::Move(state, kA, CardInstanceId{99}, CardZone::Resolving,
                             CardZone::Discard) != CardMoveResult::Moved) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    return StepCompleted{};
  }

 private:
  bool& observed_;
};

/***************************************************************************
  类型名称：DrawChainProbe
  功    能：提交解析得到的抽牌行为，随后登记收尾探针。
  说    明：验证依赖计划栈，而非只验证直接调用规则层。
 ***************************************************************************/
class DrawChainProbe final : public GameAction {
 public:
  /***************************************************************************
    函数名称：DrawChainProbe
    功    能：接管待执行效果并绑定结果标志。
    输入参数：actions：行为列表；observed：测试输出。
    返 回 值：无。
    说    明：移动所有权，不复制行为。
   ***************************************************************************/
  DrawChainProbe(std::vector<std::unique_ptr<GameAction>> actions,
                 bool& observed)
      : actions_(std::move(actions)), observed_(observed) {}

  /***************************************************************************
    函数名称：advance
    功    能：登记效果和最后的收尾探针。
    输入参数：context：执行上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成。
    说    明：由执行器负责展开各层后续计划。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    for (auto& action : actions_) {
      context.scheduleFollowUp(std::move(action));
    }
    context.scheduleFollowUp(std::make_unique<FinishProbe>(observed_));
    return StepCompleted{};
  }

 private:
  std::vector<std::unique_ptr<GameAction>> actions_;
  bool& observed_;
};
}  // namespace

/***************************************************************************
  函数名称：runDrawTests
  功    能：执行抽牌测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：每个场景重新创建状态，错误场景也不影响后续用例。
 ***************************************************************************/
bool runDrawTests() {
  bool passed = true;
  {
    auto state = MakeBattle();
    AddCards(state, kA, &CardPiles::draw, 1, 3);
    AddCards(state, kA, &CardPiles::discard, 4, 2);
    const auto before = state.players[0].shuffleRandom;
    const bool ok = RunDraw(state, kActorA, 2);
    const auto& p = state.players[0].piles;
    passed =
        check(ok &&
                  p.hand == std::vector<CardInstanceId>{CardInstanceId{3},
                                                        CardInstanceId{2}} &&
                  p.draw == std::vector<CardInstanceId>{CardInstanceId{1}} &&
                  state.players[0].shuffleRandom == before && Conserved(state),
              "Draw: top is back, no shuffle") &&
        passed;
    passed = check(RunDraw(state, kActorA, 1) && p.draw.empty() &&
                       p.discard.size() == 2 &&
                       state.players[0].shuffleRandom == before,
                   "Draw: exact last card does not reshuffle") &&
             passed;
  }
  {
    auto state = MakeBattle();
    AddCards(state, kA, &CardPiles::discard, 1, 3);
    const auto before = state.players[0];
    passed = check(RunDraw(state, kActorA, 0) &&
                       SamePiles(before.piles, state.players[0].piles) &&
                       before.shuffleRandom == state.players[0].shuffleRandom,
                   "Draw: zero request is a no-op") &&
             passed;
    AddCards(state, kA, &CardPiles::hand, 10, 10);
    const auto full = state.players[0];
    passed = check(RunDraw(state, kActorA, 100) &&
                       SamePiles(full.piles, state.players[0].piles) &&
                       full.shuffleRandom == state.players[0].shuffleRandom,
                   "Draw: full hand with empty draw pile does not reshuffle") &&
             passed;
  }
  {
    const event_fixture::Registry registry;
    auto state = MakeBattle();
    state.events.Enable(registry);
    AddCards(state, kA, &CardPiles::hand, 10, 10);
    AddCards(state, kA, &CardPiles::draw, 1, 3);
    AddCards(state, kA, &CardPiles::discard, 4, 1);
    const auto full = state.players[0];
    const bool ok = RunDraw(state, kActorA, 2);
    const auto& player = state.players[0];
    const auto events = state.events.BuildBatch(state.stamp);
    const auto* first =
        events.size() == 2
            ? std::get_if<battle::CardMovedEvent>(&events[0].data)
            : nullptr;
    const auto* second =
        events.size() == 2
            ? std::get_if<battle::CardMovedEvent>(&events[1].data)
            : nullptr;
    const auto isOverflow = [](const battle::CardMovedEvent* event,
                               CardInstanceId id) {
      return event && event->player == kA && event->card.id == id &&
             event->from == CardZone::Draw && event->to == CardZone::Discard;
    };
    passed =
        check(
            ok && player.piles.hand == full.piles.hand &&
                player.piles.draw ==
                    std::vector<CardInstanceId>{CardInstanceId{1}} &&
                player.piles.discard ==
                    std::vector<CardInstanceId>{CardInstanceId{4},
                                                CardInstanceId{3},
                                                CardInstanceId{2}} &&
                isOverflow(first, CardInstanceId{3}) &&
                isOverflow(second, CardInstanceId{2}) &&
                player.lastDrawn.empty() &&
                player.roundHistory.extraDrawn == 0 &&
                player.battleHistory.extraDrawn == 0 &&
                player.roundHistory.cardsDiscarded == 0 &&
                player.battleHistory.cardsDiscarded == 0 &&
                player.shuffleRandom == full.shuffleRandom &&
                player.effectRandom == full.effectRandom && Conserved(state),
            "Draw: full-hand extra request moves only requested top cards, with one event each and no counters or RNG") &&
        passed;
  }
  {
    const event_fixture::Registry registry;
    auto state = MakeBattle();
    state.events.Enable(registry);
    AddCards(state, kA, &CardPiles::hand, 10, 10);
    AddCards(state, kA, &CardPiles::draw, 1, 2);
    AddCards(state, kA, &CardPiles::discard, 3, 2);
    const auto full = state.players[0];
    const auto unchanged = [&] {
      return SamePiles(full.piles, state.players[0].piles) &&
             full.shuffleRandom == state.players[0].shuffleRandom &&
             state.events.BuildBatch(state.stamp).empty();
    };
    passed =
        check(RunDraw(state, kActorA, 2, true) && unchanged(),
              "Draw: a normal request cannot overflow even in PlayerAction") &&
        passed;
    for (auto phase : {BattlePhase::Initialization, BattlePhase::NextRound,
                       BattlePhase::EndTurnSettlement, BattlePhase::EnemyAction,
                       BattlePhase::VictorySettlement}) {
      state.phase = phase;
      passed =
          check(
              RunDraw(state, kActorA, 2) && unchanged(),
              "Draw: full-hand extra request does not move cards outside PlayerAction") &&
          passed;
    }
    state.phase = BattlePhase::PlayerAction;
    state.stamp.round = state.players[0].noDrawRound = 2;
    passed = check(RunDraw(state, kActorA, 2) && unchanged(),
                   "Draw: no-draw round also blocks overflow") &&
             passed;
  }
  {
    auto state = MakeBattle();
    AddCards(state, kA, &CardPiles::discard, 1, 1);
    AddCards(state, kA, &CardPiles::exhaust, 2, 1);
    AddCards(state, kA, &CardPiles::resolving, 3, 1);
    const auto before = state.players[0].shuffleRandom;
    const bool ok = RunDraw(state, kActorA, 3);
    const auto& p = state.players[0].piles;
    passed =
        check(ok && p.hand == std::vector<CardInstanceId>{CardInstanceId{1}} &&
                  p.draw.empty() && p.discard.empty() &&
                  p.exhaust.size() == 1 && p.resolving.size() == 1 &&
                  Conserved(state),
              "Draw: singleton discard, partial request, excluded zones") &&
        passed;
    passed = check(state.players[0].shuffleRandom == before,
                   "Shuffle: one card needs no random choice") &&
             passed;
    const auto snapshot = p;
    passed = check(RunDraw(state, kActorA, 5) && SamePiles(p, snapshot),
                   "Draw: no eligible cards ends normally") &&
             passed;
  }
  {
    auto state = MakeBattle();
    AddCards(state, kA, &CardPiles::draw, 1, 1);
    AddCards(state, kA, &CardPiles::discard, 2, 3);
    auto repeat = state;
    const bool ok = RunDraw(state, kActorA, 3);
    const auto& p = state.players[0].piles;
    passed =
        check(ok && p.hand.size() == 3 && p.hand.front() == CardInstanceId{1} &&
                  p.draw.size() == 1 && p.discard.empty() && Conserved(state),
              "Draw: resume only remaining two after shuffle") &&
        passed;
    passed = check(RunDraw(repeat, kActorA, 3) &&
                       SamePiles(p, repeat.players[0].piles) &&
                       state.players[0].shuffleRandom ==
                           repeat.players[0].shuffleRandom,
                   "Shuffle: same seed and inputs reproduce order") &&
             passed;
  }
  {
    auto state = MakeBattle();
    AddCards(state, kA, &CardPiles::hand, 10, 9);
    AddCards(state, kA, &CardPiles::draw, 1, 1);
    AddCards(state, kA, &CardPiles::discard, 2, 4);
    const auto before = state.players[0].shuffleRandom;
    passed = check(RunDraw(state, kActorA, 3) &&
                       state.players[0].piles.hand.size() == 10 &&
                       state.players[0].piles.discard.size() == 4 &&
                       state.players[0].shuffleRandom == before,
                   "Draw: filling tenth slot stops before shuffle") &&
             passed;
  }
  {
    auto state = MakeBattle();
    AddCards(state, kA, &CardPiles::hand, 10, 8);
    AddCards(state, kA, &CardPiles::draw, 1, 1);
    AddCards(state, kA, &CardPiles::discard, 2, 4);
    AddCards(state, kA, &CardPiles::resolving, 99, 1);
    AddCards(state, kB, &CardPiles::discard, 100, 3);
    const auto partner = state.players[1];
    const std::vector<EffectSpec> effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, DrawCardsSpec{3}}};
    const auto before = state.players[0];
    auto resolved = EffectResolver::Resolve(effects, kActorA, {});
    auto* actions =
        std::get_if<std::vector<std::unique_ptr<GameAction>>>(&resolved);
    passed = check(actions && actions->size() == 1 &&
                       SamePiles(before.piles, state.players[0].piles) &&
                       before.shuffleRandom == state.players[0].shuffleRandom,
                   "Effect: draw resolution does not change state") &&
             passed;
    bool observed = false;
    if (actions) {
      ActionExecutor executor(state);
      executor.begin(
          std::make_unique<DrawChainProbe>(std::move(*actions), observed));
      const bool ok = executor.runUntilBlocked() == ExecutorState::Idle;
      passed =
          check(
              ok && observed && state.players[0].piles.discard.size() == 2 &&
                  state.players[0].piles.discard.back() == CardInstanceId{99} &&
                  state.players[0].lastDrawn.size() == 2 &&
                  state.players[0].roundHistory.extraDrawn == 2 &&
                  state.players[0].battleHistory.extraDrawn == 2 &&
                  state.players[0].roundHistory.cardsDiscarded == 0 &&
                  Conserved(state),
              "Draw: nested chain ends before ordinary finish") &&
          passed;
    } else {
      passed = check(false, "Draw: nested chain could not start") && passed;
    }
    passed = check(SamePiles(partner.piles, state.players[1].piles) &&
                       partner.shuffleRandom == state.players[1].shuffleRandom,
                   "Draw: partner piles and RNG are unchanged") &&
             passed;
  }
  {
    auto state = MakeBattle();
    AddCards(state, kA, &CardPiles::discard, 1, 4);
    AddCards(state, kB, &CardPiles::discard, 100, 4);
    auto control = state;
    bool cycles = true;
    for (int i = 0; i < 3; ++i) {
      cycles = RunDraw(state, kActorA, 4) && cycles;
      while (!state.players[0].piles.hand.empty()) {
        const auto id = state.players[0].piles.hand.front();
        if (CardPileSystem::Move(state, kA, id, CardZone::Hand,
                                 CardZone::Discard) != CardMoveResult::Moved) {
          cycles = false;
          break;
        }
      }
      cycles = Conserved(state) && cycles;
    }
    passed = check(cycles, "Shuffle: three cycles conserve cards") && passed;
    const bool both =
        RunDraw(state, kActorB, 3) && RunDraw(control, kActorB, 3);
    passed =
        check(both &&
                  SamePiles(state.players[1].piles, control.players[1].piles) &&
                  state.players[1].shuffleRandom ==
                      control.players[1].shuffleRandom,
              "Shuffle: B sequence independent of A shuffle count") &&
        passed;
    passed = check(control.players[0].shuffleRandom !=
                       MakeBattle().players[1].shuffleRandom,
                   "Shuffle: distinct seats derive distinct initial streams") &&
             passed;
  }
  {
    auto state = MakeBattle();
    AddCards(state, kA, &CardPiles::discard, 1, 3);
    state.players[0].hp = 0;
    const auto before = state.players[0];
    passed = check(RunDraw(state, kActorA, 2) &&
                       SamePiles(before.piles, state.players[0].piles) &&
                       before.shuffleRandom == state.players[0].shuffleRandom,
                   "Draw: dead player skips request") &&
             passed;
    state.players[0].hp = 50;
    state.phase = BattlePhase::VictorySettlement;
    passed = check(RunDraw(state, kActorA, 2) &&
                       SamePiles(before.piles, state.players[0].piles) &&
                       before.shuffleRandom == state.players[0].shuffleRandom,
                   "Draw: victory lock prevents shuffle") &&
             passed;
  }
  {
    auto state = MakeBattle();
    AddCards(state, kA, &CardPiles::discard, 1, 3);
    state.players[1].piles.draw.push_back(CardInstanceId{3});
    const auto before = state.players[0];
    ActionExecutor executor(state);
    executor.begin(std::make_unique<DrawCardsAction>(kActorA, 1));
    passed =
        check(executor.runUntilBlocked() == ExecutorState::Stopped &&
                  executor.lastFault() == ActionFaultCode::StateInvariant &&
                  SamePiles(before.piles, state.players[0].piles) &&
                  before.shuffleRandom == state.players[0].shuffleRandom,
              "Fault: corrupt discard rejected atomically") &&
        passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].piles.draw.push_back(CardInstanceId{999});
    ActionExecutor executor(state);
    executor.begin(std::make_unique<DrawCardsAction>(kActorA, 3));
    passed = check(executor.runUntilBlocked() == ExecutorState::Stopped &&
                       state.players[0].piles.hand.empty() &&
                       state.players[0].piles.draw.size() == 1,
                   "Fault: unknown draw instance stops remaining request") &&
             passed;
  }
  {
    auto state = MakeBattle();
    AddCards(state, kA, &CardPiles::discard, 1, 20);
    const event_fixture::Registry registry;
    state.events.Enable(registry);
    passed =
        check(
            RunDraw(state, kActorA,
                    std::numeric_limits<std::uint32_t>::max()) &&
                state.players[0].piles.hand.size() == 10 &&
                state.players[0].piles.draw.empty() &&
                state.players[0].piles.discard.size() == 10 && Conserved(state),
            "Draw: huge request stops at empty draw pile once the hand is full") &&
        passed;
    const auto events = state.events.BuildBatch(state.stamp);
    passed =
        check(std::count_if(
                  events.begin(), events.end(),
                  [](const auto& event) {
                    return std::holds_alternative<battle::PileReshuffledEvent>(
                        event.data);
                  }) == 1,
              "Draw: only the initial refill for real draws occurs") &&
        passed;
    const std::vector<EffectSpec> bad = {
        PrimitiveEffectSpec{TargetBinding::CommandTargets, DrawCardsSpec{2}}};
    passed = check(std::holds_alternative<ActionFault>(
                       EffectResolver::Resolve(bad, kActorA, {kActorB})),
                   "Effect: rejects non-Actor draw binding") &&
             passed;
  }
  return passed;
}

}  // namespace cts::test
