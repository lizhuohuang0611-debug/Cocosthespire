#include "Network/HostSession.h"

#include <algorithm>
#include <tuple>
#include <type_traits>
#include <utility>

#include "Network/ReconnectCredential.h"
#include "Protocol/Codec.h"

namespace cts::network
{
namespace
{
void LimitChoiceToSeat(protocol::ChoiceView& choice, protocol::PlayerId seat)
{
    if (choice.owner == seat) return;
    choice.cardOptions.clear();
    auto& options = choice.options;
    options.erase(std::remove_if(options.begin(), options.end(), [](const auto& option) {
        return std::holds_alternative<protocol::CardInstanceId>(option);
    }), options.end());
}

protocol::BattleSnapshot SnapshotForSeat(protocol::BattleSnapshot snapshot, protocol::PlayerId seat,
                                         const IBattleCore& core, bool current)
{
    if (snapshot.pendingChoice) LimitChoiceToSeat(*snapshot.pendingChoice, seat);
    snapshot.privatePiles.reset();
    if (!current || std::none_of(snapshot.players.begin(), snapshot.players.end(),
        [seat](const auto& player) { return player.player == seat; })) return snapshot;
    auto& view = snapshot.privatePiles.emplace();
    view.owner = seat;
    const auto project = [&](protocol::CardZone zone, auto& faces) {
        const auto cards = core.PileCards(seat, zone);
        faces.reserve(cards.size());
        for (const auto& card : cards)
            faces.push_back({card.definition, card.upgraded, card.energyCost, card.infection,
                             card.inky, card.addedKeywords, card.replay});
        // All ties are visually identical. Do not use an instance ID even as a tiebreaker.
        const auto key = [](const auto& face) {
            return std::tie(face.definition, face.upgraded, face.energyCost, face.infection,
                            face.inky, face.addedKeywords, face.replay);
        };
        std::sort(faces.begin(), faces.end(), [&](const auto& l, const auto& r) { return key(l) < key(r); });
    };
    project(protocol::CardZone::Draw, view.draw);
    project(protocol::CardZone::Discard, view.discard);
    project(protocol::CardZone::Exhaust, view.exhaust);
    return snapshot;
}

protocol::BattleFrame FrameForSeat(const protocol::BattleFrame& frame, protocol::PlayerId seat,
                                   const IBattleCore& core, bool current)
{
    protocol::BattleFrame projected{SnapshotForSeat(frame.snapshot, seat, core, current), frame.events};
    for (auto& event : projected.events)
    {
        if (auto* choice = std::get_if<protocol::ChoiceRequestedEvent>(&event.data))
            LimitChoiceToSeat(choice->choice, seat);
        if (auto* changes = std::get_if<protocol::PrivateCardChangeEvent>(&event.data))
        {
            auto& outcomes = changes->outcomes;
            outcomes.erase(std::remove_if(outcomes.begin(), outcomes.end(), [&](const auto& change) {
                return change.player != seat;
            }), outcomes.end());
        }
    }
    return projected;
}
}

HostSession::HostSession(TcpSocket listener, protocol::RoomId room, std::string hostName,
                         std::unique_ptr<IBattleCore> core, protocol::RunId runId)
    : listener_(std::move(listener)),
      core_(std::move(core)),
      room_(room, hostName, protocol::kHostPlayer, protocol::kGuestPlayer, 4),
      roomId_(room),
      runId_(runId)
{
}

HostSession::~HostSession()
{
    Close();
}

protocol::RoomId HostSession::Room() const
{
    return roomId_;
}

protocol::RunId HostSession::RunId() const
{
    return runId_;
}

std::uint16_t HostSession::Port() const
{
    return listener_.LocalPort();
}

bool HostSession::Resumable() const
{
    return !completed_ && room_.HasGuest() && !room_.GuestConnected();
}

const std::string& HostSession::GuestCredential() const
{
    return room_.GuestCredential();
}

void HostSession::RestoreGuestSeat(const std::string& displayName,
                                   const std::string& credential)
{
    room_.RestoreGuest(displayName, credential);
}

bool HostSession::ArmPendingRestoredBattle(const protocol::RoomCheckpoint& checkpoint,
                                           RestoreBattleFactory restoreFactory,
                                           protocol::BattleId fresh)
{
    if (!restoreFactory || room_.Phase() != protocol::RoomPhase::Lobby || !room_.HasGuest())
    {
        return false;
    }
    checkpoint_ = checkpoint;
    hasCheckpoint_ = true;
    restoreFactory_ = std::move(restoreFactory);
    pendingRestoredSetup_ = restoreFactory_(checkpoint_, fresh);
    return true;
}

void HostSession::PauseAndCloseGuests(protocol::RoomPauseReason reason)
{
    if (guest_.has_value() && guestJoined_)
    {
        protocol::RoomPausedNotice notice;
        notice.reason = reason;
        notice.room = roomId_;
        notice.runId = runId_;
        guest_->Send(protocol::Message{notice});
    }
    if (guest_.has_value())
    {
        guest_->Close();
        guest_.reset();
    }
    guestJoined_ = false;
    for (std::size_t i = 0; i < extraGuests_.size(); ++i)
    {
        if (extraGuests_[i].has_value() && extraGuestJoined_[i])
        {
            protocol::RoomPausedNotice notice;
            notice.reason = reason;
            notice.room = roomId_;
            notice.runId = runId_;
            extraGuests_[i]->Send(protocol::Message{notice});
        }
        if (extraGuests_[i].has_value()) extraGuests_[i]->Close();
        extraGuests_[i].reset();
        extraGuestJoined_[i] = false;
    }
    guestSavedQuit_ = false;
    guestLeft_ = false;
}

bool HostSession::TakeGuestSavedQuit()
{
    const bool value = guestSavedQuit_;
    guestSavedQuit_ = false;
    return value;
}

bool HostSession::TakeGuestLeft()
{
    const bool value = guestLeft_;
    guestLeft_ = false;
    return value;
}

void HostSession::MarkCompleted()
{
    completed_ = true;
}

bool HostSession::Completed() const
{
    return completed_;
}

void HostSession::SetAdventureHandler(
    std::function<void(protocol::PlayerId, const std::vector<std::uint8_t>&)> handler)
{
    adventureHandler_ = std::move(handler);
}

bool HostSession::SendAdventureState(std::uint64_t revision,
                                     const std::vector<std::uint8_t>& payload)
{
    if (!guestJoined_ || !guest_.has_value())
    {
        return false;
    }
    protocol::AdventureStateMessage message;
    message.revision = revision;
    message.payload = payload;
    bool sent = guest_->Send(protocol::Message{message});
    for (std::size_t i = 0; i < extraGuests_.size(); ++i)
        if (extraGuestJoined_[i] && extraGuests_[i].has_value()) sent = extraGuests_[i]->Send(protocol::Message{message}) && sent;
    return sent;
}

bool HostSession::SetLocalReady(bool ready)
{
    if (room_.SetReady(protocol::kHostPlayer, ready) != RoomError::None)
    {
        return false;
    }
    BroadcastRoomState();
    TryLaunchPendingRestoredBattle();
    return true;
}

protocol::CommandId HostSession::SubmitLocal(const protocol::BattleViewStamp& observed,
                                             const protocol::BattleCommand& command)
{
    if (!battleRunning_ || !activeBattle_.has_value())
    {
        return protocol::CommandId{0};
    }
    protocol::CommandEnvelope envelope;
    envelope.observed = observed;
    envelope.claimedPlayer = protocol::kHostPlayer;
    envelope.id = nextLocalCommandId_;
    envelope.clientSequence = nextLocalSequence_;
    envelope.command = command;
    nextLocalCommandId_ = protocol::CommandId{static_cast<std::uint64_t>(nextLocalCommandId_) + 1};
    ++nextLocalSequence_;
    localEnvelopes_[static_cast<std::uint64_t>(envelope.id)] = envelope;
    const protocol::BattleUpdate update = core_->Submit(protocol::kHostPlayer, envelope);
    for (const protocol::CommandResult& result : update.results)
    {
        if (result.key.player != protocol::kHostPlayer || result.key.id != envelope.id ||
            result.key.battle != envelope.observed.battle)
        {
            continue;
        }
        if (result.nextExpectedSequence != 0)
        {
            nextLocalSequence_ = result.nextExpectedSequence;
        }
        else
        {
            // 身份或战斗校验失败时核心未消费序号，本地序号回退以便下一条命令复用。
            nextLocalSequence_ = envelope.clientSequence;
        }
    }
    Dispatch(update);
    return envelope.id;
}

bool HostSession::ResendLocal(protocol::CommandId id)
{
    const auto found = localEnvelopes_.find(static_cast<std::uint64_t>(id));
    if (found == localEnvelopes_.end() || !core_)
    {
        return false;
    }
    const protocol::BattleUpdate update = core_->Submit(protocol::kHostPlayer, found->second);
    Dispatch(update);
    return true;
}

bool HostSession::StartBattleLocal(const protocol::BattleSetup& setup,
                                   const protocol::RoomCheckpoint& checkpoint,
                                   RestoreBattleFactory restoreFactory)
{
    if (room_.BeginStart() != RoomError::None)
    {
        return false;
    }
    checkpoint_ = checkpoint;
    hasCheckpoint_ = true;
    restoreFactory_ = std::move(restoreFactory);
    pendingRestoredSetup_.reset();
    nextLocalSequence_ = 1;
    localEnvelopes_.clear();
    return LaunchBattle(setup);
}

bool HostSession::StartAdventureBattleLocal(const protocol::BattleSetup& setup,
                                             const protocol::RoomCheckpoint& checkpoint,
                                             RestoreBattleFactory restoreFactory)
{
    if (room_.Phase() != protocol::RoomPhase::Lobby || !room_.HasGuest())
    {
        return false;
    }
    const RoomError hostReady = room_.SetReady(protocol::kHostPlayer, true);
    if (hostReady != RoomError::None && hostReady != RoomError::AlreadyReady)
    {
        return false;
    }
    for (std::uint64_t id = 2; id <= 4; ++id)
    {
        const RoomError guestReady = room_.SetReady(protocol::PlayerId{id}, true);
        if (guestReady != RoomError::None && guestReady != RoomError::AlreadyReady) return false;
    }
    return StartBattleLocal(setup, checkpoint, std::move(restoreFactory));
}

bool HostSession::RestartBattleLocal(const protocol::BattleSetup& setup,
                                     const protocol::RoomCheckpoint& checkpoint,
                                     RestoreBattleFactory restoreFactory)
{
    if (room_.Phase() != protocol::RoomPhase::InBattle || !battleRunning_ ||
        !activeBattle_.has_value() || !core_)
    {
        return false;
    }
    const protocol::BattleId oldBattle = *activeBattle_;
    protocol::BattleUpdate stopped = core_->Abort(oldBattle, protocol::BattleStopReason::RoomAborted);
    if (!stopped.stopped.has_value())
    {
        stopped.stopped = protocol::BattleStopReason::RoomAborted;
    }
    Dispatch(stopped);
    if (room_.SetReady(protocol::kHostPlayer, true) != RoomError::None)
    {
        return false;
    }
    for (std::uint64_t id = 2; id <= 4; ++id)
        if (room_.SetReady(protocol::PlayerId{id}, true) != RoomError::None) return false;
    return StartBattleLocal(setup, checkpoint, std::move(restoreFactory));
}

void HostSession::InjectLocalUpdate(const protocol::BattleUpdate& update)
{
    Dispatch(update);
}

bool HostSession::LaunchBattle(const protocol::BattleSetup& setup)
{
    if (room_.MarkBattleStarted(setup.battle) != RoomError::None)
    {
        return false;
    }
    // 先由权威核心开场；开场被拒绝时不通知访客开战，房间退回大厅。
    protocol::BattleStartResult result = core_->Start(setup);
    if (result.error.has_value())
    {
        lastError_ = "battle start rejected by core";
        room_.AbortBattle(true);
        BroadcastRoomState();
        return false;
    }
    const protocol::BattleSetup effective = core_->StartedSetup().value_or(setup);
    if (effective.battle != setup.battle)
    {
        lastError_ = "authoritative setup battle mismatch";
        core_->Abort(setup.battle, protocol::BattleStopReason::RoomAborted);
        room_.AbortBattle(true);
        BroadcastRoomState();
        return false;
    }
    activeBattle_ = effective.battle;
    currentSetup_ = effective;
    battleRunning_ = true;
    if (guestJoined_ && guest_.has_value())
    {
        protocol::StartBattleMessage start;
        start.setup = effective;
        start.setup.seed = 0;
        for (auto& player : start.setup.players)
            if (player.player != protocol::kGuestPlayer) player.permanentDeck.clear();
        start.map = core_->StartedMap();
        // A core may omit its display projection. Do not lose the setup if it returns malformed data.
        if (start.map && !protocol::IsValidBattleMap(*start.map))
        {
            start.map.reset();
        }
        SendToGuest(protocol::Message{std::move(start)});
    }
    for (std::size_t i = 0; i < extraGuests_.size(); ++i)
    {
        if (!extraGuestJoined_[i] || !extraGuests_[i].has_value()) continue;
        protocol::StartBattleMessage start;
        start.setup = effective;
        start.setup.seed = 0;
        for (auto& player : start.setup.players)
            if (player.player != protocol::PlayerId{static_cast<std::uint64_t>(i + 3)}) player.permanentDeck.clear();
        start.map = core_->StartedMap();
        extraGuests_[i]->Send(protocol::Message{std::move(start)});
    }
    BroadcastRoomState();
    Dispatch(result.update);
    return true;
}

void HostSession::TryLaunchPendingRestoredBattle()
{
    if (pendingRestoredSetup_.has_value() && room_.CanStart())
    {
        if (room_.BeginStart() != RoomError::None)
        {
            return;
        }
        const protocol::BattleSetup setup = *pendingRestoredSetup_;
        pendingRestoredSetup_.reset();
        nextLocalSequence_ = 1;
        localEnvelopes_.clear();
        LaunchBattle(setup);
    }
}

void HostSession::Poll()
{
    TcpSocket incoming;
    while (listener_.Accept(incoming))
    {
        FramedConnection connection(std::move(incoming));
        std::size_t freeExtra = extraGuests_.size();
        for (std::size_t i = 0; i < extraGuests_.size(); ++i)
        {
            if (!extraGuests_[i].has_value())
            {
                freeExtra = i;
                break;
            }
        }
        if (!guest_.has_value())
        {
            guest_ = std::move(connection);
            guestJoined_ = false;
        }
        else if (freeExtra < extraGuests_.size())
        {
            extraGuests_[freeExtra] = std::move(connection);
            extraGuestJoined_[freeExtra] = false;
        }
        else
        {
            protocol::JoinRoomResponse response;
            response.accepted = false;
            response.reason = protocol::JoinRejectReason::RoomFull;
            connection.Send(protocol::Message{response});
            // 读出对端已发送的加入请求再关闭，避免带未读数据关闭触发 RST 导致拒绝回执丢失。
            std::vector<protocol::Message> discarded;
            connection.Poll(discarded);
            connection.Close();
        }
        incoming = TcpSocket();
    }

    if (guest_.has_value())
    {
        std::vector<protocol::Message> messages;
        const ConnectionPollStatus status = guest_->Poll(messages);
        for (const protocol::Message& message : messages)
        {
            if (!guest_.has_value())
            {
                break;
            }
            HandleGuestMessage(message);
        }
        if (status != ConnectionPollStatus::Ok && guest_.has_value())
        {
            lastError_ = guest_->LastError();
            HandleGuestDisconnected();
        }
    }
    for (std::size_t i = 0; i < extraGuests_.size(); ++i)
    {
        if (!extraGuests_[i].has_value()) continue;
        std::vector<protocol::Message> messages;
        const ConnectionPollStatus status = extraGuests_[i]->Poll(messages);
        for (const protocol::Message& message : messages)
            if (extraGuests_[i].has_value()) HandleExtraGuestMessage(i, message);
        if (status != ConnectionPollStatus::Ok && extraGuests_[i].has_value())
        {
            lastError_ = extraGuests_[i]->LastError();
            HandleExtraGuestDisconnected(i);
        }
    }
    TryLaunchPendingRestoredBattle();
}

void HostSession::HandleGuestMessage(const protocol::Message& message)
{
    std::visit([this](const auto& value)
    {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, protocol::JoinRoomRequest>)
        {
            protocol::JoinRoomResponse response;
            if (!value.hasRoom || value.room != roomId_)
            {
                response.accepted = false;
                response.reason = protocol::JoinRejectReason::RoomNotFound;
                response.state = room_.Snapshot();
                SendToGuest(protocol::Message{response});
                if (guest_.has_value())
                {
                    guest_->Close();
                    guest_.reset();
                }
                return;
            }
            if (completed_)
            {
                response.accepted = false;
                response.reason = protocol::JoinRejectReason::RoomCompleted;
                response.state = room_.Snapshot();
                SendToGuest(protocol::Message{response});
                if (guest_.has_value())
                {
                    guest_->Close();
                    guest_.reset();
                }
                return;
            }
            const bool hasCredential = !value.credential.empty();
            std::string issued;
            if (!hasCredential)
            {
                issued = GenerateReconnectCredential();
                if (!IsValidReconnectCredential(issued))
                {
                    response.accepted = false;
                    response.reason = protocol::JoinRejectReason::InvalidCredential;
                    response.state = room_.Snapshot();
                    SendToGuest(protocol::Message{response});
                    if (guest_.has_value())
                    {
                        guest_->Close();
                        guest_.reset();
                    }
                    return;
                }
            }
            const JoinOutcome outcome =
                room_.JoinGuest(value.displayName, value.credential, issued);
            response.accepted = outcome.accepted;
            response.reason = outcome.reason;
            response.state = room_.Snapshot();
            response.runId = runId_;
            if (outcome.accepted)
            {
                guestJoined_ = true;
                response.player = protocol::kGuestPlayer;
                response.resumed = outcome.resumed;
                response.issuedCredential = hasCredential ? std::string{} : issued;
                SendToGuest(protocol::Message{response});
                BroadcastRoomState();
                return;
            }
            SendToGuest(protocol::Message{response});
            if (outcome.reason != protocol::JoinRejectReason::InvalidName && guest_.has_value())
            {
                guest_->Close();
                guest_.reset();
                if (guestJoined_)
                {
                    // 已加入的访客重复发送加入请求视为断开连接，走统一的断线处理。
                    HandleGuestDisconnected();
                }
            }
        }
        else if constexpr (std::is_same_v<T, protocol::ReadyRequest>)
        {
            if (!guestJoined_)
            {
                protocol::ProtocolErrorMessage error;
                error.code = 401;
                error.detail = "join room first";
                SendToGuest(protocol::Message{error});
                return;
            }
            const RoomError roomError = room_.SetReady(protocol::kGuestPlayer, value.ready);
            if (roomError != RoomError::None)
            {
                protocol::ProtocolErrorMessage error;
                error.code = 409;
                error.detail = "ready state rejected";
                SendToGuest(protocol::Message{error});
                return;
            }
            BroadcastRoomState();
            TryLaunchPendingRestoredBattle();
        }
        else if constexpr (std::is_same_v<T, protocol::LeaveRoomRequest>)
        {
            if (!guestJoined_)
            {
                protocol::ProtocolErrorMessage error;
                error.code = 401;
                error.detail = "join room first";
                SendToGuest(protocol::Message{error});
                return;
            }
            protocol::LeaveRoomAck ack;
            ack.accepted = true;
            SendToGuest(protocol::Message{ack});
            const bool inBattle =
                battleRunning_ && activeBattle_.has_value() &&
                room_.Phase() == protocol::RoomPhase::InBattle;
            if (value.reason == protocol::LeaveRoomReason::SavedAndQuit)
            {
                guestSavedQuit_ = true;
                if (inBattle)
                {
                    AbortBattleForDeparture(true);
                }
                else
                {
                    room_.ReserveGuest();
                }
            }
            else
            {
                guestLeft_ = true;
                if (inBattle)
                {
                    AbortBattleForDeparture(false);
                }
                else
                {
                    room_.LeaveGuest();
                }
            }
            guestJoined_ = false;
            if (guest_.has_value())
            {
                guest_->Close();
                guest_.reset();
            }
        }
        else if constexpr (std::is_same_v<T, protocol::CommandEnvelopeMessage>)
        {
            if (!guestJoined_)
            {
                protocol::ProtocolErrorMessage error;
                error.code = 401;
                error.detail = "join room first";
                SendToGuest(protocol::Message{error});
                return;
            }
            const protocol::BattleUpdate update = core_->Submit(protocol::kGuestPlayer, value.envelope);
            Dispatch(update);
        }
        else if constexpr (std::is_same_v<T, protocol::SnapshotRequestMessage>)
        {
            if (!guestJoined_)
            {
                SendToGuest(protocol::Message{protocol::ProtocolErrorMessage{401, "join room first"}});
                return;
            }
            if (battleRunning_ && activeBattle_ == value.battle)
            {
                const auto snapshot = core_->Snapshot();
                if (snapshot.stamp.battle == value.battle)
                {
                    protocol::SnapshotResponseMessage response;
                    response.snapshot = SnapshotForSeat(snapshot, protocol::kGuestPlayer, *core_, true);
                    SendToGuest(protocol::Message{std::move(response)});
                    return;
                }
            }
            SendToGuest(protocol::Message{protocol::ProtocolErrorMessage{404, "no matching active battle"}});
        }
        else if constexpr (std::is_same_v<T, protocol::AdventureActionMessage>)
        {
            if (!guestJoined_)
            {
                protocol::ProtocolErrorMessage error;
                error.code = 401;
                error.detail = "join room first";
                SendToGuest(protocol::Message{error});
                return;
            }
            if (adventureHandler_)
            {
                adventureHandler_(protocol::kGuestPlayer, value.payload);
            }
        }
        else if constexpr (std::is_same_v<T, protocol::PingMessage>)
        {
            protocol::PongMessage pong;
            pong.nonce = value.nonce;
            SendToGuest(protocol::Message{pong});
        }
        else
        {
            protocol::ProtocolErrorMessage error;
            error.code = 400;
            error.detail = "unexpected message from guest";
            SendToGuest(protocol::Message{error});
        }
    }, message);
}

