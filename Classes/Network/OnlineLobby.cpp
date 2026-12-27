#include "Network/OnlineLobby.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

#include "Common/AdventureSave.h"
#include "Content/AdventureRun.h"
#include "Content/AdventureSave.h"
#include "Content/Characters.h"
#include "Content/Maps/StageMap.h"
#include "Content/Relics/AncientRelics.h"
#include "Network/AdventureRunHost.h"
#include "Network/OnlineSessionSave.h"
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

protocol::RunId GenerateRunId()
{
    std::random_device device;
    std::uint64_t value = (static_cast<std::uint64_t>(device()) << 32) ^
                          static_cast<std::uint64_t>(device());
    if (value == 0)
    {
        value = 1;
    }
    return protocol::RunId{value};
}

constexpr int kAncientPickUnset = -2;
constexpr int kAncientPickSkip = -1;

bool IsTerminalAdventurePhase(OnlineAdventurePhase phase)
{
    return phase == OnlineAdventurePhase::Finished || phase == OnlineAdventurePhase::Defeat;
}

std::optional<cts::battle::BattleOutcome> TerminalOutcome(const OnlineAdventureView& view)
{
    using cts::battle::BattleOutcome;
    if (view.phase == OnlineAdventurePhase::Finished && view.won && !view.defeated)
    {
        return BattleOutcome::Victory;
    }
    if (view.phase == OnlineAdventurePhase::Defeat && view.defeated && !view.won)
    {
        return BattleOutcome::Defeat;
    }
    return std::nullopt;
}

OnlineCardRef SetupCard(const cts::battle::DeckEntry& card)
{
    return {static_cast<std::uint32_t>(card.definition), card.upgraded};
}

std::vector<OnlineEventCardNotice> AncientCardNotices(
    const cts::content::AncientChoice& choice, const std::vector<cts::battle::DeckEntry>& starters,
    const cts::content::AncientResult& result)
{
    using namespace cts::content::ancient;
    constexpr auto source = OnlineCardNoticeSource::Ancient;
    std::vector<OnlineEventCardNotice> notices;
    if (choice.id == B02 || choice.id == B04 || choice.id == B05)
    {
        const bool removed = choice.id == B05;
        for (std::size_t i = removed ? 1 : 0; i < choice.starters.size(); ++i)
        {
            const auto slot = choice.starters[i];
            // B05's first pick is a removal, not a transformation. Only its position
            // relative to the second pick determines the latter's committed index.
            const auto committedSlot = slot - (removed && choice.starters.front() < slot ? 1 : 0);
            notices.push_back({SetupCard(result.deck[committedSlot]), SetupCard(starters[slot]), source});
        }
    }
    for (std::size_t i = starters.size(); i < result.deck.size(); ++i)
        notices.push_back({SetupCard(result.deck[i]), std::nullopt, source});
    return notices;
}

template <typename Cards>
std::vector<OnlineCardRef> SetupCards(const Cards& cards)
{
    std::vector<OnlineCardRef> view;
    view.reserve(cards.size());
    for (const auto& card : cards)
    {
        view.push_back(SetupCard(card));
    }
    return view;
}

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

struct HostSetupSeat
{
    std::uint32_t character = 0;
    bool characterConfirmed = false;
    std::optional<cts::content::AncientOffer> offer;
    int ancientSelection = -1;
    std::vector<std::size_t> selectedStarters;
    std::vector<int> cardPicks;
    std::optional<cts::content::AncientResult> ancientResult;
    SetupRandom random;

    const cts::content::AncientInfo* SelectedCandidate() const
    {
        if (!offer || ancientSelection < 0 ||
            static_cast<std::size_t>(ancientSelection) >= offer->preview().candidates.size())
        {
            return nullptr;
        }
        return &offer->preview().candidates[static_cast<std::size_t>(ancientSelection)];
    }

    std::optional<cts::content::AncientChoice> PendingChoice(int hp, int maxHp) const
    {
        const auto* candidate = SelectedCandidate();
        if (ancientResult || candidate == nullptr)
        {
            return std::nullopt;
        }
        cts::content::AncientChoice choice{candidate->id, selectedStarters, {}};
        for (const auto pick : cardPicks)
        {
            if (pick == kAncientPickUnset)
            {
                return std::nullopt;
            }
            choice.picks.push_back(pick == kAncientPickSkip ? std::nullopt :
                std::optional<std::size_t>{static_cast<std::size_t>(pick)});
        }
        if (!offer->CanConfirm(choice, hp, maxHp))
        {
            return std::nullopt;
        }
        return choice;
    }
};

} // namespace

struct HostSetupState
{
    HostSetupSeat seats[4];
    OnlineCardNoticeHistory cardNotices;
};

// 十进制字段逐位检查，避免房间号溢出或被截断。
static bool ParseUnsigned(const std::string& text, std::uint64_t& value)
{
    if (text.empty())
    {
        return false;
    }
    std::uint64_t result = 0;
    for (const char ch : text)
    {
        if (ch < '0' || ch > '9')
        {
            return false;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(ch - '0');
        if (result > (18446744073709551615ull - digit) / 10ull)
        {
            return false;
        }
        result = result * 10ull + digit;
    }
    value = result;
    return true;
}

/***************************************************************************
  函数名称：ParseDirectInput
  功    能：校验大厅共用的 IPv4/端口/房间号。
  输入参数：input 为地址文本，其余参数接收解析结果。
  返 回 值：全部字段有效时返回 true。
  说    明：仅在成功时更新输出，拒绝广播、未指定地址和非规范 IPv4。
 ***************************************************************************/
bool ParseDirectInput(const std::string& input, std::string& address, std::uint16_t& port,
                      cts::protocol::RoomId& room)
{
    const std::size_t first = input.find('/');
    if (first == std::string::npos)
    {
        return false;
    }
    const std::size_t second = input.find('/', first + 1);
    if (second == std::string::npos || input.find('/', second + 1) != std::string::npos)
    {
        return false;
    }
    // 中文输入法可能将句点转成中文句号，保留原有四段数字校验。
    auto ip = input.substr(0, first);
    for (const std::string separator : {"。", "．"})
    {
        std::size_t offset = 0;
        while ((offset = ip.find(separator, offset)) != std::string::npos)
        {
            ip.replace(offset, separator.size(), ".");
            ++offset;
        }
    }
    std::size_t start = 0;
    for (int part = 0; part < 4; ++part)
    {
        const auto end = ip.find('.', start);
        if ((part == 3) != (end == std::string::npos))
        {
            return false;
        }
        const auto octet = ip.substr(start, end - start);
        std::uint64_t value = 0;
        if (octet.size() > 3 || (octet.size() > 1 && octet.front() == '0') ||
            !ParseUnsigned(octet, value) || value > 255 ||
            (part == 0 && (value == 0 || value >= 224)))
        {
            return false;
        }
        start = end + 1;
    }
    const std::string port_text = input.substr(first + 1, second - first - 1);
    const std::string room_text = input.substr(second + 1);
    std::uint64_t port_value = 0;
    std::uint64_t room_value = 0;
    if (!ParseUnsigned(port_text, port_value) ||
        !ParseUnsigned(room_text, room_value) || port_value == 0 || port_value > 65535 ||
        room_value == 0)
    {
        return false;
    }
    address = ip;
    port = static_cast<std::uint16_t>(port_value);
    room = static_cast<cts::protocol::RoomId>(room_value);
    return true;
}

OnlineLobby::OnlineLobby() = default;

OnlineLobby::~OnlineLobby()
{
    CloseAll();
}

bool OnlineLobby::StartHost(const std::string& roomName, const std::string& hostName,
                            std::unique_ptr<IBattleCore> core, protocol::RoomId room,
                            const RoomDiscoveryConfig& config)
{
    return StartHostInternal(roomName, hostName, std::move(core), room, config, 0,
                             GenerateRunId());
}

bool OnlineLobby::StartHostInternal(const std::string& roomName, const std::string& hostName,
                                    std::unique_ptr<IBattleCore> core, protocol::RoomId room,
                                    const RoomDiscoveryConfig& config, std::uint16_t listenPort,
                                    protocol::RunId runId)
{
    if (host_)
    {
        lastError_ = "房主房间已经创建";
        return false;
    }
    std::string listenError;
    TcpSocket listener = TcpSocket::Listen("0.0.0.0", listenPort, 8, &listenError);
    if (!listener.IsValid() && listenPort != 0)
    {
        listenError.clear();
        listener = TcpSocket::Listen("0.0.0.0", 0, 8, &listenError);
    }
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
                                          std::move(core), runId);
    discoveryHost_ = std::make_unique<RoomDiscoveryHost>(config);
    if (!discoveryHost_->Start(*host_, roomName))
    {
        lastError_ = "房间发现服务启动失败：" + discoveryHost_->LastError();
        discoveryHost_.reset();
        if (!config.allowDirectOnly)
        {
            host_.reset();
            return false;
        }
#if defined(__ANDROID__)
        __android_log_print(ANDROID_LOG_WARN, "CTS_NET", "UDP unavailable: %s", lastError_.c_str());
#endif
    }
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "host listen 0.0.0.0:%u room=%llu UDP=%u",
                        HostTcpPort(), static_cast<unsigned long long>(actualRoom), HostDiscoveryPort());
