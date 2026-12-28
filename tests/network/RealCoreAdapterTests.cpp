/***************************************************************************
  文件名称：RealCoreAdapterTests.cpp
  功    能：验证实际核心适配器相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 BattleSystem、EventTestRegistry、BattleCoreAdapter 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "Core/Contracts/BattleSystem.h"
#include "EventTestRegistry.h"
#include "Network/BattleCoreAdapter.h"
#include "Network/BattleSyncTracker.h"
#include "Network/ClientSession.h"
#include "Network/FramedConnection.h"
#include "Network/HostAdventure.h"
#include "Network/ProtocolConversions.h"
#include "Network/TcpSocket.h"
#include "TestSupport.h"

namespace cts::test {

namespace {

using namespace cts::network;
namespace battle = cts::battle;
namespace protocol = cts::protocol;
using namespace cts::test::event_fixture;

/***************************************************************************
  函数名称：MakeBattlePlayer
  功    能：构造战斗玩家。
  输入参数：id：玩家身份；hp：当前生命值；maxHp：生命上限；deck：玩家永久牌组。
  返 回 值：玩家入场配置。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
battle::PlayerSetup MakeBattlePlayer(battle::PlayerId id, int hp, int maxHp,
                                     std::vector<battle::DeckEntry> deck) {
  return battle::PlayerSetup{id, kCharacter, hp, maxHp, std::move(deck), {}};
}

/***************************************************************************
  函数名称：MakeTwoPlayerSetup
  功    能：构造双玩家入场配置。
  输入参数：battleId：战斗编号；hostDeck：房主牌组；guestDeck：访客牌组。
  返 回 值：入场配置。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
protocol::BattleSetup MakeTwoPlayerSetup(
    protocol::BattleId battleId, std::vector<protocol::DeckEntry> hostDeck,
    std::vector<protocol::DeckEntry> guestDeck) {
  protocol::BattleSetup setup;
  setup.battle = battleId;
  setup.seed = 2026;
  setup.players.push_back(
      protocol::PlayerSetup{protocol::kHostPlayer,
                            protocol::CharacterDefinitionId{1},
                            50,
                            50,
                            std::move(hostDeck),
                            {}});
  setup.players.push_back(
      protocol::PlayerSetup{protocol::kGuestPlayer,
                            protocol::CharacterDefinitionId{1},
                            50,
                            50,
                            std::move(guestDeck),
                            {}});
  setup.encounter.push_back(protocol::EnemyDefinitionId{1});
  return setup;
}

/***************************************************************************
  函数名称：SameProtocolSetup
  功    能：比较两个协议入场配置是否一致。
  输入参数：a：第一个比较对象；b：第二个比较对象。
  返 回 值：匹配时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool SameProtocolSetup(const protocol::BattleSetup& a,
                       const protocol::BattleSetup& b) {
  if (a.battle != b.battle || a.seed != b.seed || a.encounter != b.encounter ||
      a.players.size() != b.players.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.players.size(); ++i) {
    const protocol::PlayerSetup& left = a.players[i];
    const protocol::PlayerSetup& right = b.players[i];
    if (left.player != right.player || left.character != right.character ||
        left.hp != right.hp || left.maxHp != right.maxHp ||
        left.permanentDeck.size() != right.permanentDeck.size() ||
        left.relics != right.relics) {
      return false;
    }
    for (std::size_t card = 0; card < left.permanentDeck.size(); ++card) {
      if (left.permanentDeck[card].definition !=
              right.permanentDeck[card].definition ||
          left.permanentDeck[card].upgraded !=
              right.permanentDeck[card].upgraded) {
        return false;
      }
    }
  }
  return true;
}

/***************************************************************************
  函数名称：WaitUntil
  功    能：等待直到。
  输入参数：done：是否动画完成后调用的回调；timeoutMs：等待上限，单位为毫秒，默认为 3000。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 done。
 ***************************************************************************/
