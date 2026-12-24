#include "Network/OnlineLobby.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <optional>
#include <random>
#include <set>
#include <utility>
#include <vector>

#include "Content/AdventureRun.h"
#include "Content/Characters.h"
#include "Content/Maps/StageMap.h"
#include "Content/Relics/AncientRelics.h"
#include "Network/AdventureRunHost.h"
#include "Network/ProtocolConversions.h"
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

struct HostSetupSeat
{
    std::uint32_t character = 0;
    bool characterConfirmed = false;
    std::optional<cts::content::AncientOffer> offer;
    int ancientSelection = -1;
    bool ancientConfirmed = false;
    std::optional<cts::content::AncientResult> ancientResult;
};

struct SetupRandom final : cts::battle::DecisionRandom
{
    std::mt19937_64 engine;
    std::uint32_t uniformIndex(std::uint32_t count) override
    {
        if (count <= 1)
        {
            return 0;
        }
        return static_cast<std::uint32_t>(
            std::uniform_int_distribution<std::uint32_t>(0, count - 1)(engine));
    }
};

struct HostSetupState
{
    HostSetupSeat seats[2];
    SetupRandom random;
};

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
    auto core = std::make_unique<AdventureRunBattleCore>();
    adventureCore_ = core.get();
    if (!StartHost(roomName, hostName, std::move(core), room, config))
    {
        adventureCore_ = nullptr;
        return false;
    }
    runSeed_ = seed;
    nextBattleId_ = 1;
    hostRun_.reset();
    hostAdventure_.reset();
    flow_.reset();
    setup_.reset();
    setupPhase_ = false;
    setupRevision_ = 0;
    adventureStarted_ = false;
    lastBroadcastRevision_ = 0;
    hasBroadcastRevision_ = false;
    pendingGuestActions_.clear();
    lastGuestJoined_ = false;
    host_->SetAdventureHandler(
        [this](protocol::PlayerId, const std::vector<std::uint8_t>& payload)
        {
            pendingGuestActions_.push_back(payload);
        });
    lastError_.clear();
    return true;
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
    if (host_->PendingRestoredBattle().has_value() && host_->GuestJoined())
    {
        const protocol::RoomState state = host_->CurrentRoom();
        bool hostReady = false;
        for (const auto& player : state.players)
        {
            if (player.player == protocol::kHostPlayer && player.ready)
            {
                hostReady = true;
            }
        }
        if (!hostReady)
        {
            host_->SetLocalReady(true);
        }
    }
    ProcessHostAdventure();
}

std::uint64_t OnlineLobby::CurrentAdventureRevision() const
{
    if (setupPhase_)
    {
        return setupRevision_;
    }
    return flow_ ? flow_->Revision() : 0;
}

void OnlineLobby::ProcessHostAdventure()
{
    if (!host_ || !adventureStarted_)
    {
        return;
    }
    const bool joined = host_->GuestJoined();
    bool joinedChanged = false;
    if (joined != lastGuestJoined_)
    {
        lastGuestJoined_ = joined;
        joinedChanged = true;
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
        if (setupPhase_)
        {
            ApplySetupAction(1, action);
        }
        else if (flow_)
        {
            flow_->Apply(cts::battle::PlayerId{2}, action);
        }
    }
    if (setupPhase_)
    {
        TryFinishSetup();
    }
    if (flow_ && flow_->Phase() == OnlineAdventurePhase::RouteDraw)
    {
        if (!routeDrawPending_ || !hasBroadcastRevision_)
        {
            routeDrawPending_ = true;
            routeDrawDeadline_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(1900);
        }
        else if (std::chrono::steady_clock::now() >= routeDrawDeadline_)
        {
            routeDrawPending_ = false;
            flow_->CompleteRouteDraw();
        }
    }
    else
    {
        routeDrawPending_ = false;
    }
    if ((joinedChanged && joined) || !hasBroadcastRevision_ ||
        CurrentAdventureRevision() != lastBroadcastRevision_)
    {
        BroadcastHostAdventureState();
    }
    StartPendingHostBattle();
}

void OnlineLobby::TouchSetup()
{
    ++setupRevision_;
}

