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
    if (completed_) return false;
    const protocol::RoomState state = room_.Snapshot();
    for (const auto& player : state.players)
    {
        if (player.isHost) continue;
        if (room_.HasPlayer(player.player) && !room_.PlayerConnected(player.player))
        {
            return true;
        }
    }
    return false;
}

const std::string& HostSession::GuestCredential() const
{
    return room_.GuestCredential();
}

const std::string& HostSession::PlayerCredential(protocol::PlayerId player) const
{
    return room_.PlayerCredential(player);
}

void HostSession::RestoreGuestSeat(const std::string& displayName,
                                   const std::string& credential)
{
    room_.RestoreGuest(displayName, credential);
}

void HostSession::RestorePlayerSeat(protocol::PlayerId player, const std::string& displayName,
                                    const std::string& credential)
{
    room_.RestorePlayer(player, displayName, credential);
}

void HostSession::LockJoins()
{
    joinsLocked_ = true;
}

bool HostSession::JoinsLocked() const
{
    return joinsLocked_;
}

bool HostSession::ArmPendingRestoredBattle(const protocol::RoomCheckpoint& checkpoint,
                                           RestoreBattleFactory restoreFactory,
                                           protocol::BattleId fresh)
{
    if (!restoreFactory || room_.Phase() != protocol::RoomPhase::Lobby || room_.PlayerCount() < 2)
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
    for (auto& link : guests_)
    {
        if (link.connection.has_value() && link.joined)
        {
            protocol::RoomPausedNotice notice;
            notice.reason = reason;
            notice.room = roomId_;
            notice.runId = runId_;
            link.connection->Send(protocol::Message{notice});
        }
        if (link.connection.has_value()) link.connection->Close();
        link.connection.reset();
        link.joined = false;
        link.player = protocol::PlayerId{};
    }
    guestSavedQuit_.fill(false);
    guestLeft_.fill(false);
}

bool HostSession::TakeGuestSavedQuit()
{
    bool value = false;
    for (std::size_t i = 0; i < guestSavedQuit_.size(); ++i)
    {
        value = value || guestSavedQuit_[i];
        guestSavedQuit_[i] = false;
    }
    return value;
}

bool HostSession::TakeGuestSavedQuit(protocol::PlayerId player)
{
    const auto id = static_cast<std::size_t>(static_cast<std::uint64_t>(player));
    if (id >= guestSavedQuit_.size()) return false;
    const bool value = guestSavedQuit_[id];
    guestSavedQuit_[id] = false;
    return value;
}

bool HostSession::TakeGuestLeft()
{
    bool value = false;
    for (std::size_t i = 0; i < guestLeft_.size(); ++i)
    {
        value = value || guestLeft_[i];
        guestLeft_[i] = false;
    }
    return value;
}