void HostSession::HandleExtraGuestMessage(std::size_t index, const protocol::Message& message)
{
    if (index >= extraGuests_.size() || !extraGuests_[index].has_value()) return;
    const protocol::PlayerId player{static_cast<std::uint64_t>(index + 3)};
    auto send = [&](const protocol::Message& value) { extraGuests_[index]->Send(value); };
    std::visit([&, player](const auto& value)
    {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, protocol::JoinRoomRequest>)
        {
            protocol::JoinRoomResponse response;
            response.runId = runId_;
            response.state = room_.Snapshot();
            if (!value.hasRoom || value.room != roomId_)
            {
                response.reason = protocol::JoinRejectReason::RoomNotFound;
            }
            else if (completed_)
            {
                response.reason = protocol::JoinRejectReason::RoomCompleted;
            }
            else
            {
                const bool hasCredential = !value.credential.empty();
                const std::string issued = hasCredential ? std::string{} : GenerateReconnectCredential();
                const JoinOutcome outcome = room_.JoinPlayer(player, value.displayName, value.credential, issued);
                response.accepted = outcome.accepted;
                response.resumed = outcome.resumed;
                response.reason = outcome.reason;
                response.state = room_.Snapshot();
                response.player = player;
                response.issuedCredential = hasCredential ? std::string{} : issued;
                extraGuestJoined_[index] = outcome.accepted;
            }
            send(protocol::Message{response});
            if (response.accepted) BroadcastRoomState();
        }
        else if constexpr (std::is_same_v<T, protocol::ReadyRequest>)
        {
            if (!extraGuestJoined_[index]) return;
            if (room_.SetReady(player, value.ready) == RoomError::None)
            {
                BroadcastRoomState();
                TryLaunchPendingRestoredBattle();
            }
        }
        else if constexpr (std::is_same_v<T, protocol::CommandEnvelopeMessage>)
        {
            if (extraGuestJoined_[index] && core_) Dispatch(core_->Submit(player, value.envelope));
        }
        else if constexpr (std::is_same_v<T, protocol::SnapshotRequestMessage>)
        {
            if (!extraGuestJoined_[index] || !battleRunning_ || activeBattle_ != value.battle) return;
            const auto snapshot = core_->Snapshot();
            protocol::SnapshotResponseMessage response;
            response.snapshot = SnapshotForSeat(snapshot, player, *core_, true);
            send(protocol::Message{std::move(response)});
        }
        else if constexpr (std::is_same_v<T, protocol::AdventureActionMessage>)
        {
            if (extraGuestJoined_[index] && adventureHandler_) adventureHandler_(player, value.payload);
        }
        else if constexpr (std::is_same_v<T, protocol::LeaveRoomRequest>)
        {
            if (!extraGuestJoined_[index]) return;
            protocol::LeaveRoomAck ack;
            ack.accepted = true;
            send(protocol::Message{ack});
            if (battleRunning_ && activeBattle_.has_value()) AbortBattleForDeparture(value.reason == protocol::LeaveRoomReason::SavedAndQuit);
            else if (value.reason == protocol::LeaveRoomReason::SavedAndQuit) room_.ReservePlayer(player);
            else room_.LeavePlayer(player);
            extraGuestJoined_[index] = false;
            extraGuests_[index]->Close();
            extraGuests_[index].reset();
            BroadcastRoomState();
        }
        else if constexpr (std::is_same_v<T, protocol::PingMessage>)
        {
            protocol::PongMessage pong;
            pong.nonce = value.nonce;
            send(protocol::Message{pong});
        }
    }, message);
}

