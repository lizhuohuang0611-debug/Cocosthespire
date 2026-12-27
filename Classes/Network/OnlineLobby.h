/***************************************************************************
  文件名称：OnlineLobby.h
  功    能：联机大厅控制器：房主建房与 UDP 房间发布、客机发现与加入、所有玩家准备状态。
  调用关系：C 的联机场景持有一个 OnlineLobby；每帧调用 Poll 并读取快照刷新界面。
  说    明：只做真实 TCP/UDP 网络与状态管理，不创建 Cocos 节点。房主未注入
            IBattleCore 时使用拒绝开战的占位核心，大厅仍可完成加入与准备。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_LOBBY_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_LOBBY_H_

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Network/BattleCore.h"
#include "Network/HostSession.h"
#include "Network/OnlineAdventure.h"
#include "Network/OnlineBattleClient.h"
#include "Network/RoomDiscovery.h"
#include "Protocol/WireTypes.h"

namespace cts::content
{
class AdventureRun;
class ReplayCapture;
}

namespace cts::network
{

class AdventureRunHost;
class AdventureRunBattleCore;
struct OnlineGuestSave;
struct HostSetupState;

// 大厅键盘与触摸输入共用同一套直连地址校验。
bool ParseDirectInput(const std::string& input, std::string& address, std::uint16_t& port,
                      protocol::RoomId& room);

class OnlineLobby
{
public:
    OnlineLobby();
    ~OnlineLobby();
    OnlineLobby(const OnlineLobby&) = delete;
    OnlineLobby& operator=(const OnlineLobby&) = delete;

    // ---------- 房主 ----------
    bool StartHost(const std::string& roomName, const std::string& hostName,
                   std::unique_ptr<IBattleCore> core = nullptr,
                   protocol::RoomId room = 0,
                   const RoomDiscoveryConfig& config = {});
    // Optional application hook for subsequently created host runs; never used by guests.
    void SetReplayRecorderFactory(std::function<std::unique_ptr<cts::content::ReplayCapture>()> factory);
    static std::uint64_t RollAdventureSeed();
    bool StartAdventureHost(const std::string& roomName, const std::string& hostName,
                            std::uint64_t seed,
                            protocol::RoomId room = 0,
                            const RoomDiscoveryConfig& config = {});
    std::optional<std::uint64_t> HostAdventureSeed() const;
    bool RerollAdventureSeed();
    bool ReadyHost(bool ready);
    void PollHost();
    void StopHost();
    bool Hosting() const;
    protocol::RoomId HostRoomId() const;
    std::uint16_t HostTcpPort() const;
    std::uint16_t HostDiscoveryPort() const;
    protocol::RoomState HostRoomState() const;
    HostSession* Host() const;
    HostBattleClient* HostClient() const;
    AdventureRunHost* HostAdventureHost() const;
    cts::content::AdventureRun* HostRun() const;
    bool BothReady() const;
    bool StartAdventure();
    bool StartAdventureBattle();
    bool HostAdventureStarted() const;
    bool HostBattleStarted() const;
    std::optional<protocol::BattleId> HostActiveBattle() const;
    OnlineAdventureView AdventureView();
    // Keep the local display cursor with the room, not with an individual map scene.
    std::size_t PresentedCardNoticeCount() const;
    void MarkCardNoticePresented(std::size_t index);
    bool SubmitAdventureAction(OnlineAdventureAction action);
    // Compatibility for callers that used to settle after their battle animation.
    bool FinishAdventureBattle();
    bool RestartAdventureBattle();
    bool DebugWinAdventureBattle();

    // ---------- 客机 ----------
    bool StartDiscovery(const std::string& displayName,
                        const RoomDiscoveryConfig& config = {});
    void PollGuest();
    bool RefreshRooms();
    std::vector<DiscoveredRoom> Rooms() const;
    bool JoinRoom(const DiscoveredRoom& room);
    bool JoinDirect(const std::string& address, std::uint16_t port,
                    protocol::RoomId room);
    bool ReadyGuest(bool ready);
    void LeaveGuest();
    void StopDiscovery();
    bool Discovering() const;
    bool GuestJoined() const;
    bool GuestConnected() const;
    protocol::JoinRejectReason GuestRejectReason() const;
    std::optional<protocol::RoomState> GuestRoomState() const;
    GuestBattleClient* GuestClient() const;
    bool GuestBattleStarted() const;
    bool GuestAdventureStarted() const;
    bool GuestDisconnected() const;
    bool ReconnectGuest();

    // ---------- 多人存档与断线重连 ----------
    // 指定多人存档目录；为空时使用默认目录（见 OnlineSessionSave）。
    void SetMultiplayerSaveDirectory(const std::string& directory);
    const std::string& SaveDirectory() const;
    // 房主保存并退出：写入房主存档，通知访客房间暂停后关闭房间。
    bool SaveHostAndQuit();
    // 房主重启后按存档恢复原房间，等待原访客凭证重连。
    bool RestoreHostFromSave(const RoomDiscoveryConfig& config = {});
    bool HasHostSave() const;
    // 访客保存并退出：写入访客存档并通知房主保留席位。
    bool SaveGuestAndQuit();
    bool ResumeGuestFromSave();
    bool ForgetGuestSave();
    bool HasGuestSave() const;
    bool GuestRoomPaused() const;

    // ---------- 公共 ----------
    // Receives one settled run per ID. Only the host copy can carry local replay keys.
    void SetTerminalHistorySink(std::function<void(const cts::content::RunStatistics&)> sink);
    void Poll();
    void CloseAll();
    const std::string& LastError() const;

private:
    static bool ParseJoinRejected(protocol::JoinRejectReason reason, std::string& message);
    bool StartHostInternal(const std::string& roomName, const std::string& hostName,
                           std::unique_ptr<IBattleCore> core, protocol::RoomId room,
                           const RoomDiscoveryConfig& config, std::uint16_t listenPort,
                           protocol::RunId runId);
    void RollbackHostRoomToEntry();
    bool ReadMatchingGuestSave(protocol::RoomId room, protocol::RunId runIdHint,
                               OnlineGuestSave& out) const;
    bool PersistGuestSave();
    void ResetGuestSession(bool notifyHost, bool forgetSave);
    void ProcessHostAdventure();
    bool TrySettleHostBattle();
    void RefreshHostBattleStatistics();
    void BroadcastHostAdventureState();
    void PublishTerminalHistory(const OnlineAdventureView& view);
    bool StartPendingHostBattle();
    bool ApplySetupAction(int seat, const OnlineAdventureAction& action);
    void TouchSetup();
    bool TryFinishSetup();
    OnlineAdventureView BuildSetupView();
    std::uint64_t CurrentAdventureRevision() const;
    int ActiveSeatIndex(protocol::PlayerId player) const;
    void RefreshActiveSeats();
    void ResetGuestRequestTracking();

    std::string hostName_;
    std::string hostRoomName_;
    protocol::RoomId hostRoomId_ = 0;
    std::function<std::unique_ptr<cts::content::ReplayCapture>()> replayRecorderFactory_;
    std::unique_ptr<cts::content::AdventureRun> hostRun_;
    std::unique_ptr<AdventureRunHost> hostAdventure_;
    std::unique_ptr<HostBattleClient> hostClient_;
    std::unique_ptr<HostSession> host_;
    std::unique_ptr<RoomDiscoveryHost> discoveryHost_;
    std::uint64_t runSeed_ = 0;
    std::optional<protocol::BattleId> lastSettledHostBattle_;
    std::unique_ptr<OnlineAdventureFlow> flow_;
    bool adventureStarted_ = false;
    std::uint64_t lastBroadcastRevision_ = 0;
    bool hasBroadcastRevision_ = false;
    std::vector<std::pair<protocol::PlayerId, std::vector<std::uint8_t>>> pendingGuestActions_;
    std::vector<protocol::PlayerId> activeSeats_;
    std::array<std::uint64_t, 4> lastSetupRequest_{};
    std::array<std::uint64_t, 4> lastFlowRequest_{};
    std::unique_ptr<HostSetupState> setup_;
    bool setupPhase_ = false;
    std::uint64_t setupRevision_ = 0;
    AdventureRunBattleCore* adventureCore_ = nullptr;
    bool lastGuestJoined_ = false;
    bool routeDrawPending_ = false;
    std::chrono::steady_clock::time_point routeDrawDeadline_;
    std::string saveDirectory_;

    std::string guestDisplayName_;
    std::unique_ptr<RoomDiscoveryClient> discoveryClient_;
    std::unique_ptr<GuestBattleClient> guest_;
    bool guestJoinedSeen_ = false;
    std::chrono::steady_clock::time_point joinDeadline_;
    OnlineAdventureView guestView_;
    bool guestViewValid_ = false;
    std::uint64_t nextAdventureRequest_ = 1;
    std::string lastGuestAddress_;
    std::uint16_t lastGuestPort_ = 0;
    protocol::RoomId lastGuestRoom_ = 0;
    bool guestReadyOnJoin_ = false;
    bool guestDisconnected_ = false;
    bool guestRoomPaused_ = false;
    std::string guestCredential_;
    protocol::RunId guestRunId_{};
    std::string guestSaveRoomName_;
    std::string guestSaveHostName_;
    protocol::RunId pendingJoinRunId_{};
    std::string pendingJoinRoomName_;
    std::string pendingJoinHostName_;

    std::size_t presentedHostCardNotices_ = 0;
    std::size_t presentedGuestCardNotices_ = 0;
    std::function<void(const cts::content::RunStatistics&)> terminalHistorySink_;
    std::set<std::string> publishedTerminalRuns_;
    std::string lastError_;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_LOBBY_H_