#endif
    hostName_ = hostName;
    hostRoomName_ = roomName;
    hostRoomId_ = actualRoom;
    hostClient_ = std::make_unique<HostBattleClient>(*host_);
    lastSetupRequest_.fill(0);
    lastFlowRequest_.fill(0);
    lastError_.clear();
    return true;
}

void OnlineLobby::SetReplayRecorderFactory(std::function<std::unique_ptr<cts::content::ReplayCapture>()> factory)
{
    replayRecorderFactory_ = std::move(factory);
}

std::uint64_t OnlineLobby::RollAdventureSeed()
{
    std::random_device entropy;
    return std::uniform_int_distribution<std::uint64_t>{}(entropy);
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
    lastSettledHostBattle_.reset();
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
    activeSeats_.clear();
    lastGuestJoined_ = false;
    lastSetupRequest_.fill(0);
    lastFlowRequest_.fill(0);
    host_->SetAdventureHandler(
        [this](protocol::PlayerId player, const std::vector<std::uint8_t>& payload)
        {
            pendingGuestActions_.emplace_back(player, payload);
        });
    lastError_.clear();
    return true;
}

std::optional<std::uint64_t> OnlineLobby::HostAdventureSeed() const
{
    return host_ && adventureCore_ ? std::optional<std::uint64_t>{runSeed_} : std::nullopt;
}