void OnlineLobby::ApplySetupAction(int seat, const OnlineAdventureAction& action)
{
    if (!setup_ || seat < 0 || seat > 1 || (seat == 1 && !host_->GuestJoined()))
    {
        return;
    }
    HostSetupSeat& target = setup_->seats[seat];
    const auto type = action.type;
    if (type == OnlineAdventureActionType::ChooseCharacter)
    {
        if (target.characterConfirmed)
        {
            return;
        }
        for (const auto& hero : cts::content::Characters())
        {
            if (static_cast<int>(hero.id) == action.arg)
            {
                target.character = static_cast<std::uint32_t>(hero.id);
                target.ancientSelection = -1;
                TouchSetup();
                return;
            }
        }
        return;
    }
    if (type == OnlineAdventureActionType::ConfirmCharacter)
    {
        if (target.characterConfirmed || target.character == 0)
        {
            return;
        }
        const auto* hero = cts::content::FindCharacterInfo(
            static_cast<cts::battle::CharacterDefinitionId>(target.character));
        if (hero == nullptr || !hero->definition)
        {
            return;
        }
        target.characterConfirmed = true;
        target.offer.reset();
        target.ancientSelection = -1;
        target.ancientConfirmed = false;
        target.ancientResult.reset();
        for (int attempt = 0; attempt < 16; ++attempt)
        {
            auto offer = cts::content::AncientOffer::DrawPlayable(hero->pool, true, setup_->random);
            if (offer.has_value())
            {
                target.offer = std::move(offer);
                break;
            }
        }
        TouchSetup();
        return;
    }
    const bool charactersReady = setup_->seats[0].characterConfirmed &&
                                 setup_->seats[1].characterConfirmed;
    if (!charactersReady || !target.characterConfirmed)
    {
        return;
    }
    if (type == OnlineAdventureActionType::ChooseAncient)
    {
        if (!target.offer.has_value() || target.ancientConfirmed || action.arg < -1 || action.arg > 2)
        {
            return;
        }
        target.ancientSelection = action.arg;
        TouchSetup();
        return;
    }
    if (type == OnlineAdventureActionType::ConfirmAncient)
    {
        if (!target.offer.has_value() || target.ancientConfirmed || target.ancientSelection < 0 ||
            target.ancientSelection >= 3)
        {
            return;
        }
        const auto* hero = cts::content::FindCharacterInfo(
            static_cast<cts::battle::CharacterDefinitionId>(target.character));
        if (hero == nullptr || !hero->definition)
        {
            return;
        }
        const auto& preview = target.offer->preview();
        const auto& candidate = preview.candidates[static_cast<std::size_t>(target.ancientSelection)];
        cts::content::AncientChoice choice;
        choice.id = candidate.id;
        for (std::size_t i = 0; i < candidate.starterCount; ++i)
        {
            choice.starters.push_back(i);
        }
        if (target.ancientSelection == 0)
        {
            choice.picks.assign(preview.groups.size(), std::size_t{0});
        }
        std::optional<cts::content::AncientResult> result = target.offer->Confirm(
            choice, hero->definition->baseMaxHp, hero->definition->baseMaxHp, setup_->random);
        if (!result.has_value())
        {
            target.offer.reset();
            for (int attempt = 0; attempt < 16; ++attempt)
            {
                auto offer = cts::content::AncientOffer::DrawPlayable(hero->pool, true, setup_->random);
                if (offer.has_value())
                {
                    target.offer = std::move(offer);
                    break;
                }
            }
            target.ancientSelection = -1;
            TouchSetup();
            return;
        }
        target.ancientResult = std::move(*result);
        target.ancientConfirmed = true;
        TouchSetup();
        return;
    }
}

bool OnlineLobby::TryFinishSetup()
{
    if (!setupPhase_ || !setup_)
    {
        return false;
    }
    for (int i = 0; i < 2; ++i)
    {
        if (!setup_->seats[i].characterConfirmed || !setup_->seats[i].ancientConfirmed ||
            !setup_->seats[i].ancientResult.has_value())
        {
            return false;
        }
    }
    std::optional<cts::content::StageMap> stageMap = cts::content::GenerateStageMap(1, runSeed_);
    if (!stageMap.has_value())
    {
        lastError_ = "生成冒险地图失败";
        return false;
    }
    try
    {
        std::vector<cts::content::AdventureSeat> seats;
        for (int i = 0; i < 2; ++i)
        {
            cts::content::AdventureSeat seat;
            seat.player = static_cast<cts::battle::PlayerId>(i + 1);
            seat.character = static_cast<cts::battle::CharacterDefinitionId>(setup_->seats[i].character);
            seat.ancient = std::move(setup_->seats[i].ancientResult);
            seats.push_back(std::move(seat));
        }
        auto run = std::make_unique<cts::content::AdventureRun>(
            seats, std::move(*stageMap), runSeed_, std::set<cts::content::EventId>{},
            cts::content::AdventureBalance{}, cts::content::AdventureMode::Campaign,
            std::nullopt, true);
        hostRun_ = std::move(run);
        hostAdventure_ = std::make_unique<AdventureRunHost>(*hostRun_);
        if (adventureCore_ != nullptr)
        {
            adventureCore_->SetRun(*hostRun_);
        }
        flow_ = std::make_unique<OnlineAdventureFlow>(*hostRun_, runSeed_);
        flow_->Initialize();
        setupPhase_ = false;
        setup_.reset();
        hasBroadcastRevision_ = false;
        lastError_.clear();
        return true;
    }
    catch (const std::exception&)
    {
        lastError_ = "冒险初始化失败";
        return false;
    }
}

