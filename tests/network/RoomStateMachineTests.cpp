/***************************************************************************
  文件名称：RoomStateMachineTests.cpp
  功    能：验证房间状态机相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 RoomStateMachine、TestSupport 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <string>

#include "Network/RoomStateMachine.h"
#include "TestSupport.h"

namespace cts::test {

using namespace cts::network;
using namespace cts::protocol;

namespace {

constexpr RoomId kRoom = 77;

/***************************************************************************
  函数名称：TestInitialState
  功    能：验证初始状态的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 room.Snapshot、Check、room.HasGuest。
 ***************************************************************************/
void TestInitialState() {
  RoomStateMachine room(kRoom, "Host");
  const RoomState state = room.Snapshot();
  Check(state.room == kRoom, "room: initial room id");
  Check(state.phase == RoomPhase::Lobby, "room: initial phase is Lobby");
  Check(state.players.size() == 1, "room: only host present initially");
  Check(state.players[0].player == kHostPlayer && state.players[0].isHost,
        "room: host seat is player 1");
  Check(state.players[0].displayName == "Host", "room: host display name kept");
  Check(!state.players[0].ready, "room: host starts not ready");
  Check(!state.battle.has_value(), "room: no battle initially");
  Check(!room.HasGuest(), "room: no guest initially");
  Check(room.Revision() == 1, "room: initial revision is 1");
}

/***************************************************************************
  函数名称：TestJoinRules
  功    能：验证加入规则的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、room.JoinGuest、room.HasGuest。
 ***************************************************************************/
void TestJoinRules() {
  RoomStateMachine room(kRoom, "Host");
  Check(room.JoinGuest("").reason == JoinRejectReason::InvalidName,
        "room: empty guest name rejected");
  Check(!room.HasGuest(), "room: rejected empty name does not occupy seat");

  const JoinOutcome accepted = room.JoinGuest("Guest");
  Check(accepted.accepted && accepted.reason == JoinRejectReason::None,
        "room: first guest accepted");
  const std::uint64_t afterJoin = room.Revision();

  const JoinOutcome second = room.JoinGuest("Other");
  Check(!second.accepted && second.reason == JoinRejectReason::RoomFull,
        "room: second guest rejected RoomFull");
  Check(room.Revision() == afterJoin,
        "room: rejected join does not bump revision");

  const RoomState state = room.Snapshot();
  Check(state.players.size() == 2, "room: two players after join");
  Check(state.players[1].player == kGuestPlayer && !state.players[1].isHost,
        "room: guest seat is player 2");
  Check(state.players[1].displayName == "Guest",
        "room: guest display name kept");
  Check(!state.players[1].ready, "room: guest starts not ready");
}

/***************************************************************************
  函数名称：TestReadyRules
  功    能：验证准备状态规则的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、room.SetReady、room.CanStart。
 ***************************************************************************/
void TestReadyRules() {
  RoomStateMachine room(kRoom, "Host");
  Check(room.SetReady(kGuestPlayer, true) == RoomError::NotInRoom,
        "room: absent guest cannot ready");
  Check(room.SetReady(PlayerId{9}, true) == RoomError::NotInRoom,
        "room: unknown player cannot ready");
  Check(room.SetReady(kHostPlayer, false) == RoomError::NotReady,
        "room: host unready when not ready rejected");
  Check(room.SetReady(kHostPlayer, true) == RoomError::None,
        "room: host ready accepted");
  Check(room.SetReady(kHostPlayer, true) == RoomError::AlreadyReady,
        "room: host double ready rejected");

  Check(!room.CanStart(), "room: cannot start without guest");
  Check(room.BeginStart() == RoomError::GuestMissing,
        "room: begin start without guest rejected");
  Check(room.Phase() == RoomPhase::Lobby,
        "room: failed begin start keeps Lobby");

  Check(room.JoinGuest("Guest").accepted, "room: guest joins after host ready");
  Check(!room.CanStart(), "room: cannot start before guest ready");
  Check(room.BeginStart() == RoomError::NotReady,
        "room: begin start before guest ready rejected");

  Check(room.SetReady(kGuestPlayer, true) == RoomError::None,
        "room: guest ready accepted");
  Check(room.CanStart(), "room: can start when both ready");

  const RoomState state = room.Snapshot();
  Check(state.players[0].ready && state.players[1].ready,
        "room: snapshot shows both ready");
}

/***************************************************************************
  函数名称：TestStartAndBattleTransitions
  功    能：验证开始与战斗转换的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 room.JoinGuest、room.SetReady、Check。
 ***************************************************************************/
