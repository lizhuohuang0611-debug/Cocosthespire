/***************************************************************************
  文件名称：BattleSyncTrackerTests.cpp
  功    能：验证战斗同步跟踪器相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 BattleSyncTracker、TestSupport 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <initializer_list>
#include <vector>

#include "Network/BattleSyncTracker.h"
#include "TestSupport.h"

namespace cts::test {

using namespace cts::network;
using namespace cts::protocol;

namespace {

constexpr BattleId kBattle{100};
constexpr BattleId kOtherBattle{200};

/***************************************************************************
  函数名称：MakeSnapshot
  功    能：计算战斗快照中的构造快照。
  输入参数：battle：战斗场次；version：当前版本号；lastEvent：上一次事件；round：当前轮次。
  返 回 值：当前发布状态的快照副本。
  说    明：供战斗同步跟踪器相关用例使用。
 ***************************************************************************/
BattleSnapshot MakeSnapshot(BattleId battle, BattleVersion version,
                            EventSequence lastEvent, std::uint32_t round) {
  BattleSnapshot snapshot;
  snapshot.stamp.battle = battle;
  snapshot.stamp.round = round;
  snapshot.stamp.version = version;
  snapshot.phase = BattlePhase::PlayerAction;
  snapshot.lastEvent = lastEvent;
  return snapshot;
}

/***************************************************************************
  函数名称：MakeFrame
  功    能：构造状态帧。
  输入参数：battle：战斗场次；version：当前版本号；lastEvent：上一次事件；round：当前轮次；
            sequences：序列。
  返 回 值：战斗帧。
  说    明：处理过程中调用 MakeSnapshot。
 ***************************************************************************/
BattleFrame MakeFrame(BattleId battle, BattleVersion version,
                      EventSequence lastEvent, std::uint32_t round,
                      std::initializer_list<EventSequence> sequences) {
  BattleFrame frame;
  frame.snapshot = MakeSnapshot(battle, version, lastEvent, round);
  for (EventSequence sequence : sequences) {
    BattleEvent event;
    event.battle = battle;
    event.version = version;
    event.sequence = sequence;
    event.data = PhaseChangedEvent{BattlePhase::PlayerAction, round};
    frame.events.push_back(event);
  }
  return frame;
}

/***************************************************************************
  函数名称：SequencesOf
  功    能：取得序列的。
  输入参数：outcome：战斗胜负。
  返 回 值：事件序号列表。
  说    明：供战斗同步跟踪器相关用例使用。
 ***************************************************************************/
std::vector<EventSequence> SequencesOf(const SyncOutcome& outcome) {
  std::vector<EventSequence> result;
  for (const BattleEvent& event : outcome.orderedEvents) {
    result.push_back(event.sequence);
  }
  return result;
}

/***************************************************************************
  函数名称：TestFirstFrame
  功    能：验证首个状态帧的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、tracker.CurrentBattle、tracker.AppliedVersion。
 ***************************************************************************/
void TestFirstFrame() {
  BattleSyncTracker tracker;
  Check(!tracker.CurrentBattle().has_value(),
        "sync: no battle before first frame");
  Check(tracker.AppliedVersion() == 0, "sync: version 0 before first frame");
  Check(!tracker.LatestSnapshot().has_value(),
        "sync: no snapshot before first frame");

  const SyncOutcome outcome =
      tracker.ApplyFrame(MakeFrame(kBattle, 1, 3, 1, {1, 2, 3}));
  Check(outcome.accepted, "sync: first frame accepted");
  Check(outcome.battleChanged, "sync: first frame marks battleChanged");
  Check(outcome.snapshotUpdated, "sync: first frame updates snapshot");
  Check(!outcome.gapDetected && !outcome.ignored,
        "sync: first frame has no gap or ignore");
  Check(SequencesOf(outcome) == std::vector<EventSequence>({1, 2, 3}),
        "sync: first frame keeps all events in order");
  Check(tracker.AppliedVersion() == 1, "sync: applied version 1");
  Check(tracker.LastAppliedEvent() == 3, "sync: last applied event 3");
  Check(tracker.LatestSnapshot().has_value() &&
            tracker.LatestSnapshot()->stamp.version == 1,
        "sync: latest snapshot stored");
  Check(tracker.CurrentBattle().has_value() &&
            *tracker.CurrentBattle() == kBattle,
        "sync: current battle recorded");
  Check(!tracker.NeedsResync(), "sync: no resync needed after clean frame");
}

