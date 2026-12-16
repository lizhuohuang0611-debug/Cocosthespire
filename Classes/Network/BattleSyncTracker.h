/***************************************************************************
  文件名称：BattleSyncTracker.h
  功    能：客户端侧维护一场战斗的展示基准：按 BattleVersion 应用快照，
            按 EventSequence 去重、排序并检测事件缺口。
  调用关系：ClientSession 持有；收到 BattleFrame 调用 ApplyFrame，
            收到完整快照响应调用 ApplySnapshot。
  说    明：发现事件缺口时标记需要重新同步，由 ClientSession 发送快照请求；
            收到完整快照后用 snapshot.lastEvent 重建事件基准。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_SYNC_TRACKER_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_SYNC_TRACKER_H_

#include <optional>
#include <vector>

#include "Protocol/WireTypes.h"

namespace cts::network
{

struct SyncOutcome
{
    bool accepted = false;         // 至少应用了快照或事件
    bool snapshotUpdated = false;  // 快照版本前进
    bool gapDetected = false;      // 事件出现缺口，需要请求完整快照
    bool battleChanged = false;    // 切换到新的战斗
    bool ignored = false;          // 旧版本或其他战斗的数据被忽略
    std::vector<protocol::BattleEvent> orderedEvents; // 应播放的事件（升序、已去重）
};

class BattleSyncTracker
{
public:
    SyncOutcome ApplyFrame(const protocol::BattleFrame& frame);
    SyncOutcome ApplySnapshot(const protocol::BattleSnapshot& snapshot);

    const std::optional<protocol::BattleSnapshot>& LatestSnapshot() const;
    std::optional<protocol::BattleId> CurrentBattle() const;
    protocol::BattleVersion AppliedVersion() const;
    protocol::EventSequence LastAppliedEvent() const;
    bool NeedsResync() const;
    bool SnapshotRequestOutstanding() const;
    void MarkSnapshotRequested();
    void Reset();

private:
    std::optional<protocol::BattleSnapshot> snapshot_;
    std::optional<protocol::BattleId> battle_;
    protocol::BattleVersion appliedVersion_ = 0;
    protocol::EventSequence lastAppliedEvent_ = 0;
    bool needsResync_ = false;
    bool snapshotRequested_ = false;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_SYNC_TRACKER_H_
