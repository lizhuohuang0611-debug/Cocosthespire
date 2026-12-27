#include "Network/ClientSession.h"

#include <type_traits>
#include <utility>

namespace cts::network
{

ClientSession::ClientSession(FramedConnection connection, protocol::RoomId roomId,
                             std::string displayName)
    : connection_(std::move(connection)),
      roomId_(roomId),
      displayName_(std::move(displayName))
{
}

void ClientSession::SetCredential(const std::string& credential)
{
    credential_ = credential;
}

void ClientSession::Start()
{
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

bool ClientSession::SendLeaveRoom(protocol::LeaveRoomReason reason)
{
    if (!connection_.IsOpen())
    {
        return false;
    }
    protocol::LeaveRoomRequest request;
    request.reason = reason;
    if (!connection_.Send(protocol::Message{request}))
    {
        lastError_ = connection_.LastError();
        return false;
    }
    return true;
}

bool ClientSession::SendReady(bool ready)
{
    if (!connection_.IsOpen())
    {
        return false;
    }
    protocol::ReadyRequest request;
    request.ready = ready;
    if (!connection_.Send(protocol::Message{request}))
    {
        lastError_ = connection_.LastError();
        return false;
    }
    return true;
}

ConnectionPollStatus ClientSession::Poll()
{
    std::vector<protocol::Message> messages;
    const ConnectionPollStatus status = connection_.Poll(messages);
    for (const protocol::Message& message : messages)
    {
        HandleMessage(message);
    }
    if (status != ConnectionPollStatus::Ok)
    {
        lastError_ = connection_.LastError();
        currentBattleMap_.reset();
        currentSetup_.reset();
        activeBattle_.reset();
        sync_.Reset();
        pending_.clear();
    }
    return status;
}

protocol::CommandId ClientSession::Submit(const protocol::BattleViewStamp& observed,
                                          const protocol::BattleCommand& command)
{
    if (!connection_.IsOpen())
    {
        return protocol::CommandId{0};
    }
    if (const auto* potion = std::get_if<protocol::UsePotionCommand>(&command);
        potion && !potion->slot.has_value())
    {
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
    if (!connection_.Send(protocol::Message{message}))
    {
        lastError_ = connection_.LastError();
        return protocol::CommandId{0};
    }
    nextCommandId_ = protocol::CommandId{static_cast<std::uint64_t>(nextCommandId_) + 1};
    ++nextSequence_;
    pending_[static_cast<std::uint64_t>(envelope.id)] = envelope;
    return envelope.id;
}

bool ClientSession::SendAdventureAction(std::uint64_t request,
                                         const std::vector<std::uint8_t>& payload)
{
    if (!connection_.IsOpen())
    {
        return false;
    }
    protocol::AdventureActionMessage message;
    message.request = request;
    message.payload = payload;
    if (!connection_.Send(protocol::Message{message}))
    {
        lastError_ = connection_.LastError();
        return false;
    }
    return true;
}

bool ClientSession::TakeAdventureState(std::uint64_t& revision,
                                       std::vector<std::uint8_t>& payload)
{
    if (!adventureStateFresh_)
    {
        return false;
    }
    revision = adventureRevision_;
    payload = adventureState_;
    adventureStateFresh_ = false;
    return true;
}

bool ClientSession::Resend(protocol::CommandId id)
{
    const auto found = pending_.find(static_cast<std::uint64_t>(id));
    if (found == pending_.end())
    {
        return false;
    }
    protocol::CommandEnvelopeMessage message;
    message.envelope = found->second;
    return connection_.Send(protocol::Message{message});
}

void ClientSession::HandleMessage(const protocol::Message& message)
{
    std::visit([this](const auto& value)
    {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, protocol::JoinRoomResponse>)
        {
            joinAccepted_ = value.accepted;
            joinReason_ = value.reason;
            joinRunId_ = value.runId;
            joinResumed_ = value.resumed;
            issuedCredential_ = value.issuedCredential;
            if (value.accepted)
            {
                self_ = value.player;
                HandleRoomState(value.state);
            }
        }
        else if constexpr (std::is_same_v<T, protocol::LeaveRoomAck>)
        {
            leaveAcked_ = value.accepted;
        }
        else if constexpr (std::is_same_v<T, protocol::RoomPausedNotice>)
        {
            roomPaused_ = value;
        }
        else if constexpr (std::is_same_v<T, protocol::RoomStateUpdate>)
        {
            HandleRoomState(value.state);
        }
        else if constexpr (std::is_same_v<T, protocol::StartBattleMessage>)
        {
            activeBattle_ = value.setup.battle;
            currentSetup_ = value.setup;
            currentBattleMap_ = value.map;
            sync_.Reset();
            pending_.clear();
            nextSequence_ = 1;
            nextCommandId_ = protocol::CommandId{1};
        }
        else if constexpr (std::is_same_v<T, protocol::CommandResultMessage>)
        {
            if (value.routedTo != self_ || value.result.key.player != self_) return;
            const auto found = pending_.find(static_cast<std::uint64_t>(value.result.key.id));
            // An explicitly submitted old-battle envelope can get WrongBattle. Ignore
            // unsolicited old results and never match a reset ID from a different battle.
            if (found != pending_.end() ? found->second.observed.battle != value.result.key.battle
                                        : activeBattle_ != value.result.key.battle) return;
            if (found != pending_.end())
            {
                // 只有针对当前待回执命令的回执才调整序号；重发得到的旧回执不改变本地序号。
                if (value.result.nextExpectedSequence != 0)
                {
                    const bool resync =
                        value.result.error == protocol::CommandError::SequenceGap ||
                        value.result.error == protocol::CommandError::StaleSequence;
                    if (resync || value.result.nextExpectedSequence > nextSequence_)
                    {
                        nextSequence_ = value.result.nextExpectedSequence;
                    }
                }
                else
                {
                    bool hasLaterPending = false;
                    for (const auto& entry : pending_)
                    {
                        if (entry.first != found->first &&
                            entry.second.clientSequence > found->second.clientSequence)
                        {
                            hasLaterPending = true;
                            break;
                        }
                    }
                    if (!hasLaterPending)
                    {
                        nextSequence_ = found->second.clientSequence;
                    }
                }
                pending_.erase(found);
            }
            protocol::BattleUpdate update;
            update.results.push_back(value.result);
            updates_.push_back(update);
        }
        else if constexpr (std::is_same_v<T, protocol::BattleFrameMessage>)
        {
            if (!joinAccepted_ || value.frame.snapshot.stamp.battle != activeBattle_ ||
                (value.frame.snapshot.privatePiles && value.frame.snapshot.privatePiles->owner != self_)) return;
            const SyncOutcome outcome = sync_.ApplyFrame(value.frame);
            if (outcome.gapDetected && !sync_.SnapshotRequestOutstanding() &&
                sync_.CurrentBattle().has_value())
            {
                protocol::SnapshotRequestMessage request;
                request.battle = *sync_.CurrentBattle();
                connection_.Send(protocol::Message{request});
                sync_.MarkSnapshotRequested();
            }
            if (outcome.accepted && sync_.LatestSnapshot().has_value())
            {
                protocol::BattleUpdate update;
                protocol::BattleFrame applied;
                applied.snapshot = *sync_.LatestSnapshot();
                applied.events = outcome.orderedEvents;
                update.frame = applied;
                updates_.push_back(update);
            }
        }
        else if constexpr (std::is_same_v<T, protocol::SnapshotResponseMessage>)
        {
            if (!joinAccepted_ || value.snapshot.stamp.battle != activeBattle_ ||
                (value.snapshot.privatePiles && value.snapshot.privatePiles->owner != self_)) return;
            const SyncOutcome outcome = sync_.ApplySnapshot(value.snapshot);
            if (!outcome.accepted && sync_.NeedsResync() && !sync_.SnapshotRequestOutstanding() &&
                sync_.CurrentBattle().has_value())
            {
                protocol::SnapshotRequestMessage request;
                request.battle = *sync_.CurrentBattle();
                connection_.Send(protocol::Message{request});
                sync_.MarkSnapshotRequested();
            }
            if (outcome.accepted && sync_.LatestSnapshot().has_value())
            {
                protocol::BattleUpdate update;
                protocol::BattleFrame refreshed;
                refreshed.snapshot = *sync_.LatestSnapshot();
                update.frame = refreshed;
                updates_.push_back(update);
            }
        }
        else if constexpr (std::is_same_v<T, protocol::BattleStoppedMessage>)
        {
            if (!activeBattle_.has_value() || value.battle != *activeBattle_)
            {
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
        }
        else if constexpr (std::is_same_v<T, protocol::AdventureStateMessage>)
        {
            adventureRevision_ = value.revision;
            adventureState_ = value.payload;
            adventureStateReady_ = true;
            adventureStateFresh_ = true;
        }
        else if constexpr (std::is_same_v<T, protocol::PingMessage>)
        {
            protocol::PongMessage pong;
            pong.nonce = value.nonce;
            connection_.Send(protocol::Message{pong});
        }
        else if constexpr (std::is_same_v<T, protocol::ProtocolErrorMessage>)
        {
            lastError_ = "protocol error " + std::to_string(value.code) + ": " + value.detail;
        }
    }, message);
}

void ClientSession::HandleRoomState(const protocol::RoomState& state)
{
    room_ = state;
    // A finished battle returns to Lobby but keeps its setup and map for the result view.
    if (state.phase == protocol::RoomPhase::Closed)
    {
        currentBattleMap_.reset();
    }
}

std::optional<protocol::BattleSnapshot> ClientSession::LatestSnapshot() const
{
    return sync_.LatestSnapshot();
}

std::vector<protocol::BattleUpdate> ClientSession::PollUpdates()
{
    std::vector<protocol::BattleUpdate> result;
    result.swap(updates_);
    return result;
}

bool ClientSession::HasPendingUpdates() const
{
    return !updates_.empty();
}

const std::optional<protocol::RoomState>& ClientSession::CurrentRoom() const
{
    return room_;
}

bool ClientSession::Connected() const
{
    return connection_.IsOpen();
}

bool ClientSession::JoinAccepted() const
{
    return joinAccepted_;
}

protocol::JoinRejectReason ClientSession::JoinReason() const
{
    return joinReason_;
}

const std::string& ClientSession::IssuedCredential() const
{
    return issuedCredential_;
}

protocol::RunId ClientSession::JoinRunId() const
{
    return joinRunId_;
}

bool ClientSession::JoinResumed() const
{
    return joinResumed_;
}

bool ClientSession::LeaveAcked() const
{
    return leaveAcked_;
}

bool ClientSession::RoomPaused() const
{
    return roomPaused_.has_value();
}

bool ClientSession::TakeRoomPaused(protocol::RoomPausedNotice& notice)
{
    if (!roomPaused_.has_value())
    {
        return false;
    }
    notice = *roomPaused_;
    roomPaused_.reset();
    return true;
}

protocol::PlayerId ClientSession::Self() const
{
    return self_;
}

std::optional<protocol::BattleId> ClientSession::ActiveBattle() const
{
    return activeBattle_;
}

const std::optional<protocol::BattleSetup>& ClientSession::CurrentSetup() const
{
    return currentSetup_;
}

const std::optional<protocol::BattleMapView>& ClientSession::CurrentBattleMap() const
{
    return currentBattleMap_;
}

const BattleSyncTracker& ClientSession::Sync() const
{
    return sync_;
}

protocol::ClientSequence ClientSession::NextClientSequence() const
{
    return nextSequence_;
}

const std::string& ClientSession::LastError() const
{
    return lastError_;
}

} // namespace cts::network