/***************************************************************************
  函数名称：TestDuplicateAndStaleVersions
  功    能：验证重复与过期版本的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 tracker.ApplyFrame、MakeFrame、Check。
 ***************************************************************************/
void TestDuplicateAndStaleVersions() {
  BattleSyncTracker tracker;
  tracker.ApplyFrame(MakeFrame(kBattle, 1, 3, 1, {1, 2, 3}));
  tracker.ApplyFrame(MakeFrame(kBattle, 2, 5, 1, {4, 5}));

  const SyncOutcome duplicate =
      tracker.ApplyFrame(MakeFrame(kBattle, 2, 5, 1, {4, 5}));
  Check(!duplicate.accepted && duplicate.ignored,
        "sync: duplicate frame ignored");
  Check(!duplicate.snapshotUpdated && duplicate.orderedEvents.empty(),
        "sync: duplicate frame yields nothing");
  Check(tracker.AppliedVersion() == 2 && tracker.LastAppliedEvent() == 5,
        "sync: duplicate leaves state unchanged");

  const SyncOutcome stale =
      tracker.ApplyFrame(MakeFrame(kBattle, 1, 3, 1, {1, 2, 3}));
  Check(!stale.accepted && stale.ignored, "sync: older version frame ignored");
  Check(tracker.LatestSnapshot().has_value() &&
            tracker.LatestSnapshot()->stamp.version == 2,
        "sync: older version does not replace snapshot");
  Check(tracker.LastAppliedEvent() == 5,
        "sync: older version does not move event baseline");

  const SyncOutcome olderWithNewEvents =
      tracker.ApplyFrame(MakeFrame(kBattle, 1, 8, 1, {6, 7, 8}));
  Check(!olderWithNewEvents.accepted && olderWithNewEvents.ignored,
        "sync: stale version events ignored");
  Check(tracker.LastAppliedEvent() == 5,
        "sync: stale version events do not advance baseline");
}

/***************************************************************************
  函数名称：TestOrderingAndDedupe
  功    能：验证顺序与去重的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 tracker.ApplyFrame、MakeFrame、Check。
 ***************************************************************************/
void TestOrderingAndDedupe() {
  BattleSyncTracker tracker;
  tracker.ApplyFrame(MakeFrame(kBattle, 1, 3, 1, {1, 2, 3}));

  const SyncOutcome unsorted =
      tracker.ApplyFrame(MakeFrame(kBattle, 2, 5, 1, {5, 4}));
  Check(unsorted.accepted && unsorted.snapshotUpdated && !unsorted.gapDetected,
        "sync: out-of-order frame accepted");
  Check(SequencesOf(unsorted) == std::vector<EventSequence>({4, 5}),
        "sync: events sorted ascending");
  Check(tracker.LastAppliedEvent() == 5, "sync: baseline 5 after sorted frame");

  const SyncOutcome repeated =
      tracker.ApplyFrame(MakeFrame(kBattle, 3, 7, 1, {5, 6, 6, 4, 7}));
  Check(repeated.accepted && !repeated.gapDetected,
        "sync: frame with repeated events accepted");
  Check(SequencesOf(repeated) == std::vector<EventSequence>({6, 7}),
        "sync: applied events deduplicated");
  Check(tracker.LastAppliedEvent() == 7, "sync: baseline 7 after dedupe frame");
}

/***************************************************************************
  函数名称：TestGapAndSnapshotRebuild
  功    能：验证缺口与快照重建的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 tracker.ApplyFrame、MakeFrame、Check。
 ***************************************************************************/
