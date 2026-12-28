/***************************************************************************
  文件名称：HostSession.h
  功    能：管理访客席位、房间状态、命令转发和战斗恢复。
  调用关系：OnlineLobby 驱动 Poll，FramedConnection 提供消息，
            IBattleCore 处理权威战斗。
  说    明：房主按连接绑定身份，访客离开时根据检查点和席位状态处理恢复。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_HOST_SESSION_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_HOST_SESSION_H_

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Network/BattleCore.h"
#include "Network/FramedConnection.h"
#include "Network/RoomStateMachine.h"
#include "Network/TcpSocket.h"
#include "Protocol/WireTypes.h"

namespace cts::network {

/***************************************************************************
  类型名称：HostSession
  功    能：封装一个房主房间及其权威战斗入口。
  说    明：独占 IBattleCore，持有监听套接字和访客连接，在 Poll 中处理加入、命令和断线。
 ***************************************************************************/
class HostSession {
 public:
  /***************************************************************************
    函数名称：HostSession
    功    能：创建持有监听端和权威核心的房主会话。
    输入参数：listener：监听套接字；room：房间标识；hostName：房主显示名称；
              core：执行战斗规则的核心对象，按值移交所有权；runId：本局冒险编号，
              默认为 protocol::RunId{1}。
    返 回 值：无。
    说    明：移动监听套接字和核心所有权，使用房间编号和名称建立房间状态。
   ***************************************************************************/
  HostSession(TcpSocket listener, protocol::RoomId room, std::string hostName,
              std::unique_ptr<IBattleCore> core,
              protocol::RunId runId = protocol::RunId{1});
  /***************************************************************************
    函数名称：~HostSession
    功    能：释放房主会话占用的连接。
    输入参数：无。
    返 回 值：无。
    说    明：析构时调用 Close。
   ***************************************************************************/
  ~HostSession();
  /***************************************************************************
    函数名称：HostSession
    功    能：禁止复制构造 HostSession 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  HostSession(const HostSession&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 HostSession 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  HostSession& operator=(const HostSession&) = delete;

  /***************************************************************************
    函数名称：Room
    功    能：查询房主房间编号。
    输入参数：无。
    返 回 值：当前房间编号。
    说    明：返回创建会话时登记的 roomId_。
   ***************************************************************************/
  protocol::RoomId Room() const;
  /***************************************************************************
    函数名称：RunId
    功    能：查询房主冒险编号。
    输入参数：无。
    返 回 值：本局冒险编号。
    说    明：用于关联房间发现结果与原有冒险。
   ***************************************************************************/
  protocol::RunId RunId() const;
  /***************************************************************************
    函数名称：Port
    功    能：查询房主监听端口。
    输入参数：无。
    返 回 值：本地 TCP 端口号。
    说    明：由监听套接字提供实际绑定的端口。
   ***************************************************************************/
  std::uint16_t Port() const;
  // 存在离线的保留席位且房间尚未结束时，允许原访客凭证重连或发现列表展示为可恢复。
  /***************************************************************************
    函数名称：Resumable
    功    能：可恢复。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  bool Resumable() const;
  /***************************************************************************
    函数名称：GuestCredential
    功    能：取得访客凭证。
    输入参数：无。
    返 回 值：访客凭证对应的文本的引用。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  const std::string& GuestCredential() const;
  // 读档恢复时写入离线保留席位。
  /***************************************************************************
    函数名称：RestoreGuestSeat
    功    能：恢复访客席位。
    输入参数：displayName：玩家显示名称；credential：用于核对原席位的重连凭证。
    返 回 值：无。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  void RestoreGuestSeat(const std::string& displayName,
                        const std::string& credential);
  // 读档恢复的战斗：在访客重连并准备后以新的 BattleId 重开。
  /***************************************************************************
    函数名称：ArmPendingRestoredBattle
    功    能：准备待处理已恢复战斗。
    输入参数：checkpoint：用于恢复进度的检查点；restoreFactory：根据检查点重建战斗的回调；
              fresh：是否为新建会话。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 HostSession 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ArmPendingRestoredBattle(const protocol::RoomCheckpoint& checkpoint,
                                RestoreBattleFactory restoreFactory,
                                protocol::BattleId fresh);
  // 房主保存退出前通知访客并关闭连接。
  /***************************************************************************
    函数名称：PauseAndCloseGuests
    功    能：暂停与关闭访客。
    输入参数：reason：触发处理的原因。
    返 回 值：无。
    说    明：由 HostSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void PauseAndCloseGuests(protocol::RoomPauseReason reason);
  /***************************************************************************
    函数名称：TakeGuestSavedQuit
    功    能：取出访客已保存退出。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 HostSession 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool TakeGuestSavedQuit();
  /***************************************************************************
    函数名称：TakeGuestLeft
    功    能：取出访客离开。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 HostSession 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool TakeGuestLeft();
  /***************************************************************************
    函数名称：MarkCompleted
    功    能：标记完成。
    输入参数：无。
    返 回 值：无。
    说    明：由 HostSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void MarkCompleted();
  /***************************************************************************
    函数名称：Completed
    功    能：完成。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  bool Completed() const;

  /***************************************************************************
    函数名称：SetAdventureHandler
    功    能：设置冒险处理函数。
    输入参数：handler：处理消息的回调。
    返 回 值：无。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  void SetAdventureHandler(
      std::function<void(protocol::PlayerId, const std::vector<std::uint8_t>&)>
          handler);
  /***************************************************************************
    函数名称：SendAdventureState
    功    能：发送冒险状态。
    输入参数：revision：冒险状态的修订号；payload：待传输的消息内容。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  bool SendAdventureState(std::uint64_t revision,
                          const std::vector<std::uint8_t>& payload);

  /***************************************************************************
    函数名称：SetLocalReady
    功    能：设置本地准备状态。
    输入参数：ready：是否准备就绪。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 HostSession 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool SetLocalReady(bool ready);

  /***************************************************************************
    函数名称：SubmitLocal
    功    能：提交房主本地的战斗操作。
    输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
    返 回 值：本次命令的编号。
    说    明：用本地席位和序号构造命令，交给权威核心。
   ***************************************************************************/
  protocol::CommandId SubmitLocal(const protocol::BattleViewStamp& observed,
                                  const protocol::BattleCommand& command);
  /***************************************************************************
    函数名称：ResendLocal
    功    能：重发本地。
    输入参数：id：待定位的命令编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 HostSession 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ResendLocal(protocol::CommandId id);

  // 开始战斗：要求双方均已准备；保存房间入口存档以便访客断线后读档重开。
  /***************************************************************************
    函数名称：StartBattleLocal
    功    能：在双方准备后启动房主战斗。
    输入参数：setup：本场战斗的入场配置；checkpoint：用于恢复进度的检查点；
              restoreFactory：根据检查点重建战斗的回调。
    返 回 值：开战成功时为 true，否则为 false。
    说    明：保存检查点和恢复工厂，重新初始化本地命令序号。
   ***************************************************************************/
  bool StartBattleLocal(const protocol::BattleSetup& setup,
                        const protocol::RoomCheckpoint& checkpoint,
                        RestoreBattleFactory restoreFactory);
  // 冒险房间战斗由房主状态机推进，准备状态由大厅自动补齐。
  /***************************************************************************
    函数名称：StartAdventureBattleLocal
    功    能：开始冒险战斗本地。
    输入参数：setup：本场战斗的入场配置；checkpoint：用于恢复进度的检查点；
              restoreFactory：根据检查点重建战斗的回调。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  bool StartAdventureBattleLocal(const protocol::BattleSetup& setup,
                                 const protocol::RoomCheckpoint& checkpoint,
                                 RestoreBattleFactory restoreFactory);
  /***************************************************************************
    函数名称：RestartBattleLocal
    功    能：重开战斗本地。
    输入参数：setup：本场战斗的入场配置；checkpoint：用于恢复进度的检查点；
              restoreFactory：根据检查点重建战斗的回调。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  bool RestartBattleLocal(const protocol::BattleSetup& setup,
                          const protocol::RoomCheckpoint& checkpoint,
                          RestoreBattleFactory restoreFactory);
  /***************************************************************************
    函数名称：InjectLocalUpdate
    功    能：注入本地更新。
    输入参数：update：本次处理产生的战斗更新。
    返 回 值：无。
    说    明：由 HostSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void InjectLocalUpdate(const protocol::BattleUpdate& update);

  // 驱动一次非阻塞网络收发。
  /***************************************************************************
    函数名称：Poll
    功    能：轮询监听端及已连接访客的消息。
    输入参数：无。
    返 回 值：无。
    说    明：接受连接并处理当前可读的请求，已有访客时拒绝额外加入。
   ***************************************************************************/
  void Poll();

