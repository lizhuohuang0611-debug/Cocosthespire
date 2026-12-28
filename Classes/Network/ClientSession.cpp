/***************************************************************************
  文件名称：ClientSession.cpp
  功    能：实现管理访客加入、命令提交、重发和战斗更新。
  调用关系：访客轮询连接并处理消息，按回执和快照更新本地展示状态。
  说    明：保留原命令用于重发，检测到事件缺口时请求完整快照。
 ***************************************************************************/
#include "Network/ClientSession.h"

#include <type_traits>
#include <utility>

namespace cts::network {

/***************************************************************************
  函数名称：ClientSession::ClientSession
  功    能：初始化 ClientSession 对象，接收连接、房间编号、显示名称。
  输入参数：connection：访客连接；roomId：当前房间编号；displayName：玩家显示名称。
  返 回 值：无。
  说    明：由 ClientSession 提供，使用当前实例的状态。
 ***************************************************************************/
ClientSession::ClientSession(FramedConnection connection,
                             protocol::RoomId roomId, std::string displayName)
    : connection_(std::move(connection)),
      roomId_(roomId),
      displayName_(std::move(displayName)) {}

/***************************************************************************
  函数名称：ClientSession::SetCredential
  功    能：设置凭证。
  输入参数：credential：用于核对原席位的重连凭证。
  返 回 值：无。
  说    明：由 ClientSession 提供，使用当前实例的状态。
 ***************************************************************************/
void ClientSession::SetCredential(const std::string& credential) {
  credential_ = credential;
}

/***************************************************************************
  函数名称：ClientSession::Start
  功    能：发起加入房间请求。
  输入参数：无。
  返 回 值：无。
  说    明：清理上次加入结果和暂停通知，按当前房间信息构造请求。
 ***************************************************************************/
void ClientSession::Start() {
  currentBattleMap_.reset();
  joinAccepted_ = false;
  joinReason_ = protocol::JoinRejectReason::None;
  issuedCredential_.clear();
  joinResumed_ = false;
  leaveAcked_ = false;
  roomPaused_.reset();
  protocol::JoinRoomRequest request;
  request.room = roomId_;
  request.hasRoom = true;
  request.displayName = displayName_;
  request.credential = credential_;
  connection_.Send(protocol::Message{request});
}

/***************************************************************************
  函数名称：ClientSession::SendLeaveRoom
  功    能：发送离开房间。
  输入参数：reason：触发处理的原因。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 connection_.IsOpen、connection_.Send、connection_.LastError。
 ***************************************************************************/
bool ClientSession::SendLeaveRoom(protocol::LeaveRoomReason reason) {
  if (!connection_.IsOpen()) {
    return false;
  }
  protocol::LeaveRoomRequest request;
  request.reason = reason;
  if (!connection_.Send(protocol::Message{request})) {
    lastError_ = connection_.LastError();
    return false;
  }
  return true;
}

/***************************************************************************
  函数名称：ClientSession::SendReady
  功    能：发送准备状态。
  输入参数：ready：是否准备就绪。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 connection_.IsOpen、connection_.Send、connection_.LastError。
 ***************************************************************************/
bool ClientSession::SendReady(bool ready) {
  if (!connection_.IsOpen()) {
    return false;
  }
  protocol::ReadyRequest request;
  request.ready = ready;
  if (!connection_.Send(protocol::Message{request})) {
    lastError_ = connection_.LastError();
    return false;
  }
  return true;
}

/***************************************************************************
  函数名称：ClientSession::Poll
  功    能：接收并处理访客连接上的消息。
  输入参数：无。
  返 回 值：本次连接轮询状态。
  说    明：逐条分派消息，出现连接错误时清理本场配置并保存错误信息。
 ***************************************************************************/
ConnectionPollStatus ClientSession::Poll() {
  std::vector<protocol::Message> messages;
  const ConnectionPollStatus status = connection_.Poll(messages);
  for (const protocol::Message& message : messages) {
    HandleMessage(message);
  }
  if (status != ConnectionPollStatus::Ok) {
    lastError_ = connection_.LastError();
    currentBattleMap_.reset();
    currentSetup_.reset();
    activeBattle_.reset();
    sync_.Reset();
    pending_.clear();
  }
  return status;
}

/***************************************************************************
  函数名称：ClientSession::Submit
  功    能：提交访客的战斗命令。
  输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
  返 回 值：本次分配的命令编号。
  说    明：保留原始命令供重发，最终受理由房主决定。
 ***************************************************************************/
protocol::CommandId ClientSession::Submit(
    const protocol::BattleViewStamp& observed,
    const protocol::BattleCommand& command) {
  if (!connection_.IsOpen()) {
    return protocol::CommandId{0};
  }
  if (const auto* potion = std::get_if<protocol::UsePotionCommand>(&command);
      potion && !potion->slot.has_value()) {
    lastError_ = "potion slot required";
    return protocol::CommandId{0};
  }
  protocol::CommandEnvelope envelope;
  envelope.observed = observed;
  envelope.claimedPlayer = self_;
  envelope.id = nextCommandId_;
  envelope.clientSequence = nextSequence_;
  envelope.command = command;
  protocol::CommandEnvelopeMessage message;
  message.envelope = envelope;
  if (!connection_.Send(protocol::Message{message})) {
    lastError_ = connection_.LastError();
    return protocol::CommandId{0};
  }
  nextCommandId_ =
      protocol::CommandId{static_cast<std::uint64_t>(nextCommandId_) + 1};
  ++nextSequence_;
  pending_[static_cast<std::uint64_t>(envelope.id)] = envelope;
  return envelope.id;
}

/***************************************************************************
  函数名称：ClientSession::SendAdventureAction
  功    能：发送冒险行为。
  输入参数：request：本次请求；payload：待传输的消息内容。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 connection_.IsOpen、connection_.Send、connection_.LastError。
 ***************************************************************************/
bool ClientSession::SendAdventureAction(
    std::uint64_t request, const std::vector<std::uint8_t>& payload) {
  if (!connection_.IsOpen()) {
    return false;
  }
  protocol::AdventureActionMessage message;
  message.request = request;
  message.payload = payload;
  if (!connection_.Send(protocol::Message{message})) {
    lastError_ = connection_.LastError();
    return false;
  }
  return true;
}

/***************************************************************************
  函数名称：ClientSession::TakeAdventureState
  功    能：取出冒险状态。
  输入参数：revision：冒险状态的修订号；payload：待传输的消息内容。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool ClientSession::TakeAdventureState(std::uint64_t& revision,
                                       std::vector<std::uint8_t>& payload) {
  if (!adventureStateFresh_) {
    return false;
  }
  revision = adventureRevision_;
  payload = adventureState_;
  adventureStateFresh_ = false;
  return true;
}

/***************************************************************************
  函数名称：ClientSession::Resend
  功    能：重发已保存的命令。
  输入参数：id：待定位的命令编号。
  返 回 值：找到原命令并成功发送时为 true，否则为 false。
  说    明：沿用原命令编号、序号和所见版本。
 ***************************************************************************/
bool ClientSession::Resend(protocol::CommandId id) {
  const auto found = pending_.find(static_cast<std::uint64_t>(id));
  if (found == pending_.end()) {
    return false;
  }
  protocol::CommandEnvelopeMessage message;
  message.envelope = found->second;
  return connection_.Send(protocol::Message{message});
}

/***************************************************************************
  函数名称：ClientSession::HandleMessage
  功    能：按消息类型更新访客会话。
  输入参数：message：错误提示或待处理的消息。
  返 回 值：无。
  说    明：区分房间状态、战斗回执、状态帧和完整快照。
 ***************************************************************************/
void ClientSession::HandleMessage(const protocol::Message& message) {
  std::visit(
      [this](const auto& value) {
        /***************************************************************************
          类型名称：T
          功    能：为T定义类型别名。
          说    明：对应 std::decay_t<decltype(value)>，用于联机中的T。
         ***************************************************************************/
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, protocol::JoinRoomResponse>) {
          joinAccepted_ = value.accepted;
          joinReason_ = value.reason;
          joinRunId_ = value.runId;
          joinResumed_ = value.resumed;
          issuedCredential_ = value.issuedCredential;
          if (value.accepted) {
            self_ = value.player;
            HandleRoomState(value.state);
          }
        } else if constexpr (std::is_same_v<T, protocol::LeaveRoomAck>) {
          leaveAcked_ = value.accepted;
        } else if constexpr (std::is_same_v<T, protocol::RoomPausedNotice>) {
          roomPaused_ = value;
        } else if constexpr (std::is_same_v<T, protocol::RoomStateUpdate>) {
          HandleRoomState(value.state);
        } else if constexpr (std::is_same_v<T, protocol::StartBattleMessage>) {
          activeBattle_ = value.setup.battle;
          currentSetup_ = value.setup;
          currentBattleMap_ = value.map;
          sync_.Reset();
          pending_.clear();
          nextSequence_ = 1;
          nextCommandId_ = protocol::CommandId{1};
        } else if constexpr (std::is_same_v<T,
                                            protocol::CommandResultMessage>) {
          if (value.routedTo != self_ || value.result.key.player != self_)
            return;
          const auto found =
              pending_.find(static_cast<std::uint64_t>(value.result.key.id));
          // 主动提交的旧命令可能返回 WrongBattle。忽略迟到的旧结果，防止误配新战斗重置后的编号。
          if (found != pending_.end()
                  ? found->second.observed.battle != value.result.key.battle
                  : activeBattle_ != value.result.key.battle)
            return;
          if (found != pending_.end()) {
            // 只有针对当前待回执命令的回执才调整序号；重发得到的旧回执不改变本地序号。
            if (value.result.nextExpectedSequence != 0) {
              const bool resync =
                  value.result.error == protocol::CommandError::SequenceGap ||
                  value.result.error == protocol::CommandError::StaleSequence;
              if (resync || value.result.nextExpectedSequence > nextSequence_) {
                nextSequence_ = value.result.nextExpectedSequence;
              }
            } else {
              bool hasLaterPending = false;
              for (const auto& entry : pending_) {
                if (entry.first != found->first &&
                    entry.second.clientSequence >
                        found->second.clientSequence) {
                  hasLaterPending = true;
                  break;
                }
              }
              if (!hasLaterPending) {
                nextSequence_ = found->second.clientSequence;
              }
            }
            pending_.erase(found);
          }
          protocol::BattleUpdate update;
          update.results.push_back(value.result);
          updates_.push_back(update);
        } else if constexpr (std::is_same_v<T, protocol::BattleFrameMessage>) {
          if (!joinAccepted_ ||
              value.frame.snapshot.stamp.battle != activeBattle_ ||
              (value.frame.snapshot.privatePiles &&
               value.frame.snapshot.privatePiles->owner != self_))
            return;
          const SyncOutcome outcome = sync_.ApplyFrame(value.frame);
          if (outcome.gapDetected && !sync_.SnapshotRequestOutstanding() &&
              sync_.CurrentBattle().has_value()) {
            protocol::SnapshotRequestMessage request;
            request.battle = *sync_.CurrentBattle();
            connection_.Send(protocol::Message{request});
            sync_.MarkSnapshotRequested();
          }
          if (outcome.accepted && sync_.LatestSnapshot().has_value()) {
            protocol::BattleUpdate update;
            protocol::BattleFrame applied;
            applied.snapshot = *sync_.LatestSnapshot();
            applied.events = outcome.orderedEvents;
            update.frame = applied;
            updates_.push_back(update);
          }
        } else if constexpr (std::is_same_v<
                                 T, protocol::SnapshotResponseMessage>) {
          if (!joinAccepted_ || value.snapshot.stamp.battle != activeBattle_ ||
              (value.snapshot.privatePiles &&
               value.snapshot.privatePiles->owner != self_))
            return;
          const SyncOutcome outcome = sync_.ApplySnapshot(value.snapshot);
          if (!outcome.accepted && sync_.NeedsResync() &&
              !sync_.SnapshotRequestOutstanding() &&
              sync_.CurrentBattle().has_value()) {
            protocol::SnapshotRequestMessage request;
            request.battle = *sync_.CurrentBattle();
            connection_.Send(protocol::Message{request});
            sync_.MarkSnapshotRequested();
          }
          if (outcome.accepted && sync_.LatestSnapshot().has_value()) {
            protocol::BattleUpdate update;
            protocol::BattleFrame refreshed;
            refreshed.snapshot = *sync_.LatestSnapshot();
            update.frame = refreshed;
            updates_.push_back(update);
          }
        } else if constexpr (std::is_same_v<T,
                                            protocol::BattleStoppedMessage>) {
          if (!activeBattle_.has_value() || value.battle != *activeBattle_) {
            return;
          }
          protocol::BattleUpdate update;
          update.stopped = value.reason;
          updates_.push_back(update);
          activeBattle_.reset();
          currentSetup_.reset();
          currentBattleMap_.reset();
          pending_.clear();
          sync_.Reset();
        } else if constexpr (std::is_same_v<T,
                                            protocol::AdventureStateMessage>) {
          adventureRevision_ = value.revision;
          adventureState_ = value.payload;
          adventureStateReady_ = true;
          adventureStateFresh_ = true;
        } else if constexpr (std::is_same_v<T, protocol::PingMessage>) {
          protocol::PongMessage pong;
          pong.nonce = value.nonce;
          connection_.Send(protocol::Message{pong});
        } else if constexpr (std::is_same_v<T,
                                            protocol::ProtocolErrorMessage>) {
          lastError_ = "protocol error " + std::to_string(value.code) + ": " +
                       value.detail;
        }
      },
      message);
}

