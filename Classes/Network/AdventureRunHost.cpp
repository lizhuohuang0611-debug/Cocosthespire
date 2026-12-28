/***************************************************************************
  文件名称：AdventureRunHost.cpp
  功    能：实现将房主冒险的房间操作接入联机会话。
  调用关系：OnlineLobby、BattleScene、MapScene 引用本文件的实现，
            主要使用 ProtocolConversions、Codec 中的声明。
  说    明：对应 AdventureRunHost.h 的接口，文件内辅助逻辑服务于将房主冒险的房间操作接入联机会话。
 ***************************************************************************/
#include "Network/AdventureRunHost.h"

#include <limits>

#include "Network/ProtocolConversions.h"
#include "Protocol/Codec.h"

namespace cts::network {

namespace {

/***************************************************************************
  函数名称：ToMapRoomType
  功    能：转为地图房间类型。
  输入参数：type：要处理的类别。
  返 回 值：房间类型，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
 ***************************************************************************/
std::optional<protocol::RoomType> ToMapRoomType(cts::content::RoomType type) {
  switch (type) {
    case cts::content::RoomType::Monster:
      return protocol::RoomType::Monster;
    case cts::content::RoomType::Event:
      return protocol::RoomType::Event;
    case cts::content::RoomType::Shop:
      return protocol::RoomType::Shop;
    case cts::content::RoomType::Campfire:
      return protocol::RoomType::Campfire;
    case cts::content::RoomType::Elite:
      return protocol::RoomType::Elite;
    case cts::content::RoomType::Chest:
      return protocol::RoomType::Chest;
    case cts::content::RoomType::Boss:
      return protocol::RoomType::Boss;
    case cts::content::RoomType::Dragon:
      return protocol::RoomType::Dragon;
  }
  return std::nullopt;
}

}  // namespace

/***************************************************************************
  函数名称：ProjectBattleMap
  功    能：取得预估战斗地图。
  输入参数：run：所属的冒险会话。
  返 回 值：战斗地图视图，未取得结果时为空。
  说    明：处理过程中调用 run.Rooms、rooms.Map、rooms.Current。
 ***************************************************************************/
std::optional<protocol::BattleMapView> ProjectBattleMap(
    const cts::content::AdventureRun& run) {
  const auto& rooms = run.Rooms().Rooms();
  const auto& stageMap = rooms.Map();
  const auto current = rooms.Current();
  const std::size_t count = stageMap.nodes.size();
  constexpr int kMaxByte = (std::numeric_limits<std::uint8_t>::max)();
  if (!current || *current >= count || count > protocol::kMaxBattleMapNodes ||
      stageMap.stage < 1 || stageMap.stage > kMaxByte) {
    return std::nullopt;
  }

  protocol::BattleMapView map;
  map.stage = static_cast<std::uint8_t>(stageMap.stage);
  map.current = static_cast<std::uint16_t>(*current);
  map.nodes.reserve(count);
  for (std::size_t index = 0; index < count; ++index) {
    const auto& source = stageMap.nodes[index];
    const bool visited = rooms.Visited(index).has_value();
    // 地图保留原图标，揭示后的问号房间仍绘制为事件。
    const auto type = ToMapRoomType(source.type);
    if (!type || source.floor < 1 || source.floor > kMaxByte ||
        source.column < 1 || source.column > kMaxByte ||
        source.next.size() >= count) {
      return std::nullopt;
    }
    auto& node = map.nodes.emplace_back();
    node.floor = static_cast<std::uint8_t>(source.floor);
    node.column = static_cast<std::uint8_t>(source.column);
    node.type = *type;
    node.visited = visited;
    node.next.reserve(source.next.size());
    for (const auto target : source.next) {
      if (target >= count) {
        return std::nullopt;
      }
      node.next.push_back(static_cast<std::uint16_t>(target));
    }
  }
  if (!protocol::IsValidBattleMap(map)) {
    return std::nullopt;
  }
  return map;
}

/***************************************************************************
  函数名称：AdventureRunBattleCore::AdventureRunBattleCore
  功    能：初始化 AdventureRunBattleCore 对象。
  输入参数：无。
  返 回 值：无。
  说    明：由 AdventureRunBattleCore 提供，使用当前实例的状态。
 ***************************************************************************/
AdventureRunBattleCore::AdventureRunBattleCore() : run_(nullptr) {}

/***************************************************************************
  函数名称：AdventureRunBattleCore::AdventureRunBattleCore
  功    能：初始化 AdventureRunBattleCore 对象，接收执行。
  输入参数：run：所属的冒险会话。
  返 回 值：无。
  说    明：由 AdventureRunBattleCore 提供，使用当前实例的状态。
 ***************************************************************************/
AdventureRunBattleCore::AdventureRunBattleCore(cts::content::AdventureRun& run)
    : run_(&run) {}

/***************************************************************************
  函数名称：AdventureRunBattleCore::SetRun
  功    能：设置执行。
  输入参数：run：所属的冒险会话。
  返 回 值：无。
  说    明：由 AdventureRunBattleCore 提供，使用当前实例的状态。
 ***************************************************************************/
void AdventureRunBattleCore::SetRun(cts::content::AdventureRun& run) {
  run_ = &run;
}

/***************************************************************************
  函数名称：AdventureRunBattleCore::Start
  功    能：将网络入场请求交给战斗核心。
  输入参数：setup：本场战斗的入场配置。
  返 回 值：入场校验错误或开场更新。
  说    明：开场结果转换为协议值并交给房主会话。
 ***************************************************************************/
protocol::BattleStartResult AdventureRunBattleCore::Start(
    const protocol::BattleSetup& setup) {
  protocol::BattleStartResult result;
  if (run_ == nullptr) {
    result.error = protocol::SetupError::InvalidContent;
    return result;
  }
  const cts::battle::BattleStartResult started =
      run_->StartBattle(ToBattle(setup.battle), setup.seed);
  if (started.error.has_value()) {
    result.error = ToProtocol(*started.error);
    return result;
  }
  result.update = ToProtocol(started.update);
  return result;
}

/***************************************************************************
  函数名称：AdventureRunBattleCore::Submit
  功    能：转交已认证席位的战斗命令。
  输入参数：authenticated：已核验的玩家身份；envelope：包含操作、序号及所见版本的命令。
  返 回 值：本次产生的命令回执及可选状态帧。
  说    明：由核心核对身份、序号及游戏规则。
 ***************************************************************************/
protocol::BattleUpdate AdventureRunBattleCore::Submit(
    protocol::PlayerId authenticated,
    const protocol::CommandEnvelope& envelope) {
  if (run_ == nullptr) {
    return protocol::BattleUpdate{};
  }
  return ToProtocol(run_->Submit(ToBattle(authenticated), ToBattle(envelope)));
}

/***************************************************************************
  函数名称：AdventureRunBattleCore::PileCards
  功    能：取得牌堆卡牌。
  输入参数：player：玩家身份；zone：指定的牌区。
  返 回 值：卡牌控件列表。
  说    明：处理过程中调用 run_->PileCards、ToBattle、ToProtocol。
 ***************************************************************************/
std::vector<protocol::CardView> AdventureRunBattleCore::PileCards(
    protocol::PlayerId player, protocol::CardZone zone) const {
  if (!run_) return {};
  const auto cards = run_->PileCards(ToBattle(player), ToBattle(zone));
  std::vector<protocol::CardView> result;
  result.reserve(cards.size());
  for (const auto& card : cards) result.push_back(ToProtocol(card));
  return result;
}

/***************************************************************************
  函数名称：AdventureRunBattleCore::Snapshot
  功    能：读取当前战斗快照。
  输入参数：无。
  返 回 值：当前发布状态的快照副本。
  说    明：处理过程中调用 ToProtocol、run_->Snapshot。
 ***************************************************************************/
protocol::BattleSnapshot AdventureRunBattleCore::Snapshot() const {
  if (run_ == nullptr) {
    return protocol::BattleSnapshot{};
  }
  try {
    return ToProtocol(run_->Snapshot());
  } catch (...) {
    return protocol::BattleSnapshot{};
  }
}

/***************************************************************************
  函数名称：AdventureRunBattleCore::Abort
  功    能：中止指定场次的战斗。
  输入参数：battle：战斗场次；reason：触发处理的原因。
  返 回 值：本次产生的命令回执及可选状态帧。
  说    明：将停止原因交给核心，返回对应的协议更新。
 ***************************************************************************/
protocol::BattleUpdate AdventureRunBattleCore::Abort(
    protocol::BattleId battle, protocol::BattleStopReason reason) {
  (void)reason;
  cts::battle::BattleUpdate stopped;
  if (run_ == nullptr || !run_->Cancel(ToBattle(battle), &stopped)) {
    return protocol::BattleUpdate{};
  }
  return ToProtocol(stopped);
}

/***************************************************************************
  函数名称：AdventureRunBattleCore::StartedSetup
  功    能：开始入场配置。
  输入参数：无。
  返 回 值：入场配置，未取得结果时为空。
  说    明：处理过程中调用 run_->StartedSetup、ToProtocol。
 ***************************************************************************/
std::optional<protocol::BattleSetup> AdventureRunBattleCore::StartedSetup()
    const {
  if (run_ == nullptr) {
    return std::nullopt;
  }
  const auto& setup = run_->StartedSetup();
  if (!setup.has_value()) {
    return std::nullopt;
  }
  return ToProtocol(*setup);
}

/***************************************************************************
  函数名称：AdventureRunBattleCore::StartedMap
  功    能：计算可选战斗地图视图中的开始地图。
  输入参数：无。
  返 回 值：战斗地图视图，未取得结果时为空。
  说    明：处理过程中调用 run_->StartedSetup、ProjectBattleMap。
 ***************************************************************************/
std::optional<protocol::BattleMapView> AdventureRunBattleCore::StartedMap()
    const {
  if (run_ == nullptr || !run_->StartedSetup()) {
    return std::nullopt;
  }
  return ProjectBattleMap(*run_);
}

/***************************************************************************
  函数名称：AdventureRunHost::AdventureRunHost
  功    能：初始化 AdventureRunHost 对象，接收执行、执行编号。
  输入参数：run：所属的冒险会话；runId：本局冒险编号。
  返 回 值：无。
  说    明：由 AdventureRunHost 提供，使用当前实例的状态。
 ***************************************************************************/
AdventureRunHost::AdventureRunHost(cts::content::AdventureRun& run,
                                   protocol::RunId runId)
    : run_(run), runId_(runId) {}

/***************************************************************************
  函数名称：AdventureRunHost::MakeRoomCheckpoint
  功    能：构造房间检查点。
  输入参数：seed：用于复现随机序列的种子。
  返 回 值：房间检查点。
  说    明：处理过程中调用 run_.Rooms。
 ***************************************************************************/
protocol::RoomCheckpoint AdventureRunHost::MakeRoomCheckpoint(
    std::uint64_t seed) const {
  protocol::RoomCheckpoint checkpoint;
  checkpoint.beforeRoom.run = runId_;
  const cts::content::EventRoom* current = run_.Rooms().Current();
  if (current != nullptr) {
    checkpoint.entry.room =
        protocol::AdventureRoomId{static_cast<std::uint64_t>(current->id)};
  }
  checkpoint.entry.battleSeed = seed;
  return checkpoint;
}

/***************************************************************************
  函数名称：AdventureRunHost::MakeRestoreFactory
  功    能：构造恢复工厂。
  输入参数：seed：用于复现随机序列的种子。
  返 回 值：恢复战斗工厂。
  说    明：由 AdventureRunHost 提供，使用当前实例的状态。
 ***************************************************************************/
RestoreBattleFactory AdventureRunHost::MakeRestoreFactory(std::uint64_t seed) {
  return [seed](const protocol::RoomCheckpoint&, protocol::BattleId fresh) {
    protocol::BattleSetup request;
    request.battle = fresh;
    request.seed = seed;
    return request;
  };
}

/***************************************************************************
  函数名称：AdventureRunHost::StartRoomBattle
  功    能：开始房间战斗。
  输入参数：session：当前会话；battle：战斗场次；seed：用于复现随机序列的种子。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 session.StartAdventureBattleLocal、MakeRoomCheckpoint、MakeRestoreFactory。
 ***************************************************************************/
bool AdventureRunHost::StartRoomBattle(HostSession& session,
                                       protocol::BattleId battle,
                                       std::uint64_t seed) {
  protocol::BattleSetup request;
  request.battle = battle;
  request.seed = seed;
  return session.StartAdventureBattleLocal(request, MakeRoomCheckpoint(seed),
                                           MakeRestoreFactory(seed));
}

/***************************************************************************
  函数名称：AdventureRunHost::RestartRoomBattle
  功    能：重开房间战斗。
  输入参数：session：当前会话；battle：战斗场次；seed：用于复现随机序列的种子。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 session.RestartBattleLocal、MakeRoomCheckpoint、MakeRestoreFactory。
 ***************************************************************************/
bool AdventureRunHost::RestartRoomBattle(HostSession& session,
                                         protocol::BattleId battle,
                                         std::uint64_t seed) {
  protocol::BattleSetup request;
  request.battle = battle;
  request.seed = seed;
  return session.RestartBattleLocal(request, MakeRoomCheckpoint(seed),
                                    MakeRestoreFactory(seed));
}

/***************************************************************************
  函数名称：AdventureRunHost::Finish
  功    能：完成房主当前战斗的结算。
  输入参数：无。
  返 回 值：战斗结算，通过 optional 表示结果是否存在。
  说    明：以 run_.Finish() 为依据。
 ***************************************************************************/
std::optional<cts::content::BattleSettlement> AdventureRunHost::Finish() {
  return run_.Finish();
}

/***************************************************************************
  函数名称：AdventureRunHost::OpenCards
  功    能：计算可选冒险牌候选奖励中的打开卡牌。
  输入参数：battle：战斗场次；player：玩家身份；random：用于候选抽取的随机源；
            options：本次操作的可选设置。
  返 回 值：冒险牌候选奖励，通过 optional 表示结果是否存在。
  说    明：处理过程中调用 run_.OpenCards、ToBattle。
 ***************************************************************************/
std::optional<cts::content::AdventureCardOffer> AdventureRunHost::OpenCards(
    protocol::BattleId battle, protocol::PlayerId player,
    cts::battle::DecisionRandom& random, cts::content::RewardOptions options) {
  return run_.OpenCards(ToBattle(battle), ToBattle(player), random, options);
}

/***************************************************************************
  函数名称：AdventureRunHost::ChooseCard
  功    能：选择牌。
  输入参数：battle：战斗场次；player：玩家身份；selected：已选中的条目。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.ChooseCard、ToBattle。
 ***************************************************************************/
bool AdventureRunHost::ChooseCard(protocol::BattleId battle,
                                  protocol::PlayerId player,
                                  std::optional<std::size_t> selected) {
  return run_.ChooseCard(ToBattle(battle), ToBattle(player), selected);
}

/***************************************************************************
  函数名称：AdventureRunHost::Checkpoint
  功    能：计算可选冒险检查点中的检查点。
  输入参数：无。
  返 回 值：冒险检查点，通过 optional 表示结果是否存在。
  说    明：以 run_.Checkpoint() 为依据。
 ***************************************************************************/
std::optional<cts::content::AdventureCheckpoint> AdventureRunHost::Checkpoint()
    const {
  return run_.Checkpoint();
}

/***************************************************************************
  函数名称：AdventureRunHost::Run
  功    能：访问房主维护的冒险对象。
  输入参数：无。
  返 回 值：房主冒险对象的可写引用。
  说    明：借用外部冒险对象，调用方应在其存活期间使用。
 ***************************************************************************/
cts::content::AdventureRun& AdventureRunHost::Run() { return run_; }

/***************************************************************************
  函数名称：AdventureRunHost::Run
  功    能：访问房主维护的冒险对象。
  输入参数：无。
  返 回 值：房主冒险对象的只读引用。
  说    明：借用外部冒险对象，调用方应在其存活期间使用。
 ***************************************************************************/
const cts::content::AdventureRun& AdventureRunHost::Run() const { return run_; }

}  // namespace cts::network
