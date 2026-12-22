#include "Network/AdventureRunHost.h"

#include "Network/ProtocolConversions.h"

namespace cts::network
{

AdventureRunBattleCore::AdventureRunBattleCore(cts::content::AdventureRun& run)
    : run_(run)
{
}

protocol::BattleStartResult AdventureRunBattleCore::Start(const protocol::BattleSetup& setup)
{
    const cts::battle::BattleStartResult started =
        run_.StartBattle(ToBattle(setup.battle), setup.seed);
    protocol::BattleStartResult result;
    if (started.error.has_value())
    {
        result.error = ToProtocol(*started.error);
        return result;
    }
    result.update = ToProtocol(started.update);
    return result;
}

protocol::BattleUpdate AdventureRunBattleCore::Submit(protocol::PlayerId authenticated,
                                                      const protocol::CommandEnvelope& envelope)
{
    return ToProtocol(run_.Submit(ToBattle(authenticated), ToBattle(envelope)));
}

protocol::BattleSnapshot AdventureRunBattleCore::Snapshot() const
{
    try
    {
        return ToProtocol(run_.Snapshot());
    }
    catch (...)
    {
        return protocol::BattleSnapshot{};
    }
}

protocol::BattleUpdate AdventureRunBattleCore::Abort(protocol::BattleId battle,
                                                     protocol::BattleStopReason reason)
{
    (void)reason;
    cts::battle::BattleUpdate stopped;
    if (!run_.Cancel(ToBattle(battle), &stopped))
    {
        return protocol::BattleUpdate{};
    }
    return ToProtocol(stopped);
}

std::optional<protocol::BattleSetup> AdventureRunBattleCore::StartedSetup() const
{
    const auto& setup = run_.StartedSetup();
    if (!setup.has_value())
    {
        return std::nullopt;
    }
    return ToProtocol(*setup);
}

AdventureRunHost::AdventureRunHost(cts::content::AdventureRun& run, protocol::RunId runId)
    : run_(run),
      runId_(runId)
{
}

protocol::RoomCheckpoint AdventureRunHost::MakeRoomCheckpoint(std::uint64_t seed) const
{
    protocol::RoomCheckpoint checkpoint;
    checkpoint.beforeRoom.run = runId_;
    const cts::content::EventRoom* current = run_.Rooms().Current();
    if (current != nullptr)
    {
        checkpoint.entry.room =
            protocol::AdventureRoomId{static_cast<std::uint64_t>(current->id)};
    }
    checkpoint.entry.battleSeed = seed;
    return checkpoint;
}

RestoreBattleFactory AdventureRunHost::MakeRestoreFactory(std::uint64_t seed)
{
    return [seed](const protocol::RoomCheckpoint&, protocol::BattleId fresh)
    {
        protocol::BattleSetup request;
        request.battle = fresh;
        request.seed = seed;
        return request;
    };
}

bool AdventureRunHost::StartRoomBattle(HostSession& session, protocol::BattleId battle,
                                       std::uint64_t seed)
{
    protocol::BattleSetup request;
    request.battle = battle;
    request.seed = seed;
    return session.StartAdventureBattleLocal(request, MakeRoomCheckpoint(seed), MakeRestoreFactory(seed));
}

std::optional<cts::content::BattleSettlement> AdventureRunHost::Finish()
{
    return run_.Finish();
}

std::optional<cts::content::AdventureCardOffer> AdventureRunHost::OpenCards(
    protocol::BattleId battle, protocol::PlayerId player, cts::battle::DecisionRandom& random,
    cts::content::RewardOptions options)
{
    return run_.OpenCards(ToBattle(battle), ToBattle(player), random, options);
}

bool AdventureRunHost::ChooseCard(protocol::BattleId battle, protocol::PlayerId player,
                                  std::optional<std::size_t> selected)
{
    return run_.ChooseCard(ToBattle(battle), ToBattle(player), selected);
}

std::optional<cts::content::AdventureCheckpoint> AdventureRunHost::Checkpoint() const
{
    return run_.Checkpoint();
}

cts::content::AdventureRun& AdventureRunHost::Run()
{
    return run_;
}

const cts::content::AdventureRun& AdventureRunHost::Run() const
{
    return run_;
}

} // namespace cts::network
