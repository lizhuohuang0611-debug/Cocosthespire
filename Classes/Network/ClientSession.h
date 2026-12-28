/***************************************************************************
  文件名称：ClientSession.h
  功    能：管理访客加入、命令提交、重发和战斗更新。
  调用关系：GuestBattleClient 调用会话接口，FramedConnection 收发消息，
            BattleSyncTracker 更新战斗视图。
  说    明：提交时为本席位分配序号，重发时沿用原始命令及所见版本。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_CLIENT_SESSION_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_CLIENT_SESSION_H_

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Network/BattleSyncTracker.h"
#include "Network/FramedConnection.h"
#include "Protocol/WireTypes.h"

namespace cts::network {

/***************************************************************************
  类型名称：ClientSession
  功    能：封装访客与房主的连接及本地命令序号。
  说    明：持有 FramedConnection 和 BattleSyncTracker，保留已提交的命令供重发。
 ***************************************************************************/
class ClientSession {
 public:
  /***************************************************************************
    函数名称：ClientSession
    功    能：初始化 ClientSession 对象，接收连接、房间编号、显示名称。
    输入参数：connection：访客连接；roomId：当前房间编号；displayName：玩家显示名称。
    返 回 值：无。
    说    明：由 ClientSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  ClientSession(FramedConnection connection, protocol::RoomId roomId,
                std::string displayName);

  // 重连时携带的凭证；为空表示新加入。
  /***************************************************************************
    函数名称：SetCredential
    功    能：设置凭证。
    输入参数：credential：用于核对原席位的重连凭证。
    返 回 值：无。
    说    明：由 ClientSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetCredential(const std::string& credential);

  // 发送加入房间请求。
  /***************************************************************************
    函数名称：Start
    功    能：发起加入房间请求。
    输入参数：无。
    返 回 值：无。
    说    明：清理上次加入结果和暂停通知，按当前房间信息构造请求。
   ***************************************************************************/
  void Start();
  // 通知房主离席；SavedAndQuit 保留席位，Left 释放席位。
  /***************************************************************************
    函数名称：SendLeaveRoom
    功    能：发送离开房间。
    输入参数：reason：触发处理的原因。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 ClientSession 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool SendLeaveRoom(protocol::LeaveRoomReason reason);

  // 发送房间准备状态请求（房间准备由网络层维护，与战斗内 Ready 命令无关）。
  /***************************************************************************
    函数名称：SendReady
    功    能：发送准备状态。
    输入参数：ready：是否准备就绪。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 ClientSession 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool SendReady(bool ready);

  // 驱动一次非阻塞网络读取并处理收到的消息。
  /***************************************************************************
    函数名称：Poll
    功    能：接收并处理访客连接上的消息。
    输入参数：无。
    返 回 值：本次连接轮询状态。
    说    明：逐条分派消息，出现连接错误时清理本场配置并保存错误信息。
   ***************************************************************************/
  ConnectionPollStatus Poll();

  /***************************************************************************
    函数名称：Submit
    功    能：提交访客的战斗命令。
    输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
    返 回 值：本次分配的命令编号。
    说    明：保留原始命令供重发，最终受理由房主决定。
   ***************************************************************************/
  protocol::CommandId Submit(const protocol::BattleViewStamp& observed,
                             const protocol::BattleCommand& command);

  /***************************************************************************
    函数名称：SendAdventureAction
    功    能：发送冒险行为。
    输入参数：request：本次请求；payload：待传输的消息内容。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  bool SendAdventureAction(std::uint64_t request,
                           const std::vector<std::uint8_t>& payload);
  /***************************************************************************
    函数名称：TakeAdventureState
    功    能：取出冒险状态。
    输入参数：revision：冒险状态的修订号；payload：待传输的消息内容。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 ClientSession 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool TakeAdventureState(std::uint64_t& revision,
                          std::vector<std::uint8_t>& payload);

  // 原样重发尚未收到回执的命令；命令不存在或已收到回执时返回 false。
  /***************************************************************************
    函数名称：Resend
    功    能：重发已保存的命令。
    输入参数：id：待定位的命令编号。
    返 回 值：找到原命令并成功发送时为 true，否则为 false。
    说    明：沿用原命令编号、序号和所见版本。
   ***************************************************************************/
  bool Resend(protocol::CommandId id);