bool OnlineLobby::RerollAdventureSeed()
{
    if (!HostAdventureSeed() || adventureStarted_)
    {
        lastError_ = "只能在冒险开始前重掷种子";
        return false;
    }
    // A manual reroll must visibly change the pending seed.
    try
    {
        auto next = RollAdventureSeed();
        if (next == runSeed_) next ^= 1;
        runSeed_ = next;
    }
    catch (const std::exception&)
    {
        lastError_ = "无法生成随机种子";
        return false;
    }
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
    if (flow_ && host_->ActiveBattle().has_value())
    {
        flow_->AdoptActiveBattle(*host_->ActiveBattle());
    }
    if (host_->PendingRestoredBattle().has_value() && host_->AllGuestsJoined())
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

int OnlineLobby::ActiveSeatIndex(protocol::PlayerId player) const
{
    for (std::size_t i = 0; i < activeSeats_.size(); ++i)
        if (activeSeats_[i] == player) return static_cast<int>(i);
    return -1;
}

void OnlineLobby::RefreshActiveSeats()
{
    activeSeats_.clear();
    if (hostRun_ && !setupPhase_)
    {
        for (const auto& player : hostRun_->Resources().Players())
        {
            activeSeats_.push_back(protocol::PlayerId{
                static_cast<std::uint64_t>(player.player)});
        }
        return;
    }
    if (!host_) return;
    for (const auto& player : host_->CurrentRoom().players)
        activeSeats_.push_back(player.player);
}

void OnlineLobby::ResetGuestRequestTracking()
{
    lastSetupRequest_.fill(0);
    lastFlowRequest_.fill(0);
}

void OnlineLobby::ProcessHostAdventure()
{
    if (!host_ || !adventureStarted_)
    {
        return;
    }
    const bool joined = host_->AllGuestsJoined();
    bool guestSavedQuit = false;
    bool guestLeft = false;
    for (const auto player : activeSeats_)
    {
        if (player == protocol::kHostPlayer) continue;
        guestSavedQuit = host_->TakeGuestSavedQuit(player) || guestSavedQuit;
        guestLeft = host_->TakeGuestLeft(player) || guestLeft;
    }
    if (guestLeft || guestSavedQuit)
    {
        // A final frame and a leave request can arrive in the same host poll.
        // Never roll a genuinely completed campaign back to its room entry.
        const bool wasInBattle = flow_ && flow_->Phase() == OnlineAdventurePhase::Battle;
        TrySettleHostBattle();
        if (setupPhase_ && guestLeft && setup_)
        {
            // A participant left before the adventure was created. Compact the
            // remaining setup seats so the host can continue with the players
            // who are still present (as long as at least one guest remains).
            std::vector<protocol::PlayerId> nextActive;
            for (const auto& player : host_->CurrentRoom().players) nextActive.push_back(player.player);
            if (nextActive.size() < 2)
            {
                setup_.reset();
                setupPhase_ = false;
                adventureStarted_ = false;
                activeSeats_.clear();
                pendingGuestActions_.clear();
                ResetGuestRequestTracking();
            }
            else
            {
                HostSetupState compact;
                bool ok = true;
                for (std::size_t newIndex = 0; newIndex < nextActive.size(); ++newIndex)
                {
                    const auto player = nextActive[newIndex];
                    const auto found = std::find(activeSeats_.begin(), activeSeats_.end(), player);
                    if (found == activeSeats_.end())
                    {
                        ok = false;
                        break;
                    }
                    const auto oldIndex = static_cast<std::size_t>(found - activeSeats_.begin());
                    compact.seats[newIndex] = std::move(setup_->seats[oldIndex]);
                    compact.cardNotices[newIndex] = setup_->cardNotices[oldIndex];
                }
                if (ok)
                {
                    setup_ = std::make_unique<HostSetupState>(std::move(compact));
                    activeSeats_ = std::move(nextActive);
                    ResetGuestRequestTracking();
                    TouchSetup();
                }
            }
        }
        else if (flow_ && !setupPhase_ && !IsTerminalAdventurePhase(flow_->Phase()))
        {
            const OnlineAdventurePhase currentPhase = flow_->Phase();
            const bool atSafePoint =
                currentPhase == OnlineAdventurePhase::Map ||
                currentPhase == OnlineAdventurePhase::RouteDraw;
            if (guestLeft || (guestSavedQuit && !wasInBattle && !atSafePoint))
            {
                ResetGuestRequestTracking();
                RollbackHostRoomToEntry();
            }
        }
    }
    bool joinedChanged = false;
    if (joined != lastGuestJoined_)
    {
        lastGuestJoined_ = joined;
        joinedChanged = true;
        ResetGuestRequestTracking();
    }
    std::vector<std::pair<protocol::PlayerId, std::vector<std::uint8_t>>> actions;
    actions.swap(pendingGuestActions_);
    for (const auto& [sender, payload] : actions)
    {
        OnlineAdventureAction action;
        if (!DecodeOnlineAdventureAction(payload, action)) continue;
        const int seat = ActiveSeatIndex(sender);
        if (seat < 0) continue;
        if (setupPhase_)
        {
            // Starter clicks toggle a slot. Do not apply the same guest request twice.
            if (joined && action.requestId > lastSetupRequest_[seat])
            {
                lastSetupRequest_[seat] = action.requestId;
                ApplySetupAction(seat, action);
            }
        }
        else if (flow_ && joined && action.requestId > lastFlowRequest_[seat])
        {
            lastFlowRequest_[seat] = action.requestId;
            flow_->Apply(cts::battle::PlayerId{
                static_cast<std::uint64_t>(sender)}, action);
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
    StartPendingHostBattle();
    TrySettleHostBattle();
    RefreshHostBattleStatistics();
    if ((joinedChanged && joined) || !hasBroadcastRevision_ ||
        CurrentAdventureRevision() != lastBroadcastRevision_)
    {
        BroadcastHostAdventureState();
    }
}

void OnlineLobby::RefreshHostBattleStatistics()
{
    if (!flow_) return;
    std::optional<cts::battle::BattleViewStamp> stamp;
    // CurrentSetup survives a terminal frame but is cleared on cancellation.
    // Do not pick up a previous attempt's snapshot while waiting to restart.
    if (flow_->Phase() == OnlineAdventurePhase::Battle && hostClient_)
    {
        if (const auto& setup = host_->CurrentSetup())
        {
            const auto snapshot = hostClient_->latestSnapshot();
            if (snapshot && ToProtocol(snapshot->stamp.battle) == setup->battle)
            {
                stamp = snapshot->stamp;
            }
        }
    }
    flow_->ObserveBattleFrame(stamp);
}

void OnlineLobby::TouchSetup()
{
    ++setupRevision_;
}

bool OnlineLobby::ApplySetupAction(int seat, const OnlineAdventureAction& action)
{
    if (!setup_ || seat < 0 || seat >= static_cast<int>(activeSeats_.size()) ||
        (seat > 0 && !host_->AllGuestsJoined()))
    {
        return false;
    }
    HostSetupSeat& target = setup_->seats[seat];
    const auto type = action.type;
    if (type == OnlineAdventureActionType::ChooseCharacter)
    {
        if (target.characterConfirmed || action.arg <= 0 || action.arg2 != -1)
        {
            return false;
        }
        const auto* hero = cts::content::FindCharacterInfo(
            static_cast<cts::battle::CharacterDefinitionId>(action.arg));
        if (hero == nullptr || !hero->definition || !hero->startingGold)
        {
            return false;
        }
        const auto character = static_cast<std::uint32_t>(hero->id);
        if (target.character != character)
        {
            target.character = character;
            TouchSetup();
        }
        return true;
    }
    const auto* hero = cts::content::FindCharacterInfo(
        static_cast<cts::battle::CharacterDefinitionId>(target.character));
    if (hero == nullptr || !hero->definition)
    {
        return false;
    }
    if (type == OnlineAdventureActionType::ConfirmCharacter)
    {
        if (target.characterConfirmed || action.arg != -1 || action.arg2 != -1)
        {
            return false;
        }
        auto random = target.random;
        auto offer = cts::content::AncientOffer::DrawPlayable(hero->pool, true, random);
        if (!offer)
        {
            lastError_ = "无法生成此角色的先古遗物";
            return false;
        }
        target.random = std::move(random);
        target.offer = std::move(offer);
        target.characterConfirmed = true;
        lastError_.clear();
        TouchSetup();
        return true;
    }

    bool allCharacters = true;
    for (std::size_t i = 0; i < activeSeats_.size() && i < 4; ++i)
        allCharacters = allCharacters && setup_->seats[i].characterConfirmed;
    if (!allCharacters || !target.offer || target.ancientResult)
    {
        return false;
    }
    const auto& preview = target.offer->preview();
    if (type == OnlineAdventureActionType::ChooseAncient)
    {
        if (action.arg2 != -1 || action.arg < -1 ||
            action.arg >= static_cast<int>(preview.candidates.size()))
        {
            return false;
        }
        if (target.ancientSelection != action.arg)
        {
            target.ancientSelection = action.arg;
            target.selectedStarters.clear();
            target.cardPicks.assign(action.arg == 0 ? preview.groups.size() : 0, kAncientPickUnset);
            TouchSetup();
        }
        return true;
    }
    const auto* candidate = target.SelectedCandidate();
    if (candidate == nullptr)
    {
        return false;
    }
    if (type == OnlineAdventureActionType::SelectAncientStarter)
    {
        const auto slot = static_cast<std::size_t>(action.arg);
        if (action.arg2 != target.ancientSelection || action.arg < 0 ||
            slot >= target.offer->starters().size() || candidate->starterCount == 0)
        {
            return false;
        }
        auto& selected = target.selectedStarters;
        const auto existing = std::find(selected.begin(), selected.end(), slot);
        if (existing != selected.end())
        {
            if (candidate->id == cts::content::ancient::B05 && existing == selected.begin())
            {
                // The second pick is a transform, never silently turn it into the delete pick.
                selected.clear();
            }
            else
            {
                selected.erase(existing);
            }
        }
        else if (selected.size() < candidate->starterCount)
        {
            selected.push_back(slot);
        }
        else
        {
            return false;
        }
        TouchSetup();
        return true;
    }
    if (type == OnlineAdventureActionType::SelectAncientCard)
    {
        const auto group = static_cast<std::size_t>(action.arg);
        if (target.ancientSelection != 0 || action.arg < 0 || group >= target.cardPicks.size() ||
            action.arg2 < kAncientPickUnset ||
            action.arg2 >= static_cast<int>(preview.groups[group].size()) ||
            (action.arg2 == kAncientPickSkip && !preview.CanSkipGroups()))
        {
            return false;
        }
        if (target.cardPicks[group] != action.arg2)
        {
            target.cardPicks[group] = action.arg2;
            TouchSetup();
        }
        return true;
    }
    if (type == OnlineAdventureActionType::ConfirmAncient && action.arg == -1 && action.arg2 == -1)
    {
        const int hp = hero->definition->baseMaxHp;
        const auto choice = target.PendingChoice(hp, hp);
        if (!choice)
        {
            return false;
        }
        auto random = target.random;
        const auto starters = target.offer->starters(); // Confirm consumes the original starter deck.
        auto result = target.offer->Confirm(*choice, hp, hp, random);
        if (!result)
        {
            return false;
        }
        setup_->cardNotices[seat] = AncientCardNotices(*choice, starters, *result);
        target.random = std::move(random);
        target.ancientResult = std::move(result);
        TouchSetup();
        return true;
    }
    return false;
}

bool OnlineLobby::TryFinishSetup()
{
    if (!setupPhase_ || !setup_)
    {
        return false;
    }
    for (std::size_t i = 0; i < activeSeats_.size() && i < 4; ++i)
    {
        if (!setup_->seats[i].characterConfirmed || !setup_->seats[i].ancientResult)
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
        for (std::size_t i = 0; i < activeSeats_.size() && i < 4; ++i)
        {
            cts::content::AdventureSeat seat;
            seat.player = static_cast<cts::battle::PlayerId>(
                static_cast<std::uint64_t>(activeSeats_[i]));
            seat.character = static_cast<cts::battle::CharacterDefinitionId>(setup_->seats[i].character);
            seat.ancient = setup_->seats[i].ancientResult;
            seats.push_back(std::move(seat));
        }
        auto run = std::make_unique<cts::content::AdventureRun>(
            seats, std::move(*stageMap), runSeed_, std::set<cts::content::EventId>{},
            cts::content::AdventureBalance{}, cts::content::AdventureMode::Campaign,
            std::nullopt, true);
        if (replayRecorderFactory_)
        {
            try
            {
                run->SetReplayCapture(replayRecorderFactory_());
            }
            catch (...)
            {
                // Recording is optional; a factory failure cannot stop play.
            }
        }
        hostRun_ = std::move(run);
        hostAdventure_ = std::make_unique<AdventureRunHost>(*hostRun_, host_->RunId());
        if (adventureCore_ != nullptr)
        {
            adventureCore_->SetRun(*hostRun_);
        }
        flow_ = std::make_unique<OnlineAdventureFlow>(*hostRun_, runSeed_);
        flow_->Initialize(setup_->cardNotices);
        setupPhase_ = false;
        setup_.reset();
        RefreshActiveSeats();
        ResetGuestRequestTracking();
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
    bool bothChars = setup_ != nullptr;
    for (std::size_t i = 0; i < activeSeats_.size() && i < 4; ++i)
        bothChars = bothChars && setup_ && setup_->seats[i].characterConfirmed;
    view.phase = bothChars ? OnlineAdventurePhase::AncientSelect : OnlineAdventurePhase::CharacterSelect;
    view.stage = 1;
    if (!setup_)
    {
        return view;
    }
    for (std::size_t i = 0; i < activeSeats_.size() && i < 4; ++i)
    {
        const HostSetupSeat& seat = setup_->seats[i];
        OnlinePlayerAdventureView pv;
        pv.player = static_cast<std::uint64_t>(activeSeats_[i]);
        pv.character = seat.character;
        pv.characterConfirmed = seat.characterConfirmed;
        pv.ancientSelection = seat.ancientSelection;
        pv.ancientConfirmed = seat.ancientResult.has_value();
        pv.cardNotices = setup_->cardNotices[i];
        pv.done = pv.ancientConfirmed;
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
            pv.ancientGifts = SetupCards(preview.gifts);
            if (preview.shownRelic)
            {
                pv.ancientShownRelic = static_cast<std::uint64_t>(*preview.shownRelic);
            }
            if (const auto* candidate = seat.SelectedCandidate())
            {
                pv.ancientId = static_cast<std::uint64_t>(candidate->id);
                if (!seat.ancientResult && candidate->starterCount > 0)
                {
                    pv.ancientSelectedStarters = seat.selectedStarters;
                    for (std::size_t slot = 0; slot < seat.offer->starters().size(); ++slot)
                    {
                        pv.ancientStarterTargets.push_back(slot);
                    }
                }
                if (seat.ancientSelection == 0)
                {
                    for (const auto& group : preview.groups)
                    {
                        pv.ancientCardGroups.push_back(SetupCards(group));
                    }
                    pv.ancientCardPicks = seat.cardPicks;
                    pv.ancientCanSkipCardGroups = preview.CanSkipGroups();
                }
            }
            if (seat.ancientResult)
            {
                pv.hp = seat.ancientResult->hp;
                pv.maxHp = seat.ancientResult->maxHp;
                pv.deckCards = SetupCards(seat.ancientResult->deck);
            }
            else
            {
                pv.deckCards = SetupCards(seat.offer->starters());
                pv.ancientReady = seat.PendingChoice(pv.hp, pv.maxHp).has_value();
            }
            pv.deckSize = static_cast<int>(pv.deckCards.size());
        }
        view.players.push_back(std::move(pv));
    }
    return view;
}

bool OnlineLobby::StartPendingHostBattle()
{
    // A queued vote may have been applied just as the guest disconnected.
    // Keep the chosen fight pending until it can actually start with both seats.
    if (!host_ || !host_->AllGuestsJoined() || !hostAdventure_ || !flow_ || setupPhase_)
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
    hasBroadcastRevision_ = !host_->AllGuestsJoined() ||
        host_->SendAdventureState(view.revision, EncodeOnlineAdventureView(view));
    if (hasBroadcastRevision_)
    {
        lastBroadcastRevision_ = view.revision;
    }
    // HostSession returns to Lobby after each battle. Only the settled campaign
    // result retires the room, and it must still reach the already joined guest.
    if (IsTerminalAdventurePhase(view.phase) && !host_->Completed())
    {
        host_->MarkCompleted();
        DeleteHostSave(HostSavePath(saveDirectory_));
    }
    // Archive the stable host projection, which still contains local replay keys.
    PublishTerminalHistory(view);
}

void OnlineLobby::PublishTerminalHistory(const OnlineAdventureView& view)
{
    const auto outcome = TerminalOutcome(view);
    if (!outcome || !terminalHistorySink_ || !view.statistics || view.statistics->id.empty() ||
        view.statistics->active || view.statistics->outcome != outcome)
    {
        return;
    }
    // Mark before calling out so a repeat poll cannot publish this run twice.
    if (publishedTerminalRuns_.insert(view.statistics->id).second)
    {
        const auto sink = terminalHistorySink_;
        const auto statistics = *view.statistics;
        sink(statistics);
    }
}

void OnlineLobby::SetMultiplayerSaveDirectory(const std::string& directory)
{
    saveDirectory_ = directory;
}

const std::string& OnlineLobby::SaveDirectory() const
{
    return saveDirectory_;
}

bool OnlineLobby::HasHostSave() const
{
    OnlineHostSave save;
    return ReadHostSave(save, HostSavePath(saveDirectory_)) && !save.completed;
}

bool OnlineLobby::HasGuestSave() const
{
    OnlineGuestSave save;
    return ReadGuestSave(save, GuestSavePath(saveDirectory_));
}

void OnlineLobby::RollbackHostRoomToEntry()
{
    if (!flow_ || !host_)
    {
        return;
    }
    OnlineAdventureSavePoint entry;
    if (!flow_->TakeRoomEntrySnapshot(entry))
    {
        return;
    }
    const std::string encoded(entry.checkpoint.begin(), entry.checkpoint.end());
    const auto decoded = cts::content::DecodeAdventure(encoded);
    if (!decoded)
    {
        return;
    }
    try
    {
        auto run = std::make_unique<cts::content::AdventureRun>(*decoded);
        hostRun_ = std::move(run);
        hostAdventure_ = std::make_unique<AdventureRunHost>(*hostRun_, host_->RunId());
        if (adventureCore_ != nullptr)
        {
            adventureCore_->SetRun(*hostRun_);
        }
        flow_ = std::make_unique<OnlineAdventureFlow>(*hostRun_, runSeed_);
        flow_->Initialize();
        flow_->RestoreSavePoint(entry);
        hasBroadcastRevision_ = false;
        lastBroadcastRevision_ = 0;
        routeDrawPending_ = false;
        lastError_.clear();
    }
    catch (const std::exception&)
    {
        lastError_ = "回滚房间入口失败";
    }
}

bool OnlineLobby::SaveHostAndQuit()
{
    if (!host_ || !flow_ || !adventureStarted_ || setupPhase_)
    {
        lastError_ = "当前没有可保存的联机冒险";
        return false;
    }
    OnlineAdventureSavePoint point;
    if (!flow_->CaptureSavePoint(point))
    {
        lastError_ = "当前阶段无法保存，请完成当前选择后再试";
        return false;
    }
    if (point.completed)
    {
        lastError_ = "冒险已结束，无需保存";
        return false;
    }
    OnlineHostSave save;
    save.room = hostRoomId_;
    save.runId = host_->RunId();
    save.seed = runSeed_;
    save.roomName = hostRoomName_;
    save.hostName = hostName_;
    save.preferredTcpPort = host_->Port();
    save.completed = false;
    save.atRoomEntry = point.atRoomEntry;
    save.savePhase = point.savePhase;
    save.roomType = point.roomType;
    save.battleSeed = point.battleSeed;
    save.nextBattleId = point.nextBattleId;
    save.randomDraws = point.randomDraws;
    save.stage = point.stage;
    save.current = point.current;
    save.visited = point.visited;
    save.checkpointBytes = point.checkpoint;
    const OnlineAdventureView view = flow_->View();
    const protocol::RoomState room = host_->CurrentRoom();
    for (const protocol::RoomPlayer& player : room.players)
    {
        OnlineSeatSave seat;
        seat.player = player.player;
        seat.isHost = player.isHost;
        seat.displayName = player.displayName;
        if (!player.isHost)
        {
            seat.credential = host_->PlayerCredential(player.player);
        }
        for (const OnlinePlayerAdventureView& pv : view.players)
        {
            if (pv.player == static_cast<std::uint64_t>(player.player))
            {
                seat.character = pv.character;
            }
        }
        save.seats.push_back(std::move(seat));
    }
    if (save.seats.empty())
    {
        OnlineSeatSave seat;
        seat.player = protocol::kHostPlayer;
        seat.isHost = true;
        seat.displayName = hostName_;
        save.seats.push_back(std::move(seat));
    }
    std::string error;
    if (!WriteHostSave(save, HostSavePath(saveDirectory_), &error))
    {
        lastError_ = "保存多人存档失败：" + error;
        return false;
    }
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "host save written");
#endif
    host_->PauseAndCloseGuests(protocol::RoomPauseReason::HostSavedAndQuit);
    StopHost();
    lastError_.clear();
    return true;
}

bool OnlineLobby::RestoreHostFromSave(const RoomDiscoveryConfig& config)
{
    if (host_)
    {
        lastError_ = "房主房间已经创建";
        return false;
    }
    OnlineHostSave save;
    std::string error;
    if (!ReadHostSave(save, HostSavePath(saveDirectory_), &error))
    {
        lastError_ = "没有可恢复的多人存档：" + error;
        return false;
    }
    if (save.completed)
    {
        lastError_ = "多人存档对应的冒险已经结束";
        return false;
    }
    const std::string encoded(save.checkpointBytes.begin(), save.checkpointBytes.end());
    auto decoded = cts::content::DecodeAdventure(encoded);
    if (!decoded)
    {
        lastError_ = "冒险进度存档无效";
        return false;
    }
    auto core = std::make_unique<AdventureRunBattleCore>();
    adventureCore_ = core.get();
    if (!StartHostInternal(save.roomName, save.hostName, std::move(core), save.room, config,
                           save.preferredTcpPort, save.runId))
    {
        adventureCore_ = nullptr;
        return false;
    }
    try
    {
        hostRun_ = std::make_unique<cts::content::AdventureRun>(std::move(*decoded));
        hostAdventure_ = std::make_unique<AdventureRunHost>(*hostRun_, host_->RunId());
        adventureCore_->SetRun(*hostRun_);
        flow_ = std::make_unique<OnlineAdventureFlow>(*hostRun_, save.seed);
        flow_->Initialize();
    }
    catch (const std::exception&)
    {
        lastError_ = "恢复冒险失败";
        StopHost();
        adventureCore_ = nullptr;
        return false;
    }
    runSeed_ = save.seed;
    hostName_ = save.hostName;
    hostRoomName_ = save.roomName;
    hostRoomId_ = save.room;
    adventureStarted_ = true;
    setupPhase_ = false;
    setup_.reset();
    setupRevision_ = 0;
    pendingGuestActions_.clear();
    lastGuestJoined_ = false;
    lastSetupRequest_.fill(0);
    lastFlowRequest_.fill(0);
    hasBroadcastRevision_ = false;
    lastBroadcastRevision_ = 0;
    routeDrawPending_ = false;
    OnlineAdventureSavePoint point;
    point.atRoomEntry = save.atRoomEntry;
    point.savePhase = save.savePhase;
    point.roomType = save.roomType;
    point.battleSeed = save.battleSeed;
    point.nextBattleId = save.nextBattleId;
    point.randomDraws = save.randomDraws;
    point.stage = save.stage;
    point.current = save.current;
    point.visited = save.visited;
    point.checkpoint = save.checkpointBytes;
    flow_->RestoreSavePoint(point);
    for (const OnlineSeatSave& seat : save.seats)
    {
        if (!seat.isHost)
        {
            host_->RestorePlayerSeat(seat.player, seat.displayName, seat.credential);
        }
    }
    RefreshActiveSeats();
    // HostSession can arm a recovery battle only after the saved guest seat is
    // reserved. Without a reservation, leave the fight queued in the flow.
    if (point.atRoomEntry && host_->Resumable())
    {
        const auto restored = flow_->TakePendingBattle();
        if (!restored ||
            !host_->ArmPendingRestoredBattle(hostAdventure_->MakeRoomCheckpoint(save.battleSeed),
                                             hostAdventure_->MakeRestoreFactory(save.battleSeed),
                                             *restored))
        {
            StopHost();
            lastError_ = "恢复房间战斗失败";
            return false;
        }
    }
    host_->SetAdventureHandler(
        [this](protocol::PlayerId player, const std::vector<std::uint8_t>& payload)
        {
            pendingGuestActions_.emplace_back(player, payload);
        });
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "host save restored");
#endif
    lastError_.clear();
    return true;
}

void OnlineLobby::StopHost()
{
#if defined(__ANDROID__)
    if (host_)
    {
        __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "host stopped");
    }
#endif
    presentedHostCardNotices_ = 0;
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
    lastSettledHostBattle_.reset();
    hostName_.clear();
    hostRoomName_.clear();
    hostRoomId_ = 0;
    activeSeats_.clear();
    lastSetupRequest_.fill(0);
    lastFlowRequest_.fill(0);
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
    if (state.phase != protocol::RoomPhase::Lobby || state.players.size() < 2) return false;
    for (const auto& player : state.players)
    {
        if (!player.connected || !player.ready) return false;
    }
    return true;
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
        lastError_ = "需要所有在场玩家准备后才能开始冒险";
        return false;
    }
    if (adventureStarted_)
    {
        lastError_ = "冒险已经开始";
        return false;
    }
    RefreshActiveSeats();
    if (activeSeats_.size() < 2) return false;
    host_->LockJoins();
    for (const auto player : activeSeats_)
    {
        if (player == protocol::kHostPlayer) continue;
        (void)host_->TakeGuestSavedQuit(player);
        (void)host_->TakeGuestLeft(player);
    }
    ResetGuestRequestTracking();
    adventureStarted_ = true;
    setupPhase_ = true;
    setup_ = std::make_unique<HostSetupState>();
    setup_->seats[0].random.engine.seed(runSeed_ ^ 0xC0FFEE123456789ULL);
    for (std::size_t i = 1; i < 4; ++i)
        setup_->seats[i].random.engine.seed(runSeed_ ^ (0x9E3779B97F4A7C15ULL + (i - 1)));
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

