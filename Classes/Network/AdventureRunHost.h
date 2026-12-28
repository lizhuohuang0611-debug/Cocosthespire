/***************************************************************************
  文件名称：AdventureRunHost.h
  功    能：声明用于将房主冒险的房间操作接入联机会话的接口和数据类型。
  调用关系：房主装配时构造AdventureRunBattleCore注入HostSession，
            并用AdventureRunHost发起房间战斗、接管断线恢复和终局结算。
  说    明：永久资源、当前房间、检查点和事件状态只存在于AdventureRun；网络层不保存第二份GameState，
            也不接受客户端指定的牌组或遭遇。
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

namespace cts::network {

// 只展示当前章节和实际访问记录，隐藏冒险私有状态。
// 尚未进入房间或无法表示当前章节时返回空地图。
/***************************************************************************
  函数名称：ProjectBattleMap
  功    能：取得预估战斗地图。
  输入参数：run：所属的冒险会话。
  返 回 值：战斗地图视图，未取得结果时为空。
  说    明：用于联机中的将房主冒险的房间操作接入联机会话。
 ***************************************************************************/
std::optional<protocol::BattleMapView> ProjectBattleMap(
    const cts::content::AdventureRun& run);

/***************************************************************************
  类型名称：AdventureRunBattleCore
  功    能：组织冒险执行战斗核心的集合执行、开始。
  说    明：继承 IBattleCore，实现 SetRun、Start、Submit。
 ***************************************************************************/
class AdventureRunBattleCore final : public IBattleCore {
 public:
  /***************************************************************************
    函数名称：AdventureRunBattleCore
    功    能：初始化 AdventureRunBattleCore 对象。
    输入参数：无。
    返 回 值：无。
    说    明：由 AdventureRunBattleCore 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  AdventureRunBattleCore();
  /***************************************************************************
    函数名称：AdventureRunBattleCore
    功    能：初始化 AdventureRunBattleCore 对象，接收执行。
    输入参数：run：所属的冒险会话。
    返 回 值：无。
    说    明：由 AdventureRunBattleCore 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  explicit AdventureRunBattleCore(cts::content::AdventureRun& run);
  /***************************************************************************
    函数名称：SetRun
    功    能：设置执行。
    输入参数：run：所属的冒险会话。
    返 回 值：无。
    说    明：由 AdventureRunBattleCore 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetRun(cts::content::AdventureRun& run);

  /***************************************************************************
    函数名称：Start
    功    能：将网络入场请求交给战斗核心。
    输入参数：setup：本场战斗的入场配置。
    返 回 值：入场校验错误或开场更新。
    说    明：开场结果转换为协议值并交给房主会话。
   ***************************************************************************/
  protocol::BattleStartResult Start(
      const protocol::BattleSetup& setup) override;
  /***************************************************************************
    函数名称：Submit
    功    能：转交已认证席位的战斗命令。
    输入参数：authenticated：已核验的玩家身份；envelope：包含操作、序号及所见版本的命令。
    返 回 值：本次产生的命令回执及可选状态帧。
    说    明：由核心核对身份、序号及游戏规则。
   ***************************************************************************/
  protocol::BattleUpdate Submit(
      protocol::PlayerId authenticated,
      const protocol::CommandEnvelope& envelope) override;
  /***************************************************************************
    函数名称：Snapshot
    功    能：读取当前战斗快照。
    输入参数：无。
    返 回 值：当前发布状态的快照副本。
    说    明：覆写基类的 Snapshot 接口。
   ***************************************************************************/
  protocol::BattleSnapshot Snapshot() const override;
  /***************************************************************************
    函数名称：PileCards
    功    能：取得牌堆卡牌。
    输入参数：player：玩家身份；zone：指定的牌区。
    返 回 值：卡牌控件列表。
    说    明：覆写基类的 PileCards 接口。
   ***************************************************************************/
  std::vector<protocol::CardView> PileCards(
      protocol::PlayerId player, protocol::CardZone zone) const override;
  /***************************************************************************
    函数名称：Abort
    功    能：中止指定场次的战斗。
    输入参数：battle：战斗场次；reason：触发处理的原因。
    返 回 值：本次产生的命令回执及可选状态帧。
    说    明：将停止原因交给核心，返回对应的协议更新。
   ***************************************************************************/
  protocol::BattleUpdate Abort(protocol::BattleId battle,
                               protocol::BattleStopReason reason) override;
  /***************************************************************************
    函数名称：StartedSetup
    功    能：开始入场配置。
    输入参数：无。
    返 回 值：入场配置，未取得结果时为空。
    说    明：覆写基类的 StartedSetup 接口。
   ***************************************************************************/
  std::optional<protocol::BattleSetup> StartedSetup() const override;
  /***************************************************************************
    函数名称：StartedMap
    功    能：计算可选战斗地图视图中的开始地图。
    输入参数：无。
    返 回 值：战斗地图视图，未取得结果时为空。
    说    明：覆写基类的 StartedMap 接口。
   ***************************************************************************/
  std::optional<protocol::BattleMapView> StartedMap() const override;