void HostSession::HandleExtraGuestDisconnected(std::size_t index)
{
    if (index >= extraGuests_.size()) return;
    extraGuests_[index].reset();
    if (extraGuestJoined_[index])
    {
        room_.ReservePlayer(protocol::PlayerId{static_cast<std::uint64_t>(index + 3)});
        extraGuestJoined_[index] = false;
        BroadcastRoomState();
    }
}

void HostSession::HandleGuestDisconnected()
{
    guest_.reset();
    if (!guestJoined_)
    {
        return;
    }
    guestJoined_ = false;
    if (battleRunning_ && activeBattle_.has_value() && room_.Phase() == protocol::RoomPhase::InBattle)
    {
        const protocol::BattleId oldBattle = *activeBattle_;
        const protocol::BattleUpdate stoppedUpdate = core_->Abort(oldBattle, protocol::BattleStopReason::RoomAborted);
        battleRunning_ = false;
        activeBattle_.reset();
        Dispatch(stoppedUpdate);
        room_.ReserveGuest();
        if (hasCheckpoint_ && restoreFactory_)
        {
            const protocol::BattleId fresh{static_cast<std::uint64_t>(oldBattle) + 1};
            pendingRestoredSetup_ = restoreFactory_(checkpoint_, fresh);
        }
    }
    else
    {
        room_.ReserveGuest();
    }
}