std::size_t OnlineLobby::PresentedCardNoticeCount() const
{
    return HostAdventureStarted() ? presentedHostCardNotices_ : presentedGuestCardNotices_;
}

void OnlineLobby::MarkCardNoticePresented(std::size_t index)
{
    auto& count = HostAdventureStarted() ? presentedHostCardNotices_ : presentedGuestCardNotices_;
    if (index == count) ++count;
}

bool OnlineLobby::SubmitAdventureAction(OnlineAdventureAction action)
{
    if (host_ && adventureStarted_)
    {
        bool applied = false;
        if (setupPhase_)
        {
            applied = ApplySetupAction(0, action);
        }
        else if (flow_)
        {
            applied = flow_->Apply(cts::battle::PlayerId{1}, action);
        }
        ProcessHostAdventure();
        return applied;
    }
    if (GuestJoined() && guestViewValid_)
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

bool OnlineLobby::TrySettleHostBattle()
{
    if (!host_ || !hostAdventure_ || !hostClient_ || !hostRun_ || !flow_ ||
        flow_->Phase() != OnlineAdventurePhase::Battle || host_->Completed() ||
        host_->BattleRunning() || host_->ActiveBattle() || host_->PendingRestoredBattle() ||
        host_->CurrentRoom().phase != protocol::RoomPhase::Lobby)
    {
        return false;
    }
    // Only a normal terminal dispatch leaves the current network setup in the
    // lobby. Stops clear it; a reconnect may have installed a newer battle ID.
    const auto& setup = host_->CurrentSetup();
    const auto& started = hostRun_->StartedSetup();
    if (!setup || !started || setup->battle != ToProtocol(started->battle) ||
        setup->battle == lastSettledHostBattle_)
    {
        return false;
    }
    const auto published = hostClient_->latestSnapshot();
    if (!published || published->stamp.battle != started->battle || !published->outcome)
    {
        return false;
    }
    // The display cache can still contain a superseded frame. Require a genuine
    // outcome at the same authoritative version before committing the run.
    using cts::battle::BattleOutcome;
    using cts::battle::BattlePhase;
    const auto terminal = hostRun_->Snapshot();
    if (terminal.stamp.battle != started->battle || terminal.stamp.version != published->stamp.version ||
        terminal.outcome != published->outcome ||
        !((terminal.outcome == BattleOutcome::Victory && terminal.phase == BattlePhase::Victory) ||
          (terminal.outcome == BattleOutcome::Defeat && terminal.phase == BattlePhase::Defeat)))
    {
        return false;
    }
    if (!flow_->OnBattleFinished(hostAdventure_->Finish()))
    {
        lastError_ = "战斗结算失败";
        return false;
    }
    lastSettledHostBattle_ = setup->battle;
    lastError_.clear();
    return true;
}

bool OnlineLobby::FinishAdventureBattle()
{
    if (!host_ || !flow_ || !adventureStarted_)
    {
        lastError_ = "尚未在联机冒险中";
        return false;
    }
    if (const auto& setup = host_->CurrentSetup(); setup && setup->battle == lastSettledHostBattle_)
    {
        lastError_.clear();
        return true;
    }
    if (!TrySettleHostBattle())
    {
        lastError_ = "战斗结算失败";
        return false;
    }
    RefreshHostBattleStatistics();
    BroadcastHostAdventureState();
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
    RefreshHostBattleStatistics();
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
        if (!discoveryClient_->LastError().empty())
        {
            lastError_ = "搜索失败，请尝试手动直连：" + discoveryClient_->LastError();
        }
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
    // 已处理的拒绝回执保留给界面读取，避免每帧重复清理存档。
    if (guestDisconnected_ && !session->JoinAccepted())
    {
        return;
    }
    bool joinedNow = false;
    if (session->JoinAccepted() && !guestJoinedSeen_)
    {
        guestJoinedSeen_ = true;
        joinedNow = true;
        guestRoomPaused_ = false;
        if (static_cast<std::uint64_t>(session->JoinRunId()) != 0)
        {
            guestRunId_ = session->JoinRunId();
        }
        if (session->JoinResumed())
        {
            if (guestCredential_.empty())
            {
                OnlineGuestSave saved;
                if (ReadMatchingGuestSave(lastGuestRoom_, guestRunId_, saved))
                {
                    guestCredential_ = saved.credential;
                }
            }
            guestReadyOnJoin_ = true;
        }
        else
        {
            if (!session->IssuedCredential().empty())
            {
                guestCredential_ = session->IssuedCredential();
            }
            guestReadyOnJoin_ = false;
        }
#if defined(__ANDROID__)
        __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "guest joined resumed=%d", session->JoinResumed());
#endif
        lastError_.clear();
        PersistGuestSave();
    }
    protocol::RoomPausedNotice paused;
    if (guest_->TakeRoomPaused(paused))
    {
        // Join acceptance and pause can be delivered together before EOF.
        guestRoomPaused_ = true;
        guestReadyOnJoin_ = false;
        lastError_ = "房主已保存并退出，房间暂时关闭";
    }
    if (!session->JoinAccepted())
    {
        const protocol::JoinRejectReason reason = session->JoinReason();
        if (reason != protocol::JoinRejectReason::None)
        {
            guestDisconnected_ = true;
            std::string message;
            if (ParseJoinRejected(reason, message))
            {
                lastError_ = message;
            }
#if defined(__ANDROID__)
            __android_log_print(ANDROID_LOG_WARN, "CTS_NET", "join rejected reason=%d",
                                static_cast<int>(reason));
#endif
            if (reason == protocol::JoinRejectReason::InvalidCredential ||
                reason == protocol::JoinRejectReason::RoomExpired ||
                reason == protocol::JoinRejectReason::RoomCompleted)
            {
                ForgetGuestSave();
            }
            return;
        }
        if (!session->Connected() || std::chrono::steady_clock::now() >= joinDeadline_)
        {
            lastError_ = session->Connected() ? "房主响应超时，请重试" :
                         "加入前连接已关闭，请检查房间和游戏版本";
            guest_.reset();
            guestDisconnected_ = true;
            return;
        }
    }
    bool receivedView = false;
    std::uint64_t revision = 0;
    std::vector<std::uint8_t> payload;
    while (session->JoinAccepted() && session->TakeAdventureState(revision, payload))
    {
        OnlineAdventureView decoded;
        if (DecodeOnlineAdventureView(payload, decoded) && decoded.revision == revision)
        {
            guestView_ = std::move(decoded);
            guestViewValid_ = true;
            receivedView = true;
        }
    }
    if (guestJoinedSeen_ && !session->Connected())
    {
#if defined(__ANDROID__)
        if (!guestDisconnected_)
        {
            __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "guest disconnected");
        }
#endif
        guestDisconnected_ = true;
        guestReadyOnJoin_ = false;
        if (!guestRoomPaused_)
        {
            lastError_ = "与房主的连接已断开";
        }
    }
    else if (session->JoinAccepted())
    {
        guestDisconnected_ = false;
        if (joinedNow && guestReadyOnJoin_)
        {
            guestReadyOnJoin_ = false;
            guest_->SendReady(true);
        }
    }
    // A settled view is sufficient even without a battle snapshot. A battle
    // frame alone must neither archive the run nor retire its reconnect save.
    if (receivedView)
    {
        const auto outcome = TerminalOutcome(guestView_);
        const bool completed = outcome && (!guestView_.statistics ||
            (!guestView_.statistics->active && guestView_.statistics->outcome == outcome));
        PublishTerminalHistory(guestView_);
        if (completed)
        {
            ForgetGuestSave();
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
    pendingJoinRunId_ = room.runId;
    pendingJoinRoomName_ = room.roomName;
    pendingJoinHostName_ = room.hostName;
    const bool joined = JoinDirect(room.hostAddress, room.tcpPort, room.room);
    pendingJoinRunId_ = {};
    pendingJoinRoomName_.clear();
    pendingJoinHostName_.clear();
    return joined;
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
    OnlineGuestSave saved;
    const bool hasRunHint = static_cast<std::uint64_t>(pendingJoinRunId_) != 0;
    const bool foundSaved = ReadMatchingGuestSave(room, pendingJoinRunId_, saved);
    // A direct join may target a freshly created room that reuses an old room id.
    // Without the discovery run id, reuse a save only when the endpoint also
    // matches the host recorded in that save. ReconnectGuest and discovery joins
    // retain their explicit run identity.
    const bool sameSavedEndpoint = foundSaved &&
                                   saved.lastHostAddress == address &&
                                   saved.lastTcpPort == port;
    const bool useSaved = foundSaved && (hasRunHint || sameSavedEndpoint);
    const std::string roomNameHint =
        pendingJoinRoomName_.empty() ? (useSaved ? saved.roomName : std::string{})
                                     : pendingJoinRoomName_;
    const std::string hostNameHint =
        pendingJoinHostName_.empty() ? (useSaved ? saved.hostName : std::string{})
                                     : pendingJoinHostName_;
    ResetGuestSession(true, false);
    lastGuestAddress_ = address;
    lastGuestPort_ = port;
    lastGuestRoom_ = room;
    guestSaveRoomName_ = roomNameHint;
    guestSaveHostName_ = hostNameHint;
    std::string credential;
    if (useSaved)
    {
        credential = saved.credential;
        guestDisplayName_ = saved.displayName;
        guestRunId_ = saved.runId;
        guestCredential_ = saved.credential;
    }
    else
    {
        guestCredential_.clear();
        guestRunId_ = {};
    }
    if (guestDisplayName_.empty())
    {
        guestDisplayName_ = "Guest";
    }
    std::string connectError;
    auto client = std::make_unique<GuestBattleClient>(address, port, room,
                                                      guestDisplayName_, 2000, &connectError);
    if (client->Valid() && !credential.empty())
    {
        client->SetCredential(credential);
    }
    if (!client->Valid() || !client->StartJoin())
    {
        lastError_ = "无法连接房主：" + (connectError.empty() ? client->LastError() : connectError);
        return false;
    }
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "joining %s:%u room=%llu",
                        address.c_str(), port, static_cast<unsigned long long>(room));
#endif
    guest_ = std::move(client);
    joinDeadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(5);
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

void OnlineLobby::ResetGuestSession(bool notifyHost, bool forgetSave)
{
    if (guest_)
    {
        if (notifyHost && guest_->Connected() && guestJoinedSeen_)
        {
            guest_->LeaveRoom(protocol::LeaveRoomReason::Left);
            guest_->Poll();
        }
        guest_.reset();
    }
    if (discoveryClient_)
    {
        discoveryClient_->Stop();
        discoveryClient_.reset();
    }
    if (forgetSave)
    {
        DeleteGuestSave(GuestSavePath(saveDirectory_));
        guestCredential_.clear();
        guestRunId_ = {};
        guestSaveRoomName_.clear();
        guestSaveHostName_.clear();
    }
    guestJoinedSeen_ = false;
    guestView_ = OnlineAdventureView{};
    guestViewValid_ = false;
    presentedGuestCardNotices_ = 0;
    nextAdventureRequest_ = 1;
    lastGuestAddress_.clear();
    lastGuestPort_ = 0;
    lastGuestRoom_ = 0;
    guestReadyOnJoin_ = false;
    guestDisconnected_ = false;
    guestRoomPaused_ = false;
}

void OnlineLobby::LeaveGuest()
{
    // Keep the historical local-close behavior. The host must observe this as
    // a transport disconnect so an in-battle room can reserve the seat and
    // prepare its recovery battle. SaveGuestAndQuit sends the explicit
    // SavedAndQuit protocol request when a graceful departure is intended.
    ResetGuestSession(false, false);
    lastError_.clear();
}

bool OnlineLobby::ReadMatchingGuestSave(protocol::RoomId room, protocol::RunId runIdHint,
                                        OnlineGuestSave& out) const
{
    if (room == 0)
    {
        return false;
    }
    OnlineGuestSave save;
    if (!ReadGuestSave(save, GuestSavePath(saveDirectory_)))
    {
        return false;
    }
    if (save.room != room)
    {
        return false;
    }
    if (static_cast<std::uint64_t>(runIdHint) != 0 && save.runId != runIdHint)
    {
        return false;
    }
    out = std::move(save);
    return true;
}

/***************************************************************************
  函数名称：PersistGuestSave
  功    能：将访客席位及原房间地址保存到私有目录。
  输入参数：无。
  返 回 值：存档成功返回 true。
  说    明：错误信息不包含重连凭证。
 ***************************************************************************/
bool OnlineLobby::PersistGuestSave()
{
    if (guestCredential_.empty() || lastGuestRoom_ == 0 || static_cast<std::uint64_t>(guestRunId_) == 0 ||
        lastGuestAddress_.empty() || lastGuestPort_ == 0)
    {
        lastError_ = "访客身份或房间地址不完整";
        return false;
    }
    OnlineGuestSave save;
    save.room = lastGuestRoom_;
    save.runId = guestRunId_;
    save.roomName = guestSaveRoomName_;
    save.hostName = guestSaveHostName_;
    save.displayName = guestDisplayName_;
    save.player = guest_ ? guest_->Self() : protocol::PlayerId{protocol::kGuestPlayer};
    if (static_cast<std::uint64_t>(save.player) == 0)
    {
        save.player = protocol::kGuestPlayer;
    }
    save.credential = guestCredential_;
    save.lastHostAddress = lastGuestAddress_;
    save.lastTcpPort = lastGuestPort_;
    std::string error;
    if (!WriteGuestSave(save, GuestSavePath(saveDirectory_), &error))
    {
        lastError_ = "写入访客存档失败：" + error;
#if defined(__ANDROID__)
        __android_log_print(ANDROID_LOG_WARN, "CTS_NET", "guest save failed");
#endif
        return false;
    }
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "guest save written");
#endif
    return true;
}

