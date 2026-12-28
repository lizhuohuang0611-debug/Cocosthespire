/***************************************************************************
  文件名称：RoomStateMachine.h
  功    能：管理席位加入、准备、开战和离开时的房间状态。
  调用关系：HostSession持有；房间准备由本模块负责，战斗内Ready由核心负责。
  说    明：房主席位固定为PlayerId1，访客席位固定为PlayerId2；只有房主可发起开始，
            双方都在房间且都已准备时才允许开始。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_ROOM_STATE_MACHINE_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_ROOM_STATE_MACHINE_H_

#include <cstdint>
#include <optional>
#include <string>

#include "Protocol/WireTypes.h"

namespace cts::network {

/***************************************************************************
  类型名称：RoomError
  功    能：区分房间错误的取值。
  说    明：取值包括 None、WrongPhase、NotHost、WrongPlayer、NotInRoom 等。
 ***************************************************************************/
enum class RoomError {
  None,
  WrongPhase,
  NotHost,
  WrongPlayer,
  NotInRoom,
  GuestMissing,
  AlreadyReady,
  NotReady
};

/***************************************************************************
  类型名称：JoinOutcome
  功    能：保存加入胜负相关的已接受、已恢复、原因。
  说    明：包含 accepted、resumed、reason 字段。
 ***************************************************************************/
struct JoinOutcome {
  bool accepted = false;
  bool resumed = false;
  protocol::JoinRejectReason reason = protocol::JoinRejectReason::None;
};

/***************************************************************************
  类型名称：RoomStateMachine
  功    能：管理席位加入、准备、开战和离开时的房间状态。
  说    明：通过 JoinGuest、ReserveGuest、RestoreGuest 提供相关操作。
 ***************************************************************************/
class RoomStateMachine {
 public:
  /***************************************************************************
    函数名称：RoomStateMachine
    功    能：初始化 RoomStateMachine 对象，接收房间、房主名称、房主玩家。
    输入参数：room：房间标识；hostName：房主显示名称；hostPlayer：房主玩家，
              默认为 protocol::kHostPlayer；guestPlayer：访客玩家，
              默认为 protocol::kGuestPlayer。
    返 回 值：无。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  RoomStateMachine(protocol::RoomId room, const std::string& hostName,
                   protocol::PlayerId hostPlayer = protocol::kHostPlayer,
                   protocol::PlayerId guestPlayer = protocol::kGuestPlayer);

  /***************************************************************************
    函数名称：JoinGuest
    功    能：处理访客加入或重连请求。
    输入参数：displayName：玩家显示名称；credential：用于核对原席位的重连凭证，默认为{}；
              issuedCredential：已发放凭证，默认为{}。
    返 回 值：加入结果及相应的拒绝原因。
    说    明：只在 Lobby 阶段受理，空凭证表示新加入，非空凭证用于恢复原席位。
   ***************************************************************************/
  JoinOutcome JoinGuest(const std::string& displayName,
                        const std::string& credential = {},
                        const std::string& issuedCredential = {});
  /***************************************************************************
    函数名称：ReserveGuest
    功    能：将访客席位标记为离线并保留。
    输入参数：无。
    返 回 值：无。
    说    明：断线或保存退出后保留原凭证。
   ***************************************************************************/
  void ReserveGuest();
  /***************************************************************************
    函数名称：RestoreGuest
    功    能：从房主存档恢复离线访客席位。
    输入参数：displayName：玩家显示名称；credential：用于核对原席位的重连凭证。
    返 回 值：无。
    说    明：记录原访客姓名和重连凭证。
   ***************************************************************************/
  void RestoreGuest(const std::string& displayName,
                    const std::string& credential);
  /***************************************************************************
    函数名称：SetGuestConnected
    功    能：设置访客已连接。
    输入参数：connected：是否已连接。
    返 回 值：无。
    说    明：由 RoomStateMachine 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetGuestConnected(bool connected);
  /***************************************************************************
    函数名称：LeaveGuest
    功    能：离开访客。
    输入参数：无。
    返 回 值：无。
    说    明：由 RoomStateMachine 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void LeaveGuest();

  /***************************************************************************
    函数名称：SetReady
    功    能：更新指定席位的房间准备状态。
    输入参数：player：玩家身份；ready：是否准备就绪。
    返 回 值：成功时返回 RoomError::None，否则返回对应的房间错误。
    说    明：房间准备状态用于启动战斗。
   ***************************************************************************/
  RoomError SetReady(protocol::PlayerId player, bool ready);