/***************************************************************************
  函数名称：ClientSession::HandleRoomState
  功    能：处理房间状态。
  输入参数：state：房间状态的当前状态。
  返 回 值：无。
  说    明：重置相应的临时状态。
 ***************************************************************************/
void ClientSession::HandleRoomState(const protocol::RoomState& state) {
  room_ = state;
  // 战斗结束后返回大厅，保留配置和地图供结算界面使用。
  if (state.phase == protocol::RoomPhase::Closed) {
    currentBattleMap_.reset();
  }
}

/***************************************************************************
  函数名称：ClientSession::LatestSnapshot
  功    能：读取访客最近同步的战斗快照。
  输入参数：无。
  返 回 值：快照副本，尚未同步时为空。
  说    明：读取不消费待播放的更新。
 ***************************************************************************/
std::optional<protocol::BattleSnapshot> ClientSession::LatestSnapshot() const {
  return sync_.LatestSnapshot();
}

/***************************************************************************
  函数名称：ClientSession::PollUpdates
  功    能：取出访客待处理的更新。
  输入参数：无。
  返 回 值：按照接收顺序排列的更新。
  说    明：取出后清空队列。
 ***************************************************************************/
std::vector<protocol::BattleUpdate> ClientSession::PollUpdates() {
  std::vector<protocol::BattleUpdate> result;
  result.swap(updates_);
  return result;
}

