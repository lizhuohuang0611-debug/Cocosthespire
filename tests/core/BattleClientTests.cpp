/***************************************************************************
  文件名称：BattleClientTests.cpp
  功    能：验证战斗客户端相关的行为和边界条件。
  调用关系：TestMain调用runBattleClientTests。
  说    明：不访问BattleState；所有实际结算由BattleSystem执行。
 ***************************************************************************/
#include <algorithm>
#include <stdexcept>
#include <vector>

#include "Core/Contracts/LocalBattleClient.h"
#include "Core/Contracts/GameState.h"
#include "EventTestRegistry.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using namespace battle;
using namespace event_fixture;
/***************************************************************************
  函数名称：FindCard
  功    能：从公开手牌按定义查找实例。
  输入参数：snap：战斗快照参数；definition：卡牌定义编号；seat：快照、定义及席位下标，默认为 0。
  返 回 值：实例ID。
  说    明：夹具遗漏预期手牌时抛错，避免继续错误测试。
 ***************************************************************************/
CardInstanceId FindCard(const BattleSnapshot& snap, CardDefinitionId definition,
                        std::size_t seat = 0) {
  for (const auto& card : snap.players.at(seat).hand) {
    if (card.definition == definition) return card.id;
  }
  throw std::logic_error("Expected fixture card not in hand");
}

/***************************************************************************
  函数名称：Count
  功    能：获取数量信息。
  输入参数：frame：当前状态帧。
  返 回 值：数量。
  说    明：供战斗客户端相关用例使用。
 ***************************************************************************/
template <typename T>
std::size_t Count(const BattleFrame& frame) {
  return static_cast<std::size_t>(std::count_if(
      frame.events.begin(), frame.events.end(),
      [](const auto& e) { return std::holds_alternative<T>(e.data); }));
}
/***************************************************************************
  函数名称：Index
  功    能：获取索引信息。
  输入参数：frame：当前状态帧。
  返 回 值：索引。
  说    明：供战斗客户端相关用例使用。
 ***************************************************************************/
template <typename T>
std::size_t Index(const BattleFrame& frame) {
  for (std::size_t i = 0; i < frame.events.size(); ++i) {
    if (std::holds_alternative<T>(frame.events[i].data)) return i;
  }
  return frame.events.size();
}

/***************************************************************************
  函数名称：Continuous
  功    能：检查帧内事件编号、版本、战斗ID与最后序号。
  输入参数：frame：当前状态帧；previous：本帧及上次事件序号。
  返 回 值：所有事件连续且对应此帧则true。
  说    明：允许无事件但有新版本的合法帧。
 ***************************************************************************/
bool Continuous(const BattleFrame& frame, EventSequence previous) {
  for (const auto& event : frame.events) {
    if (event.sequence != ++previous ||
        event.battle != frame.snapshot.stamp.battle ||
        event.version != frame.snapshot.stamp.version)
      return false;
  }
  return previous == frame.snapshot.lastEvent;
}
}  // namespace

/***************************************************************************
  函数名称：runBattleClientTests
  功    能：执行战斗客户端测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：初始队列、普通出牌、等待恢复、故障、复活均有独立场景。
 ***************************************************************************/