  /***************************************************************************
    函数名称：HasGuest
    功    能：检查是否存在访客。
    输入参数：无。
    返 回 值：检查通过时为 true，否则为 false。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  bool HasGuest() const;
  /***************************************************************************
    函数名称：GuestConnected
    功    能：访客已连接。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  bool GuestConnected() const;
  /***************************************************************************
    函数名称：GuestCredential
    功    能：取得访客凭证。
    输入参数：无。
    返 回 值：访客凭证对应的文本的引用。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  const std::string& GuestCredential() const;
  /***************************************************************************
    函数名称：GuestDisplayName
    功    能：取得访客显示名称。
    输入参数：无。
    返 回 值：访客显示名称对应的文本的引用。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  const std::string& GuestDisplayName() const;
  /***************************************************************************
    函数名称：CanStart
    功    能：判断能否开始。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  bool CanStart() const;

  /***************************************************************************
    函数名称：BeginStart
    功    能：开始开战准备。
    输入参数：无。
    返 回 值：成功时返回 RoomError::None，否则返回对应的房间错误。
    说    明：双方在场并准备就绪时从 Lobby 进入 Starting。
   ***************************************************************************/
  RoomError BeginStart();
  /***************************************************************************
    函数名称：MarkBattleStarted
    功    能：登记本场战斗编号。
    输入参数：battle：战斗场次。
    返 回 值：成功时返回 RoomError::None，否则返回对应的房间错误。
    说    明：从 Starting 进入 InBattle。
   ***************************************************************************/
  RoomError MarkBattleStarted(protocol::BattleId battle);
  /***************************************************************************
    函数名称：AbortBattle
    功    能：中止当前战斗。
    输入参数：keepGuest：是否保留访客。
    返 回 值：成功时返回 RoomError::None，否则返回对应的房间错误。
    说    明：从 InBattle 返回 Lobby，清空双方准备状态，按参数决定是否保留访客。
   ***************************************************************************/
  RoomError AbortBattle(bool keepGuest);
  /***************************************************************************
    函数名称：FinishBattle
    功    能：完成当前战斗。
    输入参数：无。
    返 回 值：成功时返回 RoomError::None，否则返回对应的房间错误。
    说    明：从 InBattle 返回 Lobby，清空准备状态并保留访客席位。
   ***************************************************************************/
  RoomError FinishBattle();

  /***************************************************************************
    函数名称：Phase
    功    能：读取当前房间阶段。
    输入参数：无。
    返 回 值：房间阶段。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  protocol::RoomPhase Phase() const;
  /***************************************************************************
    函数名称：Room
    功    能：读取当前房间信息。
    输入参数：无。
    返 回 值：房间编号。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  protocol::RoomId Room() const;
  /***************************************************************************
    函数名称：Revision
    功    能：取得修订号。
    输入参数：无。
    返 回 值：修订号。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  std::uint64_t Revision() const;
  /***************************************************************************
    函数名称：Snapshot
    功    能：读取房间状态。
    输入参数：无。
    返 回 值：房间状态。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  protocol::RoomState Snapshot() const;

 private:
  /***************************************************************************
    函数名称：FindPlayer
    功    能：计算数值中的查找玩家。
    输入参数：player：玩家身份。
    返 回 值：查找玩家。
    说    明：查询 RoomStateMachine 当前保存的数据。
   ***************************************************************************/
  int FindPlayer(protocol::PlayerId player) const;

  protocol::RoomId room_;
  protocol::PlayerId hostPlayer_;
  protocol::PlayerId guestPlayer_;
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

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_ROOM_STATE_MACHINE_H_
