/***************************************************************************
  文件名称：BattleCoreAdapter.h
  功    能：用真实的 cts::battle::BattleSystem 实现房主侧 IBattleCore。
  调用关系：HostSession 持有一个 BattleCoreAdapter；应用层传入内容库。
  说    明：只做协议值与核心值的双向转换；规则、去重、序号与结算均由真实核心负责。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_ADAPTER_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_ADAPTER_H_

#include <memory>

#include "Core/Contracts/BattleSystem.h"
#include "Network/BattleCore.h"

namespace cts::network
{

class BattleCoreAdapter final : public IBattleCore
{
public:
    explicit BattleCoreAdapter(const cts::battle::ContentRegistry& content);

    protocol::BattleStartResult Start(const protocol::BattleSetup& setup) override;
    protocol::BattleUpdate Submit(protocol::PlayerId authenticated,
                                  const protocol::CommandEnvelope& envelope) override;
    protocol::BattleSnapshot Snapshot() const override;
    std::vector<protocol::CardView> PileCards(protocol::PlayerId player,
                                              protocol::CardZone zone) const override;
    protocol::BattleUpdate Abort(protocol::BattleId battle,
                                 protocol::BattleStopReason reason) override;

    bool Active() const;

private:
    bool IsTerminal(const cts::battle::BattleUpdate& update) const;

    cts::battle::BattleSystem core_;
    bool active_ = false;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_BATTLE_CORE_ADAPTER_H_