bool WaitUntil(std::function<bool()> done, int timeoutMs = 3000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  while (!done()) {
    if (std::chrono::steady_clock::now() >= deadline) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return true;
}

/***************************************************************************
  函数名称：AcceptOne
  功    能：计算TCP套接字中的接收单个。
  输入参数：listener：监听套接字；timeoutMs：等待上限，单位为毫秒，默认为 3000。
  返 回 值：TCP套接字。
  说    明：处理过程中调用 listener.Accept、TcpSocket。
 ***************************************************************************/
TcpSocket AcceptOne(TcpSocket& listener, int timeoutMs = 3000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  while (std::chrono::steady_clock::now() < deadline) {
    TcpSocket accepted;
    if (listener.Accept(accepted)) {
      return accepted;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return TcpSocket();
}

/***************************************************************************
  函数名称：CollectMessages
  功    能：计算协议消息列表中的收集消息。
  输入参数：connection：访客连接；expected：预期结果；timeoutMs：等待上限，单位为毫秒，
            默认为 3000。
  返 回 值：协议消息列表。
  说    明：处理过程中调用 connection.Poll。
 ***************************************************************************/
std::vector<protocol::Message> CollectMessages(FramedConnection& connection,
                                               std::size_t expected,
                                               int timeoutMs = 3000) {
  std::vector<protocol::Message> result;
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  while (result.size() < expected &&
         std::chrono::steady_clock::now() < deadline) {
    connection.Poll(result);
    if (result.size() < expected) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  }
  return result;
}

/***************************************************************************
  函数名称：PollClientUntil
  功    能：轮询客户端直到。
  输入参数：client：客户端；done：是否动画完成后调用的回调；timeoutMs：等待上限，单位为毫秒，
            默认为 3000。
  返 回 值：无。
  说    明：处理过程中调用 done、client.Poll。
 ***************************************************************************/
void PollClientUntil(ClientSession& client, std::function<bool()> done,
                     int timeoutMs = 3000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  while (!done() && std::chrono::steady_clock::now() < deadline) {
    client.Poll();
    if (!done()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  }
}

/***************************************************************************
  函数名称：TestEnumMappings
  功    能：验证枚举映射的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ToProtocol、ToBattle。
 ***************************************************************************/
bool TestEnumMappings() {
  bool ok = true;
  const std::vector<std::pair<battle::BattlePhase, protocol::BattlePhase>>
      phases{{battle::BattlePhase::Initialization,
              protocol::BattlePhase::Initialization},
             {battle::BattlePhase::PlayerAction,
              protocol::BattlePhase::PlayerAction},
             {battle::BattlePhase::EndTurnSettlement,
              protocol::BattlePhase::EndTurnSettlement},
             {battle::BattlePhase::EnemyAction,
              protocol::BattlePhase::EnemyAction},
             {battle::BattlePhase::NextRound, protocol::BattlePhase::NextRound},
             {battle::BattlePhase::VictorySettlement,
              protocol::BattlePhase::VictorySettlement},
             {battle::BattlePhase::Victory, protocol::BattlePhase::Victory},
             {battle::BattlePhase::Defeat, protocol::BattlePhase::Defeat}};
  for (const auto& entry : phases) {
    ok = ok && ToProtocol(entry.first) == entry.second &&
         ToBattle(entry.second) == entry.first;
  }
  const std::vector<std::pair<battle::CommandError, protocol::CommandError>>
      errors{{battle::CommandError::None, protocol::CommandError::None},
             {battle::CommandError::WrongBattle,
              protocol::CommandError::WrongBattle},
             {battle::CommandError::WrongPlayer,
              protocol::CommandError::WrongPlayer},
             {battle::CommandError::WrongRound,
              protocol::CommandError::WrongRound},
             {battle::CommandError::FutureVersion,
              protocol::CommandError::FutureVersion},
             {battle::CommandError::SequenceGap,
              protocol::CommandError::SequenceGap},
             {battle::CommandError::StaleSequence,
              protocol::CommandError::StaleSequence},
             {battle::CommandError::CommandIdConflict,
              protocol::CommandError::CommandIdConflict},
             {battle::CommandError::WrongPhase,
              protocol::CommandError::WrongPhase},
             {battle::CommandError::PlayerDead,
              protocol::CommandError::PlayerDead},
             {battle::CommandError::AlreadyReady,
              protocol::CommandError::AlreadyReady},
             {battle::CommandError::NotReady, protocol::CommandError::NotReady},
             {battle::CommandError::CardNotInHand,
              protocol::CommandError::CardNotInHand},
             {battle::CommandError::InsufficientEnergy,
              protocol::CommandError::InsufficientEnergy},
             {battle::CommandError::InvalidTarget,
              protocol::CommandError::InvalidTarget},
             {battle::CommandError::WaitingForChoice,
              protocol::CommandError::WaitingForChoice},
             {battle::CommandError::InvalidChoice,
              protocol::CommandError::InvalidChoice},
             {battle::CommandError::BattleClosed,
              protocol::CommandError::BattleClosed}};
  for (const auto& entry : errors) {
    const protocol::CommandResult converted = ToProtocol(battle::CommandResult{
        {battle::BattleId{1}, battle::PlayerId{1}, battle::CommandId{1}},
        battle::CommandState::Rejected,
        entry.first,
        std::nullopt,
        0,
        0,
        std::nullopt});
    ok = ok && converted.error == entry.second &&
         ToBattle(converted).error == entry.first;
  }
  const std::vector<std::pair<battle::SetupError, protocol::SetupError>>
      setupErrors{{battle::SetupError::InvalidParticipants,
                   protocol::SetupError::InvalidParticipants},
                  {battle::SetupError::InvalidEncounter,
                   protocol::SetupError::InvalidEncounter},
                  {battle::SetupError::InvalidStats,
                   protocol::SetupError::InvalidStats},
                  {battle::SetupError::InvalidContent,
                   protocol::SetupError::InvalidContent}};
  for (const auto& entry : setupErrors) {
    ok = ok && ToProtocol(entry.first) == entry.second;
  }
  return ok;
}

/***************************************************************************
  函数名称：TestSetupAndSnapshotRoundTrip
  功    能：验证入场配置与快照轮次行程的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 MakeTwoPlayerSetup、SameProtocolSetup、ToProtocol。
 ***************************************************************************/
bool TestSetupAndSnapshotRoundTrip() {
  bool ok = true;
  protocol::BattleSetup setup =
      MakeTwoPlayerSetup(protocol::BattleId{9},
                         {{protocol::CardDefinitionId{1}, false},
                          {protocol::CardDefinitionId{2}, true}},
                         {{protocol::CardDefinitionId{3}, false}});
  setup.players[0].relics.push_back(protocol::RelicDefinitionId{4});
  ok = ok && SameProtocolSetup(ToProtocol(ToBattle(setup)), setup);

  battle::BattleSnapshot snapshot;
  snapshot.stamp = battle::BattleViewStamp{battle::BattleId{9}, 2, 5};
  snapshot.phase = battle::BattlePhase::PlayerAction;
  battle::PlayerView player;
  player.player = battle::PlayerId{1};
  player.combatant = battle::CombatantView{
      battle::EntityId{1},
      44,
      50,
      3,
      {battle::StatusView{battle::StatusTypeId{2}, 1, 0}}};
  player.energy = 2;
  player.ready = true;
  player.hand.push_back(battle::CardView{
      battle::CardInstanceId{7}, battle::CardDefinitionId{1}, false, 1});
  player.piles = battle::PileCounts{3, 2, 1};
  snapshot.players.push_back(player);
  battle::EnemyView enemy;
  enemy.combatant = battle::CombatantView{battle::EntityId{3}, 30, 40, 0, {}};
  battle::EnemyIntent intent;
  intent.moveId = 1;
  intent.targets.push_back(battle::EntityId{1});
  intent.previews.push_back(
      battle::IntentPreview{battle::IntentKind::Attack, 6, 1, std::nullopt});
  enemy.intent = intent;
  snapshot.enemies.push_back(enemy);
  battle::ChoiceView choice;
  choice.request = battle::ChoiceRequestId{11};
  choice.owner = battle::PlayerId{1};
  choice.rule = battle::TargetRule{battle::TargetDomain::OwnHand, 1, 1};
  choice.options.push_back(battle::CardInstanceId{7});
  snapshot.pendingChoice = choice;
  snapshot.outcome = battle::BattleOutcome::Victory;
  snapshot.lastEvent = 12;

  const protocol::BattleSnapshot converted = ToProtocol(snapshot);
  const battle::BattleSnapshot back = ToBattle(converted);
  ok = ok && back.stamp.battle == snapshot.stamp.battle &&
       back.stamp.round == 2 && back.stamp.version == 5 &&
       back.phase == battle::BattlePhase::PlayerAction &&
       back.players.size() == 1 && back.players[0].hand.size() == 1 &&
       back.players[0].hand[0].id == battle::CardInstanceId{7} &&
       back.players[0].combatant.statuses.size() == 1 &&
       back.players[0].combatant.statuses[0].type == battle::StatusTypeId{2} &&
       back.enemies[0].intent.has_value() &&
       back.enemies[0].intent->previews.size() == 1 &&
       back.enemies[0].intent->previews[0].kind == battle::IntentKind::Attack &&
       back.pendingChoice.has_value() &&
       back.pendingChoice->options.size() == 1 &&
       std::holds_alternative<battle::CardInstanceId>(
           back.pendingChoice->options[0]) &&
       back.outcome == battle::BattleOutcome::Victory && back.lastEvent == 12;
  const std::optional<protocol::BattleResolution> resolution =
      BuildResolution(converted);
  ok = ok && resolution.has_value() &&
       resolution->battle == protocol::BattleId{9} &&
       resolution->outcome == protocol::BattleOutcome::Victory &&
       resolution->players.size() == 1 && resolution->players[0].hp == 44 &&
       resolution->players[0].maxHp == 50;

  protocol::BattleUpdate update;
  protocol::BattleFrame frame;
  frame.snapshot = converted;
  update.frame = frame;
  const protocol::BattleUpdate roundTrip = ToProtocol(ToBattle(update));
  ok = ok && roundTrip.frame.has_value() && roundTrip.resolution.has_value() &&
       roundTrip.resolution->outcome == protocol::BattleOutcome::Victory;
  return ok;
}

/***************************************************************************
  函数名称：TestBattleCoreAdapter
  功    能：验证战斗核心适配器的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 adapter.Snapshot、adapter.Active、MakeTwoPlayerSetup。
 ***************************************************************************/
bool TestBattleCoreAdapter() {
  bool ok = true;
  Registry registry;
  BattleCoreAdapter adapter(registry);

  const protocol::BattleSnapshot empty = adapter.Snapshot();
  ok = ok && empty.stamp.battle == protocol::BattleId{0} && !adapter.Active();

  protocol::BattleSetup bad =
      MakeTwoPlayerSetup(protocol::BattleId{20}, {}, {});
  bad.players.clear();
  ok = ok &&
       adapter.Start(bad).error == protocol::SetupError::InvalidParticipants;

  bad =
      MakeTwoPlayerSetup(protocol::BattleId{20}, {{ToProtocol(kStrike), false}},
                         {{ToProtocol(kStrike), false}});
  bad.encounter.clear();
  ok = ok && adapter.Start(bad).error == protocol::SetupError::InvalidEncounter;

  bad =
      MakeTwoPlayerSetup(protocol::BattleId{20}, {{ToProtocol(kStrike), false}},
                         {{ToProtocol(kStrike), false}});
  bad.players[0].hp = 60;
  ok = ok && adapter.Start(bad).error == protocol::SetupError::InvalidStats;

  bad = MakeTwoPlayerSetup(protocol::BattleId{20},
                           {{protocol::CardDefinitionId{99}, false}},
                           {{ToProtocol(kStrike), false}});
  ok = ok && adapter.Start(bad).error == protocol::SetupError::InvalidContent;

  const protocol::BattleSetup good = MakeTwoPlayerSetup(
      protocol::BattleId{20},
      {{ToProtocol(kStrike), false}, {ToProtocol(kDraw), false}},
      {{ToProtocol(kStrike), false}});
  const protocol::BattleStartResult started = adapter.Start(good);
  ok = ok && !started.error.has_value() && started.update.frame.has_value() &&
       started.update.frame->snapshot.stamp.battle == protocol::BattleId{20} &&
       adapter.Active();

  const protocol::BattleStartResult second = adapter.Start(good);
  ok = ok && second.error == protocol::SetupError::AlreadyActive;

  protocol::BattleSnapshot snap = adapter.Snapshot();
  const protocol::PlayerView* host = nullptr;
  for (const protocol::PlayerView& view : snap.players) {
    if (view.player == protocol::kHostPlayer) {
      host = &view;
    }
  }
  const protocol::CardView* strike = nullptr;
  if (host != nullptr) {
    for (const protocol::CardView& card : host->hand) {
      if (card.definition == ToProtocol(kStrike)) {
        strike = &card;
      }
    }
  }
  ok = ok && strike != nullptr && snap.enemies.size() == 1 &&
       host->energy == 3 && host->hand.size() == 2;

  protocol::CommandEnvelope wrongPlayer;
  wrongPlayer.observed = snap.stamp;
  wrongPlayer.claimedPlayer = protocol::kHostPlayer;
  wrongPlayer.id = protocol::CommandId{1};
  wrongPlayer.clientSequence = 1;
  wrongPlayer.command = protocol::EndTurnCommand{};
  const protocol::BattleUpdate rejected =
      adapter.Submit(protocol::kGuestPlayer, wrongPlayer);
  ok = ok && rejected.results.size() == 1 &&
       rejected.results[0].error == protocol::CommandError::WrongPlayer &&
       rejected.results[0].nextExpectedSequence == 0 &&
       !rejected.frame.has_value() &&
       adapter.Snapshot().stamp.version == snap.stamp.version;

  protocol::CommandEnvelope play = wrongPlayer;
  play.command =
      protocol::PlayCardCommand{strike->id, {snap.enemies[0].combatant.id}};
  const protocol::BattleUpdate played =
      adapter.Submit(protocol::kHostPlayer, play);
  ok = ok && played.results.size() == 1 &&
       played.results[0].state == protocol::CommandState::Resolved &&
       played.results[0].error == protocol::CommandError::None &&
       played.frame.has_value() && !played.resolution.has_value() &&
       played.frame->snapshot.players[0].energy == 2 &&
       played.frame->snapshot.enemies[0].combatant.hp == 30;

  const protocol::BattleUpdate duplicate =
      adapter.Submit(protocol::kHostPlayer, play);
  ok = ok && duplicate.results.size() == 1 &&
       duplicate.results[0].key.id == play.id && !duplicate.frame.has_value() &&
       duplicate.results[0].version == played.results[0].version;

  const protocol::BattleUpdate wrongAbort = adapter.Abort(
      protocol::BattleId{999}, protocol::BattleStopReason::RoomAborted);
  ok = ok && !wrongAbort.stopped.has_value() && adapter.Active();

  const protocol::BattleUpdate aborted = adapter.Abort(
      protocol::BattleId{20}, protocol::BattleStopReason::RoomAborted);
  ok = ok && aborted.stopped == protocol::BattleStopReason::RoomAborted &&
       aborted.frame.has_value() && aborted.frame->events.empty() &&
       !aborted.frame->snapshot.pendingChoice.has_value() && !adapter.Active();

  protocol::BattleSetup next = good;
  next.battle = protocol::BattleId{21};
  const protocol::BattleStartResult restarted = adapter.Start(next);
  ok = ok && !restarted.error.has_value() &&
       restarted.update.frame.has_value() &&
       restarted.update.frame->snapshot.stamp.battle == protocol::BattleId{21};

  protocol::BattleSetup reused = good;
  const protocol::BattleUpdate abortAgain = adapter.Abort(
      protocol::BattleId{21}, protocol::BattleStopReason::InternalFault);
  ok = ok && abortAgain.stopped == protocol::BattleStopReason::InternalFault;
  const protocol::BattleStartResult reusedResult = adapter.Start(reused);
  ok = ok && reusedResult.error == protocol::SetupError::InvalidParticipants;
  return ok;
}

/***************************************************************************
  函数名称：TestHostAdventureUnits
  功    能：验证房主冒险单位的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 MakeBattlePlayer、adventure.Players、adventure.ActiveBattle。
 ***************************************************************************/
bool TestHostAdventureUnits() {
  bool ok = true;
  Registry registry;
  const std::vector<battle::PlayerSetup> players{
      MakeBattlePlayer(battle::PlayerId{1}, 50, 50, {{kStrike, false}}),
      MakeBattlePlayer(battle::PlayerId{2}, 50, 50, {{kDraw, false}})};
  HostAdventure adventure(registry, protocol::RunId{3}, players,
                          {protocol::AdventureRoomId{1}});
  ok = ok && adventure.Players().size() == 2 &&
       !adventure.ActiveBattle().has_value() &&
       !adventure.SavedCheckpoint().has_value() &&
       adventure.CompletedRooms().size() == 1;

  const protocol::RoomCheckpoint checkpoint = adventure.MakeCheckpoint(
      protocol::AdventureRoomId{2}, 77, {protocol::EnemyDefinitionId{1}});
  ok = ok && checkpoint.beforeRoom.run == protocol::RunId{3} &&
       checkpoint.beforeRoom.players.size() == 2 &&
       checkpoint.beforeRoom.completedRooms.size() == 1 &&
       checkpoint.entry.room == protocol::AdventureRoomId{2} &&
       checkpoint.entry.battleSeed == 77 &&
       checkpoint.entry.encounter.size() == 1;

  const std::optional<protocol::BattleSetup> started =
      adventure.BeginRoom(protocol::BattleId{30}, protocol::AdventureRoomId{2},
                          77, {protocol::EnemyDefinitionId{1}});
  ok = ok && started.has_value() && started->battle == protocol::BattleId{30} &&
       started->players.size() == 2 &&
       adventure.ActiveBattle() == protocol::BattleId{30} &&
       adventure.SavedCheckpoint().has_value();
  ok = ok &&
       !adventure
            .BeginRoom(protocol::BattleId{31}, protocol::AdventureRoomId{2}, 77,
                       {protocol::EnemyDefinitionId{1}})
            .has_value();
  return ok;
}

/***************************************************************************
  函数名称：TestBattleSyncTrackerResync
  功    能：验证战斗同步跟踪器重新同步的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 tracker.ApplyFrame、tracker.LastAppliedEvent、tracker.NeedsResync。
 ***************************************************************************/
bool TestBattleSyncTrackerResync() {
  bool ok = true;
  BattleSyncTracker tracker;
  protocol::BattleSnapshot first;
  first.stamp.battle = protocol::BattleId{5};
  first.stamp.round = 1;
  first.stamp.version = 1;
  first.lastEvent = 1;
  protocol::BattleFrame firstFrame;
  firstFrame.snapshot = first;
  protocol::BattleEvent firstEvent;
  firstEvent.battle = protocol::BattleId{5};
  firstEvent.version = 1;
  firstEvent.sequence = 1;
  firstEvent.data = protocol::CardDrawnEvent{protocol::kHostPlayer,
                                             protocol::CardInstanceId{1}};
  firstFrame.events.push_back(firstEvent);
  const SyncOutcome initial = tracker.ApplyFrame(firstFrame);
  ok = ok && initial.accepted && !initial.gapDetected &&
       tracker.LastAppliedEvent() == 1;

  protocol::BattleSnapshot gapSnapshot = first;
  gapSnapshot.stamp.version = 3;
  gapSnapshot.lastEvent = 3;
  protocol::BattleFrame gapFrame;
  gapFrame.snapshot = gapSnapshot;
  protocol::BattleEvent missing = firstEvent;
  missing.version = 3;
  missing.sequence = 3;
  gapFrame.events.push_back(missing);
  const SyncOutcome gap = tracker.ApplyFrame(gapFrame);
  ok = ok && gap.gapDetected && tracker.NeedsResync() &&
       !tracker.SnapshotRequestOutstanding();

  tracker.MarkSnapshotRequested();
  ok = ok && tracker.SnapshotRequestOutstanding();
  protocol::BattleSnapshot stale = first;
  stale.stamp.version = 2;
  const SyncOutcome staleOutcome = tracker.ApplySnapshot(stale);
  ok = ok && staleOutcome.ignored && !tracker.SnapshotRequestOutstanding() &&
       tracker.NeedsResync() && tracker.AppliedVersion() == 3;

  ok = ok && !tracker.SnapshotRequestOutstanding();
  tracker.MarkSnapshotRequested();
  const SyncOutcome fresh = tracker.ApplySnapshot(gapSnapshot);
  ok = ok && fresh.accepted && !tracker.NeedsResync() &&
       !tracker.SnapshotRequestOutstanding() && tracker.AppliedVersion() == 3 &&
       tracker.LastAppliedEvent() == 3;
  return ok;
}

/***************************************************************************
  函数名称：TestClientSessionPipelinedSequence
  功    能：验证客户端会话流水线序号的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 TcpSocket::Listen、listener.IsValid、Check。
 ***************************************************************************/
bool TestClientSessionPipelinedSequence() {
  bool ok = true;
  std::string error;
  TcpSocket listener = TcpSocket::Listen("127.0.0.1", 0, 4, &error);
  if (!listener.IsValid()) {
    Check(false, "sequence test: listener");
    return false;
  }
  const std::uint16_t port = listener.LocalPort();
  TcpSocket connected = TcpSocket::Connect("127.0.0.1", port, 2000, &error);
  if (!connected.IsValid()) {
    Check(false, "sequence test: connect");
    return false;
  }
  TcpSocket accepted = AcceptOne(listener);
  if (!accepted.IsValid()) {
    Check(false, "sequence test: accept");
    return false;
  }
  FramedConnection server(std::move(accepted));
  ClientSession client(FramedConnection(std::move(connected)),
                       protocol::RoomId{9}, "Guest");
  client.Start();
  const std::vector<protocol::Message> join = CollectMessages(server, 1);
  ok = ok && join.size() == 1 &&
       std::holds_alternative<protocol::JoinRoomRequest>(join[0]);

  protocol::JoinRoomResponse response;
  response.accepted = true;
  response.reason = protocol::JoinRejectReason::None;
  response.state.room = protocol::RoomId{9};
  response.state.phase = protocol::RoomPhase::Lobby;
  response.player = protocol::kGuestPlayer;
  server.Send(protocol::Message{response});
  PollClientUntil(client, [&client]() { return client.JoinAccepted(); });
  ok = ok && client.JoinAccepted() && client.Self() == protocol::kGuestPlayer;

  protocol::StartBattleMessage start;
  start.setup.battle = protocol::BattleId{500};
  start.setup.seed = 1;
  start.setup.encounter.push_back(protocol::EnemyDefinitionId{1});
  server.Send(protocol::Message{start});
  PollClientUntil(client,
                  [&client]() { return client.ActiveBattle().has_value(); });
  ok = ok && client.ActiveBattle() == protocol::BattleId{500};

  protocol::BattleViewStamp stamp;
  stamp.battle = protocol::BattleId{500};
  stamp.round = 1;
  stamp.version = 1;
  const protocol::CommandId first =
      client.Submit(stamp, protocol::EndTurnCommand{});
  const protocol::CommandId second =
      client.Submit(stamp, protocol::CancelEndTurnCommand{});
  ok = ok && first == protocol::CommandId{1} &&
       second == protocol::CommandId{2} && client.NextClientSequence() == 3;

  const std::vector<protocol::Message> two = CollectMessages(server, 2);
  ok = ok && two.size() == 2;
  if (two.size() == 2) {
    const auto* a = std::get_if<protocol::CommandEnvelopeMessage>(&two[0]);
    const auto* b = std::get_if<protocol::CommandEnvelopeMessage>(&two[1]);
    ok = ok && a != nullptr && b != nullptr &&
         a->envelope.clientSequence == 1 && b->envelope.clientSequence == 2 &&
         a->envelope.id == first && b->envelope.id == second;
  }

  protocol::CommandResultMessage receipt;
  receipt.routedTo = protocol::kGuestPlayer;
  receipt.result.key.battle = protocol::BattleId{500};
  receipt.result.key.player = protocol::kGuestPlayer;
  receipt.result.key.id = first;
  receipt.result.state = protocol::CommandState::Resolved;
  receipt.result.error = protocol::CommandError::None;
  receipt.result.order = 1;
  receipt.result.nextExpectedSequence = 2;
  receipt.result.version = 2;
  server.Send(protocol::Message{receipt});
  PollClientUntil(client, [&client]() { return client.HasPendingUpdates(); });
  client.PollUpdates();
  ok = ok && client.NextClientSequence() == 3;

  receipt.result.key.id = second;
  receipt.result.order = 2;
  receipt.result.nextExpectedSequence = 3;
  receipt.result.version = 3;
  server.Send(protocol::Message{receipt});
  PollClientUntil(client, [&client]() { return client.HasPendingUpdates(); });
  client.PollUpdates();
  ok = ok && client.NextClientSequence() == 3;

  const protocol::CommandId third =
      client.Submit(stamp, protocol::EndTurnCommand{});
  ok =
      ok && third == protocol::CommandId{3} && client.NextClientSequence() == 4;
  const std::vector<protocol::Message> one = CollectMessages(server, 1);
  ok = ok && one.size() == 1;
  if (one.size() == 1) {
    const auto* envelope =
        std::get_if<protocol::CommandEnvelopeMessage>(&one[0]);
    ok = ok && envelope != nullptr && envelope->envelope.id == third &&
         envelope->envelope.clientSequence == 3;
  }

  receipt.result.key.id = first;
  receipt.result.nextExpectedSequence = 2;
  server.Send(protocol::Message{receipt});
  PollClientUntil(client, [&client]() { return client.HasPendingUpdates(); });
  client.PollUpdates();
  ok = ok && client.NextClientSequence() == 4;

  server.Close();
  listener.Close();
  return ok;
}

}  // namespace

/***************************************************************************
  函数名称：RunRealCoreAdapterTests
  功    能：执行实际核心适配器测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 Check、TestEnumMappings、TestSetupAndSnapshotRoundTrip。
 ***************************************************************************/
bool RunRealCoreAdapterTests() {
  Check(TestEnumMappings(),
        "real adapter: every enum value maps correctly both ways");
  Check(TestSetupAndSnapshotRoundTrip(),
        "real adapter: setup/snapshot/resolution round-trip");
  Check(TestBattleCoreAdapter(),
        "real adapter: BattleSystem errors, dedupe, abort and restart");
  Check(TestHostAdventureUnits(),
        "real adapter: HostAdventure checkpoint and single active battle");
  Check(TestBattleSyncTrackerResync(),
        "real adapter: stale snapshot response unblocks resync request");
  Check(TestClientSessionPipelinedSequence(),
        "real adapter: pipelined receipts keep next client sequence");
  return FinishSuite("cts_real_network_tests/adapters");
}

}  // namespace cts::test