bool runBattleClientTests() {
  bool ok = true;
  Registry registry;
  {
    LocalBattleClient client(registry, kA);
    IBattleClient& port = client;
    ok = check(!port.latestSnapshot() && port.pollUpdates().empty(),
               "P5B client: no frame before start") &&
         ok;
    auto setup = Setup({{kStrike, false}, {kDraw, false}});
    const auto start = client.start(setup);
    auto updates = port.pollUpdates();
    if (!start.update.frame || updates.size() != 1 || !updates[0].frame ||
        !port.latestSnapshot())
      return false;
    const auto initial = *updates[0].frame;
    ok =
        check(
            !start.error && Count<CardDrawnEvent>(initial) == 2 &&
                Count<EnemyIntentChangedEvent>(initial) == 1 &&
                Continuous(initial, 0) && port.pollUpdates().empty(),
            "P5B client: initial frame has real draw and intent events, consumed once") &&
        ok;
    auto snap = *port.latestSnapshot();
    auto old = snap.stamp;
    old.battle = BattleId{99};
    const auto bad_id = port.submit(old, EndTurnCommand{});
    const auto strike = FindCard(snap, kStrike);
    const auto play_id = port.submit(
        snap.stamp, PlayCardCommand{strike, {snap.enemies[0].combatant.id}});
    updates = port.pollUpdates();
    if (updates.size() != 2 || !updates[1].frame ||
        updates[0].results.empty() || updates[1].results.empty())
      return false;
    const auto& play = *updates[1].frame;
    ok =
        check(
            bad_id == CommandId{1} && play_id == CommandId{2} &&
                !updates[0].frame &&
                updates[0].results[0].error == CommandError::WrongBattle &&
                updates[1].results[0].order == 1 &&
                updates[1].results[0].nextExpectedSequence == 2,
            "P5B client: wrong-battle reject does not consume seat sequence") &&
        ok;
    ok =
        check(
            Continuous(play, initial.snapshot.lastEvent) &&
                Count<CardPlayedEvent>(play) == 1 &&
                Count<DamageAppliedEvent>(play) == 2 &&
                Count<CardMovedEvent>(play) == 1 &&
                Index<CardPlayedEvent>(play) <
                    Index<DamageAppliedEvent>(play) &&
                Index<DamageAppliedEvent>(play) < Index<CardMovedEvent>(play) &&
                play.snapshot.enemies[0].combatant.hp == 30,
            "P5B client: public frame contains both separate hits and final move") &&
        ok;
    // updates 下一次赋值会销毁当前帧，提前按值保存已发布的事件序号。
    const EventSequence last_play_event = play.snapshot.lastEvent;
    snap = *port.latestSnapshot();
    const auto ready = port.submit(snap.stamp, EndTurnCommand{});
    updates = port.pollUpdates();
    if (updates.size() != 1 || !updates[0].frame || updates[0].results.empty())
      return false;
    const auto& round = *updates[0].frame;
    ok =
        check(
            ready == CommandId{3} && updates[0].results[0].order == 2 &&
                Continuous(round, last_play_event) &&
                round.snapshot.stamp.round == 2 &&
                Count<ReadyChangedEvent>(round) == 2 &&
                Count<PhaseChangedEvent>(round) == 4 &&
                Count<DamageAppliedEvent>(round) == 1 &&
                Count<EnemyIntentChangedEvent>(round) == 0,
            "P5B client: full round publishes phases, ready reset, enemy damage and stable intent") &&
        ok;
    const auto stopped = client.abort(kBattle, BattleStopReason::RoomAborted);
    ok =
        check(
            stopped.stopped == BattleStopReason::RoomAborted && stopped.frame &&
                stopped.frame->events.empty() &&
                stopped.frame->snapshot.lastEvent == round.snapshot.lastEvent,
            "P5B client: room abort never invents end events or consumes event number") &&
        ok;
    setup.battle = BattleId{78};
    const auto restart = client.start(setup);
    ok =
        check(
            restart.update.frame && Continuous(*restart.update.frame, 0) &&
                port.latestSnapshot()->stamp.battle == BattleId{78} &&
                port.pollUpdates().size() == 1,
            "P5B client: new battle resets sequence and old presentation queue") &&
        ok;
  }
  {
    BattleSystem core(registry);
    const auto start = core.start(Setup({{kChoice, false}, {kStrike, true}}));
    if (!start.update.frame) return false;
    auto snap = core.snapshot();
    const CommandEnvelope play{snap.stamp, kA, CommandId{1}, 1,
                               PlayCardCommand{FindCard(snap, kChoice), {}}};
    const auto wait = core.submit(kA, play);
    if (!wait.frame || !wait.frame->snapshot.pendingChoice ||
        wait.results.empty())
      return false;
    const auto pending = *wait.frame->snapshot.pendingChoice;
    const auto index = Index<ChoiceRequestedEvent>(*wait.frame);
    const auto* request =
        index < wait.frame->events.size()
            ? std::get_if<ChoiceRequestedEvent>(&wait.frame->events[index].data)
            : nullptr;
    ok =
        check(
            Continuous(*wait.frame, snap.lastEvent) && request &&
                request->choice.request == pending.request &&
                request->choice.options == pending.options &&
                wait.frame->events.size() == 2 &&
                Count<CardPlayedEvent>(*wait.frame) == 1 &&
                wait.results[0].state == CommandState::WaitingForInput,
            "P5B client: waiting publishes exact choice event after played event") &&
        ok;
    const auto duplicate = core.submit(kA, play);
    snap = core.snapshot();
    const CommandEnvelope invalid{snap.stamp, kA, CommandId{2}, 2,
                                  ChooseCardsCommand{pending.request, {}}};
    const auto rejected = core.submit(kA, invalid);
    ok = check(!duplicate.frame && !rejected.frame &&
                   !rejected.results.empty() &&
                   rejected.results[0].error == CommandError::InvalidChoice &&
                   core.snapshot().lastEvent == snap.lastEvent,
               "P5B client: retry and invalid choice publish no new events") &&
         ok;
    const auto selected = std::get<CardInstanceId>(pending.options.front());
    const CommandEnvelope reply{
        snap.stamp, kA, CommandId{3}, 3,
        ChooseCardsCommand{pending.request, {selected}}};
    const auto done = core.submit(kA, reply);
    if (!done.frame) return false;
    ok =
        check(
            Continuous(*done.frame, snap.lastEvent) &&
                done.results.size() == 2 && done.frame->events.size() == 3 &&
                Count<CardMovedEvent>(*done.frame) == 2 &&
                Count<StatusChangedEvent>(*done.frame) == 1 &&
                Count<CardPlayedEvent>(*done.frame) == 0 &&
                !done.frame->snapshot.pendingChoice &&
                !core.submit(kA, reply).frame,
            "P5B client: resume publishes only remaining events and both receipts") &&
        ok;
  }
  {
    BattleSystem core(registry);
    const auto start = core.start(Setup({{kFault, false}, {kStrike, false}}));
    if (!start.update.frame) return false;
    auto snap = core.snapshot();
    const auto wait =
        core.submit(kA, {snap.stamp, kA, CommandId{1}, 1,
                         PlayCardCommand{FindCard(snap, kFault), {}}});
    if (!wait.frame || !wait.frame->snapshot.pendingChoice) return false;
    snap = core.snapshot();
    const auto choice = *snap.pendingChoice;
    const auto failed = core.submit(
        kA, {snap.stamp, kA, CommandId{2}, 2,
             ChooseCardsCommand{
                 choice.request,
                 {std::get<CardInstanceId>(choice.options.front())}}});
    ok =
        check(
            failed.stopped == BattleStopReason::InternalFault &&
                !failed.frame &&
                core.snapshot().stamp.version == snap.stamp.version &&
                core.snapshot().lastEvent == snap.lastEvent &&
                failed.results.size() == 2 &&
                failed.results[0].state == CommandState::Interrupted &&
                failed.results[1].state == CommandState::Interrupted,
            "P5B client: fault after selected move discards unpublished events") &&
        ok;
  }
  {
    BattleSystem core(registry);
    auto setup = Setup({{kBurn, false}, {kStrike, true}});
    setup.players[0].hp = 2;
    setup.players[0].maxHp = 80;
    setup.players.push_back({kB, kCharacter, 50, 50, {{kKill, false}}, {}});
    GameState adventure(registry, setup.players);
    const auto entry =
        adventure.beginBattle(setup.battle, setup.seed, setup.encounter);
    if (!entry) return false;
    const auto start = core.start(*entry);
    if (!start.update.frame) return false;
    auto snap = core.snapshot();
    const auto death =
        core.submit(kA, {snap.stamp, kA, CommandId{1}, 1,
                         PlayCardCommand{FindCard(snap, kBurn), {}}});
    if (!death.frame) return false;
    ok = check(Continuous(*death.frame, snap.lastEvent) &&
                   Count<PlayerDiedEvent>(*death.frame) == 1 &&
                   Count<BattleEndedEvent>(*death.frame) == 0,
               "P5B client: partner death is not end of battle") &&
         ok;
    snap = core.snapshot();
    const auto win =
        core.submit(kB, {snap.stamp, kB, CommandId{1}, 1,
                         PlayCardCommand{FindCard(snap, kKill, 1),
                                         {snap.enemies[0].combatant.id}}});
    if (!win.frame) return false;
    const auto& terminal = *win.frame;
    const auto revive_index = Index<PlayerRevivedEvent>(terminal);
    const auto* revive = revive_index < terminal.events.size()
                             ? std::get_if<PlayerRevivedEvent>(
                                   &terminal.events[revive_index].data)
                             : nullptr;
    ok = check(
             Continuous(terminal, snap.lastEvent) && revive &&
                 revive->player == kA && revive->hp == 1 &&
                 revive->maxHp == 80 && Count<EnemyDiedEvent>(terminal) == 1 &&
                 Index<EnemyDiedEvent>(terminal) < revive_index &&
                 revive_index < Index<BattleEndedEvent>(terminal) &&
                 std::holds_alternative<BattleEndedEvent>(
                     terminal.events.back().data) &&
                 terminal.snapshot.outcome == BattleOutcome::Victory,
             "P5B client: victory revival precedes final battle-ended event") &&
         ok;
    ok = check(!adventure.applyTerminal(death.frame->snapshot) &&
                   adventure.players()[0].hp == 2,
               "P5B adventure: partial death cannot modify permanent record") &&
         ok;
    const bool applied = adventure.applyTerminal(terminal.snapshot);
    const auto saved = adventure.players();
    ok =
        check(
            applied && !adventure.applyTerminal(terminal.snapshot) &&
                saved[0].hp == 1 && saved[0].maxHp == 80 &&
                saved[0].permanentDeck.size() == 2 &&
                saved[0].permanentDeck[1].definition == kStrike &&
                saved[0].permanentDeck[1].upgraded,
            "P5B adventure: victory applies once, restores HP and original permanent deck") &&
        ok;
    const std::vector<DeckEntry> offers{{kStrike, true}, {kDraw, false}};
    ok =
        check(
            !adventure.chooseCardReward(setup.battle, kA, offers, 9) &&
                adventure.chooseCardReward(setup.battle, kA, offers, 0) &&
                !adventure.chooseCardReward(setup.battle, kA, offers, 0) &&
                adventure.chooseCardReward(setup.battle, kB, offers,
                                           std::nullopt),
            "P5B adventure: valid card reward or skip applies only once per seat") &&
        ok;
    const auto next = adventure.beginBattle(BattleId{78}, 123, {kEnemy});
    ok =
        check(
            next && next->players[0].permanentDeck.size() == 3 &&
                next->players[0].permanentDeck.back().upgraded &&
                next->players[0].hp == 1 &&
                !adventure.beginBattle(BattleId{79}, 123, {kEnemy}),
            "P5B adventure: reward enters next battle setup, active battle cannot overlap") &&
        ok;
    ok =
        check(
            adventure.cancelBattle(BattleId{78}) &&
                !adventure.beginBattle(BattleId{78}, 123, {kEnemy}) &&
                adventure.players()[0].permanentDeck.size() == 3,
            "P5B adventure: abort retains permanent checkpoint and prevents old battle reuse") &&
        ok;
  }
  return ok;
}
}  // namespace cts::test