void HostSession::AbortBattleForDeparture(bool keepReservedSeat)
{
    const protocol::BattleId oldBattle = *activeBattle_;
    const protocol::BattleUpdate stoppedUpdate =
        core_->Abort(oldBattle, protocol::BattleStopReason::RoomAborted);
    battleRunning_ = false;
    activeBattle_.reset();
    Dispatch(stoppedUpdate);
    if (keepReservedSeat)
    {
        room_.ReserveGuest();
        if (hasCheckpoint_ && restoreFactory_)
        {
            const protocol::BattleId fresh{static_cast<std::uint64_t>(oldBattle) + 1};
            pendingRestoredSetup_ = restoreFactory_(checkpoint_, fresh);
        }
    }
    else
    {
        room_.LeaveGuest();
    }
}

void HostSession::SendToGuest(const protocol::Message& message)
{
    if (guest_.has_value())
    {
        guest_->Send(message);
    }
}

void HostSession::BroadcastRoomState()
{
    bool anyGuest = guestJoined_ && guest_.has_value();
    for (std::size_t i = 0; i < extraGuests_.size(); ++i)
        anyGuest = anyGuest || (extraGuestJoined_[i] && extraGuests_[i].has_value());
    if (!anyGuest)
    {
        return;
    }
    protocol::RoomStateUpdate update;
    update.state = room_.Snapshot();
    guest_->Send(protocol::Message{update});
    for (std::size_t i = 0; i < extraGuests_.size(); ++i)
        if (extraGuestJoined_[i] && extraGuests_[i].has_value()) extraGuests_[i]->Send(protocol::Message{update});
}

