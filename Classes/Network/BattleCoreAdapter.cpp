#include "Network/BattleCoreAdapter.h"

#include "Network/ProtocolConversions.h"

namespace cts::network
{

BattleCoreAdapter::BattleCoreAdapter(const cts::battle::ContentRegistry& content)
    : core_(content)
{
}

bool BattleCoreAdapter::IsTerminal(const cts::battle::BattleUpdate& update) const
{
    if (update.stopped.has_value())
    {
        return true;
    }
    return update.frame.has_value() && update.frame->snapshot.outcome.has_value();
}

protocol::BattleStartResult BattleCoreAdapter::Start(const protocol::BattleSetup& setup)
{
    protocol::BattleStartResult result;
    if (active_)
    {
        result.error = protocol::SetupError::AlreadyActive;
        return result;
    }
    cts::battle::BattleStartResult started = core_.start(ToBattle(setup));
    if (started.error.has_value())
    {
        result.error = ToProtocol(*started.error);
        return result;
    }
    result.update = ToProtocol(started.update);
    active_ = !IsTerminal(started.update);
    return result;
}

protocol::BattleUpdate BattleCoreAdapter::Submit(protocol::PlayerId authenticated,
                                                 const protocol::CommandEnvelope& envelope)
{
    cts::battle::BattleUpdate update = core_.submit(ToBattle(authenticated), ToBattle(envelope));
    if (IsTerminal(update))
    {
        active_ = false;
    }
    return ToProtocol(update);
}

protocol::BattleSnapshot BattleCoreAdapter::Snapshot() const
{
    try
    {
        return ToProtocol(core_.snapshot());
    }
    catch (...)
    {
        return protocol::BattleSnapshot{};
    }
}

protocol::BattleUpdate BattleCoreAdapter::Abort(protocol::BattleId battle,
                                                protocol::BattleStopReason reason)
{
    cts::battle::BattleUpdate update = core_.abort(ToBattle(battle), ToBattle(reason));
    if (IsTerminal(update))
    {
        active_ = false;
    }
    return ToProtocol(update);
}

bool BattleCoreAdapter::Active() const
{
    return active_;
}

} // namespace cts::network