OnlineAdventureView OnlineLobby::BuildSetupView()
{
    OnlineAdventureView view;
    view.revision = setupRevision_;
    const bool bothChars = setup_ &&
                           setup_->seats[0].characterConfirmed &&
                           setup_->seats[1].characterConfirmed;
    view.phase = bothChars ? OnlineAdventurePhase::AncientSelect : OnlineAdventurePhase::CharacterSelect;
    view.stage = 1;
    if (!setup_)
    {
        return view;
    }
    for (int i = 0; i < 2; ++i)
    {
        const HostSetupSeat& seat = setup_->seats[i];
        OnlinePlayerAdventureView pv;
        pv.player = static_cast<std::uint64_t>(i + 1);
        pv.character = seat.character;
        pv.characterConfirmed = seat.characterConfirmed;
        pv.ancientSelection = seat.ancientSelection;
        pv.ancientConfirmed = seat.ancientConfirmed;
        pv.done = seat.ancientConfirmed;
        const auto* hero = cts::content::FindCharacterInfo(
            static_cast<cts::battle::CharacterDefinitionId>(seat.character));
        if (hero != nullptr && hero->definition)
        {
            pv.hp = hero->definition->baseMaxHp;
            pv.maxHp = hero->definition->baseMaxHp;
        }
        if (seat.offer.has_value() && bothChars)
        {
            const auto& preview = seat.offer->preview();
            for (std::size_t c = 0; c < preview.candidates.size(); ++c)
            {
                const auto& candidate = preview.candidates[c];
                OnlineAncientChoiceView choice;
                choice.id = static_cast<std::uint64_t>(candidate.id);
                choice.name = std::string(candidate.name);
                choice.effect = std::string(candidate.effect);
                choice.hpCost = candidate.hpCost;
                choice.maxHpCost = candidate.maxHpCost;
                choice.starterCount = static_cast<int>(candidate.starterCount);
                pv.ancientChoices.push_back(std::move(choice));
            }
            if (seat.ancientSelection >= 0 && seat.ancientSelection < 3)
            {
                pv.ancientId = static_cast<std::uint64_t>(
                    preview.candidates[static_cast<std::size_t>(seat.ancientSelection)].id);
            }
        }
        view.players.push_back(std::move(pv));
    }
    return view;
}

bool OnlineLobby::StartPendingHostBattle()
{
    if (!host_ || !hostAdventure_ || !flow_ || setupPhase_)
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
    if (!host_ || (!flow_ && !setupPhase_))
    {
        return;
    }
    const OnlineAdventureView view = setupPhase_ ? BuildSetupView() : flow_->View();
    const std::vector<std::uint8_t> payload = EncodeOnlineAdventureView(view);
    host_->SendAdventureState(view.revision, payload);
    lastBroadcastRevision_ = view.revision;
    hasBroadcastRevision_ = true;
}

void OnlineLobby::StopHost()
{
    setup_.reset();
    setupPhase_ = false;
    setupRevision_ = 0;
    adventureCore_ = nullptr;
    lastGuestJoined_ = false;
    routeDrawPending_ = false;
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
    if (!host_ || adventureCore_ == nullptr)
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
    setupPhase_ = true;
    setup_ = std::make_unique<HostSetupState>();
    setup_->random.engine.seed(runSeed_ ^ 0xC0FFEE123456789ULL);
    setupRevision_ = 0;
    TouchSetup();
    hasBroadcastRevision_ = false;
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
    return host_ != nullptr && adventureStarted_;
}

OnlineAdventureView OnlineLobby::AdventureView()
{
    if (host_ && adventureStarted_)
    {
        if (setupPhase_)
        {
            return BuildSetupView();
        }
        if (flow_)
        {
            return flow_->View();
        }
    }
    return guestView_;
}