void TestStartAndBattleTransitions() {
  RoomStateMachine room(kRoom, "Host");
  room.JoinGuest("Guest");
  room.SetReady(kHostPlayer, true);
  room.SetReady(kGuestPlayer, true);
  Check(room.BeginStart() == RoomError::None,
        "room: begin start accepted when both ready");
  Check(room.Phase() == RoomPhase::Starting,
        "room: phase Starting after begin");

  Check(room.BeginStart() == RoomError::WrongPhase,
        "room: second begin start rejected");
  Check(room.SetReady(kHostPlayer, false) == RoomError::WrongPhase,
        "room: ready change rejected in Starting");
  Check(room.JoinGuest("Late").reason == JoinRejectReason::RoomInProgress,
        "room: join rejected in Starting");

  Check(room.MarkBattleStarted(BattleId{55}) == RoomError::None,
        "room: mark battle started accepted");
  Check(room.Phase() == RoomPhase::InBattle, "room: phase InBattle");
  RoomState state = room.Snapshot();
  Check(state.battle.has_value() && *state.battle == BattleId{55},
        "room: snapshot records battle id");
  Check(room.JoinGuest("Late").reason == JoinRejectReason::RoomInProgress,
        "room: join rejected InBattle");

  // AbortBattle 保留访客时回到大厅、清空双方准备，访客仍占席位。
  Check(room.AbortBattle(true) == RoomError::None,
        "room: abort battle keeping guest");
  state = room.Snapshot();
  Check(state.phase == RoomPhase::Lobby, "room: Lobby after abort");
  Check(!state.battle.has_value(), "room: battle cleared after abort");
  Check(state.players.size() == 2, "room: guest kept after abort(true)");
  Check(!state.players[0].ready && !state.players[1].ready,
        "room: both ready cleared after abort");
  Check(room.AbortBattle(true) == RoomError::WrongPhase,
        "room: abort rejected outside battle");
  Check(room.FinishBattle() == RoomError::WrongPhase,
        "room: finish rejected outside battle");

  // 重新准备并开战，FinishBattle 保留访客并清空准备。
  room.SetReady(kHostPlayer, true);
  room.SetReady(kGuestPlayer, true);
  Check(room.BeginStart() == RoomError::None,
        "room: second begin start accepted");
  Check(room.AbortBattle(false) == RoomError::None,
        "room: abort from Starting accepted");
  Check(!room.HasGuest(), "room: abort(false) in Starting removes guest");
  Check(room.Phase() == RoomPhase::Lobby,
        "room: Lobby after abort in Starting");

  room.JoinGuest("Guest2");
  room.SetReady(kHostPlayer, true);
  room.SetReady(kGuestPlayer, true);
  Check(room.BeginStart() == RoomError::None,
        "room: third begin start accepted");
  Check(room.MarkBattleStarted(BattleId{56}) == RoomError::None,
        "room: second battle marked");
  Check(room.FinishBattle() == RoomError::None, "room: finish battle accepted");
  state = room.Snapshot();
  Check(state.phase == RoomPhase::Lobby, "room: Lobby after finish");
  Check(!state.battle.has_value(), "room: battle cleared after finish");
  Check(state.players.size() == 2, "room: guest kept after finish");
  Check(!state.players[0].ready && !state.players[1].ready,
        "room: ready cleared after finish");
  Check(state.players[1].displayName == "Guest2",
        "room: guest name kept after finish");
}

/***************************************************************************
  函数名称：TestLeaveGuest
  功    能：验证离开访客的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 room.Revision、room.LeaveGuest、Check。
 ***************************************************************************/
void TestLeaveGuest() {
  RoomStateMachine room(kRoom, "Host");
  const std::uint64_t before = room.Revision();
  room.LeaveGuest();
  Check(room.Revision() == before, "room: leaving without guest is a no-op");

  room.JoinGuest("Guest");
  room.SetReady(kGuestPlayer, true);
  const std::uint64_t joined = room.Revision();
  room.LeaveGuest();
  Check(!room.HasGuest(), "room: guest removed by LeaveGuest");
  Check(room.Revision() == joined + 1, "room: LeaveGuest bumps revision once");
  Check(room.Snapshot().players.size() == 1,
        "room: snapshot only host after leave");
  Check(room.SetReady(kHostPlayer, true) == RoomError::None,
        "room: host can ready after guest leaves");
  Check(!room.CanStart(), "room: cannot start after guest left");
}

}  // namespace

/***************************************************************************
  函数名称：RunRoomStateMachineTests
  功    能：执行房间状态机测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 TestInitialState、TestJoinRules、TestReadyRules。
 ***************************************************************************/
bool RunRoomStateMachineTests() {
  TestInitialState();
  TestJoinRules();
  TestReadyRules();
  TestStartAndBattleTransitions();
  TestLeaveGuest();
  return FinishSuite("RoomStateMachine");
}

}  // namespace cts::test
