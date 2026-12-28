/***************************************************************************
  文件名称：BattleSyncTracker.h
  功    能：声明用于依据快照版本和事件序号同步客户端的战斗视图的接口和数据类型。
  调用关系：ClientSession持有；收到BattleFrame调用ApplyFrame，
            收到完整快照响应调用ApplySnapshot。
  说    明：发现事件缺口时标记需要重新同步，由ClientSession发送快照请求；
            收到完整快照后用snapshot.lastEvent重建事件基准。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_SYNC_TRACKER_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_SYNC_TRACKER_H_

#include <optional>
#include <vector>

#include "Protocol/WireTypes.h"

namespace cts::network {

/***************************************************************************
  类型名称：SyncOutcome
  功    能：汇总一次同步是否接受数据、更新快照或发现缺口。
  说    明：orderedEvents 保存去重后按序播放的事件。
 ***************************************************************************/
struct SyncOutcome {
  bool accepted = false;         // 至少应用了快照或事件
  bool snapshotUpdated = false;  // 快照版本前进
  bool gapDetected = false;      // 事件出现缺口，需要请求完整快照
  bool battleChanged = false;    // 切换到新的战斗
  bool ignored = false;          // 旧版本或其他战斗的数据被忽略
  std::vector<protocol::BattleEvent>
      orderedEvents;  // 应播放的事件（升序、已去重）
};

/***************************************************************************
  类型名称：BattleSyncTracker
  功    能：跟踪已应用的战斗版本及事件序号。
  说    明：忽略旧数据，事件序号出现缺口时请求重建展示基准。
 ***************************************************************************/
class BattleSyncTracker {
 public:
  /***************************************************************************
    函数名称：ApplyFrame
    功    能：应用状态帧。
    输入参数：frame：当前状态帧。
    返 回 值：同步结果。
    说    明：由 BattleSyncTracker 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  SyncOutcome ApplyFrame(const protocol::BattleFrame& frame);
  /***************************************************************************
    函数名称：ApplySnapshot
    功    能：计算同步结果中的应用快照。
    输入参数：snapshot：已发布的战斗状态快照。
    返 回 值：同步结果。
    说    明：由 BattleSyncTracker 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  SyncOutcome ApplySnapshot(const protocol::BattleSnapshot& snapshot);

  /***************************************************************************
    函数名称：LatestSnapshot
    功    能：取得最新快照。
    输入参数：无。
    返 回 值：战斗快照，未取得结果时为空的引用。
    说    明：查询 BattleSyncTracker 当前保存的数据。
   ***************************************************************************/
  const std::optional<protocol::BattleSnapshot>& LatestSnapshot() const;
  /***************************************************************************
    函数名称：CurrentBattle
    功    能：取得当前战斗。
    输入参数：无。
    返 回 值：战斗场次，未取得结果时为空。
    说    明：查询 BattleSyncTracker 当前保存的数据。
   ***************************************************************************/
  std::optional<protocol::BattleId> CurrentBattle() const;
  /***************************************************************************
    函数名称：AppliedVersion
    功    能：取得已应用版本。
    输入参数：无。
    返 回 值：战斗版本。
    说    明：查询 BattleSyncTracker 当前保存的数据。
   ***************************************************************************/
  protocol::BattleVersion AppliedVersion() const;
  /***************************************************************************
    函数名称：LastAppliedEvent
    功    能：取得上一次已应用事件。
    输入参数：无。
    返 回 值：事件序号。
    说    明：查询 BattleSyncTracker 当前保存的数据。
   ***************************************************************************/
  protocol::EventSequence LastAppliedEvent() const;
  /***************************************************************************
    函数名称：NeedsResync
    功    能：需要重新同步。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 BattleSyncTracker 当前保存的数据。
   ***************************************************************************/
  bool NeedsResync() const;
  /***************************************************************************
    函数名称：SnapshotRequestOutstanding
    功    能：快照请求待处理。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 BattleSyncTracker 当前保存的数据。
   ***************************************************************************/
  bool SnapshotRequestOutstanding() const;
  /***************************************************************************
    函数名称：MarkSnapshotRequested
    功    能：标记快照请求。
    输入参数：无。
    返 回 值：无。
    说    明：由 BattleSyncTracker 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void MarkSnapshotRequested();
  /***************************************************************************
    函数名称：Reset
    功    能：清空当前战斗的同步基准。
    输入参数：无。
    返 回 值：无。
    说    明：重置快照、场次、版本和事件序号。
   ***************************************************************************/
  void Reset();

 private:
  std::optional<protocol::BattleSnapshot> snapshot_;
  std::optional<protocol::BattleId> battle_;
  protocol::BattleVersion appliedVersion_ = 0;
  protocol::EventSequence lastAppliedEvent_ = 0;
  bool needsResync_ = false;
  bool snapshotRequested_ = false;
};

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_SYNC_TRACKER_H_
