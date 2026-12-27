#include "Network/AdventureRunHost.h"

#include <limits>

#include "Network/ProtocolConversions.h"
#include "Protocol/Codec.h"

namespace cts::network
{

namespace
{

std::optional<protocol::RoomType> ToMapRoomType(cts::content::RoomType type)
{
    switch (type)
    {
    case cts::content::RoomType::Monster: return protocol::RoomType::Monster;
    case cts::content::RoomType::Event: return protocol::RoomType::Event;
    case cts::content::RoomType::Shop: return protocol::RoomType::Shop;
    case cts::content::RoomType::Campfire: return protocol::RoomType::Campfire;
    case cts::content::RoomType::Elite: return protocol::RoomType::Elite;
    case cts::content::RoomType::Chest: return protocol::RoomType::Chest;
    case cts::content::RoomType::Boss: return protocol::RoomType::Boss;
    case cts::content::RoomType::Dragon: return protocol::RoomType::Dragon;
    }
    return std::nullopt;
}

} // namespace

std::optional<protocol::BattleMapView> ProjectBattleMap(const cts::content::AdventureRun& run)
{
    const auto& rooms = run.Rooms().Rooms();
    const auto& stageMap = rooms.Map();
    const auto current = rooms.Current();
    const std::size_t count = stageMap.nodes.size();
    constexpr int kMaxByte = (std::numeric_limits<std::uint8_t>::max)();
    if (!current || *current >= count || count > protocol::kMaxBattleMapNodes ||
        stageMap.stage < 1 || stageMap.stage > kMaxByte)
    {
        return std::nullopt;
    }

    protocol::BattleMapView map;
    map.stage = static_cast<std::uint8_t>(stageMap.stage);
    map.current = static_cast<std::uint16_t>(*current);
    map.nodes.reserve(count);
    for (std::size_t index = 0; index < count; ++index)
    {
        const auto& source = stageMap.nodes[index];
        const bool visited = rooms.Visited(index).has_value();
        // The stage map keeps its authored icons: a revealed "?" room is still drawn as Event.
        const auto type = ToMapRoomType(source.type);
        if (!type || source.floor < 1 || source.floor > kMaxByte ||
            source.column < 1 || source.column > kMaxByte || source.next.size() >= count)
        {
            return std::nullopt;
        }
        auto& node = map.nodes.emplace_back();
        node.floor = static_cast<std::uint8_t>(source.floor);
        node.column = static_cast<std::uint8_t>(source.column);
        node.type = *type;
        node.visited = visited;
        node.next.reserve(source.next.size());
        for (const auto target : source.next)
        {
            if (target >= count)
            {
                return std::nullopt;
            }
            node.next.push_back(static_cast<std::uint16_t>(target));
        }
    }
    if (!protocol::IsValidBattleMap(map))
    {
        return std::nullopt;
    }
    return map;
}

AdventureRunBattleCore::AdventureRunBattleCore()
    : run_(nullptr)
{
}

AdventureRunBattleCore::AdventureRunBattleCore(cts::content::AdventureRun& run)
    : run_(&run)
{
}

void AdventureRunBattleCore::SetRun(cts::content::AdventureRun& run)
{
    run_ = &run;
}

protocol::BattleStartResult AdventureRunBattleCore::Start(const protocol::BattleSetup& setup)
{
    protocol::BattleStartResult result;
    if (run_ == nullptr)
    {
        result.error = protocol::SetupError::InvalidContent;
        return result;
    }
    const cts::battle::BattleStartResult started =
        run_->StartBattle(ToBattle(setup.battle), setup.seed);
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
    if (run_ == nullptr)
    {
        return protocol::BattleUpdate{};
    }
    return ToProtocol(run_->Submit(ToBattle(authenticated), ToBattle(envelope)));
}

std::vector<protocol::CardView> AdventureRunBattleCore::PileCards(protocol::PlayerId player,
                                                        protocol::CardZone zone) const
{
    if (!run_) return {};
    const auto cards = run_->PileCards(ToBattle(player), ToBattle(zone));
    std::vector<protocol::CardView> result;
    result.reserve(cards.size());
    for (const auto& card : cards) result.push_back(ToProtocol(card));
    return result;
}

protocol::BattleSnapshot AdventureRunBattleCore::Snapshot() const
{
    if (run_ == nullptr)
    {
        return protocol::BattleSnapshot{};
    }
    try
    {
        return ToProtocol(run_->Snapshot());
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
    if (run_ == nullptr || !run_->Cancel(ToBattle(battle), &stopped))
    {
        return protocol::BattleUpdate{};
    }
    return ToProtocol(stopped);
}

std::optional<protocol::BattleSetup> AdventureRunBattleCore::StartedSetup() const
{
    if (run_ == nullptr)
    {
        return std::nullopt;
    }
    const auto& setup = run_->StartedSetup();
    if (!setup.has_value())
    {
        return std::nullopt;
    }
    return ToProtocol(*setup);
}

std::optional<protocol::BattleMapView> AdventureRunBattleCore::StartedMap() const
{
    if (run_ == nullptr || !run_->StartedSetup())
    {
        return std::nullopt;
    }
    return ProjectBattleMap(*run_);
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

bool AdventureRunHost::RestartRoomBattle(HostSession& session, protocol::BattleId battle,
                                         std::uint64_t seed)
{
    protocol::BattleSetup request;
    request.battle = battle;
    request.seed = seed;
    return session.RestartBattleLocal(request, MakeRoomCheckpoint(seed), MakeRestoreFactory(seed));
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
