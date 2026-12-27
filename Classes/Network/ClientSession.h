/***************************************************************************
  文件名称：ClientSession.h
  功    能：访客端会话：加入房间、响应房间状态、提交命令并维护本席位序号、
            重发相同请求、接收回执并按 BattleVersion/EventSequence 同步状态。
  调用关系：由访客端应用或测试驱动 Poll；网络之上为 FramedConnection。
  说    明：提交命令时自动分配 CommandId 和从 1 开始的 ClientSequence；
            同一命令重发时原样重发保存的 CommandEnvelope，不分配新序号。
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

namespace cts::network
{

class ClientSession
{
public:
    ClientSession(FramedConnection connection, protocol::RoomId roomId, std::string displayName);

    // 重连时携带的凭证；为空表示新加入。
    void SetCredential(const std::string& credential);

    // 发送加入房间请求。
    void Start();
    // 通知房主离席；SavedAndQuit 保留席位，Left 释放席位。
    bool SendLeaveRoom(protocol::LeaveRoomReason reason);

    // 发送房间准备状态请求（房间准备由网络层维护，与战斗内 Ready 命令无关）。
    bool SendReady(bool ready);

    // 驱动一次非阻塞网络读取并处理收到的消息。
    ConnectionPollStatus Poll();

    protocol::CommandId Submit(const protocol::BattleViewStamp& observed,
                               const protocol::BattleCommand& command);

    bool SendAdventureAction(std::uint64_t request,
                             const std::vector<std::uint8_t>& payload);
    bool TakeAdventureState(std::uint64_t& revision, std::vector<std::uint8_t>& payload);

    // 原样重发尚未收到回执的命令；命令不存在或已收到回执时返回 false。
    bool Resend(protocol::CommandId id);

    std::optional<protocol::BattleSnapshot> LatestSnapshot() const;
    std::vector<protocol::BattleUpdate> PollUpdates();
    bool HasPendingUpdates() const;

    const std::optional<protocol::RoomState>& CurrentRoom() const;
    bool Connected() const;
    bool JoinAccepted() const;
    protocol::JoinRejectReason JoinReason() const;
    const std::string& IssuedCredential() const;
    protocol::RunId JoinRunId() const;
    bool JoinResumed() const;
    bool LeaveAcked() const;
    bool RoomPaused() const;
    // 读取并清除“房主保存并退出导致房间暂停”的通知。
    bool TakeRoomPaused(protocol::RoomPausedNotice& notice);
    protocol::PlayerId Self() const;
    std::optional<protocol::BattleId> ActiveBattle() const;
    const std::optional<protocol::BattleSetup>& CurrentSetup() const;
    // Read-only map supplied with CurrentSetup() for that battle, never inferred from snapshots.
    const std::optional<protocol::BattleMapView>& CurrentBattleMap() const;
    const BattleSyncTracker& Sync() const;
    protocol::ClientSequence NextClientSequence() const;
    const std::string& LastError() const;

private:
    void HandleMessage(const protocol::Message& message);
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

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_CLIENT_SESSION_H_
