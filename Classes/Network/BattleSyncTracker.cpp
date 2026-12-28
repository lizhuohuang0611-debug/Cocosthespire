/***************************************************************************
  文件名称：BattleSyncTracker.cpp
  功    能：实现依据快照版本和事件序号同步客户端的战斗视图。
  调用关系：ClientSession、BattleSyncTrackerTests、RealCoreAdapterTests 引用本文件的实现。
  说    明：对应 BattleSyncTracker.h 的接口，
            文件内辅助逻辑服务于依据快照版本和事件序号同步客户端的战斗视图。
 ***************************************************************************/
#include "Network/BattleSyncTracker.h"

#include <algorithm>

namespace cts::network {

/***************************************************************************
  函数名称：BattleSyncTracker::ApplyFrame
  功    能：应用状态帧。
  输入参数：frame：当前状态帧。
  返 回 值：同步结果。
  说    明：按容器中的顺序逐项处理。
 ***************************************************************************/
SyncOutcome BattleSyncTracker::ApplyFrame(const protocol::BattleFrame& frame) {
  SyncOutcome outcome;
  const protocol::BattleSnapshot& snapshot = frame.snapshot;
  if (battle_.has_value() && snapshot.stamp.battle != *battle_) {
    outcome.ignored = true;
    return outcome;
  }
  const bool newBattle = !battle_.has_value();
  if (newBattle) {
    battle_ = snapshot.stamp.battle;
    appliedVersion_ = 0;
    lastAppliedEvent_ = 0;
    needsResync_ = false;
    snapshotRequested_ = false;
    outcome.battleChanged = true;
  }
  if (snapshot.stamp.version < appliedVersion_) {
    outcome.ignored = true;
    return outcome;
  }
  if (snapshot.stamp.version > appliedVersion_) {
    snapshot_ = snapshot;
    appliedVersion_ = snapshot.stamp.version;
    outcome.snapshotUpdated = true;
  }

  std::vector<protocol::BattleEvent> events;
  events.reserve(frame.events.size());
  for (const protocol::BattleEvent& event : frame.events) {
    if (event.battle == *battle_) {
      events.push_back(event);
    }
  }
  std::stable_sort(events.begin(), events.end(),
                   [](const protocol::BattleEvent& left,
                      const protocol::BattleEvent& right) {
                     return left.sequence < right.sequence;
                   });

  for (const protocol::BattleEvent& event : events) {
    if (event.sequence <= lastAppliedEvent_) {
      continue;
    }
    if (event.sequence != lastAppliedEvent_ + 1) {
      outcome.gapDetected = true;
      needsResync_ = true;
      snapshotRequested_ = false;
      break;
    }
    outcome.orderedEvents.push_back(event);
    lastAppliedEvent_ = event.sequence;
  }
  if (!outcome.gapDetected && outcome.snapshotUpdated &&
      lastAppliedEvent_ < snapshot.lastEvent) {
    // 新基准或初始快照覆盖了未逐条下发的事件，直接以快照的 lastEvent 作为后续起点。
    lastAppliedEvent_ = snapshot.lastEvent;
  }
  if (outcome.gapDetected) {
    lastAppliedEvent_ = snapshot.lastEvent;
    needsResync_ = true;
  }
  outcome.accepted = outcome.snapshotUpdated || !outcome.orderedEvents.empty();
  if (!outcome.accepted) {
    outcome.ignored = true;
  }
  return outcome;
}

/***************************************************************************
  函数名称：BattleSyncTracker::ApplySnapshot
  功    能：计算同步结果中的应用快照。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：同步结果。
  说    明：由 BattleSyncTracker 提供，使用当前实例的状态。
 ***************************************************************************/
SyncOutcome BattleSyncTracker::ApplySnapshot(
    const protocol::BattleSnapshot& snapshot) {
  SyncOutcome outcome;
  if (battle_.has_value() && snapshot.stamp.battle != *battle_) {
    outcome.ignored = true;
    return outcome;
  }
  if (snapshot.stamp.version < appliedVersion_) {
    // 过期的补发快照不影响当前视图，但视为本次请求结束，允许后续缺口重新请求。
    outcome.ignored = true;
    snapshotRequested_ = false;
    return outcome;
  }
  if (!battle_.has_value()) {
    battle_ = snapshot.stamp.battle;
    outcome.battleChanged = true;
  }
  const bool sameVersion = snapshot.stamp.version == appliedVersion_;
  snapshot_ = snapshot;
  appliedVersion_ = snapshot.stamp.version;
  if (sameVersion) {
    // 版本未变时不回退已经播放过的事件位置。
    lastAppliedEvent_ = std::max(lastAppliedEvent_, snapshot.lastEvent);
  } else {
    lastAppliedEvent_ = snapshot.lastEvent;
  }
  needsResync_ = false;
  snapshotRequested_ = false;
  outcome.snapshotUpdated = true;
  outcome.accepted = true;
  return outcome;
}

/***************************************************************************
  函数名称：BattleSyncTracker::LatestSnapshot
  功    能：计算可选战斗快照中的读取快照。
  输入参数：无。
  返 回 值：战斗快照，通过 optional 表示结果是否存在的引用。
  说    明：直接访问成员 snapshot_。
 ***************************************************************************/
const std::optional<protocol::BattleSnapshot>&
BattleSyncTracker::LatestSnapshot() const {
  return snapshot_;
}

/***************************************************************************
  函数名称：BattleSyncTracker::CurrentBattle
  功    能：计算可选战斗场次中的读取战斗。
  输入参数：无。
  返 回 值：战斗场次，通过 optional 表示结果是否存在。
  说    明：直接访问成员 battle_。
 ***************************************************************************/
std::optional<protocol::BattleId> BattleSyncTracker::CurrentBattle() const {
  return battle_;
}

/***************************************************************************
  函数名称：BattleSyncTracker::AppliedVersion
  功    能：读取已应用版本。
  输入参数：无。
  返 回 值：战斗版本。
  说    明：直接访问成员 appliedVersion_。
 ***************************************************************************/
protocol::BattleVersion BattleSyncTracker::AppliedVersion() const {
  return appliedVersion_;
}

/***************************************************************************
  函数名称：BattleSyncTracker::LastAppliedEvent
  功    能：读取上一次已应用事件。
  输入参数：无。
  返 回 值：事件序号。
  说    明：直接访问成员 lastAppliedEvent_。
 ***************************************************************************/
protocol::EventSequence BattleSyncTracker::LastAppliedEvent() const {
  return lastAppliedEvent_;
}

/***************************************************************************
  函数名称：BattleSyncTracker::NeedsResync
  功    能：读取需要重新同步。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 needsResync_。
 ***************************************************************************/
bool BattleSyncTracker::NeedsResync() const { return needsResync_; }

/***************************************************************************
  函数名称：BattleSyncTracker::SnapshotRequestOutstanding
  功    能：读取快照请求。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 snapshotRequested_。
 ***************************************************************************/
bool BattleSyncTracker::SnapshotRequestOutstanding() const {
  return snapshotRequested_;
}

/***************************************************************************
  函数名称：BattleSyncTracker::MarkSnapshotRequested
  功    能：标记快照请求。
  输入参数：无。
  返 回 值：无。
  说    明：由 BattleSyncTracker 提供，使用当前实例的状态。
 ***************************************************************************/
void BattleSyncTracker::MarkSnapshotRequested() { snapshotRequested_ = true; }

/***************************************************************************
  函数名称：BattleSyncTracker::Reset
  功    能：清空当前战斗的同步基准。
  输入参数：无。
  返 回 值：无。
  说    明：重置快照、场次、版本和事件序号。
 ***************************************************************************/
void BattleSyncTracker::Reset() {
  snapshot_.reset();
  battle_.reset();
  appliedVersion_ = 0;
  lastAppliedEvent_ = 0;
  needsResync_ = false;
  snapshotRequested_ = false;
}

}  // namespace cts::network