  /***************************************************************************
    函数名称：PollLocalUpdates
    功    能：取出房主待消费的战斗更新。
    输入参数：无。
    返 回 值：按顺序保存的更新列表。
    说    明：取出后清空本地队列。
   ***************************************************************************/
  std::vector<protocol::BattleUpdate> PollLocalUpdates();
  /***************************************************************************
    函数名称：CurrentRoom
    功    能：取得当前房间。
    输入参数：无。
    返 回 值：房间状态。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  protocol::RoomState CurrentRoom() const;
  /***************************************************************************
    函数名称：GuestConnected
    功    能：判断是否持有访客连接。
    输入参数：无。
    返 回 值：已持有连接时为 true，否则为 false。
    说    明：连接建立与加入房间是两个阶段。
   ***************************************************************************/
  bool GuestConnected() const;
  /***************************************************************************
    函数名称：GuestJoined
    功    能：查询访客是否已加入房间。
    输入参数：无。
    返 回 值：已加入时为 true，否则为 false。
    说    明：由加入请求处理和断开流程维护。
   ***************************************************************************/
  bool GuestJoined() const;
  /***************************************************************************
    函数名称：BattleRunning
    功    能：战斗正在运行。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  bool BattleRunning() const;
  /***************************************************************************
    函数名称：ActiveBattle
    功    能：查询当前活跃的战斗场次。
    输入参数：无。
    返 回 值：场次编号，无活跃场次时为空。
    说    明：区别于等待重开的场次。
   ***************************************************************************/
  std::optional<protocol::BattleId> ActiveBattle() const;
  // 保留实际生效的开战配置，用于展示终局帧。
  /***************************************************************************
    函数名称：CurrentSetup
    功    能：取得当前入场配置。
    输入参数：无。
    返 回 值：入场配置，未取得结果时为空的引用。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  const std::optional<protocol::BattleSetup>& CurrentSetup() const;
  /***************************************************************************
    函数名称：PendingRestoredBattle
    功    能：取得待处理已恢复战斗。
    输入参数：无。
    返 回 值：战斗场次，未取得结果时为空。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  std::optional<protocol::BattleId> PendingRestoredBattle() const;
  /***************************************************************************
    函数名称：LastError
    功    能：取得上一次错误。
    输入参数：无。
    返 回 值：上一次错误对应的文本的引用。
    说    明：查询 HostSession 当前保存的数据。
   ***************************************************************************/
  const std::string& LastError() const;
  /***************************************************************************
    函数名称：Close
    功    能：关闭访客连接和监听端口。
    输入参数：无。
    返 回 值：无。
    说    明：清理访客加入标记及当前战斗配置。
   ***************************************************************************/
  void Close();

