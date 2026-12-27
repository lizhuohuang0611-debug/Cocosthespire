#include "Network/OnlineBattleClient.h"

#include <utility>

#include "Network/FramedConnection.h"
#include "Network/ProtocolConversions.h"
#include "Network/TcpSocket.h"

namespace cts::network
{

std::optional<cts::battle::EnemyDefinitionId> OnlineBattleClient::EnemyDefinitionAt(
    cts::battle::BattleId battle, std::size_t slot) const
{
    const auto* setup = CurrentSetup();
    if (setup == nullptr || setup->battle != ToProtocol(battle) || slot >= setup->encounter.size())
    {
        return std::nullopt;
    }
    return ToBattle(setup->encounter[slot]);
}

std::vector<cts::battle::CardView> OnlineBattleClient::PileCards(cts::battle::CardZone zone) const
{
    if (!privatePiles_) return {};
    const std::vector<protocol::PileCardFace>* pile = nullptr;
    switch (zone)
    {
    case cts::battle::CardZone::Draw: pile = &privatePiles_->draw; break;
    case cts::battle::CardZone::Discard: pile = &privatePiles_->discard; break;
    case cts::battle::CardZone::Exhaust: pile = &privatePiles_->exhaust; break;
    default: return {};
    }
    std::vector<cts::battle::CardView> result;
    result.reserve(pile->size());
    for (const auto& face : *pile)
    {
        const protocol::CardView card{{}, face.definition, face.upgraded, face.energyCost,
            face.infection, face.inky, face.addedKeywords, face.replay};
        result.push_back(ToBattle(card));
    }
    return result;
}

HostBattleClient::HostBattleClient(HostSession& session)
    : session_(session)
{
}

cts::battle::CommandId HostBattleClient::submit(cts::battle::BattleViewStamp observed,
                                                cts::battle::BattleCommand command)
{
    const protocol::CommandId id =
        session_.SubmitLocal(ToProtocol(observed), ToProtocol(command));
    return ToBattle(id);
}

std::optional<cts::battle::BattleSnapshot> HostBattleClient::latestSnapshot() const
{
    return latest_;
}

std::vector<cts::battle::BattleUpdate> HostBattleClient::pollUpdates()
{
    Drain();
    std::vector<cts::battle::BattleUpdate> result;
    result.swap(updates_);
    return result;
}

void HostBattleClient::Poll()
{
    session_.Poll();
    Drain();
}

bool HostBattleClient::SetLocalReady(bool ready)
{
    const bool ok = session_.SetLocalReady(ready);
    Drain();
    return ok;
}

bool HostBattleClient::Resend(cts::battle::CommandId id)
{
    const bool ok = session_.ResendLocal(ToProtocol(id));
    Drain();
    return ok;
}

bool HostBattleClient::StartBattleLocal(const cts::battle::BattleSetup& setup,
                                        const protocol::RoomCheckpoint& checkpoint,
                                        RestoreBattleFactory restoreFactory)
{
    const bool ok =
        session_.StartBattleLocal(ToProtocol(setup), checkpoint, std::move(restoreFactory));
    Drain();
    return ok;
}

void HostBattleClient::Close()
{
    session_.Close();
    privatePiles_.reset();
}

std::optional<protocol::BattleResolution> HostBattleClient::FinalResolution() const
{
    if (!latest_.has_value())
    {
        return std::nullopt;
    }
    return BuildResolution(ToProtocol(*latest_));
}

HostSession& HostBattleClient::Session()
{
    return session_;
}

const protocol::BattleSetup* HostBattleClient::CurrentSetup() const
{
    const auto& setup = session_.CurrentSetup();
    return setup ? &*setup : nullptr;
}

void HostBattleClient::Drain()
{
    std::vector<protocol::BattleUpdate> incoming = session_.PollLocalUpdates();
    for (const protocol::BattleUpdate& update : incoming)
    {
        if (update.frame.has_value())
        {
            cts::battle::BattleSnapshot snapshot = ToBattle(update.frame->snapshot);
            const bool freshBattle = !latest_.has_value() ||
                latest_->stamp.battle != snapshot.stamp.battle;
            if (freshBattle || snapshot.stamp.version >= latest_->stamp.version)
            {
                latest_ = snapshot;
                privatePiles_ = update.frame->snapshot.privatePiles;
                if (privatePiles_ && privatePiles_->owner != protocol::kHostPlayer) privatePiles_.reset();
            }
        }
        if (update.stopped) privatePiles_.reset();
        updates_.push_back(ToBattle(update));
    }
}

GuestBattleClient::GuestBattleClient(std::unique_ptr<ClientSession> session)
    : session_(std::move(session))
{
}

GuestBattleClient::GuestBattleClient(const std::string& host, std::uint16_t port,
                                     protocol::RoomId room, const std::string& displayName,
                                     int timeoutMs, std::string* error)
{
    std::string connectError;
    TcpSocket socket = TcpSocket::Connect(host, port, timeoutMs, &connectError);
    if (!socket.IsValid())
    {
        if (error != nullptr)
        {
            *error = connectError;
        }
        return;
    }
    session_ = std::make_unique<ClientSession>(FramedConnection(std::move(socket)), room, displayName);
}

cts::battle::CommandId GuestBattleClient::submit(cts::battle::BattleViewStamp observed,
                                                 cts::battle::BattleCommand command)
{
    if (!session_)
    {
        return cts::battle::CommandId{0};
    }
    const protocol::CommandId id =
        session_->Submit(ToProtocol(observed), ToProtocol(command));
    return ToBattle(id);
}

std::optional<cts::battle::BattleSnapshot> GuestBattleClient::latestSnapshot() const
{
    return latest_;
}

std::vector<cts::battle::BattleUpdate> GuestBattleClient::pollUpdates()
{
    Drain();
    std::vector<cts::battle::BattleUpdate> result;
    result.swap(updates_);
    return result;
}

void GuestBattleClient::Poll()
{
    if (session_)
    {
        session_->Poll();
        Drain();
    }
}

void GuestBattleClient::SetCredential(const std::string& credential)
{
    if (session_)
    {
        session_->SetCredential(credential);
    }
}

bool GuestBattleClient::StartJoin()
{
    if (!session_)
    {
        return false;
    }
    session_->Start();
    return true;
}

bool GuestBattleClient::LeaveRoom(protocol::LeaveRoomReason reason)
{
    return session_ && session_->SendLeaveRoom(reason);
}

bool GuestBattleClient::SendReady(bool ready)
{
    return session_ && session_->SendReady(ready);
}

bool GuestBattleClient::SendAdventureAction(std::uint64_t request,
                                            const std::vector<std::uint8_t>& payload)
{
    return session_ && session_->SendAdventureAction(request, payload);
}

bool GuestBattleClient::Resend(protocol::CommandId id)
{
    return session_ && session_->Resend(id);
}

bool GuestBattleClient::Valid() const
{
    return session_ != nullptr;
}

bool GuestBattleClient::JoinAccepted() const
{
    return session_ && session_->JoinAccepted();
}

bool GuestBattleClient::JoinResumed() const
{
    return session_ && session_->JoinResumed();
}

const std::string& GuestBattleClient::IssuedCredential() const
{
    static const std::string empty;
    return session_ ? session_->IssuedCredential() : empty;
}

protocol::RunId GuestBattleClient::JoinRunId() const
{
    return session_ ? session_->JoinRunId() : protocol::RunId{};
}

bool GuestBattleClient::LeaveAcked() const
{
    return session_ && session_->LeaveAcked();
}

bool GuestBattleClient::RoomPaused() const
{
    return session_ && session_->RoomPaused();
}

bool GuestBattleClient::TakeRoomPaused(protocol::RoomPausedNotice& notice)
{
    return session_ && session_->TakeRoomPaused(notice);
}

bool GuestBattleClient::Connected() const
{
    return session_ && session_->Connected();
}

protocol::PlayerId GuestBattleClient::Self() const
{
    return session_ ? session_->Self() : protocol::PlayerId{};
}

std::optional<protocol::BattleId> GuestBattleClient::ActiveBattle() const
{
    if (!session_)
    {
        return std::nullopt;
    }
    return session_->ActiveBattle();
}

std::optional<protocol::BattleResolution> GuestBattleClient::FinalResolution() const
{
    if (!latest_.has_value())
    {
        return std::nullopt;
    }
    return BuildResolution(ToProtocol(*latest_));
}

const std::string& GuestBattleClient::LastError() const
{
    static const std::string empty;
    return session_ ? session_->LastError() : empty;
}

ClientSession* GuestBattleClient::Session()
{
    return session_.get();
}

const protocol::BattleSetup* GuestBattleClient::CurrentSetup() const
{
    if (!session_)
    {
        return nullptr;
    }
    const auto& setup = session_->CurrentSetup();
    return setup ? &*setup : nullptr;
}

void GuestBattleClient::Drain()
{
    if (!session_)
    {
        return;
    }
    std::vector<protocol::BattleUpdate> incoming = session_->PollUpdates();
    for (const protocol::BattleUpdate& update : incoming)
    {
        updates_.push_back(ToBattle(update));
    }
    const std::optional<protocol::BattleSnapshot> snapshot = session_->LatestSnapshot();
    if (!snapshot)
    {
        privatePiles_.reset();
        latest_.reset();
    }
    if (snapshot.has_value())
    {
        cts::battle::BattleSnapshot converted = ToBattle(*snapshot);
        const bool freshBattle = !latest_.has_value() ||
            latest_->stamp.battle != converted.stamp.battle;
        if (freshBattle || converted.stamp.version >= latest_->stamp.version)
        {
            latest_ = converted;
            privatePiles_ = snapshot->privatePiles;
        }
    }
}

} // namespace cts::network
