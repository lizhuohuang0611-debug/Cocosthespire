/***************************************************************************
  文件名称：HostAdventure.h
  功    能：声明用于协调房主的战斗开场、房间检查点和终局处理的接口和数据类型。
  调用关系：房主应用在开战前、访客断线重开、终局结算和选奖励时调用。
  说    明：永久牌组、HP、遗物、奖励均以房主侧GameState为准；访客只通过同步与终局帧获得结果。
            不恢复断线前的命令队列，也不做房主迁移。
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

namespace cts::network {

/***************************************************************************
  类型名称：HostAdventure
  功    能：协调房主的战斗开场、房间检查点和终局处理。
  说    明：通过 MakeCheckpoint、BeginRoom、StartRoomBattle 提供相关操作。
 ***************************************************************************/
class HostAdventure {
 public:
  /***************************************************************************
    函数名称：HostAdventure
    功    能：初始化 HostAdventure 对象，接收内容、执行、玩家。
    输入参数：content：提供可信定义和规则的内容库；run：所属的冒险编号；players：参与本局的玩家列表；
              completedRooms：已完成的房间，默认为 {}。
    返 回 值：无。
    说    明：由 HostAdventure 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  HostAdventure(const cts::battle::ContentRegistry& content,
                protocol::RunId run,
                std::vector<cts::battle::PlayerSetup> players,
                std::vector<protocol::AdventureRoomId> completedRooms = {});

  /***************************************************************************
    函数名称：MakeCheckpoint
    功    能：构造检查点。
    输入参数：room：房间标识；seed：用于复现随机序列的种子；encounter：遭遇配置。
    返 回 值：房间检查点。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  protocol::RoomCheckpoint MakeCheckpoint(
      protocol::AdventureRoomId room, std::uint64_t seed,
      const std::vector<protocol::EnemyDefinitionId>& encounter) const;

  /***************************************************************************
    函数名称：BeginRoom
    功    能：计算可选入场配置中的开始房间。
    输入参数：battle：战斗场次；room：房间标识；seed：用于复现随机序列的种子；encounter：遭遇配置。
    返 回 值：入场配置，未取得结果时为空。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  std::optional<protocol::BattleSetup> BeginRoom(
      protocol::BattleId battle, protocol::AdventureRoomId room,
      std::uint64_t seed,
      const std::vector<protocol::EnemyDefinitionId>& encounter);

  /***************************************************************************
    函数名称：StartRoomBattle
    功    能：开始房间战斗。
    输入参数：session：当前会话；battle：战斗场次；room：房间标识；seed：用于复现随机序列的种子；
              encounter：遭遇配置。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  bool StartRoomBattle(
      HostSession& session, protocol::BattleId battle,
      protocol::AdventureRoomId room, std::uint64_t seed,
      const std::vector<protocol::EnemyDefinitionId>& encounter);

  /***************************************************************************
    函数名称：RestoreForDisconnect
    功    能：恢复对应断线。
    输入参数：checkpoint：用于恢复进度的检查点；fresh：是否为新建会话。
    返 回 值：入场配置。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  protocol::BattleSetup RestoreForDisconnect(
      const protocol::RoomCheckpoint& checkpoint, protocol::BattleId fresh);
  /***************************************************************************
    函数名称：MakeRestoreFactory
    功    能：构造恢复工厂。
    输入参数：无。
    返 回 值：恢复战斗工厂。
    说    明：由 HostAdventure 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  RestoreBattleFactory MakeRestoreFactory();

  /***************************************************************************
    函数名称：ApplyTerminal
    功    能：应用终局。
    输入参数：snapshot：已发布的战斗状态快照。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 HostAdventure 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyTerminal(const cts::battle::BattleSnapshot& snapshot);
  /***************************************************************************
    函数名称：ApplyTerminal
    功    能：应用终局。
    输入参数：snapshot：已发布的战斗状态快照。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 HostAdventure 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyTerminal(const protocol::BattleSnapshot& snapshot);

  /***************************************************************************
    函数名称：ChooseReward
    功    能：选择奖励。
    输入参数：battle：战斗场次；player：玩家身份；offers：当前提供的奖励候选；
              selected：已选中的条目。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  bool ChooseReward(protocol::BattleId battle, protocol::PlayerId player,
                    const std::vector<protocol::DeckEntry>& offers,
                    std::optional<std::size_t> selected);
  /***************************************************************************
    函数名称：ChooseReward
    功    能：选择奖励。
    输入参数：battle：战斗场次；player：玩家身份；offers：当前提供的奖励候选；
              selected：已选中的条目。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  bool ChooseReward(protocol::BattleId battle, protocol::PlayerId player,
                    const std::vector<cts::battle::DeckEntry>& offers,
                    std::optional<std::size_t> selected);

  /***************************************************************************
    函数名称：Players
    功    能：计算玩家入场配置列表中的玩家。
    输入参数：无。
    返 回 值：玩家入场配置列表。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  std::vector<protocol::PlayerSetup> Players() const;
  /***************************************************************************
    函数名称：ActiveBattle
    功    能：取得活跃战斗。
    输入参数：无。
    返 回 值：战斗场次，未取得结果时为空。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  std::optional<protocol::BattleId> ActiveBattle() const;
  /***************************************************************************
    函数名称：SavedCheckpoint
    功    能：已保存检查点。
    输入参数：无。
    返 回 值：房间检查点，未取得结果时为空。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  std::optional<protocol::RoomCheckpoint> SavedCheckpoint() const;
  /***************************************************************************
    函数名称：LastOutcome
    功    能：取得上一次胜负。
    输入参数：无。
    返 回 值：胜负结果，未取得结果时为空。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  std::optional<protocol::BattleOutcome> LastOutcome() const;
  /***************************************************************************
    函数名称：CompletedRooms
    功    能：取得完成房间。
    输入参数：无。
    返 回 值：冒险房间编号列表的引用。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
  const std::vector<protocol::AdventureRoomId>& CompletedRooms() const;
  /***************************************************************************
    函数名称：Defeated
    功    能：已战败。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 HostAdventure 当前保存的数据。
   ***************************************************************************/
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

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_HOST_ADVENTURE_H_
