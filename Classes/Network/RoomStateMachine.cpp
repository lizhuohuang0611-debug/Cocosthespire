#include "Network/RoomStateMachine.h"

#include <algorithm>

#include "Network/ReconnectCredential.h"

namespace cts::network
{

namespace
{
std::size_t SeatIndex(protocol::PlayerId player)
{
    const auto value = static_cast<std::uint64_t>(player);
    return value >= 2 ? static_cast<std::size_t>(value - 2) : std::size_t(-1);
}
}

RoomStateMachine::RoomStateMachine(protocol::RoomId room, const std::string& hostName,
                                   protocol::PlayerId hostPlayer, protocol::PlayerId guestPlayer,
                                   std::size_t maxPlayers)
    : room_(room), hostPlayer_(hostPlayer), guestPlayer_(guestPlayer),
      phase_(protocol::RoomPhase::Lobby), hostName_(hostName), hostReady_(false),
      battle_(std::nullopt), revision_(1),
      maxPlayers_(std::max<std::size_t>(2, std::min<std::size_t>(4, maxPlayers))),
      seats_(maxPlayers_ - 1)
{
}

JoinOutcome RoomStateMachine::JoinPlayer(protocol::PlayerId player, const std::string& displayName,
                                         const std::string& credential,
                                         const std::string& issuedCredential)
{
    JoinOutcome outcome;
    const std::size_t index = SeatIndex(player);
    if (phase_ != protocol::RoomPhase::Lobby || index >= seats_.size())
    {
        outcome.reason = protocol::JoinRejectReason::RoomInProgress;
        return outcome;
    }
    Seat& seat = seats_[index];
    if (seat.present)
    {
        if (!credential.empty() && !seat.connected && CredentialsEqual(credential, seat.credential))
        {
            seat.connected = true;
            seat.ready = false;
            ++revision_;
            outcome.accepted = true;
            outcome.resumed = true;
            return outcome;
        }
        outcome.reason = seat.connected ? protocol::JoinRejectReason::RoomFull
                                        : (credential.empty() ? protocol::JoinRejectReason::SeatOccupied
                                                               : protocol::JoinRejectReason::InvalidCredential);
        return outcome;
    }
    if (!credential.empty())
    {
        outcome.reason = protocol::JoinRejectReason::RoomExpired;
        return outcome;
    }
    if (displayName.empty())
    {
        outcome.reason = protocol::JoinRejectReason::InvalidName;
        return outcome;
    }
    seat.name = displayName;
    seat.present = true;
    seat.connected = true;
    seat.ready = false;
    seat.credential = issuedCredential;
    ++revision_;
    outcome.accepted = true;
    return outcome;
}

JoinOutcome RoomStateMachine::JoinGuest(const std::string& displayName,
                                        const std::string& credential,
                                        const std::string& issuedCredential)
{
    return JoinPlayer(guestPlayer_, displayName, credential, issuedCredential);
}

void RoomStateMachine::SetPlayerConnected(protocol::PlayerId player, bool connected)
{
    const std::size_t index = SeatIndex(player);
    if (index >= seats_.size() || !seats_[index].present || seats_[index].connected == connected) return;
    seats_[index].connected = connected;
    if (!connected) seats_[index].ready = false;
    ++revision_;
}

void RoomStateMachine::SetGuestConnected(bool connected) { SetPlayerConnected(guestPlayer_, connected); }
void RoomStateMachine::ReservePlayer(protocol::PlayerId player) { SetPlayerConnected(player, false); }
void RoomStateMachine::ReserveGuest() { ReservePlayer(guestPlayer_); }

void RoomStateMachine::RestorePlayer(protocol::PlayerId player, const std::string& displayName,
                                     const std::string& credential)
{
    const std::size_t index = SeatIndex(player);
    if (index >= seats_.size() || displayName.empty() || !IsValidReconnectCredential(credential) || seats_[index].present) return;
    seats_[index].name = displayName;
    seats_[index].present = true;
    seats_[index].connected = false;
    seats_[index].ready = false;
    seats_[index].credential = credential;
    ++revision_;
}

void RoomStateMachine::RestoreGuest(const std::string& displayName, const std::string& credential)
{
    RestorePlayer(guestPlayer_, displayName, credential);
}

void RoomStateMachine::LeavePlayer(protocol::PlayerId player)
{
    const std::size_t index = SeatIndex(player);
    if (index >= seats_.size() || !seats_[index].present) return;
    seats_[index] = Seat{};
    ++revision_;
}

void RoomStateMachine::LeaveGuest() { LeavePlayer(guestPlayer_); }

int RoomStateMachine::FindPlayer(protocol::PlayerId player) const
{
    if (player == hostPlayer_) return 1;
    const std::size_t index = SeatIndex(player);
    return index < seats_.size() && seats_[index].present ? static_cast<int>(index + 2) : 0;
}

RoomError RoomStateMachine::SetReady(protocol::PlayerId player, bool ready)
{
    if (phase_ != protocol::RoomPhase::Lobby) return RoomError::WrongPhase;
    if (player == hostPlayer_)
    {
        if (ready && hostReady_) return RoomError::AlreadyReady;
        if (!ready && !hostReady_) return RoomError::NotReady;
        hostReady_ = ready;
        ++revision_;
        return RoomError::None;
    }
    const std::size_t index = SeatIndex(player);
    if (index >= seats_.size() || !seats_[index].present) return RoomError::NotInRoom;
    if (ready && seats_[index].ready) return RoomError::AlreadyReady;
    if (!ready && !seats_[index].ready) return RoomError::NotReady;
    seats_[index].ready = ready;
    ++revision_;
    return RoomError::None;
}

bool RoomStateMachine::HasGuest() const { return HasPlayer(guestPlayer_); }
bool RoomStateMachine::GuestConnected() const { return PlayerConnected(guestPlayer_); }
const std::string& RoomStateMachine::GuestCredential() const { return PlayerCredential(guestPlayer_); }
const std::string& RoomStateMachine::GuestDisplayName() const { return PlayerDisplayName(guestPlayer_); }
bool RoomStateMachine::HasPlayer(protocol::PlayerId player) const
{
    if (player == hostPlayer_) return true;
    const std::size_t index = SeatIndex(player);
    return index < seats_.size() && seats_[index].present;
}
bool RoomStateMachine::PlayerConnected(protocol::PlayerId player) const
{
    if (player == hostPlayer_) return true;
    const std::size_t index = SeatIndex(player);
    return index < seats_.size() && seats_[index].present && seats_[index].connected;
}
const std::string& RoomStateMachine::PlayerCredential(protocol::PlayerId player) const
{
    static const std::string empty;
    if (player == hostPlayer_) return empty;
    const std::size_t index = SeatIndex(player);
    return index < seats_.size() ? seats_[index].credential : empty;
}
const std::string& RoomStateMachine::PlayerDisplayName(protocol::PlayerId player) const
{
    if (player == hostPlayer_) return hostName_;
    static const std::string empty;
    const std::size_t index = SeatIndex(player);
    return index < seats_.size() ? seats_[index].name : empty;
}
std::size_t RoomStateMachine::MaxPlayers() const { return maxPlayers_; }
std::size_t RoomStateMachine::PlayerCount() const
{
    return 1 + static_cast<std::size_t>(std::count_if(seats_.begin(), seats_.end(), [](const Seat& seat) { return seat.present; }));
}

protocol::PlayerId RoomStateMachine::FirstFreeGuestSeat() const
{
    for (std::uint64_t id = 2; id <= maxPlayers_; ++id)
    {
        if (!HasPlayer(protocol::PlayerId{id})) return protocol::PlayerId{id};
    }
    return protocol::PlayerId{0};
}

std::optional<protocol::PlayerId> RoomStateMachine::FindGuestByCredential(
    const std::string& credential) const
{
    if (credential.empty()) return std::nullopt;
    for (std::uint64_t id = 2; id <= maxPlayers_; ++id)
    {
        const protocol::PlayerId player{id};
        if (HasPlayer(player) && CredentialsEqual(credential, PlayerCredential(player)))
        {
            return player;
        }
    }
    return std::nullopt;
}

bool RoomStateMachine::CanStart() const
{
    // A room is capped at four players but may start with any 2-4 currently
    // connected participants. The host locks further joins when starting.
    if (phase_ != protocol::RoomPhase::Lobby || !hostReady_ || PlayerCount() < 2) return false;
    return std::all_of(seats_.begin(), seats_.end(), [](const Seat& seat) {
        return !seat.present || (seat.connected && seat.ready);
    });
}
RoomError RoomStateMachine::BeginStart()
{
    if (phase_ != protocol::RoomPhase::Lobby) return RoomError::WrongPhase;
    if (PlayerCount() < 2) return RoomError::GuestMissing;
    if (!CanStart()) return RoomError::NotReady;
    phase_ = protocol::RoomPhase::Starting;
    ++revision_;
    return RoomError::None;
}
RoomError RoomStateMachine::MarkBattleStarted(protocol::BattleId battle)
{
    if (phase_ != protocol::RoomPhase::Starting) return RoomError::WrongPhase;
    phase_ = protocol::RoomPhase::InBattle;
    battle_ = battle;
    ++revision_;
    return RoomError::None;
}
RoomError RoomStateMachine::AbortBattle(bool keepGuest)
{
    if (phase_ != protocol::RoomPhase::InBattle && phase_ != protocol::RoomPhase::Starting) return RoomError::WrongPhase;
    phase_ = protocol::RoomPhase::Lobby;
    battle_.reset();
    hostReady_ = false;
    for (auto& seat : seats_)
    {
        seat.ready = false;
        if (!keepGuest) seat = Seat{};
    }
    ++revision_;
    return RoomError::None;
}
RoomError RoomStateMachine::FinishBattle()
{
    if (phase_ != protocol::RoomPhase::InBattle) return RoomError::WrongPhase;
    phase_ = protocol::RoomPhase::Lobby;
    battle_.reset();
    hostReady_ = false;
    for (auto& seat : seats_) seat.ready = false;
    ++revision_;
    return RoomError::None;
}
protocol::RoomPhase RoomStateMachine::Phase() const { return phase_; }
protocol::RoomId RoomStateMachine::Room() const { return room_; }
std::uint64_t RoomStateMachine::Revision() const { return revision_; }
protocol::RoomState RoomStateMachine::Snapshot() const
{
    protocol::RoomState state;
    state.room = room_;
    state.phase = phase_;
    state.battle = battle_;
    state.players.push_back({hostPlayer_, hostName_, hostReady_, true, true});
    for (std::size_t i = 0; i < seats_.size(); ++i)
    {
        const auto& seat = seats_[i];
        if (!seat.present) continue;
        state.players.push_back({protocol::PlayerId{static_cast<std::uint64_t>(i + 2)}, seat.name,
                                 seat.ready, false, seat.connected});
    }
    return state;
}

} // namespace cts::network
