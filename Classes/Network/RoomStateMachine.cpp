#include "Network/RoomStateMachine.h"

namespace cts::network
{

RoomStateMachine::RoomStateMachine(protocol::RoomId room, const std::string& hostName,
                                   protocol::PlayerId hostPlayer, protocol::PlayerId guestPlayer)
    : room_(room),
      hostPlayer_(hostPlayer),
      guestPlayer_(guestPlayer),
      phase_(protocol::RoomPhase::Lobby),
      hostName_(hostName),
      guestName_(),
      hostReady_(false),
      guestPresent_(false),
      guestReady_(false),
      battle_(std::nullopt),
      revision_(1)
{
}

JoinOutcome RoomStateMachine::JoinGuest(const std::string& displayName)
{
    JoinOutcome outcome;
    if (phase_ != protocol::RoomPhase::Lobby)
    {
        outcome.reason = protocol::JoinRejectReason::RoomInProgress;
        return outcome;
    }
    if (guestPresent_)
    {
        outcome.reason = protocol::JoinRejectReason::RoomFull;
        return outcome;
    }
    if (displayName.empty())
    {
        outcome.reason = protocol::JoinRejectReason::InvalidName;
        return outcome;
    }
    guestName_ = displayName;
    guestPresent_ = true;
    guestReady_ = false;
    ++revision_;
    outcome.accepted = true;
    return outcome;
}

void RoomStateMachine::LeaveGuest()
{
    if (!guestPresent_)
    {
        return;
    }
    guestPresent_ = false;
    guestReady_ = false;
    guestName_.clear();
    ++revision_;
}

int RoomStateMachine::FindPlayer(protocol::PlayerId player) const
{
    if (player == hostPlayer_)
    {
        return 1;
    }
    if (player == guestPlayer_ && guestPresent_)
    {
        return 2;
    }
    return 0;
}

RoomError RoomStateMachine::SetReady(protocol::PlayerId player, bool ready)
{
    if (phase_ != protocol::RoomPhase::Lobby)
    {
        return RoomError::WrongPhase;
    }
    const int seat = FindPlayer(player);
    if (seat == 0)
    {
        return RoomError::NotInRoom;
    }
    bool& current = (seat == 1) ? hostReady_ : guestReady_;
    if (ready && current)
    {
        return RoomError::AlreadyReady;
    }
    if (!ready && !current)
    {
        return RoomError::NotReady;
    }
    current = ready;
    ++revision_;
    return RoomError::None;
}

bool RoomStateMachine::HasGuest() const
{
    return guestPresent_;
}

bool RoomStateMachine::CanStart() const
{
    return phase_ == protocol::RoomPhase::Lobby && guestPresent_ && hostReady_ && guestReady_;
}

RoomError RoomStateMachine::BeginStart()
{
    if (phase_ != protocol::RoomPhase::Lobby)
    {
        return RoomError::WrongPhase;
    }
    if (!guestPresent_)
    {
        return RoomError::GuestMissing;
    }
    if (!hostReady_ || !guestReady_)
    {
        return RoomError::NotReady;
    }
    phase_ = protocol::RoomPhase::Starting;
    ++revision_;
    return RoomError::None;
}

RoomError RoomStateMachine::MarkBattleStarted(protocol::BattleId battle)
{
    if (phase_ != protocol::RoomPhase::Starting)
    {
        return RoomError::WrongPhase;
    }
    phase_ = protocol::RoomPhase::InBattle;
    battle_ = battle;
    ++revision_;
    return RoomError::None;
}

RoomError RoomStateMachine::AbortBattle(bool keepGuest)
{
    if (phase_ != protocol::RoomPhase::InBattle && phase_ != protocol::RoomPhase::Starting)
    {
        return RoomError::WrongPhase;
    }
    phase_ = protocol::RoomPhase::Lobby;
    battle_.reset();
    hostReady_ = false;
    guestReady_ = false;
    if (!keepGuest)
    {
        guestPresent_ = false;
        guestName_.clear();
    }
    ++revision_;
    return RoomError::None;
}

RoomError RoomStateMachine::FinishBattle()
{
    if (phase_ != protocol::RoomPhase::InBattle)
    {
        return RoomError::WrongPhase;
    }
    phase_ = protocol::RoomPhase::Lobby;
    battle_.reset();
    hostReady_ = false;
    guestReady_ = false;
    ++revision_;
    return RoomError::None;
}

protocol::RoomPhase RoomStateMachine::Phase() const
{
    return phase_;
}

protocol::RoomId RoomStateMachine::Room() const
{
    return room_;
}

std::uint64_t RoomStateMachine::Revision() const
{
    return revision_;
}

protocol::RoomState RoomStateMachine::Snapshot() const
{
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
    if (guestPresent_)
    {
        protocol::RoomPlayer guest;
        guest.player = guestPlayer_;
        guest.displayName = guestName_;
        guest.ready = guestReady_;
        guest.isHost = false;
        state.players.push_back(guest);
    }
    return state;
}

} // namespace cts::network