void HostSession::Dispatch(const protocol::BattleUpdate& update)
{
    protocol::BattleUpdate local;
    for (const protocol::CommandResult& result : update.results)
    {
        const protocol::PlayerId seat = result.key.player;
        if (seat == protocol::kHostPlayer)
        {
            local.results.push_back(result);
        }
        else if (seat == protocol::kGuestPlayer)
        {
            if (guestJoined_ && guest_.has_value())
            {
                protocol::CommandResultMessage message;
                message.routedTo = protocol::kGuestPlayer;
                message.result = result;
                guest_->Send(protocol::Message{message});
            }
        }
        else if (static_cast<std::uint64_t>(seat) >= 3)
        {
            const std::size_t index = static_cast<std::size_t>(static_cast<std::uint64_t>(seat) - 3);
            if (index < extraGuests_.size() && extraGuestJoined_[index] && extraGuests_[index].has_value())
            {
                protocol::CommandResultMessage message;
                message.routedTo = seat;
                message.result = result;
                extraGuests_[index]->Send(protocol::Message{message});
            }
        }
    }
    if (update.frame.has_value())
    {
        const auto& stamp = update.frame->snapshot.stamp;
        const auto authority = core_->Snapshot().stamp;
        const bool current = authority.battle == stamp.battle && authority.version == stamp.version;
        local.frame = FrameForSeat(*update.frame, protocol::kHostPlayer, *core_, current);
        if (guestJoined_ && guest_.has_value())
        {
            protocol::BattleFrameMessage message;
            message.frame = FrameForSeat(*update.frame, protocol::kGuestPlayer, *core_, current);
            guest_->Send(protocol::Message{message});
        }
        for (std::size_t i = 0; i < extraGuests_.size(); ++i)
        {
            if (!extraGuestJoined_[i] || !extraGuests_[i].has_value()) continue;
            protocol::BattleFrameMessage message;
            message.frame = FrameForSeat(*update.frame,
                protocol::PlayerId{static_cast<std::uint64_t>(i + 3)}, *core_, current);
            extraGuests_[i]->Send(protocol::Message{message});
        }
    }
    if (update.stopped.has_value())
    {
        local.stopped = update.stopped;
        if (guestJoined_ && guest_.has_value() && activeBattle_.has_value())
        {
            protocol::BattleStoppedMessage message;
            message.battle = *activeBattle_;
            message.reason = *update.stopped;
            guest_->Send(protocol::Message{message});
        }
        for (std::size_t i = 0; i < extraGuests_.size(); ++i)
        {
            if (!extraGuestJoined_[i] || !extraGuests_[i].has_value()) continue;
            protocol::BattleStoppedMessage message;
            message.battle = *activeBattle_;
            message.reason = *update.stopped;
            extraGuests_[i]->Send(protocol::Message{message});
        }
        battleRunning_ = false;
        activeBattle_.reset();
        currentSetup_.reset();
        if (room_.Phase() == protocol::RoomPhase::InBattle)
        {
            room_.AbortBattle(true);
            BroadcastRoomState();
        }
        pendingRestoredSetup_.reset();
    }
    if (update.resolution.has_value())
    {
        local.resolution = update.resolution;
    }
    if (!local.results.empty() || local.frame.has_value() ||
        local.stopped.has_value() || local.resolution.has_value())
    {
        localUpdates_.push_back(local);
    }

    if (update.frame.has_value() && update.frame->snapshot.outcome.has_value())
    {
        battleRunning_ = false;
        activeBattle_.reset();
        if (room_.Phase() == protocol::RoomPhase::InBattle)
        {
            room_.FinishBattle();
            BroadcastRoomState();
        }
        pendingRestoredSetup_.reset();
    }
}

