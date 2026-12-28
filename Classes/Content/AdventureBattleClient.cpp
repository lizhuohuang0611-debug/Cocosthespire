/***************************************************************************
  文件名称：AdventureBattleClient.cpp
  功    能：实现将单人冒险的战斗操作适配为 IBattleClient 接口。
  调用关系：C持有IBattleClient引用；本类只调用B的公开冒险入口。
  说    明：复用现有命令、回执、事件和终局交接，不复制规则或永久记录。
 ***************************************************************************/
#include "Content/AdventureBattleClient.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace cts::content {
using battle::BattleId;
using battle::BattleStartResult;
using battle::BattleUpdate;

/***************************************************************************
  函数名称：AdventureBattleClient::AdventureBattleClient
  功    能：绑定单人冒险，验证本地席位。
  输入参数：run：所属的冒险会话；player：玩家身份。
  返 回 值：无。
  说    明：不允许用两个单机适配器模拟联机的两个席位。
 ***************************************************************************/
AdventureBattleClient::AdventureBattleClient(AdventureRun& run,
                                             battle::PlayerId player)
    : run_(run), player_(player) {
  const auto& players = run_.Resources().Players();
  if (players.size() != 1 || players.front().player != player_) {
    throw std::invalid_argument(
        "AdventureBattleClient requires its sole local seat");
  }
}

/***************************************************************************
  函数名称：AdventureBattleClient::start
  功    能：由AdventureRun负责可信入场，初始化本场客户端状态。
  输入参数：id：本次战斗的场次编号；seed：用于复现随机序列的种子。
  返 回 值：真实开场结果或未交接上一场的拒绝。
  说    明：不会绕过地图、奖励或场次复用校验。
 ***************************************************************************/
BattleStartResult AdventureBattleClient::start(BattleId id,
                                               std::uint64_t seed) {
  if (open_) return {battle::SetupError::InvalidParticipants, {}};
  auto result = run_.StartBattle(id, seed);
  if (!result.error && (result.update.frame || result.update.stopped)) {
    battle_ = id;
    next_id_ = 1;
    next_sequence_ = 1;
    open_ = result.update.frame.has_value() && !result.update.stopped;
    stopped_ = false;
    latest_.reset();
    updates_.clear();
    AcceptUpdate(result.update);
  }
  return result;
}

/***************************************************************************
  函数名称：AdventureBattleClient::submit
  功    能：按界面所见的战斗版本提交操作。
  输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
  返 回 值：本次提交的命令编号。
  说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
 ***************************************************************************/
battle::CommandId AdventureBattleClient::submit(
    battle::BattleViewStamp observed, battle::BattleCommand command) {
  if (!open_ || !battle_ || !latest_ || stopped_) {
    throw std::logic_error("Adventure battle not available");
  }
  if (next_id_ == std::numeric_limits<std::uint64_t>::max()) {
    throw std::overflow_error("Adventure command ID exhausted");
  }
  const battle::CommandId id{next_id_++};
  const battle::CommandEnvelope envelope{observed, player_, id, next_sequence_,
                                         std::move(command)};
  AcceptUpdate(run_.Submit(player_, envelope));
  return id;
}

/***************************************************************************
  函数名称：AdventureBattleClient::latestSnapshot
  功    能：读取最近一次发布的战斗快照。
  输入参数：无。
  返 回 值：最新快照副本，尚无快照时为空。
  说    明：读取不消费更新队列。
 ***************************************************************************/
std::optional<battle::BattleSnapshot> AdventureBattleClient::latestSnapshot()
    const {
  return latest_;
}

/***************************************************************************
  函数名称：AdventureBattleClient::pollUpdates
  功    能：取出尚未消费的战斗更新。
  输入参数：无。
  返 回 值：按顺序排列的更新列表。
  说    明：取出后清空待消费队列。
 ***************************************************************************/
std::vector<BattleUpdate> AdventureBattleClient::pollUpdates() {
  std::vector<BattleUpdate> result;
  result.swap(updates_);
  return result;
}

/***************************************************************************
  函数名称：AdventureBattleClient::pileCards
  功    能：取得牌堆卡牌。
  输入参数：zone：指定的牌区。
  返 回 值：卡牌控件列表。
  说    明：处理过程中调用 run_.PileCards。
 ***************************************************************************/
std::vector<battle::CardView> AdventureBattleClient::pileCards(
    battle::CardZone zone) const {
  return run_.PileCards(player_, zone);
}

/***************************************************************************
  函数名称：AdventureBattleClient::finish
  功    能：把真实终局提交给局外唯一所有者。
  输入参数：id：本次战斗的场次编号。
  返 回 值：AdventureRun的结算结果或空。
  说    明：胜利、失败均可提交；仅成功后关闭客户端命令入口。
 ***************************************************************************/
std::optional<BattleSettlement> AdventureBattleClient::finish(BattleId id) {
  if (!open_ || stopped_ || battle_ != id || !latest_ || !latest_->outcome) {
    return std::nullopt;
  }
  auto result = run_.Finish();
  if (result) open_ = false;
  return result;
}

/***************************************************************************
  函数名称：AdventureBattleClient::cancel
  功    能：请求正式冒险取消战斗，保留Core真实中断更新。
  输入参数：id：本次战斗的场次编号。
  返 回 值：取消是否成功。
  说    明：若已在战斗命令中收到InternalFault，仍允许取消会话，但不重复制造第二份停止通知。
 ***************************************************************************/
bool AdventureBattleClient::cancel(BattleId id) {
  if (!open_ || battle_ != id) return false;
  BattleUpdate update;
  if (!run_.Cancel(id, &update)) return false;
  open_ = false;
  stopped_ = true;
  if (update.stopped || update.frame || !update.results.empty()) {
    AcceptUpdate(std::move(update));
  }
  return true;
}

/***************************************************************************
  函数名称：AdventureBattleClient::debugWin
  功    能：调试胜利。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.DebugWin、AcceptUpdate。
 ***************************************************************************/
bool AdventureBattleClient::debugWin() {
  if (!open_ || stopped_ || !battle_) return false;
  auto update = run_.DebugWin(*battle_);
  if (!update.frame ||
      update.frame->snapshot.outcome != battle::BattleOutcome::Victory) {
    return false;
  }
  AcceptUpdate(std::move(update));
  return true;
}

/***************************************************************************
  函数名称：AdventureBattleClient::AcceptUpdate
  功    能：采纳匹配本场与本席位的回执、最新快照并保存完整更新。
  输入参数：update：本次处理产生的战斗更新。
  返 回 值：无。
  说    明：与LocalBattleClient保持序号推进规则一致；保留中途选择恢复时同时返回的多个回执。
            仅记录Core已经发布的事件。
 ***************************************************************************/
void AdventureBattleClient::AcceptUpdate(BattleUpdate update) {
  for (const auto& result : update.results) {
    if (battle_ && result.key.battle == *battle_ &&
        result.key.player == player_) {
      next_sequence_ = std::max(next_sequence_, result.nextExpectedSequence);
    }
  }
  if (update.frame && battle_ &&
      update.frame->snapshot.stamp.battle == *battle_ &&
      (!latest_ ||
       update.frame->snapshot.stamp.version > latest_->stamp.version)) {
    latest_ = update.frame->snapshot;
  }
  if (update.stopped) stopped_ = true;
  updates_.push_back(std::move(update));
}

}  // namespace cts::content