void TestGapAndSnapshotRebuild() {
  BattleSyncTracker tracker;
  tracker.ApplyFrame(MakeFrame(kBattle, 1, 3, 1, {1, 2, 3}));

  const SyncOutcome gap =
      tracker.ApplyFrame(MakeFrame(kBattle, 2, 6, 1, {2, 5, 6}));
  Check(gap.snapshotUpdated, "sync: gap frame still updates snapshot");
  Check(gap.gapDetected, "sync: missing sequence 4 detected as gap");
  Check(gap.accepted, "sync: gap frame accepted for snapshot");
  Check(gap.orderedEvents.empty(),
        "sync: events after gap are not played out of order");
  Check(tracker.NeedsResync(), "sync: tracker requests resync after gap");
  Check(!tracker.SnapshotRequestOutstanding(),
        "sync: request flag cleared when gap found");
  Check(tracker.LastAppliedEvent() == 6,
        "sync: gap adopts frame snapshot lastEvent as baseline");
  Check(tracker.AppliedVersion() == 2, "sync: gap frame version applied");

  tracker.MarkSnapshotRequested();
  Check(tracker.SnapshotRequestOutstanding(),
        "sync: snapshot request marked outstanding");

  const std::uint64_t beforeRevision = tracker.AppliedVersion();
  const SyncOutcome snapshotOutcome =
      tracker.ApplySnapshot(MakeSnapshot(kBattle, 10, 20, 2));
  Check(snapshotOutcome.accepted && snapshotOutcome.snapshotUpdated &&
            !snapshotOutcome.gapDetected,
        "sync: full snapshot accepted");
  Check(!snapshotOutcome.battleChanged,
        "sync: same battle snapshot not treated as new battle");
  Check(tracker.AppliedVersion() == 10, "sync: snapshot version adopted");
  Check(tracker.LastAppliedEvent() == 20,
        "sync: snapshot lastEvent rebuilds event baseline");
  Check(!tracker.NeedsResync(), "sync: resync flag cleared by snapshot");
  Check(!tracker.SnapshotRequestOutstanding(),
        "sync: outstanding flag cleared by snapshot");
  Check(tracker.LatestSnapshot().has_value() &&
            tracker.LatestSnapshot()->stamp.round == 2,
        "sync: snapshot view replaced");
  Check(beforeRevision != tracker.AppliedVersion(),
        "sync: snapshot advanced version");

  const SyncOutcome afterSnapshot =
      tracker.ApplyFrame(MakeFrame(kBattle, 11, 22, 2, {21, 22}));
  Check(afterSnapshot.accepted && !afterSnapshot.gapDetected,
        "sync: events after new baseline continue cleanly");
  Check(SequencesOf(afterSnapshot) == std::vector<EventSequence>({21, 22}),
        "sync: post-snapshot events played in order");
  Check(tracker.LastAppliedEvent() == 22, "sync: baseline advances to 22");

  const SyncOutcome oldEvent =
      tracker.ApplyFrame(MakeFrame(kBattle, 12, 24, 2, {22, 23, 24}));
  Check(!oldEvent.gapDetected,
        "sync: already covered event treated as duplicate");
  Check(SequencesOf(oldEvent) == std::vector<EventSequence>({23, 24}),
        "sync: only new events after baseline played");
}

/***************************************************************************
  函数名称：TestApplySnapshotRules
  功    能：验证应用快照规则的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 tracker.ApplyFrame、MakeFrame、Check。
 ***************************************************************************/