bool HostSession::TakeGuestLeft(protocol::PlayerId player)
{
    const auto id = static_cast<std::size_t>(static_cast<std::uint64_t>(player));
    if (id >= guestLeft_.size()) return false;
    const bool value = guestLeft_[id];
    guestLeft_[id] = false;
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
    protocol::AdventureStateMessage message;
    message.revision = revision;
    message.payload = payload;
    bool any = false;
    bool sent = true;
    for (auto& link : guests_)
    {
        if (!link.joined || !link.connection.has_value()) continue;
        any = true;
        sent = link.connection->Send(protocol::Message{message}) && sent;
    }
    return any && sent;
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
    if (room_.Phase() != protocol::RoomPhase::Lobby || room_.PlayerCount() < 2)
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
        const protocol::PlayerId player{id};
        if (!room_.HasPlayer(player)) continue;
        const RoomError guestReady = room_.SetReady(player, true);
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
    {
        const protocol::PlayerId player{id};
        if (!room_.HasPlayer(player)) continue;
        if (room_.SetReady(player, true) != RoomError::None) return false;
    }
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
    for (auto& link : guests_)
    {
        if (!link.joined || !link.connection.has_value()) continue;
        protocol::StartBattleMessage start;
        start.setup = effective;
        start.setup.seed = 0;
        for (auto& player : start.setup.players)
            if (player.player != link.player) player.permanentDeck.clear();
        start.map = core_->StartedMap();
        // A core may omit its display projection. Do not lose the setup if it returns malformed data.
        if (start.map && !protocol::IsValidBattleMap(*start.map))
        {
            start.map.reset();
        }
        link.connection->Send(protocol::Message{std::move(start)});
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

void HostSession::ClearLink(std::size_t slot)
{
    if (slot >= guests_.size()) return;
    if (guests_[slot].connection.has_value()) guests_[slot].connection->Close();
    guests_[slot].connection.reset();
    guests_[slot].joined = false;
    guests_[slot].player = protocol::PlayerId{};
}

HostSession::GuestLink* HostSession::FindLink(protocol::PlayerId player)
{
    if (static_cast<std::uint64_t>(player) < 2) return nullptr;
    for (auto& link : guests_)
    {
        if (link.connection.has_value() && link.joined && link.player == player) return &link;
    }
    return nullptr;
}

const HostSession::GuestLink* HostSession::FindLink(protocol::PlayerId player) const
{
    if (static_cast<std::uint64_t>(player) < 2) return nullptr;
    for (const auto& link : guests_)
    {
        if (link.connection.has_value() && link.joined && link.player == player) return &link;
    }
    return nullptr;
}

bool HostSession::IsGuestSeat(protocol::PlayerId player) const
{
    const auto id = static_cast<std::uint64_t>(player);
    return id >= 2 && id <= 4;
}

void HostSession::SendToPlayer(protocol::PlayerId player, const protocol::Message& message)
{
    for (auto& link : guests_)
    {
        if (link.connection.has_value() && link.joined && link.player == player)
        {
            link.connection->Send(message);
            return;
        }
    }
}

void HostSession::BroadcastToGuests(const protocol::Message& message)
{
    for (auto& link : guests_)
    {
        if (link.connection.has_value() && link.joined) link.connection->Send(message);
    }
}

void HostSession::Poll()
{
    TcpSocket incoming;
    while (listener_.Accept(incoming))
    {
        std::size_t freeSlot = guests_.size();
        for (std::size_t i = 0; i < guests_.size(); ++i)
        {
            if (!guests_[i].connection.has_value())
            {
                freeSlot = i;
                break;
            }
        }
        if (freeSlot == guests_.size())
        {
            FramedConnection connection(std::move(incoming));
            protocol::JoinRoomResponse response;
            response.accepted = false;
            response.reason = protocol::JoinRejectReason::RoomFull;
            response.runId = runId_;
            response.state = room_.Snapshot();
            connection.Send(protocol::Message{response});
            // 读出对端已发送的加入请求再关闭，避免带未读数据关闭触发 RST 导致拒绝回执丢失。
            std::vector<protocol::Message> discarded;
            connection.Poll(discarded);
            connection.Close();
        }
        else
        {
            guests_[freeSlot].connection.emplace(std::move(incoming));
            guests_[freeSlot].joined = false;
            guests_[freeSlot].player = protocol::PlayerId{};
        }
        incoming = TcpSocket();
    }

    for (std::size_t i = 0; i < guests_.size(); ++i)
    {
        if (!guests_[i].connection.has_value()) continue;
        std::vector<protocol::Message> messages;
        const ConnectionPollStatus status = guests_[i].connection->Poll(messages);
        for (const protocol::Message& message : messages)
        {
            if (!guests_[i].connection.has_value()) break;
            HandleGuestMessage(i, message);
        }
        if (status != ConnectionPollStatus::Ok && guests_[i].connection.has_value())
        {
            lastError_ = guests_[i].connection->LastError();
            HandleGuestDisconnected(i);
        }
    }
    TryLaunchPendingRestoredBattle();
}

void HostSession::LostPlayer(protocol::PlayerId player, bool keepReservedSeat)
{
    if (!IsGuestSeat(player)) return;
    const bool inBattle = battleRunning_ && activeBattle_.has_value() &&
                          room_.Phase() == protocol::RoomPhase::InBattle;
    if (inBattle)
    {
        const protocol::BattleId oldBattle = *activeBattle_;
        protocol::BattleUpdate stopped = core_->Abort(oldBattle, protocol::BattleStopReason::RoomAborted);
        if (!stopped.stopped.has_value()) stopped.stopped = protocol::BattleStopReason::RoomAborted;
        Dispatch(stopped);
        if (keepReservedSeat)
        {
            room_.ReservePlayer(player);
            // Remaining connected guests should not have to re-ready manually
            // just because a different seat dropped. The reconnecting seat is
            // still required to send its own ready request.
            for (std::uint64_t id = 2; id <= 4; ++id)
            {
                const protocol::PlayerId other{id};
                if (other == player) continue;
                if (room_.HasPlayer(other) && room_.PlayerConnected(other))
                    room_.SetReady(other, true);
            }
            if (hasCheckpoint_ && restoreFactory_)
            {
                pendingRestoredSetup_ = restoreFactory_(checkpoint_, protocol::BattleId{
                    static_cast<std::uint64_t>(oldBattle) + 1});
            }
        }
        else
        {
            room_.LeavePlayer(player);
            pendingRestoredSetup_.reset();
        }
        BroadcastRoomState();
        return;
    }
    if (keepReservedSeat) room_.ReservePlayer(player);
    else room_.LeavePlayer(player);
    BroadcastRoomState();
}

void HostSession::HandleGuestDisconnected(std::size_t slot)
{
    if (slot >= guests_.size()) return;
    const bool joined = guests_[slot].joined;
    const protocol::PlayerId player = guests_[slot].player;
    ClearLink(slot);
    if (joined) LostPlayer(player, true);
}

void HostSession::HandleGuestMessage(std::size_t slot, const protocol::Message& message)
{
    if (slot >= guests_.size() || !guests_[slot].connection.has_value()) return;
    auto send = [&](const protocol::Message& value) {
        if (guests_[slot].connection.has_value()) guests_[slot].connection->Send(value);
    };
    std::visit([&](const auto& value)
    {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, protocol::JoinRoomRequest>)
        {
            GuestLink& link = guests_[slot];
            protocol::JoinRoomResponse response;
            response.runId = runId_;
            response.state = room_.Snapshot();
            if (!value.hasRoom || value.room != roomId_)
            {
                response.reason = protocol::JoinRejectReason::RoomNotFound;
                send(protocol::Message{response});
                ClearLink(slot);
                return;
            }
            if (completed_)
            {
                response.reason = protocol::JoinRejectReason::RoomCompleted;
                send(protocol::Message{response});
                ClearLink(slot);
                return;
            }

            const bool wasJoined = link.joined;
            const bool hasCredential = !value.credential.empty();
            protocol::PlayerId target = wasJoined ? link.player : protocol::PlayerId{};
            std::string issued;
            if (!wasJoined)
            {
                if (hasCredential)
                {
                    const auto found = room_.FindGuestByCredential(value.credential);
                    if (!found.has_value())
                    {
                        bool anyGuest = false;
                        for (const auto& player : room_.Snapshot().players)
                            anyGuest = anyGuest || !player.isHost;
                        response.reason = anyGuest ? protocol::JoinRejectReason::InvalidCredential
                                                   : protocol::JoinRejectReason::RoomExpired;
                        send(protocol::Message{response});
                        ClearLink(slot);
                        return;
                    }
                    target = *found;
                }
                else
                {
                    if (joinsLocked_)
                    {
                        response.reason = protocol::JoinRejectReason::RoomInProgress;
                        send(protocol::Message{response});
                        ClearLink(slot);
                        return;
                    }
                    target = room_.FirstFreeGuestSeat();
                    if (target == protocol::PlayerId{0})
                    {
                        response.reason = protocol::JoinRejectReason::RoomFull;
                        send(protocol::Message{response});
                        ClearLink(slot);
                        return;
                    }
                    issued = GenerateReconnectCredential();
                    if (!IsValidReconnectCredential(issued))
                    {
                        response.reason = protocol::JoinRejectReason::InvalidCredential;
                        send(protocol::Message{response});
                        ClearLink(slot);
                        return;
                    }
                }
            }

            const JoinOutcome outcome = room_.JoinPlayer(
                target, value.displayName, value.credential, hasCredential || wasJoined ? std::string{} : issued);
            response.accepted = outcome.accepted;
            response.resumed = outcome.resumed;
            response.reason = outcome.reason;
            response.state = room_.Snapshot();
            response.player = outcome.accepted ? target : protocol::PlayerId{};
            response.issuedCredential = (outcome.accepted && !hasCredential && !wasJoined) ? issued : std::string{};
            if (outcome.accepted)
            {
                link.player = target;
                link.joined = true;
                send(protocol::Message{response});
                BroadcastRoomState();
                TryLaunchPendingRestoredBattle();
                return;
            }
            send(protocol::Message{response});
            if (outcome.reason != protocol::JoinRejectReason::InvalidName)
            {
                ClearLink(slot);
                if (wasJoined) LostPlayer(target, true);
            }
        }
        else if constexpr (std::is_same_v<T, protocol::ReadyRequest>)
        {
            if (!guests_[slot].joined)
            {
                send(protocol::Message{protocol::ProtocolErrorMessage{401, "join room first"}});
                return;
            }
            const RoomError roomError = room_.SetReady(guests_[slot].player, value.ready);
            if (roomError != RoomError::None)
            {
                send(protocol::Message{protocol::ProtocolErrorMessage{409, "ready state rejected"}});
                return;
            }
            BroadcastRoomState();
            TryLaunchPendingRestoredBattle();
        }
        else if constexpr (std::is_same_v<T, protocol::LeaveRoomRequest>)
        {
            if (!guests_[slot].joined)
            {
                send(protocol::Message{protocol::ProtocolErrorMessage{401, "join room first"}});
                return;
            }
            protocol::LeaveRoomAck ack;
            ack.accepted = true;
            send(protocol::Message{ack});
            const protocol::PlayerId player = guests_[slot].player;
            const bool savedQuit = value.reason == protocol::LeaveRoomReason::SavedAndQuit;
            const auto seat = static_cast<std::size_t>(static_cast<std::uint64_t>(player));
            if (savedQuit) guestSavedQuit_[seat] = true;
            else guestLeft_[seat] = true;
            ClearLink(slot);
            LostPlayer(player, savedQuit);
        }
        else if constexpr (std::is_same_v<T, protocol::CommandEnvelopeMessage>)
        {
            if (!guests_[slot].joined)
            {
                send(protocol::Message{protocol::ProtocolErrorMessage{401, "join room first"}});
                return;
            }
            const protocol::BattleUpdate update = core_->Submit(guests_[slot].player, value.envelope);
            Dispatch(update);
        }
        else if constexpr (std::is_same_v<T, protocol::SnapshotRequestMessage>)
        {
            if (!guests_[slot].joined)
            {
                send(protocol::Message{protocol::ProtocolErrorMessage{401, "join room first"}});
                return;
            }
            if (battleRunning_ && activeBattle_ == value.battle)
            {
                const auto snapshot = core_->Snapshot();
                if (snapshot.stamp.battle == value.battle)
                {
                    protocol::SnapshotResponseMessage response;
                    response.snapshot = SnapshotForSeat(snapshot, guests_[slot].player, *core_, true);
                    send(protocol::Message{std::move(response)});
                    return;
                }
            }
            send(protocol::Message{protocol::ProtocolErrorMessage{404, "no matching active battle"}});
        }
        else if constexpr (std::is_same_v<T, protocol::AdventureActionMessage>)
        {
            if (!guests_[slot].joined)
            {
                send(protocol::Message{protocol::ProtocolErrorMessage{401, "join room first"}});
                return;
            }
            if (adventureHandler_) adventureHandler_(guests_[slot].player, value.payload);
        }
        else if constexpr (std::is_same_v<T, protocol::PingMessage>)
        {
            protocol::PongMessage pong;
            pong.nonce = value.nonce;
            send(protocol::Message{pong});
        }
        else
        {
            send(protocol::Message{protocol::ProtocolErrorMessage{400, "unexpected message from guest"}});
        }
    }, message);
}

void HostSession::BroadcastRoomState()
{
    protocol::RoomStateUpdate update;
    update.state = room_.Snapshot();
    bool anyGuest = false;
    for (auto& link : guests_)
    {
        if (!link.joined || !link.connection.has_value()) continue;
        anyGuest = true;
        link.connection->Send(protocol::Message{update});
    }
    (void)anyGuest;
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
            continue;
        }
        if (FindLink(seat) != nullptr)
        {
            protocol::CommandResultMessage message;
            message.routedTo = seat;
            message.result = result;
            SendToPlayer(seat, protocol::Message{message});
        }
    }
    if (update.frame.has_value())
    {
        const auto& stamp = update.frame->snapshot.stamp;
        const auto authority = core_->Snapshot().stamp;
        const bool current = authority.battle == stamp.battle && authority.version == stamp.version;
        local.frame = FrameForSeat(*update.frame, protocol::kHostPlayer, *core_, current);
        for (auto& link : guests_)
        {
            if (!link.joined || !link.connection.has_value()) continue;
            protocol::BattleFrameMessage message;
            message.frame = FrameForSeat(*update.frame, link.player, *core_, current);
            link.connection->Send(protocol::Message{message});
        }
    }
    if (update.stopped.has_value())
    {
        local.stopped = update.stopped;
        if (activeBattle_.has_value())
        {
            for (auto& link : guests_)
            {
                if (!link.joined || !link.connection.has_value()) continue;
                protocol::BattleStoppedMessage message;
                message.battle = *activeBattle_;
                message.reason = *update.stopped;
                link.connection->Send(protocol::Message{message});
            }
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
    for (const auto& link : guests_)
        if (link.connection.has_value()) return true;
    return false;
}

bool HostSession::GuestJoined() const
{
    return GuestJoined(protocol::kGuestPlayer);
}

bool HostSession::GuestJoined(protocol::PlayerId player) const
{
    return FindLink(player) != nullptr;
}

std::size_t HostSession::GuestConnectionCount() const
{
    std::size_t count = 0;
    for (const auto& link : guests_)
        if (link.connection.has_value()) ++count;
    return count;
}

bool HostSession::AllGuestsJoined() const
{
    if (room_.PlayerCount() < 2) return false;
    for (std::uint64_t id = 2; id <= 4; ++id)
    {
        const protocol::PlayerId player{id};
        if (room_.HasPlayer(player) && !room_.PlayerConnected(player)) return false;
    }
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
    for (auto& link : guests_)
    {
        if (link.connection.has_value()) link.connection->Close();
        link.connection.reset();
        link.joined = false;
        link.player = protocol::PlayerId{};
    }
    guestSavedQuit_.fill(false);
    guestLeft_.fill(false);
    currentSetup_.reset();
    listener_.Close();
}

} // namespace cts::network
