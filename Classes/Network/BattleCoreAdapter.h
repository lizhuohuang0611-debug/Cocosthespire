/***************************************************************************
  文件名称：BattleCoreAdapter.h
  功    能：声明用于将网络命令转交给战斗核心并转换回执的接口和数据类型。
  调用关系：HostSession持有一个BattleCoreAdapter；应用层传入内容库。
  说    明：只做协议值与核心值的双向转换；规则、去重、序号与结算均由真实核心负责。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_ADAPTER_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_ADAPTER_H_

#include <memory>

#include "Core/Contracts/BattleSystem.h"
#include "Network/BattleCore.h"

namespace cts::network {

/***************************************************************************
  类型名称：BattleCoreAdapter
  功    能：在网络协议和 BattleSystem 之间转交请求。
  说    明：实现 IBattleCore，使用 ProtocolConversions 转换入场配置、命令和结果。
 ***************************************************************************/
class BattleCoreAdapter final : public IBattleCore {
 public:
  /***************************************************************************
    函数名称：BattleCoreAdapter
    功    能：初始化 BattleCoreAdapter 对象，接收内容。
    输入参数：content：提供可信定义和规则的内容库。
    返 回 值：无。
    说    明：由 BattleCoreAdapter 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  explicit BattleCoreAdapter(const cts::battle::ContentRegistry& content);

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
    函数名称：Active
    功    能：活跃。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 BattleCoreAdapter 当前保存的数据。
   ***************************************************************************/
  bool Active() const;

 private:
  /***************************************************************************
    函数名称：IsTerminal
    功    能：判断是否终局。
    输入参数：update：本次处理产生的战斗更新。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 BattleCoreAdapter 当前保存的数据。
   ***************************************************************************/
  bool IsTerminal(const cts::battle::BattleUpdate& update) const;

  cts::battle::BattleSystem core_;
  bool active_ = false;
};

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_ADAPTER_H_