  /***************************************************************************
    函数名称：LatestSnapshot
    功    能：读取访客最近同步的战斗快照。
    输入参数：无。
    返 回 值：快照副本，尚未同步时为空。
    说    明：读取不消费待播放的更新。
   ***************************************************************************/
  std::optional<protocol::BattleSnapshot> LatestSnapshot() const;
  /***************************************************************************
    函数名称：PollUpdates
    功    能：取出访客待处理的更新。
    输入参数：无。
    返 回 值：按照接收顺序排列的更新。
    说    明：取出后清空队列。
   ***************************************************************************/
  std::vector<protocol::BattleUpdate> PollUpdates();
  /***************************************************************************
    函数名称：HasPendingUpdates
    功    能：检查是否存在待处理更新。
    输入参数：无。
    返 回 值：检查通过时为 true，否则为 false。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  bool HasPendingUpdates() const;

  /***************************************************************************
    函数名称：CurrentRoom
    功    能：取得当前房间。
    输入参数：无。
    返 回 值：房间状态，未取得结果时为空的引用。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  const std::optional<protocol::RoomState>& CurrentRoom() const;
  /***************************************************************************
    函数名称：Connected
    功    能：已连接。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  bool Connected() const;
  /***************************************************************************
    函数名称：JoinAccepted
    功    能：加入已接受。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  bool JoinAccepted() const;
  /***************************************************************************
    函数名称：JoinReason
    功    能：取得加入原因。
    输入参数：无。
    返 回 值：加入拒绝原因。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  protocol::JoinRejectReason JoinReason() const;
  /***************************************************************************
    函数名称：IssuedCredential
    功    能：取得已发放凭证。
    输入参数：无。
    返 回 值：已发放凭证对应的文本的引用。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  const std::string& IssuedCredential() const;
  /***************************************************************************
    函数名称：JoinRunId
    功    能：取得加入执行编号。
    输入参数：无。
    返 回 值：冒险编号。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  protocol::RunId JoinRunId() const;
  /***************************************************************************
    函数名称：JoinResumed
    功    能：加入已恢复。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  bool JoinResumed() const;
  /***************************************************************************
    函数名称：LeaveAcked
    功    能：离开已确认。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  bool LeaveAcked() const;
  /***************************************************************************
    函数名称：RoomPaused
    功    能：房间已暂停。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  bool RoomPaused() const;
  // 读取并清除“房主保存并退出导致房间暂停”的通知。
  /***************************************************************************
    函数名称：TakeRoomPaused
    功    能：取出房间已暂停。
    输入参数：notice：待处理的通知。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 ClientSession 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool TakeRoomPaused(protocol::RoomPausedNotice& notice);
  /***************************************************************************
    函数名称：Self
    功    能：查询已分配给访客的玩家身份。
    输入参数：无。
    返 回 值：当前席位标识。
    说    明：由房主的加入响应确定。
   ***************************************************************************/
  protocol::PlayerId Self() const;
  /***************************************************************************
    函数名称：ActiveBattle
    功    能：取得活跃战斗。
    输入参数：无。
    返 回 值：战斗场次，未取得结果时为空。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  std::optional<protocol::BattleId> ActiveBattle() const;
  /***************************************************************************
    函数名称：CurrentSetup
    功    能：取得当前入场配置。
    输入参数：无。
    返 回 值：入场配置，未取得结果时为空的引用。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  const std::optional<protocol::BattleSetup>& CurrentSetup() const;
  // 只读地图与本场 CurrentSetup() 一同提供，不从快照推断。
  /***************************************************************************
    函数名称：CurrentBattleMap
    功    能：取得当前战斗地图。
    输入参数：无。
    返 回 值：战斗地图视图，未取得结果时为空的引用。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  const std::optional<protocol::BattleMapView>& CurrentBattleMap() const;
  /***************************************************************************
    函数名称：Sync
    功    能：访问客户端的战斗同步状态。
    输入参数：无。
    返 回 值：战斗同步跟踪器的引用。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  const BattleSyncTracker& Sync() const;
  /***************************************************************************
    函数名称：NextClientSequence
    功    能：取得下一项客户端序号。
    输入参数：无。
    返 回 值：客户端序号。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  protocol::ClientSequence NextClientSequence() const;
  /***************************************************************************
    函数名称：LastError
    功    能：取得上一次错误。
    输入参数：无。
    返 回 值：上一次错误对应的文本的引用。
    说    明：查询 ClientSession 当前保存的数据。
   ***************************************************************************/
  const std::string& LastError() const;

 private:
  /***************************************************************************
    函数名称：HandleMessage
    功    能：按消息类型更新访客会话。
    输入参数：message：错误提示或待处理的消息。
    返 回 值：无。
    说    明：区分房间状态、战斗回执、状态帧和完整快照。
   ***************************************************************************/
  void HandleMessage(const protocol::Message& message);
  /***************************************************************************
    函数名称：HandleRoomState
    功    能：处理房间状态。
    输入参数：state：房间状态的当前状态。
    返 回 值：无。
    说    明：由 ClientSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void HandleRoomState(const protocol::RoomState& state);

  FramedConnection connection_;
  protocol::RoomId roomId_;
  std::string displayName_;
  std::string credential_;
  bool joinAccepted_ = false;
  protocol::JoinRejectReason joinReason_ = protocol::JoinRejectReason::None;
  std::string issuedCredential_;
  protocol::RunId joinRunId_{};
  bool joinResumed_ = false;
  bool leaveAcked_ = false;
  std::optional<protocol::RoomPausedNotice> roomPaused_;
  std::optional<protocol::RoomState> room_;
  protocol::PlayerId self_{};
  protocol::CommandId nextCommandId_{1};
  protocol::ClientSequence nextSequence_ = 1;
  std::map<std::uint64_t, protocol::CommandEnvelope> pending_;
  std::vector<protocol::BattleUpdate> updates_;
  BattleSyncTracker sync_;
  std::optional<protocol::BattleId> activeBattle_;
  std::optional<protocol::BattleSetup> currentSetup_;
  std::optional<protocol::BattleMapView> currentBattleMap_;
  std::uint64_t adventureRevision_ = 0;
  std::vector<std::uint8_t> adventureState_;
  bool adventureStateReady_ = false;
  bool adventureStateFresh_ = false;
  std::string lastError_;
};

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_CLIENT_SESSION_H_
