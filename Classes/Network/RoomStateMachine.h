/***************************************************************************
  文件名称：RoomStateMachine.h
  功    能：维护联机房间的席位、准备状态与开始/中止/恢复转换。
  调用关系：HostSession 持有；房间准备由本模块负责，战斗内 Ready 由核心负责。
  说    明：房主席位固定为 PlayerId 1，访客席位为 PlayerId 2 起，最多 4 人；
            只有房主可发起开始，当前所有在场席位都已连接并准备时才允许开始。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_ROOM_STATE_MACHINE_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_ROOM_STATE_MACHINE_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Protocol/WireTypes.h"

namespace cts::network
{

enum class RoomError
{
    None,
    WrongPhase,
    NotHost,
    WrongPlayer,
    NotInRoom,
    GuestMissing,
    AlreadyReady,
    NotReady
};

struct JoinOutcome
{
    bool accepted = false;
    bool resumed = false;
    protocol::JoinRejectReason reason = protocol::JoinRejectReason::None;
};

class RoomStateMachine
{
public:
    RoomStateMachine(protocol::RoomId room, const std::string& hostName,
                     protocol::PlayerId hostPlayer = protocol::kHostPlayer,
                     protocol::PlayerId guestPlayer = protocol::kGuestPlayer,
                     std::size_t maxPlayers = 2);

    // 访客加入：只允许在 Lobby。空凭证为新加入；非空凭证用于重连已保留的席位。
    JoinOutcome JoinGuest(const std::string& displayName, const std::string& credential = {},
                          const std::string& issuedCredential = {});
    // 断线或保存退出后保留席位但标记离线；凭证保持不变。
    void ReserveGuest();
    // 房主读档时直接恢复离线保留席位。
    void RestoreGuest(const std::string& displayName, const std::string& credential);
    void SetGuestConnected(bool connected);
    void LeaveGuest();

    // 席位准备；成功返回 RoomError::None。
    RoomError SetReady(protocol::PlayerId player, bool ready);

    bool HasGuest() const;
    bool GuestConnected() const;
    const std::string& GuestCredential() const;
    const std::string& GuestDisplayName() const;
    bool CanStart() const;
    std::size_t MaxPlayers() const;
    std::size_t PlayerCount() const;
    bool HasPlayer(protocol::PlayerId player) const;
    bool PlayerConnected(protocol::PlayerId player) const;
    const std::string& PlayerCredential(protocol::PlayerId player) const;
    const std::string& PlayerDisplayName(protocol::PlayerId player) const;
    void ReservePlayer(protocol::PlayerId player);
    void RestorePlayer(protocol::PlayerId player, const std::string& displayName,
                       const std::string& credential);
    JoinOutcome JoinPlayer(protocol::PlayerId player, const std::string& displayName,
                           const std::string& credential, const std::string& issuedCredential);
    void SetPlayerConnected(protocol::PlayerId player, bool connected);
    void LeavePlayer(protocol::PlayerId player);
    // 返回第一个尚未占用的访客席位；满员返回 PlayerId{0}。
    protocol::PlayerId FirstFreeGuestSeat() const;
    // 按重连凭证查找已保留的访客席位；找不到返回 nullopt。
    std::optional<protocol::PlayerId> FindGuestByCredential(const std::string& credential) const;

    // Lobby -> Starting；要求至少两人且当前所有在场、已连接席位均已准备。
    RoomError BeginStart();
    // Starting -> InBattle，记录本场 BattleId。
    RoomError MarkBattleStarted(protocol::BattleId battle);
    // InBattle -> Lobby；中止当前战斗并清空准备，可选择保留或移除访客席位。
    RoomError AbortBattle(bool keepGuest);
    // InBattle -> Lobby；正常结束战斗，清空准备并保留访客席位。
    RoomError FinishBattle();

    protocol::RoomPhase Phase() const;
    protocol::RoomId Room() const;
    std::uint64_t Revision() const;
    protocol::RoomState Snapshot() const;

private:
    int FindPlayer(protocol::PlayerId player) const;

    protocol::RoomId room_;
    protocol::PlayerId hostPlayer_;
    protocol::PlayerId guestPlayer_;
    struct Seat
    {
        std::string name;
        bool present = false;
        bool connected = false;
        bool ready = false;
        std::string credential;
    };
    std::size_t maxPlayers_;
    std::vector<Seat> seats_;
    protocol::RoomPhase phase_;
    std::string hostName_;
    std::string guestName_;
    bool hostReady_;
    bool guestPresent_;
    bool guestConnected_;
    bool guestReady_;
    std::string guestCredential_;
    std::optional<protocol::BattleId> battle_;
    std::uint64_t revision_;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_ROOM_STATE_MACHINE_H_
