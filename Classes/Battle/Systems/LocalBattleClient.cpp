/***************************************************************************
  文件名称：LocalBattleClient.cpp
  功    能：为单机席位封装战斗命令并缓存待消费的更新。
  调用关系：C依赖公共IBattleClient；本文件直接调用房主BattleSystem。
  说    明：不复制规则，不调用任何内部Action，不使用引擎线程。
 ***************************************************************************/
#include "Core/Contracts/LocalBattleClient.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace cts::battle {
/***************************************************************************
  函数名称：LocalBattleClient::LocalBattleClient
  功    能：绑定可信单机席位。
  输入参数：content：提供可信定义和规则的内容库；player：玩家身份。
  返 回 值：无。
  说    明：绑定席位并创建本地战斗核心，借用内容库。
 ***************************************************************************/
LocalBattleClient::LocalBattleClient(const ContentRegistry& content,
                                     PlayerId player)
    : core_(content), player_(player) {}

/***************************************************************************
  函数名称：LocalBattleClient::start
  功    能：启动本地战斗并初始化客户端队列。
  输入参数：setup：本场战斗的入场配置。
  返 回 值：开场错误或包含初始更新的结果。
  说    明：只接受匹配的单人配置，开场成功后清空旧队列并接收初始更新。
 ***************************************************************************/
BattleStartResult LocalBattleClient::start(const BattleSetup& setup) {
  if (setup.players.size() != 1 || setup.players.front().player != player_) {
    return {SetupError::InvalidParticipants, {}};
  }
  auto result = core_.start(setup);
  if (!result.error) {
    battle_ = setup.battle;
    next_id_ = 1;
    next_sequence_ = 1;
    stopped_ = false;
    latest_.reset();
    updates_.clear();
    AcceptUpdate(result.update);
  }
  return result;
}

/***************************************************************************
  函数名称：LocalBattleClient::submit
  功    能：按界面所见的战斗版本提交操作。
  输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
  返 回 值：本次提交的命令编号。
  说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
 ***************************************************************************/
CommandId LocalBattleClient::submit(BattleViewStamp observed,
                                    BattleCommand command) {
  if (!battle_ || !latest_ || stopped_) {
    throw std::logic_error("Local battle not available");
  }
  if (next_id_ == std::numeric_limits<std::uint64_t>::max()) {
    throw std::overflow_error("Local command ID exhausted");
  }
  const CommandId id{next_id_++};
  CommandEnvelope envelope{observed, player_, id, next_sequence_,
                           std::move(command)};
  AcceptUpdate(core_.submit(player_, envelope));
  return id;
}

/***************************************************************************
  函数名称：LocalBattleClient::latestSnapshot
  功    能：读取最近一次发布的战斗快照。
  输入参数：无。
  返 回 值：最新快照副本，尚无快照时为空。
  说    明：读取不消费更新队列。
 ***************************************************************************/
std::optional<BattleSnapshot> LocalBattleClient::latestSnapshot() const {
  return latest_;
}

/***************************************************************************
  函数名称：LocalBattleClient::pollUpdates
  功    能：取出尚未消费的战斗更新。
  输入参数：无。
  返 回 值：按顺序排列的更新列表。
  说    明：取出后清空待消费队列。
 ***************************************************************************/
std::vector<BattleUpdate> LocalBattleClient::pollUpdates() {
  std::vector<BattleUpdate> result;
  result.swap(updates_);
  return result;
}

/***************************************************************************
  函数名称：LocalBattleClient::abort
  功    能：将中止结果交给展示队列。
  输入参数：battle：战斗场次；reason：触发处理的原因。
  返 回 值：核心返回的本次中止更新。
  说    明：仅在存在停止标记、发布帧或回执时缓存更新。
 ***************************************************************************/
BattleUpdate LocalBattleClient::abort(BattleId battle,
                                      BattleStopReason reason) {
  auto update = core_.abort(battle, reason);
  if (update.stopped || update.frame || !update.results.empty()) {
    AcceptUpdate(update);
  }
  return update;
}

/***************************************************************************
  函数名称：LocalBattleClient::AcceptUpdate
  功    能：更新本地序号、快照与停止状态。
  输入参数：update：本次处理产生的战斗更新。
  返 回 值：无。
  说    明：只采纳当前场次和本席位的回执，序号单调推进，停止后禁止继续提交。
 ***************************************************************************/
void LocalBattleClient::AcceptUpdate(BattleUpdate update) {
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
}  // namespace cts::battle
