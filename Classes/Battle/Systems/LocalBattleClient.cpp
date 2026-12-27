/***************************************************************************
  文件名称：LocalBattleClient.cpp
  功    能：实现本地单人客户端，自动维护命令和展示队列。
  调用关系：C 依赖公共 IBattleClient；本文件直接调用房主 BattleSystem。
  说    明：不复制规则，不调用任何内部 Action，不使用引擎线程。
 ***************************************************************************/
#include "Core/Contracts/LocalBattleClient.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace cts::battle {
/***************************************************************************
  函数名称：LocalBattleClient
  功    能：绑定可信单机席位。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
LocalBattleClient::LocalBattleClient(const ContentRegistry& content,
                                     PlayerId player)
    : core_(content), player_(player) {}

/***************************************************************************
  函数名称：start
  功    能：启动本地战斗并初始化客户端队列。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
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
  函数名称：submit
  功    能：生成命令信封并同步推进房主。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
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
  函数名称：latestSnapshot
  功    能：复制最新公开快照。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
std::optional<BattleSnapshot> LocalBattleClient::latestSnapshot() const {
  return latest_;
}

/***************************************************************************
  函数名称：pollUpdates
  功    能：取走尚未消费的更新。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
std::vector<BattleUpdate> LocalBattleClient::pollUpdates() {
  std::vector<BattleUpdate> result;
  result.swap(updates_);
  return result;
}

/***************************************************************************
  函数名称：abort
  功    能：将中止结果交给展示队列。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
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
  函数名称：AcceptUpdate
  功    能：更新本地序号、快照与停止状态。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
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
