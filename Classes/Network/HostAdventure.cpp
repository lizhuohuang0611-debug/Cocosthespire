/***************************************************************************
  文件名称：HostAdventure.cpp
  功    能：实现协调房主的战斗开场、房间检查点和终局处理。
  调用关系：MissingColorlessTests、RoninCardRuntimeTests、ContentNetworkTests 引用本文件的实现，
            主要使用 ProtocolConversions 中的声明。
  说    明：对应 HostAdventure.h 的接口，文件内辅助逻辑服务于协调房主的战斗开场、房间检查点和终局处理。
 ***************************************************************************/
#include "Network/HostAdventure.h"

#include <algorithm>
#include <utility>

#include "Network/ProtocolConversions.h"

namespace cts::network {

namespace {

/***************************************************************************
  函数名称：ToBattleEncounters
  功    能：转为战斗遭遇。
  输入参数：encounter：遭遇配置。
  返 回 值：敌人定义编号列表。
  说    明：处理过程中调用 ToBattle。
 ***************************************************************************/
std::vector<cts::battle::EnemyDefinitionId> ToBattleEncounters(
    const std::vector<protocol::EnemyDefinitionId>& encounter) {
  std::vector<cts::battle::EnemyDefinitionId> result;
  result.reserve(encounter.size());
  for (const protocol::EnemyDefinitionId id : encounter) {
    result.push_back(ToBattle(id));
  }
  return result;
}

}  // namespace

/***************************************************************************
  函数名称：HostAdventure::HostAdventure
  功    能：初始化 HostAdventure 对象，接收内容、执行、玩家。
  输入参数：content：提供可信定义和规则的内容库；run：所属的冒险编号；players：参与本局的玩家列表；
            completedRooms：已完成的房间。
  返 回 值：无。
  说    明：由 HostAdventure 提供，使用当前实例的状态。
 ***************************************************************************/
HostAdventure::HostAdventure(
    const cts::battle::ContentRegistry& content, protocol::RunId run,
    std::vector<cts::battle::PlayerSetup> players,
    std::vector<protocol::AdventureRoomId> completedRooms)
    : content_(content),
      state_(content, std::move(players)),
      run_(run),
      completedRooms_(std::move(completedRooms)) {}

/***************************************************************************
  函数名称：HostAdventure::MakeCheckpoint
  功    能：构造检查点。
  输入参数：room：房间标识；seed：用于复现随机序列的种子；encounter：遭遇配置。
  返 回 值：房间检查点。
  说    明：处理过程中调用 Players。
 ***************************************************************************/
protocol::RoomCheckpoint HostAdventure::MakeCheckpoint(
    protocol::AdventureRoomId room, std::uint64_t seed,
    const std::vector<protocol::EnemyDefinitionId>& encounter) const {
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

/***************************************************************************
  函数名称：HostAdventure::BeginRoom
  功    能：计算可选入场配置中的开始房间。
  输入参数：battle：战斗场次；room：房间标识；seed：用于复现随机序列的种子；encounter：遭遇配置。
  返 回 值：入场配置，未取得结果时为空。
  说    明：处理过程中调用 MakeCheckpoint、state_.beginBattle、ToBattle。
 ***************************************************************************/
std::optional<protocol::BattleSetup> HostAdventure::BeginRoom(
    protocol::BattleId battle, protocol::AdventureRoomId room,
    std::uint64_t seed,
    const std::vector<protocol::EnemyDefinitionId>& encounter) {
  const protocol::RoomCheckpoint checkpoint =
      MakeCheckpoint(room, seed, encounter);
  const auto entered =
      state_.beginBattle(ToBattle(battle), seed, ToBattleEncounters(encounter));
  if (!entered.has_value()) {
    return std::nullopt;
  }
  checkpoint_ = checkpoint;
  activeBattle_ = battle;
  return ToProtocol(*entered);
}

/***************************************************************************
  函数名称：HostAdventure::StartRoomBattle
  功    能：开始房间战斗。
  输入参数：session：当前会话；battle：战斗场次；room：房间标识；seed：用于复现随机序列的种子；
            encounter：遭遇配置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 BeginRoom、session.StartBattleLocal、MakeRestoreFactory。
 ***************************************************************************/
bool HostAdventure::StartRoomBattle(
    HostSession& session, protocol::BattleId battle,
    protocol::AdventureRoomId room, std::uint64_t seed,
    const std::vector<protocol::EnemyDefinitionId>& encounter) {
  const std::optional<protocol::BattleSetup> setup =
      BeginRoom(battle, room, seed, encounter);
  if (!setup.has_value() || !checkpoint_.has_value()) {
    return false;
  }
  if (!session.StartBattleLocal(*setup, *checkpoint_, MakeRestoreFactory())) {
    state_.cancelBattle(ToBattle(battle));
    activeBattle_.reset();
    checkpoint_.reset();
    return false;
  }
  return true;
}

/***************************************************************************
  函数名称：HostAdventure::RestoreForDisconnect
  功    能：恢复对应断线。
  输入参数：checkpoint：用于恢复进度的检查点；fresh：是否为新建会话。
  返 回 值：入场配置。
  说    明：处理过程中调用 state_.cancelBattle、ToBattle、state_.beginBattle。
 ***************************************************************************/
protocol::BattleSetup HostAdventure::RestoreForDisconnect(
    const protocol::RoomCheckpoint& checkpoint, protocol::BattleId fresh) {
  if (activeBattle_.has_value()) {
    state_.cancelBattle(ToBattle(*activeBattle_));
  }
  checkpoint_ = checkpoint;
  activeBattle_.reset();
  const auto entered =
      state_.beginBattle(ToBattle(fresh), checkpoint.entry.battleSeed,
                         ToBattleEncounters(checkpoint.entry.encounter));
  if (entered.has_value()) {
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

/***************************************************************************
  函数名称：HostAdventure::MakeRestoreFactory
  功    能：构造恢复工厂。
  输入参数：无。
  返 回 值：恢复战斗工厂。
  说    明：由 HostAdventure 提供，使用当前实例的状态。
 ***************************************************************************/
RestoreBattleFactory HostAdventure::MakeRestoreFactory() {
  return [this](const protocol::RoomCheckpoint& checkpoint,
                protocol::BattleId fresh) {
    return RestoreForDisconnect(checkpoint, fresh);
  };
}

/***************************************************************************
  函数名称：HostAdventure::ApplyTerminal
  功    能：应用终局。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 state_.applyTerminal、ToProtocol。
 ***************************************************************************/
bool HostAdventure::ApplyTerminal(const cts::battle::BattleSnapshot& snapshot) {
  if (!state_.applyTerminal(snapshot)) {
    return false;
  }
  if (snapshot.outcome.has_value()) {
    lastOutcome_ = ToProtocol(*snapshot.outcome);
    if (*snapshot.outcome == cts::battle::BattleOutcome::Defeat) {
      defeated_ = true;
    } else if (checkpoint_.has_value()) {
      const protocol::AdventureRoomId room = checkpoint_->entry.room;
      if (std::find(completedRooms_.begin(), completedRooms_.end(), room) ==
          completedRooms_.end()) {
        completedRooms_.push_back(room);
      }
    }
  }
  activeBattle_.reset();
  checkpoint_.reset();
  return true;
}

/***************************************************************************
  函数名称：HostAdventure::ApplyTerminal
  功    能：应用终局。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 ApplyTerminal(ToBattle(snapshot)) 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool HostAdventure::ApplyTerminal(const protocol::BattleSnapshot& snapshot) {
  return ApplyTerminal(ToBattle(snapshot));
}

/***************************************************************************
  函数名称：HostAdventure::ChooseReward
  功    能：选择奖励。
  输入参数：battle：战斗场次；player：玩家身份；offers：当前提供的奖励候选；selected：已选中的条目。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ToBattle、state_.chooseCardReward。
 ***************************************************************************/
bool HostAdventure::ChooseReward(protocol::BattleId battle,
                                 protocol::PlayerId player,
                                 const std::vector<protocol::DeckEntry>& offers,
                                 std::optional<std::size_t> selected) {
  std::vector<cts::battle::DeckEntry> convertedOffers;
  convertedOffers.reserve(offers.size());
  for (const protocol::DeckEntry& offer : offers) {
    convertedOffers.push_back(ToBattle(offer));
  }
  return state_.chooseCardReward(ToBattle(battle), ToBattle(player),
                                 convertedOffers, selected);
}

/***************************************************************************
  函数名称：HostAdventure::ChooseReward
  功    能：选择奖励。
  输入参数：battle：战斗场次；player：玩家身份；offers：当前提供的奖励候选；selected：已选中的条目。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 state_.chooseCardReward、ToBattle。
 ***************************************************************************/
bool HostAdventure::ChooseReward(
    protocol::BattleId battle, protocol::PlayerId player,
    const std::vector<cts::battle::DeckEntry>& offers,
    std::optional<std::size_t> selected) {
  return state_.chooseCardReward(ToBattle(battle), ToBattle(player), offers,
                                 selected);
}

/***************************************************************************
  函数名称：HostAdventure::Players
  功    能：计算玩家入场配置列表中的玩家。
  输入参数：无。
  返 回 值：玩家入场配置列表。
  说    明：处理过程中调用 state_.players、ToProtocol。
 ***************************************************************************/
std::vector<protocol::PlayerSetup> HostAdventure::Players() const {
  std::vector<protocol::PlayerSetup> result;
  for (const cts::battle::PlayerSetup& player : state_.players()) {
    result.push_back(ToProtocol(player));
  }
  return result;
}

/***************************************************************************
  函数名称：HostAdventure::ActiveBattle
  功    能：读取活跃战斗。
  输入参数：无。
  返 回 值：战斗场次，通过 optional 表示结果是否存在。
  说    明：直接访问成员 activeBattle_。
 ***************************************************************************/
std::optional<protocol::BattleId> HostAdventure::ActiveBattle() const {
  return activeBattle_;
}

/***************************************************************************
  函数名称：HostAdventure::SavedCheckpoint
  功    能：读取检查点。
  输入参数：无。
  返 回 值：房间检查点，通过 optional 表示结果是否存在。
  说    明：直接访问成员 checkpoint_。
 ***************************************************************************/
std::optional<protocol::RoomCheckpoint> HostAdventure::SavedCheckpoint() const {
  return checkpoint_;
}

/***************************************************************************
  函数名称：HostAdventure::LastOutcome
  功    能：读取上一次胜负。
  输入参数：无。
  返 回 值：胜负结果，通过 optional 表示结果是否存在。
  说    明：直接访问成员 lastOutcome_。
 ***************************************************************************/
std::optional<protocol::BattleOutcome> HostAdventure::LastOutcome() const {
  return lastOutcome_;
}

/***************************************************************************
  函数名称：HostAdventure::CompletedRooms
  功    能：读取完成房间。
  输入参数：无。
  返 回 值：冒险房间编号列表的引用。
  说    明：直接访问成员 completedRooms_。
 ***************************************************************************/
const std::vector<protocol::AdventureRoomId>& HostAdventure::CompletedRooms()
    const {
  return completedRooms_;
}

/***************************************************************************
  函数名称：HostAdventure::Defeated
  功    能：读取已战败。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 defeated_。
 ***************************************************************************/
bool HostAdventure::Defeated() const { return defeated_; }

}  // namespace cts::network
