#include "Network/HostAdventure.h"

#include <algorithm>
#include <utility>

#include "Network/ProtocolConversions.h"

namespace cts::network
{

namespace
{

std::vector<cts::battle::EnemyDefinitionId> ToBattleEncounters(
    const std::vector<protocol::EnemyDefinitionId>& encounter)
{
    std::vector<cts::battle::EnemyDefinitionId> result;
    result.reserve(encounter.size());
    for (const protocol::EnemyDefinitionId id : encounter)
    {
        result.push_back(ToBattle(id));
    }
    return result;
}

} // namespace

HostAdventure::HostAdventure(const cts::battle::ContentRegistry& content, protocol::RunId run,
                             std::vector<cts::battle::PlayerSetup> players,
                             std::vector<protocol::AdventureRoomId> completedRooms)
    : content_(content),
      state_(content, std::move(players)),
      run_(run),
      completedRooms_(std::move(completedRooms))
{
}

protocol::RoomCheckpoint HostAdventure::MakeCheckpoint(
    protocol::AdventureRoomId room, std::uint64_t seed,
    const std::vector<protocol::EnemyDefinitionId>& encounter) const
{
    protocol::RoomCheckpoint checkpoint;
    checkpoint.beforeRoom.run = run_;
    checkpoint.beforeRoom.players = Players();
    checkpoint.beforeRoom.completedRooms = completedRooms_;
    checkpoint.beforeRoom.defeated = defeated_;
    checkpoint.entry.room = room;
    checkpoint.entry.battleSeed = seed;
    checkpoint.entry.encounter = encounter;
    return checkpoint;
}

std::optional<protocol::BattleSetup> HostAdventure::BeginRoom(
    protocol::BattleId battle, protocol::AdventureRoomId room, std::uint64_t seed,
    const std::vector<protocol::EnemyDefinitionId>& encounter)
{
    const protocol::RoomCheckpoint checkpoint = MakeCheckpoint(room, seed, encounter);
    const auto entered =
        state_.beginBattle(ToBattle(battle), seed, ToBattleEncounters(encounter));
    if (!entered.has_value())
    {
        return std::nullopt;
    }
    checkpoint_ = checkpoint;
    activeBattle_ = battle;
    return ToProtocol(*entered);
}

bool HostAdventure::StartRoomBattle(HostSession& session, protocol::BattleId battle,
                                    protocol::AdventureRoomId room, std::uint64_t seed,
                                    const std::vector<protocol::EnemyDefinitionId>& encounter)
{
    const std::optional<protocol::BattleSetup> setup = BeginRoom(battle, room, seed, encounter);
    if (!setup.has_value() || !checkpoint_.has_value())
    {
        return false;
    }
    if (!session.StartBattleLocal(*setup, *checkpoint_, MakeRestoreFactory()))
    {
        state_.cancelBattle(ToBattle(battle));
        activeBattle_.reset();
        checkpoint_.reset();
        return false;
    }
    return true;
}

protocol::BattleSetup HostAdventure::RestoreForDisconnect(const protocol::RoomCheckpoint& checkpoint,
                                                          protocol::BattleId fresh)
{
    if (activeBattle_.has_value())
    {
        state_.cancelBattle(ToBattle(*activeBattle_));
    }
    checkpoint_ = checkpoint;
    activeBattle_.reset();
    const auto entered = state_.beginBattle(ToBattle(fresh), checkpoint.entry.battleSeed,
                                            ToBattleEncounters(checkpoint.entry.encounter));
    if (entered.has_value())
    {
        activeBattle_ = fresh;
        return ToProtocol(*entered);
    }
    protocol::BattleSetup fallback;
    fallback.battle = fresh;
    fallback.seed = checkpoint.entry.battleSeed;
    fallback.players = checkpoint.beforeRoom.players;
    fallback.encounter = checkpoint.entry.encounter;
    return fallback;
}

RestoreBattleFactory HostAdventure::MakeRestoreFactory()
{
    return [this](const protocol::RoomCheckpoint& checkpoint, protocol::BattleId fresh)
    {
        return RestoreForDisconnect(checkpoint, fresh);
    };
}

bool HostAdventure::ApplyTerminal(const cts::battle::BattleSnapshot& snapshot)
{
    if (!state_.applyTerminal(snapshot))
    {
        return false;
    }
    if (snapshot.outcome.has_value())
    {
        lastOutcome_ = ToProtocol(*snapshot.outcome);
        if (*snapshot.outcome == cts::battle::BattleOutcome::Defeat)
        {
            defeated_ = true;
        }
        else if (checkpoint_.has_value())
        {
            const protocol::AdventureRoomId room = checkpoint_->entry.room;
            if (std::find(completedRooms_.begin(), completedRooms_.end(), room) ==
                completedRooms_.end())
            {
                completedRooms_.push_back(room);
            }
        }
    }
    activeBattle_.reset();
    checkpoint_.reset();
    return true;
}

bool HostAdventure::ApplyTerminal(const protocol::BattleSnapshot& snapshot)
{
    return ApplyTerminal(ToBattle(snapshot));
}

bool HostAdventure::ChooseReward(protocol::BattleId battle, protocol::PlayerId player,
                                 const std::vector<protocol::DeckEntry>& offers,
                                 std::optional<std::size_t> selected)
{
    std::vector<cts::battle::DeckEntry> convertedOffers;
    convertedOffers.reserve(offers.size());
    for (const protocol::DeckEntry& offer : offers)
    {
        convertedOffers.push_back(ToBattle(offer));
    }
    return state_.chooseCardReward(ToBattle(battle), ToBattle(player), convertedOffers, selected);
}

bool HostAdventure::ChooseReward(protocol::BattleId battle, protocol::PlayerId player,
                                 const std::vector<cts::battle::DeckEntry>& offers,
                                 std::optional<std::size_t> selected)
{
    return state_.chooseCardReward(ToBattle(battle), ToBattle(player), offers, selected);
}

std::vector<protocol::PlayerSetup> HostAdventure::Players() const
{
    std::vector<protocol::PlayerSetup> result;
    for (const cts::battle::PlayerSetup& player : state_.players())
    {
        result.push_back(ToProtocol(player));
    }
    return result;
}

std::optional<protocol::BattleId> HostAdventure::ActiveBattle() const
{
    return activeBattle_;
}

std::optional<protocol::RoomCheckpoint> HostAdventure::SavedCheckpoint() const
{
    return checkpoint_;
}

std::optional<protocol::BattleOutcome> HostAdventure::LastOutcome() const
{
    return lastOutcome_;
}

const std::vector<protocol::AdventureRoomId>& HostAdventure::CompletedRooms() const
{
    return completedRooms_;
}

bool HostAdventure::Defeated() const
{
    return defeated_;
}

} // namespace cts::network
