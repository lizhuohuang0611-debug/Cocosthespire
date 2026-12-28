/***************************************************************************
  文件名称：BattleCoreAdapter.cpp
  功    能：实现将网络命令转交给战斗核心并转换回执。
  调用关系：MissingColorlessTests、RoninCardRuntimeTests、ContentNetworkTests 引用本文件的实现，
            主要使用 ProtocolConversions 中的声明。
  说    明：对应 BattleCoreAdapter.h 的接口，文件内辅助逻辑服务于将网络命令转交给战斗核心并转换回执。
 ***************************************************************************/
#include "Network/BattleCoreAdapter.h"

#include "Network/ProtocolConversions.h"

namespace cts::network {

/***************************************************************************
  函数名称：BattleCoreAdapter::BattleCoreAdapter
  功    能：初始化 BattleCoreAdapter 对象，接收内容。
  输入参数：content：提供可信定义和规则的内容库。
  返 回 值：无。
  说    明：由 BattleCoreAdapter 提供，使用当前实例的状态。
 ***************************************************************************/
BattleCoreAdapter::BattleCoreAdapter(
    const cts::battle::ContentRegistry& content)
    : core_(content) {}

/***************************************************************************
  函数名称：BattleCoreAdapter::IsTerminal
  功    能：判断是否终局。
  输入参数：update：本次处理产生的战斗更新。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：由 BattleCoreAdapter 提供，使用当前实例的状态。
 ***************************************************************************/
bool BattleCoreAdapter::IsTerminal(
    const cts::battle::BattleUpdate& update) const {
  if (update.stopped.has_value()) {
    return true;
  }
  return update.frame.has_value() && update.frame->snapshot.outcome.has_value();
}

/***************************************************************************
  函数名称：BattleCoreAdapter::Start
  功    能：将网络入场请求交给战斗核心。
  输入参数：setup：本场战斗的入场配置。
  返 回 值：入场校验错误或开场更新。
  说    明：开场结果转换为协议值并交给房主会话。
 ***************************************************************************/
protocol::BattleStartResult BattleCoreAdapter::Start(
    const protocol::BattleSetup& setup) {
  protocol::BattleStartResult result;
  if (active_) {
    result.error = protocol::SetupError::AlreadyActive;
    return result;
  }
  cts::battle::BattleStartResult started = core_.start(ToBattle(setup));
  if (started.error.has_value()) {
    result.error = ToProtocol(*started.error);
    return result;
  }
  result.update = ToProtocol(started.update);
  active_ = !IsTerminal(started.update);
  return result;
}

/***************************************************************************
  函数名称：BattleCoreAdapter::Submit
  功    能：转交已认证席位的战斗命令。
  输入参数：authenticated：已核验的玩家身份；envelope：包含操作、序号及所见版本的命令。
  返 回 值：本次产生的命令回执及可选状态帧。
  说    明：由核心核对身份、序号及游戏规则。
 ***************************************************************************/
protocol::BattleUpdate BattleCoreAdapter::Submit(
    protocol::PlayerId authenticated,
    const protocol::CommandEnvelope& envelope) {
  cts::battle::BattleUpdate update =
      core_.submit(ToBattle(authenticated), ToBattle(envelope));
  if (IsTerminal(update)) {
    active_ = false;
  }
  return ToProtocol(update);
}

/***************************************************************************
  函数名称：BattleCoreAdapter::PileCards
  功    能：取得牌堆卡牌。
  输入参数：player：玩家身份；zone：指定的牌区。
  返 回 值：卡牌控件列表。
  说    明：处理过程中调用 core_.pileCards、ToBattle、ToProtocol。
 ***************************************************************************/
std::vector<protocol::CardView> BattleCoreAdapter::PileCards(
    protocol::PlayerId player, protocol::CardZone zone) const {
  const auto cards = core_.pileCards(ToBattle(player), ToBattle(zone));
  std::vector<protocol::CardView> result;
  result.reserve(cards.size());
  for (const auto& card : cards) result.push_back(ToProtocol(card));
  return result;
}

/***************************************************************************
  函数名称：BattleCoreAdapter::Snapshot
  功    能：读取当前战斗快照。
  输入参数：无。
  返 回 值：当前发布状态的快照副本。
  说    明：处理过程中调用 ToProtocol、core_.snapshot。
 ***************************************************************************/
protocol::BattleSnapshot BattleCoreAdapter::Snapshot() const {
  try {
    return ToProtocol(core_.snapshot());
  } catch (...) {
    return protocol::BattleSnapshot{};
  }
}

/***************************************************************************
  函数名称：BattleCoreAdapter::Abort
  功    能：中止指定场次的战斗。
  输入参数：battle：战斗场次；reason：触发处理的原因。
  返 回 值：本次产生的命令回执及可选状态帧。
  说    明：将停止原因交给核心，返回对应的协议更新。
 ***************************************************************************/
protocol::BattleUpdate BattleCoreAdapter::Abort(
    protocol::BattleId battle, protocol::BattleStopReason reason) {
  cts::battle::BattleUpdate update =
      core_.abort(ToBattle(battle), ToBattle(reason));
  if (IsTerminal(update)) {
    active_ = false;
  }
  return ToProtocol(update);
}

/***************************************************************************
  函数名称：BattleCoreAdapter::Active
  功    能：计算标志中的读取活跃。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 active_。
 ***************************************************************************/
bool BattleCoreAdapter::Active() const { return active_; }

}  // namespace cts::network
