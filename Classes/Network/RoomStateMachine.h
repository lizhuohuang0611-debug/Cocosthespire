/***************************************************************************
  文件名称：RoomStateMachine.h
  功    能：维护联机房间的席位、准备状态与开始/中止/恢复转换。
  调用关系：HostSession 持有；房间准备由本模块负责，战斗内 Ready 由核心负责。
  说    明：房主席位固定为 PlayerId 1，访客席位固定为 PlayerId 2；
            只有房主可发起开始，双方都在房间且都已准备时才允许开始。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_ROOM_STATE_MACHINE_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_ROOM_STATE_MACHINE_H_

#include <cstdint>
#include <optional>
#include <string>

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
    protocol::JoinRejectReason reason = protocol::JoinRejectReason::None;
};

class RoomStateMachine
{
public:
    RoomStateMachine(protocol::RoomId room, const std::string& hostName,
                     protocol::PlayerId hostPlayer = protocol::kHostPlayer,
                     protocol::PlayerId guestPlayer = protocol::kGuestPlayer);

    // 访客加入：只允许在 Lobby 且访客席位为空时接受。
    JoinOutcome JoinGuest(const std::string& displayName);
    void LeaveGuest();

    // 席位准备；成功返回 RoomError::None。
    RoomError SetReady(protocol::PlayerId player, bool ready);

    bool HasGuest() const;
    bool CanStart() const;

    // Lobby -> Starting；要求双方在场且均已准备。
    RoomError BeginStart();
    // Starting -> InBattle，记录本场 BattleId。
    RoomError MarkBattleStarted(protocol::BattleId battle);
    // InBattle -> Lobby；中止当前战斗并清空双方准备，可选择保留或移除访客席位。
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
    protocol::RoomPhase phase_;
    std::string hostName_;
    std::string guestName_;
    bool hostReady_;
    bool guestPresent_;
    bool guestReady_;
    std::optional<protocol::BattleId> battle_;
    std::uint64_t revision_;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_ROOM_STATE_MACHINE_H_