bool OnlineLobby::SaveGuestAndQuit()
{
    if (!GuestJoined())
    {
        lastError_ = "尚未加入房间，无法保存退出";
        return false;
    }
    if (guestCredential_.empty())
    {
        lastError_ = "缺少重连凭证，无法保存退出";
        return false;
    }
    // 先确认凭证已落盘，再通知房主释放连接，写入失败时允许重试。
    if (!PersistGuestSave())
    {
        return false;
    }
    if (!guest_->LeaveRoom(protocol::LeaveRoomReason::SavedAndQuit))
    {
        lastError_ = "发送保存退出请求失败";
        return false;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    while (std::chrono::steady_clock::now() < deadline)
    {
        // The terminal adventure view may be queued ahead of the leave ack.
        // Process it before persisting (or clearing) the guest's resume state.
        PollGuest();
        if (!guest_ || guest_->LeaveAcked() || !guest_->Connected())
        {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ResetGuestSession(false, false);
    lastError_.clear();
    return true;
}

bool OnlineLobby::ResumeGuestFromSave()
{
    OnlineGuestSave save;
    std::string error;
    if (!ReadGuestSave(save, GuestSavePath(saveDirectory_), &error))
    {
        lastError_ = "没有可恢复的访客存档：" + error;
        return false;
    }
    if (save.lastHostAddress.empty() || save.lastTcpPort == 0)
    {
        lastError_ = "访客存档缺少房主地址，无法重连";
        return false;
    }
    pendingJoinRunId_ = save.runId;
    pendingJoinRoomName_ = save.roomName;
    pendingJoinHostName_ = save.hostName;
    const bool joined = JoinDirect(save.lastHostAddress, save.lastTcpPort, save.room);
    pendingJoinRunId_ = {};
    pendingJoinRoomName_.clear();
    pendingJoinHostName_.clear();
    return joined;
}

bool OnlineLobby::ForgetGuestSave()
{
    DeleteGuestSave(GuestSavePath(saveDirectory_));
    guestCredential_.clear();
    guestRunId_ = {};
    guestSaveRoomName_.clear();
    guestSaveHostName_.clear();
    return true;
}

bool OnlineLobby::GuestRoomPaused() const
{
    return guestRoomPaused_;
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
    return guest_ && guest_->Connected() && guest_->JoinAccepted();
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
    if (!GuestJoined() || !guest_->ActiveBattle().has_value())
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
    if (guestCredential_.empty())
    {
        OnlineGuestSave saved;
        if (ReadMatchingGuestSave(lastGuestRoom_, protocol::RunId{}, saved))
        {
            guestCredential_ = saved.credential;
            guestRunId_ = saved.runId;
            if (!saved.displayName.empty())
            {
                guestDisplayName_ = saved.displayName;
            }
        }
    }
    guestJoinedSeen_ = false;
    guestDisconnected_ = false;
    guestRoomPaused_ = false;
    guestReadyOnJoin_ = true;
    std::string connectError;
    auto client = std::make_unique<GuestBattleClient>(lastGuestAddress_, lastGuestPort_,
                                                      lastGuestRoom_, guestDisplayName_, 2000,
                                                      &connectError);
    if (client->Valid() && !guestCredential_.empty())
    {
        client->SetCredential(guestCredential_);
    }
    if (!client->Valid() || !client->StartJoin())
    {
        guestDisconnected_ = true;
        guestReadyOnJoin_ = false;
        lastError_ = "重新连接失败：" + (connectError.empty() ? client->LastError() : connectError);
        return false;
    }
    guest_ = std::move(client);
    joinDeadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    lastError_.clear();
    return true;
}

void OnlineLobby::SetTerminalHistorySink(std::function<void(const cts::content::RunStatistics&)> sink)
{
    terminalHistorySink_ = std::move(sink);
}

void OnlineLobby::Poll()
{
    PollHost();
    PollGuest();
}

void OnlineLobby::CloseAll()
{
    StopHost();
    ResetGuestSession(false, false);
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
    case protocol::JoinRejectReason::InvalidCredential:
        message = "重连凭证无效，无法恢复原席位";
        return true;
    case protocol::JoinRejectReason::SeatOccupied:
        message = "该房间的访客席位已被占用";
        return true;
    case protocol::JoinRejectReason::RoomExpired:
        message = "原房间已不存在或已结束";
        return true;
    case protocol::JoinRejectReason::RoomCompleted:
        message = "该房间冒险已结束";
        return true;
    case protocol::JoinRejectReason::None:
        return false;
    }
    return false;
}

} // namespace cts::network