std::vector<protocol::BattleUpdate> HostSession::PollLocalUpdates()
{
    std::vector<protocol::BattleUpdate> result;
    result.swap(localUpdates_);
    return result;
}

protocol::RoomState HostSession::CurrentRoom() const
{
    return room_.Snapshot();
}

bool HostSession::GuestConnected() const
{
    return guest_.has_value();
}

bool HostSession::GuestJoined() const
{
    return guestJoined_;
}

bool HostSession::AllGuestsJoined() const
{
    if (room_.PlayerCount() != room_.MaxPlayers()) return false;
    for (std::uint64_t id = 2; id <= 4; ++id)
        if (!room_.PlayerConnected(protocol::PlayerId{id})) return false;
    return true;
}

bool HostSession::BattleRunning() const
{
    return battleRunning_;
}

std::optional<protocol::BattleId> HostSession::ActiveBattle() const
{
    return activeBattle_;
}

const std::optional<protocol::BattleSetup>& HostSession::CurrentSetup() const
{
    return currentSetup_;
}

std::optional<protocol::BattleId> HostSession::PendingRestoredBattle() const
{
    if (!pendingRestoredSetup_.has_value())
    {
        return std::nullopt;
    }
    return pendingRestoredSetup_->battle;
}

const std::string& HostSession::LastError() const
{
    return lastError_;
}

void HostSession::Close()
{
    if (guest_.has_value())
    {
        guest_->Close();
        guest_.reset();
    }
    guestJoined_ = false;
    for (auto& guest : extraGuests_)
    {
        if (guest.has_value()) guest->Close();
        guest.reset();
    }
    extraGuestJoined_.fill(false);
    currentSetup_.reset();
    listener_.Close();
}

} // namespace cts::network
