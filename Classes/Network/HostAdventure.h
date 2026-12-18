/***************************************************************************
  文件名称：HostAdventure.h
  功    能：把 A 的 GameState 与 D 的 RoomCheckpoint/断线恢复接起来，管理永久冒险状态。
  调用关系：房主应用在开战前、访客断线重开、终局结算和选奖励时调用。
  说    明：永久牌组、HP、遗物、奖励均以房主侧 GameState 为准；访客只通过同步与终局帧
            获得结果。不恢复断线前的命令队列，也不做房主迁移。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_HOST_ADVENTURE_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_HOST_ADVENTURE_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "Core/Contracts/GameState.h"
#include "Network/BattleCore.h"
#include "Network/HostSession.h"
#include "Protocol/WireTypes.h"

namespace cts::network
{

class HostAdventure
{
public:
    HostAdventure(const cts::battle::ContentRegistry& content, protocol::RunId run,
                  std::vector<cts::battle::PlayerSetup> players,
                  std::vector<protocol::AdventureRoomId> completedRooms = {});

    protocol::RoomCheckpoint MakeCheckpoint(protocol::AdventureRoomId room, std::uint64_t seed,
                                            const std::vector<protocol::EnemyDefinitionId>& encounter) const;

    std::optional<protocol::BattleSetup> BeginRoom(
        protocol::BattleId battle, protocol::AdventureRoomId room, std::uint64_t seed,
        const std::vector<protocol::EnemyDefinitionId>& encounter);

    bool StartRoomBattle(HostSession& session, protocol::BattleId battle,
                         protocol::AdventureRoomId room, std::uint64_t seed,
                         const std::vector<protocol::EnemyDefinitionId>& encounter);

    protocol::BattleSetup RestoreForDisconnect(const protocol::RoomCheckpoint& checkpoint,
                                               protocol::BattleId fresh);
    RestoreBattleFactory MakeRestoreFactory();

    bool ApplyTerminal(const cts::battle::BattleSnapshot& snapshot);
    bool ApplyTerminal(const protocol::BattleSnapshot& snapshot);

    bool ChooseReward(protocol::BattleId battle, protocol::PlayerId player,
                      const std::vector<protocol::DeckEntry>& offers,
                      std::optional<std::size_t> selected);
    bool ChooseReward(protocol::BattleId battle, protocol::PlayerId player,
                      const std::vector<cts::battle::DeckEntry>& offers,
                      std::optional<std::size_t> selected);

    std::vector<protocol::PlayerSetup> Players() const;
    std::optional<protocol::BattleId> ActiveBattle() const;
    std::optional<protocol::RoomCheckpoint> SavedCheckpoint() const;
    std::optional<protocol::BattleOutcome> LastOutcome() const;
    const std::vector<protocol::AdventureRoomId>& CompletedRooms() const;
    bool Defeated() const;

private:
    const cts::battle::ContentRegistry& content_;
    cts::battle::GameState state_;
    protocol::RunId run_{};
    std::vector<protocol::AdventureRoomId> completedRooms_;
    bool defeated_ = false;
    std::optional<protocol::BattleId> activeBattle_;
    std::optional<protocol::RoomCheckpoint> checkpoint_;
    std::optional<protocol::BattleOutcome> lastOutcome_;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_HOST_ADVENTURE_H_
