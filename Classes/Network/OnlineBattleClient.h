/***************************************************************************
  文件名称：OnlineBattleClient.h
  功    能：把房主/访客网络会话适配成 A 的 cts::battle::IBattleClient，供 C 的 BattleScene 统一调用。
  调用关系：房主应用持有 HostSession 与 HostBattleClient；访客应用持有 GuestBattleClient。
  说    明：联机双方共享房主唯一权威 BattleSystem；访客端只转发命令、接收广播帧与回执。
            不创建第二个真实战斗，也不在适配器内重复规则。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_BATTLE_CLIENT_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_BATTLE_CLIENT_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Core/Contracts/BattleSystem.h"
#include "Network/ClientSession.h"
#include "Network/HostSession.h"
#include "Protocol/WireTypes.h"

namespace cts::network
{

class OnlineBattleClient : public cts::battle::IBattleClient
{
public:
    std::optional<cts::battle::EnemyDefinitionId> EnemyDefinitionAt(
        cts::battle::BattleId battle, std::size_t slot) const;
    std::vector<cts::battle::CardView> PileCards(cts::battle::CardZone zone) const;

protected:
    std::optional<protocol::PrivatePileView> privatePiles_;

private:
    virtual const protocol::BattleSetup* CurrentSetup() const = 0;
};

class HostBattleClient final : public OnlineBattleClient
{
public:
    explicit HostBattleClient(HostSession& session);

    cts::battle::CommandId submit(cts::battle::BattleViewStamp observed,
                                  cts::battle::BattleCommand command) override;
    std::optional<cts::battle::BattleSnapshot> latestSnapshot() const override;
    std::vector<cts::battle::BattleUpdate> pollUpdates() override;

    void Poll();
    bool SetLocalReady(bool ready);
    bool Resend(cts::battle::CommandId id);
    bool StartBattleLocal(const cts::battle::BattleSetup& setup,
                          const protocol::RoomCheckpoint& checkpoint,
                          RestoreBattleFactory restoreFactory);
    void Close();
    std::optional<protocol::BattleResolution> FinalResolution() const;
    HostSession& Session();

private:
    const protocol::BattleSetup* CurrentSetup() const override;
    void Drain();

    HostSession& session_;
    std::optional<cts::battle::BattleSnapshot> latest_;
    std::vector<cts::battle::BattleUpdate> updates_;
};

class GuestBattleClient final : public OnlineBattleClient
{
public:
    explicit GuestBattleClient(std::unique_ptr<ClientSession> session);
    GuestBattleClient(const std::string& host, std::uint16_t port, protocol::RoomId room,
                      const std::string& displayName, int timeoutMs = 2000,
                      std::string* error = nullptr);

    cts::battle::CommandId submit(cts::battle::BattleViewStamp observed,
                                  cts::battle::BattleCommand command) override;
    std::optional<cts::battle::BattleSnapshot> latestSnapshot() const override;
    std::vector<cts::battle::BattleUpdate> pollUpdates() override;

    void Poll();
    void SetCredential(const std::string& credential);
    bool StartJoin();
    bool LeaveRoom(protocol::LeaveRoomReason reason);
    bool SendReady(bool ready);
    bool SendAdventureAction(std::uint64_t request, const std::vector<std::uint8_t>& payload);
    bool Resend(protocol::CommandId id);
    bool Valid() const;
    bool JoinAccepted() const;
    bool JoinResumed() const;
    const std::string& IssuedCredential() const;
    protocol::RunId JoinRunId() const;
    bool LeaveAcked() const;
    bool RoomPaused() const;
    bool TakeRoomPaused(protocol::RoomPausedNotice& notice);
    bool Connected() const;
    protocol::PlayerId Self() const;
    std::optional<protocol::BattleId> ActiveBattle() const;
    std::optional<protocol::BattleResolution> FinalResolution() const;
    const std::string& LastError() const;
    ClientSession* Session();

private:
    const protocol::BattleSetup* CurrentSetup() const override;
    void Drain();

    std::unique_ptr<ClientSession> session_;
    std::optional<cts::battle::BattleSnapshot> latest_;
    std::vector<cts::battle::BattleUpdate> updates_;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_BATTLE_CLIENT_H_