/***************************************************************************
  函数名称：ClientSession::HasPendingUpdates
  功    能：检查是否存在待处理更新。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：以 !updates_.empty() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool ClientSession::HasPendingUpdates() const { return !updates_.empty(); }

/***************************************************************************
  函数名称：ClientSession::CurrentRoom
  功    能：计算可选房间状态中的读取房间。
  输入参数：无。
  返 回 值：房间状态，通过 optional 表示结果是否存在的引用。
  说    明：直接访问成员 room_。
 ***************************************************************************/
const std::optional<protocol::RoomState>& ClientSession::CurrentRoom() const {
  return room_;
}

/***************************************************************************
  函数名称：ClientSession::Connected
  功    能：已连接。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 connection_.IsOpen() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool ClientSession::Connected() const { return connection_.IsOpen(); }

/***************************************************************************
  函数名称：ClientSession::JoinAccepted
  功    能：读取加入已接受。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 joinAccepted_。
 ***************************************************************************/
bool ClientSession::JoinAccepted() const { return joinAccepted_; }

/***************************************************************************
  函数名称：ClientSession::JoinReason
  功    能：读取加入原因。
  输入参数：无。
  返 回 值：加入拒绝原因。
  说    明：直接访问成员 joinReason_。
 ***************************************************************************/