bool OnlineLobby::SubmitAdventureAction(OnlineAdventureAction action)
{
    if (host_ && adventureStarted_)
    {
        bool applied = false;
        if (setupPhase_)
        {
            ApplySetupAction(0, action);
            applied = true;
        }
        else if (flow_)
        {
            applied = flow_->Apply(cts::battle::PlayerId{1}, action);
        }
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

bool OnlineLobby::RestartAdventureBattle()
{
    if (!host_ || !hostAdventure_ || !flow_ || !adventureStarted_ || setupPhase_)
    {
        lastError_ = "当前无法重置战斗";
        return false;
    }
    if (!host_->BattleRunning() || !host_->ActiveBattle().has_value())
    {
        lastError_ = "当前没有进行中的战斗";
        return false;
    }
    const protocol::BattleId fresh = flow_->RestartBattle();
    if (fresh == protocol::BattleId{0})
    {
        lastError_ = "重置战斗失败";
        return false;
    }
    const bool restarted = hostAdventure_->RestartRoomBattle(
        *host_, fresh, flow_->BattleSeed(fresh));
    flow_->TakePendingBattle();
    if (!restarted)
    {
        lastError_ = "重置战斗失败";
        return false;
    }
    if (hostClient_)
    {
        hostClient_->Poll();
    }
    BroadcastHostAdventureState();
    lastError_.clear();
    return true;
}

bool OnlineLobby::DebugWinAdventureBattle()
{
#ifdef NDEBUG
    return false;
#else
    if (!host_ || !hostRun_ || !host_->ActiveBattle().has_value())
    {
        return false;
    }
    const cts::battle::BattleUpdate update =
        hostRun_->DebugWin(ToBattle(*host_->ActiveBattle()));
    if (!update.frame.has_value())
    {
        return false;
    }
    host_->InjectLocalUpdate(ToProtocol(update));
    if (hostClient_)
    {
        hostClient_->Poll();
    }
    return true;
#endif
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
    bool joinedNow = false;
    if (session->JoinAccepted() && !guestJoinedSeen_)
    {
        guestJoinedSeen_ = true;
        joinedNow = true;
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
        guestDisconnected_ = true;
        guestReadyOnJoin_ = false;
        lastError_ = "与房主的连接已断开";
        return;
    }
    if (session->JoinAccepted())
    {
        guestDisconnected_ = false;
        lastError_.clear();
        if (joinedNow && guestReadyOnJoin_)
        {
            guestReadyOnJoin_ = false;
            guest_->SendReady(true);
        }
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
    std::vector<DiscoveredRoom> rooms = discoveryClient_->Rooms();
    if (host_)
    {
        const protocol::RoomId ownRoom = HostRoomId();
        const std::uint16_t ownPort = HostTcpPort();
        rooms.erase(std::remove_if(rooms.begin(), rooms.end(),
                                   [ownRoom, ownPort](const DiscoveredRoom& room)
                                   {
                                       return room.room == ownRoom && room.tcpPort == ownPort;
                                   }),
                    rooms.end());
    }
    return rooms;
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
    if (host_ && room != 0 && room == HostRoomId() && port == HostTcpPort())
    {
        lastError_ = "不能加入自己创建的房间";
        return false;
    }
    LeaveGuest();
    lastGuestAddress_ = address;
    lastGuestPort_ = port;
    lastGuestRoom_ = room;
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
    lastGuestAddress_.clear();
    lastGuestPort_ = 0;
    lastGuestRoom_ = 0;
    guestReadyOnJoin_ = false;
    guestDisconnected_ = false;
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

bool OnlineLobby::GuestDisconnected() const
{
    return guestDisconnected_;
}

bool OnlineLobby::ReconnectGuest()
{
    if (lastGuestAddress_.empty() || lastGuestPort_ == 0 || lastGuestRoom_ == 0)
    {
        lastError_ = "没有可重新连接的房间";
        return false;
    }
    if (guest_)
    {
        guest_.reset();
    }
    guestJoinedSeen_ = false;
    guestDisconnected_ = false;
    guestReadyOnJoin_ = true;
    std::string connectError;
    auto client = std::make_unique<GuestBattleClient>(lastGuestAddress_, lastGuestPort_,
                                                      lastGuestRoom_, guestDisplayName_, 2000,
                                                      &connectError);
    if (!client->Valid() || !client->StartJoin())
    {
        guestReadyOnJoin_ = false;
        lastError_ = "重新连接失败：" + (connectError.empty() ? client->LastError() : connectError);
        return false;
    }
    guest_ = std::move(client);
    lastError_.clear();
    return true;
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