void TestApplySnapshotRules() {
  BattleSyncTracker tracker;
  tracker.ApplyFrame(MakeFrame(kBattle, 5, 15, 1, {13, 14, 15}));
  Check(tracker.LastAppliedEvent() == 15,
        "sync: baseline starts from snapshot lastEvent of first frame");

  const SyncOutcome stale =
      tracker.ApplySnapshot(MakeSnapshot(kBattle, 4, 12, 1));
  Check(!stale.accepted && stale.ignored, "sync: older snapshot ignored");
  Check(tracker.AppliedVersion() == 5 && tracker.LastAppliedEvent() == 15,
        "sync: stale snapshot changes nothing");
  Check(tracker.LatestSnapshot()->stamp.version == 5,
        "sync: stale snapshot does not replace stored snapshot");

  const SyncOutcome sameVersionPad =
      tracker.ApplySnapshot(MakeSnapshot(kBattle, 5, 10, 1));
  Check(sameVersionPad.accepted && sameVersionPad.snapshotUpdated,
        "sync: same-version snapshot accepted");
  Check(tracker.LastAppliedEvent() == 15,
        "sync: same-version snapshot never regresses event baseline");

  const SyncOutcome sameVersionHigher =
      tracker.ApplySnapshot(MakeSnapshot(kBattle, 5, 18, 1));
  Check(sameVersionHigher.accepted,
        "sync: same-version snapshot with higher lastEvent accepted");
  Check(tracker.LastAppliedEvent() == 18,
        "sync: same-version snapshot advances baseline to max");

  const SyncOutcome fresh =
      tracker.ApplySnapshot(MakeSnapshot(kBattle, 7, 25, 2));
  Check(fresh.accepted && fresh.snapshotUpdated,
        "sync: newer snapshot accepted");
  Check(tracker.AppliedVersion() == 7 && tracker.LastAppliedEvent() == 25,
        "sync: newer snapshot resets baseline");
}

/***************************************************************************
  函数名称：TestBattleBoundariesAndReset
  功    能：验证战斗边界与重置的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 tracker.ApplyFrame、MakeFrame、Check。
 ***************************************************************************/
void TestBattleBoundariesAndReset() {
  BattleSyncTracker tracker;
  tracker.ApplyFrame(MakeFrame(kOtherBattle, 3, 9, 1, {8, 9}));
  Check(tracker.CurrentBattle().has_value() &&
            *tracker.CurrentBattle() == kOtherBattle,
        "sync: tracks battle id");

  const SyncOutcome otherFrame =
      tracker.ApplyFrame(MakeFrame(kBattle, 10, 30, 1, {1}));
  Check(!otherFrame.accepted && otherFrame.ignored,
        "sync: frame from another battle ignored");
  Check(tracker.AppliedVersion() == 3 && tracker.LastAppliedEvent() == 9,
        "sync: other battle leaves state unchanged");

  const SyncOutcome otherSnapshot =
      tracker.ApplySnapshot(MakeSnapshot(kBattle, 11, 31, 1));
  Check(!otherSnapshot.accepted && otherSnapshot.ignored,
        "sync: snapshot from another battle ignored");

  tracker.MarkSnapshotRequested();
  tracker.Reset();
  Check(!tracker.CurrentBattle().has_value(), "sync: reset clears battle");
  Check(!tracker.LatestSnapshot().has_value(), "sync: reset clears snapshot");
  Check(tracker.AppliedVersion() == 0 && tracker.LastAppliedEvent() == 0,
        "sync: reset clears version and baseline");
  Check(!tracker.NeedsResync() && !tracker.SnapshotRequestOutstanding(),
        "sync: reset clears resync flags");

  const SyncOutcome fresh =
      tracker.ApplyFrame(MakeFrame(kBattle, 1, 2, 1, {1, 2}));
  Check(fresh.accepted && fresh.battleChanged,
        "sync: new battle after reset accepted");
  Check(SequencesOf(fresh) == std::vector<EventSequence>({1, 2}),
        "sync: new battle events start from 1");
}

}  // namespace

/***************************************************************************
  函数名称：RunBattleSyncTrackerTests
  功    能：执行战斗同步跟踪器测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 TestFirstFrame、TestDuplicateAndStaleVersions、TestOrderingAndDedupe。
 ***************************************************************************/
bool RunBattleSyncTrackerTests() {
  TestFirstFrame();
  TestDuplicateAndStaleVersions();
  TestOrderingAndDedupe();
  TestGapAndSnapshotRebuild();
  TestApplySnapshotRules();
  TestBattleBoundariesAndReset();
  return FinishSuite("BattleSyncTracker");
}

}  // namespace cts::test