protocol::JoinRejectReason ClientSession::JoinReason() const {
  return joinReason_;
}

/***************************************************************************
  函数名称：ClientSession::IssuedCredential
  功    能：读取已发放凭证。
  输入参数：无。
  返 回 值：已发放凭证对应的文本的引用。
  说    明：直接访问成员 issuedCredential_。
 ***************************************************************************/
const std::string& ClientSession::IssuedCredential() const {
  return issuedCredential_;
}

/***************************************************************************
  函数名称：ClientSession::JoinRunId
  功    能：读取加入执行编号。
  输入参数：无。
  返 回 值：冒险编号。
  说    明：直接访问成员 joinRunId_。
 ***************************************************************************/
protocol::RunId ClientSession::JoinRunId() const { return joinRunId_; }

/***************************************************************************
  函数名称：ClientSession::JoinResumed
  功    能：读取加入已恢复。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 joinResumed_。
 ***************************************************************************/
bool ClientSession::JoinResumed() const { return joinResumed_; }

/***************************************************************************
  函数名称：ClientSession::LeaveAcked
  功    能：读取离开已确认。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 leaveAcked_。
 ***************************************************************************/
bool ClientSession::LeaveAcked() const { return leaveAcked_; }

/***************************************************************************
  函数名称：ClientSession::RoomPaused
  功    能：房间已暂停。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 roomPaused_.has_value() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool ClientSession::RoomPaused() const { return roomPaused_.has_value(); }

/***************************************************************************
  函数名称：ClientSession::TakeRoomPaused
  功    能：取出房间已暂停。
  输入参数：notice：待处理的通知。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool ClientSession::TakeRoomPaused(protocol::RoomPausedNotice& notice) {
  if (!roomPaused_.has_value()) {
    return false;
  }
  notice = *roomPaused_;
  roomPaused_.reset();
  return true;
}

/***************************************************************************
  函数名称：ClientSession::Self
  功    能：查询已分配给访客的玩家身份。
  输入参数：无。
  返 回 值：当前席位标识。
  说    明：由房主的加入响应确定。
 ***************************************************************************/
