/***************************************************************************
  文件名称：BattleCore.h
  功    能：约定房主会话访问权威战斗的接口。
  调用关系：HostSession 调用 IBattleCore，BattleCoreAdapter 及冒险适配器提供实现。
  说    明：会话负责绑定连接身份，核心判断命令及战斗规则是否合法。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_H_

#include <functional>
#include <optional>

#include "Protocol/WireTypes.h"

namespace cts::network {

/***************************************************************************
  类型名称：IBattleCore
  功    能：约定房主会话调用战斗核心的方式。
  说    明：HostSession 通过虚函数提交受认证的命令，具体实现负责校验和结算。
 ***************************************************************************/
class IBattleCore {
 public:
  /***************************************************************************
    函数名称：~IBattleCore
    功    能：结束 IBattleCore 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由编译器生成默认实现。
   ***************************************************************************/
  virtual ~IBattleCore() = default;

  // 开始一场新战斗并返回初始帧；配置无效时 error 非空。
  /***************************************************************************
    函数名称：Start
    功    能：校验房主配置并启动新战斗。
    输入参数：setup：本场战斗的入场配置。
    返 回 值：入场校验错误或初始战斗更新。
    说    明：具体核心实现负责建立本场权威状态。
   ***************************************************************************/
  virtual protocol::BattleStartResult Start(
      const protocol::BattleSetup& setup) = 0;

  // authenticated 为房主侧根据连接绑定得到的席位，核心负责核对命令声明与战斗规则。
  /***************************************************************************
    函数名称：Submit
    功    能：以已认证的席位身份提交战斗命令。
    输入参数：authenticated：已核验的玩家身份；envelope：包含操作、序号及所见版本的命令。
    返 回 值：命令回执及可能产生的状态更新。
    说    明：房主根据连接确定身份，核心核对命令声明、顺序和规则。
   ***************************************************************************/
  virtual protocol::BattleUpdate Submit(
      protocol::PlayerId authenticated,
      const protocol::CommandEnvelope& envelope) = 0;

  // 权威核心按自身规则装配出的最近一次开场配置；为空表示沿用调用方传入的 setup。
  /***************************************************************************
    函数名称：StartedSetup
    功    能：查询核心实际采用的入场配置。
    输入参数：无。
    返 回 值：最近的配置，空值表示沿用调用方传入的配置。
    说    明：默认实现返回空值。
   ***************************************************************************/
  virtual std::optional<protocol::BattleSetup> StartedSetup() const {
    return std::nullopt;
  }

  // 启动成功后可读取与 StartedSetup() 同场战斗的可选展示地图。
  /***************************************************************************
    函数名称：StartedMap
    功    能：计算可选战斗地图视图中的开始地图。
    输入参数：无。
    返 回 值：战斗地图视图，未取得结果时为空。
    说    明：以 std::nullopt 为依据。
   ***************************************************************************/
  virtual std::optional<protocol::BattleMapView> StartedMap() const {
    return std::nullopt;
  }

  // 读取最近发布的权威快照，供在线补足展示使用。
  /***************************************************************************
    函数名称：Snapshot
    功    能：读取当前战斗快照。
    输入参数：无。
    返 回 值：当前发布状态的快照副本。
    说    明：纯虚接口，具体行为由派生类提供。
   ***************************************************************************/
  virtual protocol::BattleSnapshot Snapshot() const = 0;

  // 仅权威端使用。HostSession 为接收席位生成牌面时移除身份信息。
  /***************************************************************************
    函数名称：PileCards
    功    能：取得牌堆卡牌。
    输入参数：未命名参数：玩家身份；未命名参数：牌区。
    返 回 值：卡牌控件列表。
    说    明：由 IBattleCore 提供，使用当前实例的状态。
   ***************************************************************************/
  virtual std::vector<protocol::CardView> PileCards(protocol::PlayerId,
                                                    protocol::CardZone) const {
    return {};
  }

  // 中止指定活跃战斗；只处理匹配的 BattleId。
  /***************************************************************************
    函数名称：Abort
    功    能：中止指定场次的战斗。
    输入参数：battle：战斗场次；reason：触发处理的原因。
    返 回 值：本次中止产生的更新。
    说    明：房主在房间结束或战斗中断时调用。
   ***************************************************************************/
  virtual protocol::BattleUpdate Abort(protocol::BattleId battle,
                                       protocol::BattleStopReason reason) = 0;
};

// 由应用层根据房间入口存档生成新的 BattleSetup；freshBattle 必须与旧战斗不同。
/***************************************************************************
  类型名称：RestoreBattleFactory
  功    能：为恢复战斗工厂定义类型别名。
  说    明：封装可调用对象，参数和返回值由签名约定。
 ***************************************************************************/
using RestoreBattleFactory = std::function<protocol::BattleSetup(
    const protocol::RoomCheckpoint&, protocol::BattleId)>;

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_H_
