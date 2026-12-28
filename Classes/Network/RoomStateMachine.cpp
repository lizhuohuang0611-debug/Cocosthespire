/***************************************************************************
  文件名称：RoomStateMachine.cpp
  功    能：实现管理席位加入、准备、开战和离开时的房间状态。
  调用关系：HostSession、RoomStateMachineTests 引用本文件的实现，
            主要使用 ReconnectCredential 中的声明。
  说    明：对应 RoomStateMachine.h 的接口，
            文件内辅助逻辑服务于管理席位加入、准备、开战和离开时的房间状态。
 ***************************************************************************/
#include "Network/RoomStateMachine.h"

#include "Network/ReconnectCredential.h"

namespace cts::network {

/***************************************************************************
  函数名称：RoomStateMachine::RoomStateMachine
  功    能：初始化 RoomStateMachine 对象，接收房间、房主名称、房主玩家。
  输入参数：room：房间标识；hostName：房主显示名称；hostPlayer：房主玩家；
            guestPlayer：访客玩家。
  返 回 值：无。
  说    明：由 RoomStateMachine 提供，使用当前实例的状态。
 ***************************************************************************/
RoomStateMachine::RoomStateMachine(protocol::RoomId room,
                                   const std::string& hostName,
                                   protocol::PlayerId hostPlayer,
                                   protocol::PlayerId guestPlayer)
    : room_(room),
      hostPlayer_(hostPlayer),
      guestPlayer_(guestPlayer),
      phase_(protocol::RoomPhase::Lobby),
      hostName_(hostName),
      guestName_(),
      hostReady_(false),
      guestPresent_(false),
      guestConnected_(false),
      guestReady_(false),
      guestCredential_(),
      battle_(std::nullopt),
      revision_(1) {}

/***************************************************************************
  函数名称：RoomStateMachine::JoinGuest
  功    能：取得加入访客。
  输入参数：displayName：玩家显示名称；credential：用于核对原席位的重连凭证；
            issuedCredential：已发放凭证。
  返 回 值：加入胜负。
  说    明：处理过程中调用 CredentialsEqual。
 ***************************************************************************/
JoinOutcome RoomStateMachine::JoinGuest(const std::string& displayName,
                                        const std::string& credential,
                                        const std::string& issuedCredential) {
  JoinOutcome outcome;
  if (phase_ != protocol::RoomPhase::Lobby) {
    outcome.reason = protocol::JoinRejectReason::RoomInProgress;
    return outcome;
  }
  if (guestPresent_) {
    if (!credential.empty() && guestConnected_ &&
        CredentialsEqual(credential, guestCredential_)) {
      outcome.reason = protocol::JoinRejectReason::SeatOccupied;
      return outcome;
    }
    if (!guestConnected_ && !credential.empty() &&
        CredentialsEqual(credential, guestCredential_)) {
      guestConnected_ = true;
      guestReady_ = false;
      ++revision_;
      outcome.accepted = true;
      outcome.resumed = true;
      return outcome;
    }
    if (guestConnected_) {
      outcome.reason = protocol::JoinRejectReason::RoomFull;
      return outcome;
    }
    outcome.reason = credential.empty()
                         ? protocol::JoinRejectReason::SeatOccupied
                         : protocol::JoinRejectReason::InvalidCredential;
    return outcome;
  }
  if (!credential.empty()) {
    outcome.reason = protocol::JoinRejectReason::RoomExpired;
    return outcome;
  }
  if (displayName.empty()) {
    outcome.reason = protocol::JoinRejectReason::InvalidName;
    return outcome;
  }
  guestName_ = displayName;
  guestPresent_ = true;
  guestConnected_ = true;
  guestReady_ = false;
  guestCredential_ = issuedCredential;
  ++revision_;
  outcome.accepted = true;
  return outcome;
}

/***************************************************************************
  函数名称：RoomStateMachine::ReserveGuest
  功    能：预留访客。
  输入参数：无。
  返 回 值：无。
  说    明：在不满足处理条件时提前返回。
 ***************************************************************************/
void RoomStateMachine::ReserveGuest() {
  if (!guestPresent_ || !guestConnected_) {
    return;
  }
  guestConnected_ = false;
  guestReady_ = false;
  ++revision_;
}

/***************************************************************************
  函数名称：RoomStateMachine::RestoreGuest
  功    能：恢复访客。
  输入参数：displayName：玩家显示名称；credential：用于核对原席位的重连凭证。
  返 回 值：无。
  说    明：处理过程中调用 IsValidReconnectCredential。
 ***************************************************************************/
void RoomStateMachine::RestoreGuest(const std::string& displayName,
                                    const std::string& credential) {
  if (displayName.empty() || !IsValidReconnectCredential(credential)) {
    return;
  }
  if (guestPresent_) {
    return;
  }
  guestName_ = displayName;
  guestPresent_ = true;
  guestConnected_ = false;
  guestReady_ = false;
  guestCredential_ = credential;
  ++revision_;
}

/***************************************************************************
  函数名称：RoomStateMachine::SetGuestConnected
  功    能：设置访客已连接。
  输入参数：connected：是否已连接。
  返 回 值：无。
  说    明：在不满足处理条件时提前返回。
 ***************************************************************************/
void RoomStateMachine::SetGuestConnected(bool connected) {
  if (!guestPresent_ || guestConnected_ == connected) {
    return;
  }
  guestConnected_ = connected;
  ++revision_;
}

/***************************************************************************
  函数名称：RoomStateMachine::LeaveGuest
  功    能：离开访客。
  输入参数：无。
  返 回 值：无。
  说    明：清空已有记录后再处理后续数据。
 ***************************************************************************/
void RoomStateMachine::LeaveGuest() {
  if (!guestPresent_) {
    return;
  }
  guestPresent_ = false;
  guestConnected_ = false;
  guestReady_ = false;
  guestName_.clear();
  guestCredential_.clear();
  ++revision_;
}

/***************************************************************************
  函数名称：RoomStateMachine::FindPlayer
  功    能：计算数值中的查找玩家。
  输入参数：player：玩家身份。
  返 回 值：查找玩家。
  说    明：由 RoomStateMachine 提供，使用当前实例的状态。
 ***************************************************************************/
int RoomStateMachine::FindPlayer(protocol::PlayerId player) const {
  if (player == hostPlayer_) {
    return 1;
  }
  if (player == guestPlayer_ && guestPresent_) {
    return 2;
  }
  return 0;
}

/***************************************************************************
  函数名称：RoomStateMachine::SetReady
  功    能：设置准备状态。
  输入参数：player：玩家身份；ready：是否准备就绪。
  返 回 值：房间错误。
  说    明：处理过程中调用 FindPlayer。
 ***************************************************************************/
RoomError RoomStateMachine::SetReady(protocol::PlayerId player, bool ready) {
  if (phase_ != protocol::RoomPhase::Lobby) {
    return RoomError::WrongPhase;
  }
  const int seat = FindPlayer(player);
  if (seat == 0) {
    return RoomError::NotInRoom;
  }
  bool& current = (seat == 1) ? hostReady_ : guestReady_;
  if (ready && current) {
    return RoomError::AlreadyReady;
  }
  if (!ready && !current) {
    return RoomError::NotReady;
  }
  current = ready;
  ++revision_;
  return RoomError::None;
}

/***************************************************************************
  函数名称：RoomStateMachine::HasGuest
  功    能：读取访客显示。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：直接访问成员 guestPresent_。
 ***************************************************************************/
bool RoomStateMachine::HasGuest() const { return guestPresent_; }

/***************************************************************************
  函数名称：RoomStateMachine::GuestConnected
  功    能：访客已连接。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 guestPresent_ && guestConnected_ 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool RoomStateMachine::GuestConnected() const {
  return guestPresent_ && guestConnected_;
}

/***************************************************************************
  函数名称：RoomStateMachine::GuestCredential
  功    能：读取访客凭证。
  输入参数：无。
  返 回 值：访客凭证对应的文本的引用。
  说    明：直接访问成员 guestCredential_。
 ***************************************************************************/
const std::string& RoomStateMachine::GuestCredential() const {
  return guestCredential_;
}

/***************************************************************************
  函数名称：RoomStateMachine::GuestDisplayName
  功    能：读取访客名称。
  输入参数：无。
  返 回 值：访客显示名称对应的文本的引用。
  说    明：直接访问成员 guestName_。
 ***************************************************************************/
const std::string& RoomStateMachine::GuestDisplayName() const {
  return guestName_;
}

/***************************************************************************
  函数名称：RoomStateMachine::CanStart
  功    能：判断能否开始。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：由 RoomStateMachine 提供，使用当前实例的状态。
 ***************************************************************************/
bool RoomStateMachine::CanStart() const {
  return phase_ == protocol::RoomPhase::Lobby && guestPresent_ &&
         guestConnected_ && hostReady_ && guestReady_;
}

/***************************************************************************
  函数名称：RoomStateMachine::BeginStart
  功    能：计算房间错误中的开始开始。
  输入参数：无。
  返 回 值：房间错误。
  说    明：由 RoomStateMachine 提供，使用当前实例的状态。
 ***************************************************************************/
RoomError RoomStateMachine::BeginStart() {
  if (phase_ != protocol::RoomPhase::Lobby) {
    return RoomError::WrongPhase;
  }
  if (!guestPresent_ || !guestConnected_) {
    return RoomError::GuestMissing;
  }
  if (!hostReady_ || !guestReady_) {
    return RoomError::NotReady;
  }
  phase_ = protocol::RoomPhase::Starting;
  ++revision_;
  return RoomError::None;
}

/***************************************************************************
  函数名称：RoomStateMachine::MarkBattleStarted
  功    能：标记战斗开始。
  输入参数：battle：战斗场次。
  返 回 值：房间错误。
  说    明：由 RoomStateMachine 提供，使用当前实例的状态。
 ***************************************************************************/
RoomError RoomStateMachine::MarkBattleStarted(protocol::BattleId battle) {
  if (phase_ != protocol::RoomPhase::Starting) {
    return RoomError::WrongPhase;
  }
  phase_ = protocol::RoomPhase::InBattle;
  battle_ = battle;
  ++revision_;
  return RoomError::None;
}

/***************************************************************************
  函数名称：RoomStateMachine::AbortBattle
  功    能：计算房间错误中的中止战斗。
  输入参数：keepGuest：是否保留访客。
  返 回 值：房间错误。
  说    明：清空已有记录后再处理后续数据。
 ***************************************************************************/
RoomError RoomStateMachine::AbortBattle(bool keepGuest) {
  if (phase_ != protocol::RoomPhase::InBattle &&
      phase_ != protocol::RoomPhase::Starting) {
    return RoomError::WrongPhase;
  }
  phase_ = protocol::RoomPhase::Lobby;
  battle_.reset();
  hostReady_ = false;
  guestReady_ = false;
  if (!keepGuest) {
    guestPresent_ = false;
    guestConnected_ = false;
    guestName_.clear();
    guestCredential_.clear();
  }
  ++revision_;
  return RoomError::None;
}

/***************************************************************************
  函数名称：RoomStateMachine::FinishBattle
  功    能：计算房间错误中的结束战斗。
  输入参数：无。
  返 回 值：房间错误。
  说    明：重置相应的临时状态。
 ***************************************************************************/
RoomError RoomStateMachine::FinishBattle() {
  if (phase_ != protocol::RoomPhase::InBattle) {
    return RoomError::WrongPhase;
  }
  phase_ = protocol::RoomPhase::Lobby;
  battle_.reset();
  hostReady_ = false;
  guestReady_ = false;
  ++revision_;
  return RoomError::None;
}

/***************************************************************************
  函数名称：RoomStateMachine::Phase
  功    能：读取当前房间阶段。
  输入参数：无。
  返 回 值：房间阶段。
  说    明：直接访问成员 phase_。
 ***************************************************************************/
protocol::RoomPhase RoomStateMachine::Phase() const { return phase_; }

/***************************************************************************
  函数名称：RoomStateMachine::Room
  功    能：读取当前房间信息。
  输入参数：无。
  返 回 值：房间编号。
  说    明：直接访问成员 room_。
 ***************************************************************************/
protocol::RoomId RoomStateMachine::Room() const { return room_; }

/***************************************************************************
  函数名称：RoomStateMachine::Revision
  功    能：读取修订号。
  输入参数：无。
  返 回 值：修订号。
  说    明：直接访问成员 revision_。
 ***************************************************************************/
std::uint64_t RoomStateMachine::Revision() const { return revision_; }

/***************************************************************************
  函数名称：RoomStateMachine::Snapshot
  功    能：读取房间状态。
  输入参数：无。
  返 回 值：房间状态。
  说    明：由 RoomStateMachine 提供，使用当前实例的状态。
 ***************************************************************************/
protocol::RoomState RoomStateMachine::Snapshot() const {
  protocol::RoomState state;
  state.room = room_;
  state.phase = phase_;
  state.battle = battle_;
  protocol::RoomPlayer host;
  host.player = hostPlayer_;
  host.displayName = hostName_;
  host.ready = hostReady_;
  host.isHost = true;
  state.players.push_back(host);
  if (guestPresent_) {
    protocol::RoomPlayer guest;
    guest.player = guestPlayer_;
    guest.displayName = guestName_;
    guest.ready = guestReady_;
    guest.isHost = false;
    guest.connected = guestConnected_;
    state.players.push_back(guest);
  }
  return state;
}

}  // namespace cts::network