protocol::PlayerId ClientSession::Self() const { return self_; }

/***************************************************************************
  函数名称：ClientSession::ActiveBattle
  功    能：读取活跃战斗。
  输入参数：无。
  返 回 值：战斗场次，通过 optional 表示结果是否存在。
  说    明：直接访问成员 activeBattle_。
 ***************************************************************************/
std::optional<protocol::BattleId> ClientSession::ActiveBattle() const {
  return activeBattle_;
}

/***************************************************************************
  函数名称：ClientSession::CurrentSetup
  功    能：读取当前入场配置。
  输入参数：无。
  返 回 值：入场配置，通过 optional 表示结果是否存在的引用。
  说    明：直接访问成员 currentSetup_。
 ***************************************************************************/
const std::optional<protocol::BattleSetup>& ClientSession::CurrentSetup()
    const {
  return currentSetup_;
}

/***************************************************************************
  函数名称：ClientSession::CurrentBattleMap
  功    能：读取当前战斗地图。
  输入参数：无。
  返 回 值：战斗地图视图，通过 optional 表示结果是否存在的引用。
  说    明：直接访问成员 currentBattleMap_。
 ***************************************************************************/
const std::optional<protocol::BattleMapView>& ClientSession::CurrentBattleMap()
    const {
  return currentBattleMap_;
}

/***************************************************************************
  函数名称：ClientSession::Sync
  功    能：访问客户端的战斗同步状态。
  输入参数：无。
  返 回 值：战斗同步跟踪器的引用。
  说    明：直接访问成员 sync_。
 ***************************************************************************/
const BattleSyncTracker& ClientSession::Sync() const { return sync_; }

/***************************************************************************
  函数名称：ClientSession::NextClientSequence
  功    能：读取下一项序号。
  输入参数：无。
  返 回 值：客户端序号。
  说    明：直接访问成员 nextSequence_。
 ***************************************************************************/
protocol::ClientSequence ClientSession::NextClientSequence() const {
  return nextSequence_;
}

/***************************************************************************
  函数名称：ClientSession::LastError
  功    能：读取上一次错误。
  输入参数：无。
  返 回 值：上一次错误对应的文本的引用。
  说    明：直接访问成员 lastError_。
 ***************************************************************************/
const std::string& ClientSession::LastError() const { return lastError_; }

}  // namespace cts::network
