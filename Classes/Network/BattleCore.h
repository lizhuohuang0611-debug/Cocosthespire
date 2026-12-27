/***************************************************************************
  文件名称：BattleCore.h
  功    能：定义房主侧权威战斗核心的接入边界，隔离网络层与 A 的 BattleSystem 实现。
  调用关系：HostSession 在房主执行线程调用 IBattleCore；测试使用 FakeBattleCore 替身；
            装配层后续用 A 的 BattleSystem 适配器实现本接口。
  说    明：接口签名与 core-api.md 第 4 节 BattleSystem 对应，参数使用协议值类型。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_H_

#include <functional>
#include <optional>

#include "Protocol/WireTypes.h"

namespace cts::network
{

class IBattleCore
{
public:
    virtual ~IBattleCore() = default;

    // 开始一场新战斗并返回初始帧；配置无效时 error 非空。
    virtual protocol::BattleStartResult Start(const protocol::BattleSetup& setup) = 0;

    // authenticated 为房主侧根据连接绑定得到的席位，核心负责核对命令声明与战斗规则。
    virtual protocol::BattleUpdate Submit(protocol::PlayerId authenticated,
                                          const protocol::CommandEnvelope& envelope) = 0;

    // 权威核心按自身规则装配出的最近一次开场配置；为空表示沿用调用方传入的 setup。
    virtual std::optional<protocol::BattleSetup> StartedSetup() const
    {
        return std::nullopt;
    }

    // Optional display-only map for the same battle as StartedSetup(), read after Start succeeds.
    virtual std::optional<protocol::BattleMapView> StartedMap() const
    {
        return std::nullopt;
    }

    // 读取最近发布的权威快照，供在线补足展示使用。
    virtual protocol::BattleSnapshot Snapshot() const = 0;

    // Authority-only. HostSession strips identity before projecting the receiving seat's faces.
    virtual std::vector<protocol::CardView> PileCards(protocol::PlayerId, protocol::CardZone) const
    {
        return {};
    }

    // 中止指定活跃战斗；只处理匹配的 BattleId。
    virtual protocol::BattleUpdate Abort(protocol::BattleId battle,
                                         protocol::BattleStopReason reason) = 0;
};

// 由应用层根据房间入口存档生成新的 BattleSetup；freshBattle 必须与旧战斗不同。
using RestoreBattleFactory =
    std::function<protocol::BattleSetup(const protocol::RoomCheckpoint&, protocol::BattleId)>;

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_H_
