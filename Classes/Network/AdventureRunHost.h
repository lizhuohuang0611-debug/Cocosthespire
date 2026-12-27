/***************************************************************************
  文件名称：AdventureRunHost.h
  功    能：把 B 的 AdventureRun 接入房主会话，作为联机冒险唯一权威记录。
  调用关系：房主装配时构造 AdventureRunBattleCore 注入 HostSession，并用
            AdventureRunHost 发起房间战斗、接管断线恢复和终局结算。
  说    明：永久资源、当前房间、检查点和事件状态只存在于 AdventureRun；
            网络层不保存第二份 GameState，也不接受客户端指定的牌组或遭遇。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_ADVENTURE_RUN_HOST_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_ADVENTURE_RUN_HOST_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "Content/AdventureRun.h"
#include "Network/BattleCore.h"
#include "Network/HostSession.h"
#include "Protocol/WireTypes.h"

namespace cts::network
{

// Project the current stage and actual visits without exposing private run state.
// Returns no map before a room is entered or if the stage cannot be represented.
std::optional<protocol::BattleMapView> ProjectBattleMap(const cts::content::AdventureRun& run);

class AdventureRunBattleCore final : public IBattleCore
{
public:
    AdventureRunBattleCore();
    explicit AdventureRunBattleCore(cts::content::AdventureRun& run);
    void SetRun(cts::content::AdventureRun& run);

    protocol::BattleStartResult Start(const protocol::BattleSetup& setup) override;
    protocol::BattleUpdate Submit(protocol::PlayerId authenticated,
                                  const protocol::CommandEnvelope& envelope) override;
    protocol::BattleSnapshot Snapshot() const override;
    std::vector<protocol::CardView> PileCards(protocol::PlayerId player,
                                              protocol::CardZone zone) const override;
    protocol::BattleUpdate Abort(protocol::BattleId battle,
                                 protocol::BattleStopReason reason) override;
    std::optional<protocol::BattleSetup> StartedSetup() const override;
    std::optional<protocol::BattleMapView> StartedMap() const override;

private:
    cts::content::AdventureRun* run_;
};

class AdventureRunHost
{
public:
    AdventureRunHost(cts::content::AdventureRun& run, protocol::RunId runId = protocol::RunId{1});

    // 以 AdventureRun 当前房间和永久资源开战；客户端提供的玩家与遭遇不参与装配。
    bool StartRoomBattle(HostSession& session, protocol::BattleId battle, std::uint64_t seed);
    bool RestartRoomBattle(HostSession& session, protocol::BattleId battle, std::uint64_t seed);
    RestoreBattleFactory MakeRestoreFactory(std::uint64_t seed);
    protocol::RoomCheckpoint MakeRoomCheckpoint(std::uint64_t seed) const;

    std::optional<cts::content::BattleSettlement> Finish();
    std::optional<cts::content::AdventureCardOffer> OpenCards(
        protocol::BattleId battle, protocol::PlayerId player,
        cts::battle::DecisionRandom& random, cts::content::RewardOptions options = {});
    bool ChooseCard(protocol::BattleId battle, protocol::PlayerId player,
                    std::optional<std::size_t> selected);
    std::optional<cts::content::AdventureCheckpoint> Checkpoint() const;

    cts::content::AdventureRun& Run();
    const cts::content::AdventureRun& Run() const;

private:
    cts::content::AdventureRun& run_;
    protocol::RunId runId_;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_ADVENTURE_RUN_HOST_H_