 private:
  /***************************************************************************
    函数名称：HandleGuestMessage
    功    能：处理访客消息。
    输入参数：message：错误提示或待处理的消息。
    返 回 值：无。
    说    明：由 HostSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void HandleGuestMessage(const protocol::Message& message);
  /***************************************************************************
    函数名称：HandleGuestDisconnected
    功    能：处理已断开连接的访客席位。
    输入参数：无。
    返 回 值：无。
    说    明：活跃战斗中止旧场次，按房间检查点准备恢复。
   ***************************************************************************/
  void HandleGuestDisconnected();
  /***************************************************************************
    函数名称：AbortBattleForDeparture
    功    能：中止战斗对应离开。
    输入参数：keepReservedSeat：是否保留原访客席位。
    返 回 值：无。
    说    明：由 HostSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void AbortBattleForDeparture(bool keepReservedSeat);
  /***************************************************************************
    函数名称：SendToGuest
    功    能：发送转为访客。
    输入参数：message：错误提示或待处理的消息。
    返 回 值：无。
    说    明：由 HostSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SendToGuest(const protocol::Message& message);
  /***************************************************************************
    函数名称：BroadcastRoomState
    功    能：广播房间状态。
    输入参数：无。
    返 回 值：无。
    说    明：由 HostSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void BroadcastRoomState();
  /***************************************************************************
    函数名称：Dispatch
    功    能：将权威战斗更新分派给对应席位。
    输入参数：update：本次处理产生的战斗更新。
    返 回 值：无。
    说    明：回执按席位路由，状态更新用于同步双方视图。
   ***************************************************************************/
  void Dispatch(const protocol::BattleUpdate& update);
  /***************************************************************************
    函数名称：LaunchBattle
    功    能：启动战斗。
    输入参数：setup：本场战斗的入场配置。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 HostSession 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool LaunchBattle(const protocol::BattleSetup& setup);
  /***************************************************************************
    函数名称：TryLaunchPendingRestoredBattle
    功    能：尝试启动待处理已恢复战斗。
    输入参数：无。
    返 回 值：无。
    说    明：由 HostSession 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void TryLaunchPendingRestoredBattle();

  TcpSocket listener_;
  std::unique_ptr<IBattleCore> core_;
  RoomStateMachine room_;
  protocol::RoomId roomId_;
  protocol::RunId runId_;
  bool completed_ = false;
  bool guestSavedQuit_ = false;
  bool guestLeft_ = false;
  std::optional<FramedConnection> guest_;
  bool guestJoined_ = false;
  bool battleRunning_ = false;
  std::optional<protocol::BattleId> activeBattle_;
  std::optional<protocol::BattleSetup> currentSetup_;
  bool hasCheckpoint_ = false;
  protocol::RoomCheckpoint checkpoint_;
  RestoreBattleFactory restoreFactory_;
  std::optional<protocol::BattleSetup> pendingRestoredSetup_;
  protocol::CommandId nextLocalCommandId_{1};
  protocol::ClientSequence nextLocalSequence_ = 1;
  std::map<std::uint64_t, protocol::CommandEnvelope> localEnvelopes_;
  std::vector<protocol::BattleUpdate> localUpdates_;
  std::function<void(protocol::PlayerId, const std::vector<std::uint8_t>&)>
      adventureHandler_;
  std::string lastError_;
};

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_HOST_SESSION_H_
