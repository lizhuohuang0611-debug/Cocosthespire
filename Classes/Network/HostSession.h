/***************************************************************************
  文件名称：HostSession.h
  功    能：房主端会话：监听并接受访客连接、绑定席位、维护房间准备状态、
            将本地/远程命令交给权威核心，把回执路由到发起席位并广播状态帧。
  调用关系：应用层在房主执行循环中调用 Poll 与 PollLocalUpdates；
            战斗规则和序号/去重语义由注入的 IBattleCore 负责。
  说    明：支持房主 + 最多 3 名访客（2～4 人）。连接在加入时按重连凭证或
            首个空席位绑定；访客断线且战斗进行中时中止旧战斗，按房间入口存档
            生成新 BattleId，等待访客重新加入并准备后以新战斗重开。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_HOST_SESSION_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_HOST_SESSION_H_

#include <cstdint>
#include <array>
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

namespace cts::network
{

class HostSession
{
public:
    HostSession(TcpSocket listener, protocol::RoomId room, std::string hostName,
                std::unique_ptr<IBattleCore> core, protocol::RunId runId = protocol::RunId{1});
    ~HostSession();
    HostSession(const HostSession&) = delete;
    HostSession& operator=(const HostSession&) = delete;

    protocol::RoomId Room() const;
    protocol::RunId RunId() const;
    std::uint16_t Port() const;
    // 存在离线的保留席位且房间尚未结束时，允许原访客凭证重连或发现列表展示为可恢复。
    bool Resumable() const;
    const std::string& GuestCredential() const;
    const std::string& PlayerCredential(protocol::PlayerId player) const;
    // 读档恢复时写入离线保留席位。
    void RestoreGuestSeat(const std::string& displayName, const std::string& credential);
    void RestorePlayerSeat(protocol::PlayerId player, const std::string& displayName,
                           const std::string& credential);
    // 开始冒险后锁定新席位加入，已保留席位的凭证重连仍允许。
    void LockJoins();
    bool JoinsLocked() const;
    // 读档恢复的战斗：在访客重连并准备后以新的 BattleId 重开。
    bool ArmPendingRestoredBattle(const protocol::RoomCheckpoint& checkpoint,
                                  RestoreBattleFactory restoreFactory,
                                  protocol::BattleId fresh);
    // 房主保存退出前通知访客并关闭连接。
    void PauseAndCloseGuests(protocol::RoomPauseReason reason);
    bool TakeGuestSavedQuit();
    bool TakeGuestLeft();
    bool TakeGuestSavedQuit(protocol::PlayerId player);
    bool TakeGuestLeft(protocol::PlayerId player);
    void MarkCompleted();
    bool Completed() const;

    void SetAdventureHandler(
        std::function<void(protocol::PlayerId, const std::vector<std::uint8_t>&)> handler);
    bool SendAdventureState(std::uint64_t revision, const std::vector<std::uint8_t>& payload);

    bool SetLocalReady(bool ready);

    protocol::CommandId SubmitLocal(const protocol::BattleViewStamp& observed,
                                    const protocol::BattleCommand& command);
    bool ResendLocal(protocol::CommandId id);

    // 开始战斗：要求当前所有在场玩家均已准备；保存房间入口存档以便访客断线后读档重开。
    bool StartBattleLocal(const protocol::BattleSetup& setup,
                          const protocol::RoomCheckpoint& checkpoint,
                          RestoreBattleFactory restoreFactory);
    // 冒险房间战斗由房主状态机推进，准备状态由大厅自动补齐。
    bool StartAdventureBattleLocal(const protocol::BattleSetup& setup,
                                   const protocol::RoomCheckpoint& checkpoint,
                                   RestoreBattleFactory restoreFactory);
    bool RestartBattleLocal(const protocol::BattleSetup& setup,
                            const protocol::RoomCheckpoint& checkpoint,
                            RestoreBattleFactory restoreFactory);
    void InjectLocalUpdate(const protocol::BattleUpdate& update);

    // 驱动一次非阻塞网络收发。
    void Poll();

    std::vector<protocol::BattleUpdate> PollLocalUpdates();
    protocol::RoomState CurrentRoom() const;
    bool GuestConnected() const;
    bool GuestJoined() const;
    bool GuestJoined(protocol::PlayerId player) const;
    bool AllGuestsJoined() const;
    std::size_t GuestConnectionCount() const;
    bool BattleRunning() const;
    std::optional<protocol::BattleId> ActiveBattle() const;
    // The effective StartBattle setup, retained for presentation of the terminal frame.
    const std::optional<protocol::BattleSetup>& CurrentSetup() const;
    std::optional<protocol::BattleId> PendingRestoredBattle() const;
    const std::string& LastError() const;
    void Close();

private:
    struct GuestLink
    {
        std::optional<FramedConnection> connection;
        protocol::PlayerId player{};
        bool joined = false;
    };

    GuestLink* FindLink(protocol::PlayerId player);
    const GuestLink* FindLink(protocol::PlayerId player) const;
    void HandleGuestMessage(std::size_t slot, const protocol::Message& message);
    void HandleGuestDisconnected(std::size_t slot);
    void LostPlayer(protocol::PlayerId player, bool savedQuit);
    void SendToPlayer(protocol::PlayerId player, const protocol::Message& message);
    void BroadcastToGuests(const protocol::Message& message);
    bool IsGuestSeat(protocol::PlayerId player) const;
    void ClearLink(std::size_t slot);
    void BroadcastRoomState();
    void Dispatch(const protocol::BattleUpdate& update);
    bool LaunchBattle(const protocol::BattleSetup& setup);
    void TryLaunchPendingRestoredBattle();

    TcpSocket listener_;
    std::unique_ptr<IBattleCore> core_;
    RoomStateMachine room_;
    protocol::RoomId roomId_;
    protocol::RunId runId_;
    bool completed_ = false;
    bool joinsLocked_ = false;
    std::array<bool, 5> guestSavedQuit_{};
    std::array<bool, 5> guestLeft_{};
    std::array<GuestLink, 3> guests_;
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
    std::function<void(protocol::PlayerId, const std::vector<std::uint8_t>&)> adventureHandler_;
    std::string lastError_;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_HOST_SESSION_H_