 private:
  cts::content::AdventureRun* run_;
};

/***************************************************************************
  类型名称：AdventureRunHost
  功    能：将房主冒险的房间操作接入联机会话。
  说    明：通过 StartRoomBattle、RestartRoomBattle、MakeRestoreFactory 提供相关操作。
 ***************************************************************************/
class AdventureRunHost {
 public:
  /***************************************************************************
    函数名称：AdventureRunHost
    功    能：初始化 AdventureRunHost 对象，接收执行、执行编号。
    输入参数：run：所属的冒险会话；runId：本局冒险编号，默认为 protocol::RunId{1}。
    返 回 值：无。
    说    明：由 AdventureRunHost 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  AdventureRunHost(cts::content::AdventureRun& run,
                   protocol::RunId runId = protocol::RunId{1});

  // 以 AdventureRun 当前房间和永久资源开战；客户端提供的玩家与遭遇不参与装配。
  /***************************************************************************
    函数名称：StartRoomBattle
    功    能：开始房间战斗。
    输入参数：session：当前会话；battle：战斗场次；seed：用于复现随机序列的种子。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureRunHost 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool StartRoomBattle(HostSession& session, protocol::BattleId battle,
                       std::uint64_t seed);
  /***************************************************************************
    函数名称：RestartRoomBattle
    功    能：重开房间战斗。
    输入参数：session：当前会话；battle：战斗场次；seed：用于复现随机序列的种子。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureRunHost 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool RestartRoomBattle(HostSession& session, protocol::BattleId battle,
                         std::uint64_t seed);
  /***************************************************************************
    函数名称：MakeRestoreFactory
    功    能：构造恢复工厂。
    输入参数：seed：用于复现随机序列的种子。
    返 回 值：恢复战斗工厂。
    说    明：由 AdventureRunHost 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  RestoreBattleFactory MakeRestoreFactory(std::uint64_t seed);
  /***************************************************************************
    函数名称：MakeRoomCheckpoint
    功    能：构造房间检查点。
    输入参数：seed：用于复现随机序列的种子。
    返 回 值：房间检查点。
    说    明：查询 AdventureRunHost 当前保存的数据。
   ***************************************************************************/
  protocol::RoomCheckpoint MakeRoomCheckpoint(std::uint64_t seed) const;

  /***************************************************************************
    函数名称：Finish
    功    能：完成房主当前战斗的结算。
    输入参数：无。
    返 回 值：战斗结算，未取得结果时为空。
    说    明：由 AdventureRunHost 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  std::optional<cts::content::BattleSettlement> Finish();
  /***************************************************************************
    函数名称：OpenCards
    功    能：计算可选冒险牌候选奖励中的打开卡牌。
    输入参数：battle：战斗场次；player：玩家身份；random：用于候选抽取的随机源；
              options：本次操作的可选设置，默认为 {}。
    返 回 值：冒险牌候选奖励，未取得结果时为空。
    说    明：由 AdventureRunHost 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  std::optional<cts::content::AdventureCardOffer> OpenCards(
      protocol::BattleId battle, protocol::PlayerId player,
      cts::battle::DecisionRandom& random,
      cts::content::RewardOptions options = {});
  /***************************************************************************
    函数名称：ChooseCard
    功    能：选择牌。
    输入参数：battle：战斗场次；player：玩家身份；selected：已选中的条目。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureRunHost 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ChooseCard(protocol::BattleId battle, protocol::PlayerId player,
                  std::optional<std::size_t> selected);
  /***************************************************************************
    函数名称：Checkpoint
    功    能：计算可选冒险检查点中的检查点。
    输入参数：无。
    返 回 值：冒险检查点，未取得结果时为空。
    说    明：查询 AdventureRunHost 当前保存的数据。
   ***************************************************************************/
  std::optional<cts::content::AdventureCheckpoint> Checkpoint() const;

  /***************************************************************************
    函数名称：Run
    功    能：访问房主维护的冒险对象。
    输入参数：无。
    返 回 值：房主冒险对象的借用引用。
    说    明：由 AdventureRunHost 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  cts::content::AdventureRun& Run();
  /***************************************************************************
    函数名称：Run
    功    能：访问房主维护的冒险对象。
    输入参数：无。
    返 回 值：房主冒险对象的借用引用。
    说    明：查询 AdventureRunHost 当前保存的数据。
   ***************************************************************************/
  const cts::content::AdventureRun& Run() const;

 private:
  cts::content::AdventureRun& run_;
  protocol::RunId runId_;
};

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_ADVENTURE_RUN_HOST_H_
