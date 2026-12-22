#include "Network/OnlineLobby.h"

#include <chrono>
#include <exception>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Content/AdventureRun.h"
#include "Content/Characters.h"
#include "Content/Maps/StageMap.h"
#include "Network/AdventureRunHost.h"
#include "Network/TcpSocket.h"

namespace cts::network
{

namespace
{

class LobbyOnlyCore final : public IBattleCore
{
public:
    protocol::BattleStartResult Start(const protocol::BattleSetup&) override
    {
        protocol::BattleStartResult result;
        result.error = protocol::SetupError::InvalidContent;
        return result;
    }

    protocol::BattleUpdate Submit(protocol::PlayerId, const protocol::CommandEnvelope&) override
    {
        return protocol::BattleUpdate{};
    }

    protocol::BattleSnapshot Snapshot() const override
    {
        return protocol::BattleSnapshot{};
    }

    protocol::BattleUpdate Abort(protocol::BattleId, protocol::BattleStopReason) override
    {
        return protocol::BattleUpdate{};
    }
};

protocol::RoomId GenerateRoomId()
{
    const auto ticks = std::chrono::system_clock::now().time_since_epoch().count();
    const auto value = static_cast<std::uint64_t>(ticks) % 900000000ull;
    return static_cast<protocol::RoomId>(value + 100000000ull);
}

} // namespace

OnlineLobby::OnlineLobby() = default;

OnlineLobby::~OnlineLobby()
{
    CloseAll();
}

bool OnlineLobby::StartHost(const std::string& roomName, const std::string& hostName,
                            std::unique_ptr<IBattleCore> core, protocol::RoomId room,
                            const RoomDiscoveryConfig& config)
{
    if (host_)
    {
        lastError_ = "房主房间已经创建";
        return false;
    }
    std::string listenError;
    TcpSocket listener = TcpSocket::Listen("0.0.0.0", 0, 8, &listenError);
    if (!listener.IsValid())
    {
        lastError_ = "无法监听端口：" + listenError;
        return false;
    }
    if (!core)
    {
        core = std::make_unique<LobbyOnlyCore>();
    }
    const protocol::RoomId actualRoom = room != 0 ? room : GenerateRoomId();
    host_ = std::make_unique<HostSession>(std::move(listener), actualRoom, hostName,
                                          std::move(core));
    discoveryHost_ = std::make_unique<RoomDiscoveryHost>(config);
    if (!discoveryHost_->Start(*host_, roomName))
    {
        lastError_ = "房间发现服务启动失败：" + discoveryHost_->LastError();
        discoveryHost_.reset();
        host_.reset();
        return false;
    }
    hostName_ = hostName;
    hostRoomName_ = roomName;
    hostRoomId_ = actualRoom;
    hostClient_ = std::make_unique<HostBattleClient>(*host_);
    lastError_.clear();
    return true;
}

bool OnlineLobby::StartAdventureHost(const std::string& roomName, const std::string& hostName,
                                     std::uint64_t seed, protocol::RoomId room,
                                     const RoomDiscoveryConfig& config)
{
    if (host_)
    {
        lastError_ = "房主房间已经创建";
        return false;
    }
    std::optional<cts::content::StageMap> stageMap = cts::content::GenerateStageMap(1, seed);
    if (!stageMap.has_value())
    {
        lastError_ = "生成冒险地图失败";
        return false;
    }
    try
    {
        std::vector<cts::content::AdventureSeat> seats{
            {cts::battle::PlayerId{1}, cts::content::kIroncladCharacter},
            {cts::battle::PlayerId{2}, cts::content::kIroncladCharacter}};
        auto run = std::make_unique<cts::content::AdventureRun>(
            seats, std::move(*stageMap), seed, std::set<cts::content::EventId>{},
            cts::content::AdventureBalance{}, cts::content::AdventureMode::Campaign,
            std::nullopt, true);
        auto adventure = std::make_unique<AdventureRunHost>(*run);
        auto core = std::make_unique<AdventureRunBattleCore>(*run);
        if (!StartHost(roomName, hostName, std::move(core), room, config))
        {
            return false;
        }
        hostRun_ = std::move(run);
        hostAdventure_ = std::move(adventure);
        runSeed_ = seed;
        nextBattleId_ = 1;
        flow_ = std::make_unique<OnlineAdventureFlow>(*hostRun_, seed);
        adventureStarted_ = false;
        lastBroadcastRevision_ = 0;
        hasBroadcastRevision_ = false;
        pendingGuestActions_.clear();
        host_->SetAdventureHandler(
            [this](protocol::PlayerId, const std::vector<std::uint8_t>& payload)
            {
                pendingGuestActions_.push_back(payload);
            });
        lastError_.clear();
        return true;
    }
    catch (const std::exception&)
    {
        lastError_ = "冒险初始化失败";
        return false;
    }
}

bool OnlineLobby::ReadyHost(bool ready)
{
    if (!host_)
    {
        lastError_ = "尚未创建房主房间";
        return false;
    }
    if (!host_->SetLocalReady(ready))
    {
        lastError_ = "当前无法修改房主准备状态";
        return false;
    }
    return true;
}

void OnlineLobby::PollHost()
{
    if (!host_)
    {
        return;
    }
    if (hostClient_)
    {
        hostClient_->Poll();
    }
    else
    {
        host_->Poll();
    }
    if (discoveryHost_)
    {
        discoveryHost_->Poll();
    }
    ProcessHostAdventure();
}

void OnlineLobby::ProcessHostAdventure()
{
    if (!host_ || !flow_ || !adventureStarted_)
    {
        return;
    }
    std::vector<std::vector<std::uint8_t>> actions;
    actions.swap(pendingGuestActions_);
    for (const auto& payload : actions)
    {
        OnlineAdventureAction action;
        if (!DecodeOnlineAdventureAction(payload, action))
        {
            continue;
        }
        flow_->Apply(cts::battle::PlayerId{2}, action);
    }
    if (!hasBroadcastRevision_ || flow_->Revision() != lastBroadcastRevision_)
    {
        BroadcastHostAdventureState();
    }
    StartPendingHostBattle();
}

bool OnlineLobby::StartPendingHostBattle()
{
    if (!host_ || !hostAdventure_ || !flow_)
    {
        return false;
    }
    const std::optional<protocol::BattleId> pending = flow_->TakePendingBattle();
    if (!pending.has_value())
    {
        return false;
    }
    const std::uint64_t battleSeed = flow_->BattleSeed(*pending);
    if (!hostAdventure_->StartRoomBattle(*host_, *pending, battleSeed))
    {
        flow_->OnBattleStartFailed();
        BroadcastHostAdventureState();
        lastError_ = "开始冒险战斗失败";
        return false;
    }
    if (hostClient_)
    {
        hostClient_->Poll();
    }
    lastError_.clear();
    return true;
}

void OnlineLobby::BroadcastHostAdventureState()
{
    if (!host_ || !flow_)
    {
        return;
    }
    const OnlineAdventureView view = flow_->View();
    const std::vector<std::uint8_t> payload = EncodeOnlineAdventureView(view);
    host_->SendAdventureState(view.revision, payload);
    lastBroadcastRevision_ = view.revision;
    hasBroadcastRevision_ = true;
}

void OnlineLobby::StopHost()
{
    if (discoveryHost_)
    {
        discoveryHost_->Stop();
        discoveryHost_.reset();
    }
    if (hostClient_)
    {
        hostClient_.reset();
    }
    if (hostAdventure_)
    {
        hostAdventure_.reset();
    }
    if (host_)
    {
        host_->Close();
        host_.reset();
    }
    flow_.reset();
    if (hostRun_)
    {
        hostRun_.reset();
    }
    adventureStarted_ = false;
    lastBroadcastRevision_ = 0;
    hasBroadcastRevision_ = false;
    pendingGuestActions_.clear();
    runSeed_ = 0;
    nextBattleId_ = 1;
    hostName_.clear();
    hostRoomName_.clear();
    hostRoomId_ = 0;
}

bool OnlineLobby::Hosting() const
{
    return host_ != nullptr;
}

protocol::RoomId OnlineLobby::HostRoomId() const
{
    return host_ ? host_->Room() : protocol::RoomId{0};
}

std::uint16_t OnlineLobby::HostTcpPort() const
{
    return host_ ? host_->Port() : 0;
}

std::uint16_t OnlineLobby::HostDiscoveryPort() const
{
    return discoveryHost_ ? discoveryHost_->Port() : 0;
}

protocol::RoomState OnlineLobby::HostRoomState() const
{
    if (!host_)
    {
        return protocol::RoomState{};
    }
    return host_->CurrentRoom();
}

HostSession* OnlineLobby::Host() const
{
    return host_.get();
}

HostBattleClient* OnlineLobby::HostClient() const
{
    return hostClient_.get();
}

AdventureRunHost* OnlineLobby::HostAdventureHost() const
{
    return hostAdventure_.get();
}

cts::content::AdventureRun* OnlineLobby::HostRun() const
{
    return hostRun_.get();
}

bool OnlineLobby::BothReady() const
{
    if (!host_)
    {
        return false;
    }
    const protocol::RoomState state = host_->CurrentRoom();
    return state.phase == protocol::RoomPhase::Lobby && state.players.size() == 2 &&
           state.players[0].ready && state.players[1].ready;
}

bool OnlineLobby::StartAdventure()
{
    if (!host_ || !hostAdventure_ || !hostRun_ || !flow_)
    {
        lastError_ = "尚未创建联机冒险房间";
        return false;
    }
    if (host_->BattleRunning())
    {
        lastError_ = "战斗已经开始";
        return false;
    }
    if (!BothReady())
    {
        lastError_ = "需要双方都准备后才能开始冒险";
        return false;
    }
    if (adventureStarted_)
    {
        lastError_ = "冒险已经开始";
        return false;
    }
    adventureStarted_ = true;
    flow_->Initialize();
    BroadcastHostAdventureState();
    lastError_.clear();
    return true;
}

bool OnlineLobby::StartAdventureBattle()
{
    return StartAdventure();
}

bool OnlineLobby::HostAdventureStarted() const
{
    return flow_ != nullptr && adventureStarted_;
}

OnlineAdventureView OnlineLobby::AdventureView()
{
    if (host_ && flow_ && adventureStarted_)
    {
        return flow_->View();
    }
    return guestView_;
}

bool OnlineLobby::SubmitAdventureAction(OnlineAdventureAction action)
{
    if (host_ && flow_ && adventureStarted_)
    {
        const bool applied = flow_->Apply(cts::battle::PlayerId{1}, action);
        ProcessHostAdventure();
        return applied;
    }
    if (guest_ && guestViewValid_)
    {
        action.requestId = nextAdventureRequest_++;
        const std::vector<std::uint8_t> payload = EncodeOnlineAdventureAction(action);
        const bool sent = guest_->SendAdventureAction(action.requestId, payload);
        if (!sent)
        {
            lastError_ = "发送冒险操作失败";
        }
        return sent;
    }
    lastError_ = "当前不在联机冒险中";
    return false;
}

bool OnlineLobby::FinishAdventureBattle()
{
    if (!host_ || !hostAdventure_ || !flow_ || !adventureStarted_)
    {
        lastError_ = "尚未在联机冒险中";
        return false;
    }
    const std::optional<cts::content::BattleSettlement> settlement = hostAdventure_->Finish();
    if (!flow_->OnBattleFinished(settlement))
    {
        lastError_ = "战斗结算失败";
        return false;
    }
    BroadcastHostAdventureState();
    ProcessHostAdventure();
    lastError_.clear();
    return true;
}

bool OnlineLobby::HostBattleStarted() const
{
    if (!host_ || !host_->ActiveBattle().has_value() || !hostClient_)
    {
        return false;
    }
    const auto snapshot = hostClient_->latestSnapshot();
    return snapshot.has_value() && static_cast<std::uint64_t>(snapshot->stamp.battle) == static_cast<std::uint64_t>(*host_->ActiveBattle()) &&
           !snapshot->outcome.has_value();
}

std::optional<protocol::BattleId> OnlineLobby::HostActiveBattle() const
{
    if (!host_)
    {
        return std::nullopt;
    }
    return host_->ActiveBattle();
}

bool OnlineLobby::StartDiscovery(const std::string& displayName,
                                 const RoomDiscoveryConfig& config)
{
    if (guest_)
    {
        lastError_ = "已加入房间，请先离开当前房间";
        return false;
    }
    if (discoveryClient_)
    {
        discoveryClient_->Stop();
        discoveryClient_.reset();
    }
    guestDisplayName_ = displayName.empty() ? "Guest" : displayName;
    discoveryClient_ = std::make_unique<RoomDiscoveryClient>(config);
    if (!discoveryClient_->Start())
    {
        lastError_ = "房间搜索启动失败：" + discoveryClient_->LastError();
        discoveryClient_.reset();
        return false;
    }
    lastError_.clear();
    return true;
}

void OnlineLobby::PollGuest()
{
    if (discoveryClient_)
    {
        discoveryClient_->Poll();
    }
    if (!guest_)
    {
        return;
    }
    guest_->Poll();
    ClientSession* session = guest_->Session();
    if (session == nullptr)
    {
        return;
    }
    if (session->JoinAccepted())
    {
        guestJoinedSeen_ = true;
    }
    std::uint64_t revision = 0;
    std::vector<std::uint8_t> payload;
    while (session->TakeAdventureState(revision, payload))
    {
        OnlineAdventureView decoded;
        if (DecodeOnlineAdventureView(payload, decoded))
        {
            guestView_ = std::move(decoded);
            guestViewValid_ = true;
        }
    }
    if (!session->JoinAccepted())
    {
        const protocol::JoinRejectReason reason = session->JoinReason();
        if (reason != protocol::JoinRejectReason::None)
        {
            std::string message;
            if (ParseJoinRejected(reason, message))
            {
                lastError_ = message;
            }
            return;
        }
    }
    if (guestJoinedSeen_ && !session->Connected())
    {
        lastError_ = "与房主的连接已断开";
        return;
    }
    if (session->JoinAccepted())
    {
        lastError_.clear();
    }
}

bool OnlineLobby::RefreshRooms()
{
    if (!discoveryClient_)
    {
        lastError_ = "尚未开始搜索房间";
        return false;
    }
    discoveryClient_->Refresh();
    return true;
}

std::vector<DiscoveredRoom> OnlineLobby::Rooms() const
{
    if (!discoveryClient_)
    {
        return {};
    }
    return discoveryClient_->Rooms();
}

bool OnlineLobby::JoinRoom(const DiscoveredRoom& room)
{
    if (!room.joinable)
    {
        lastError_ = "该房间当前不可加入";
        return false;
    }
    if (room.hostAddress.empty() || room.tcpPort == 0)
    {
        lastError_ = "房间地址无效";
        return false;
    }
    return JoinDirect(room.hostAddress, room.tcpPort, room.room);
}

bool OnlineLobby::JoinDirect(const std::string& address, std::uint16_t port,
                             protocol::RoomId room)
{
    if (address.empty() || port == 0)
    {
        lastError_ = "请填写正确的房主地址和端口";
        return false;
    }
    LeaveGuest();
    if (guestDisplayName_.empty())
    {
        guestDisplayName_ = "Guest";
    }
    std::string connectError;
    auto client = std::make_unique<GuestBattleClient>(address, port, room,
                                                      guestDisplayName_, 2000, &connectError);
    if (!client->Valid() || !client->StartJoin())
    {
        lastError_ = "无法连接房主：" + (connectError.empty() ? client->LastError() : connectError);
        return false;
    }
    guest_ = std::move(client);
    guestJoinedSeen_ = false;
    lastError_.clear();
    return true;
}

bool OnlineLobby::ReadyGuest(bool ready)
{
    if (!guest_)
    {
        lastError_ = "尚未加入房间";
        return false;
    }
    if (!guest_->SendReady(ready))
    {
        lastError_ = "准备状态发送失败";
        return false;
    }
    return true;
}

void OnlineLobby::LeaveGuest()
{
    if (discoveryClient_)
    {
        discoveryClient_->Stop();
        discoveryClient_.reset();
    }
    if (guest_)
    {
        guest_.reset();
    }
    guestJoinedSeen_ = false;
    guestView_ = OnlineAdventureView{};
    guestViewValid_ = false;
    nextAdventureRequest_ = 1;
}

void OnlineLobby::StopDiscovery()
{
    if (discoveryClient_)
    {
        discoveryClient_->Stop();
        discoveryClient_.reset();
    }
}

bool OnlineLobby::Discovering() const
{
    return discoveryClient_ != nullptr && discoveryClient_->Running();
}

bool OnlineLobby::GuestJoined() const
{
    return guest_ && guest_->JoinAccepted();
}

bool OnlineLobby::GuestConnected() const
{
    return guest_ && guest_->Connected();
}

protocol::JoinRejectReason OnlineLobby::GuestRejectReason() const
{
    if (!guest_ || guest_->Session() == nullptr)
    {
        return protocol::JoinRejectReason::None;
    }
    return guest_->Session()->JoinReason();
}

std::optional<protocol::RoomState> OnlineLobby::GuestRoomState() const
{
    if (!guest_ || guest_->Session() == nullptr)
    {
        return std::nullopt;
    }
    return guest_->Session()->CurrentRoom();
}

GuestBattleClient* OnlineLobby::GuestClient() const
{
    return guest_.get();
}

bool OnlineLobby::GuestBattleStarted() const
{
    if (!guest_ || !guest_->ActiveBattle().has_value())
    {
        return false;
    }
    const auto snapshot = guest_->latestSnapshot();
    return snapshot.has_value() && static_cast<std::uint64_t>(snapshot->stamp.battle) == static_cast<std::uint64_t>(*guest_->ActiveBattle()) &&
           !snapshot->outcome.has_value();
}

bool OnlineLobby::GuestAdventureStarted() const
{
    return guestViewValid_;
}

void OnlineLobby::Poll()
{
    PollHost();
    PollGuest();
}

void OnlineLobby::CloseAll()
{
    StopHost();
    LeaveGuest();
}

const std::string& OnlineLobby::LastError() const
{
    return lastError_;
}

bool OnlineLobby::ParseJoinRejected(protocol::JoinRejectReason reason, std::string& message)
{
    switch (reason)
    {
    case protocol::JoinRejectReason::RoomNotFound:
        message = "房间不存在，可能已关闭";
        return true;
    case protocol::JoinRejectReason::RoomFull:
        message = "房间已满";
        return true;
    case protocol::JoinRejectReason::RoomInProgress:
        message = "房间正在游戏中";
        return true;
    case protocol::JoinRejectReason::InvalidName:
        message = "昵称无效";
        return true;
    case protocol::JoinRejectReason::None:
        return false;
    }
    return false;
}

} // namespace cts::network
