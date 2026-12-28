/***************************************************************************
  文件名称：EnemyGold.cpp
  功    能：实现记录各席位的金币、偷取、返还和逃跑损失。
  调用关系：EnemyGoldTests、BattleState 引用本文件的实现，
            主要使用 BattleLifecycle、EnemyReactions、BattleState 中的声明。
  说    明：对应 EnemyGold.h 的接口，文件内辅助逻辑服务于记录各席位的金币、偷取、返还和逃跑损失。
 ***************************************************************************/
#include "Battle/Systems/EnemyGold.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Model/BattleState.h"

namespace cts::battle {
/***************************************************************************
  函数名称：EnemyGold::AddSeat
  功    能：添加席位。
  输入参数：player：玩家身份；balance：奖励的数值配置。
  返 回 值：无。
  说    明：异常分支抛出 std::invalid_argument。
 ***************************************************************************/
void EnemyGold::AddSeat(PlayerId player, int balance) {
  if (balance < 0 ||
      !seats_.try_emplace(player, Seat{balance, balance}).second) {
    throw std::invalid_argument("Invalid battle gold seat");
  }
}

/***************************************************************************
  函数名称：EnemyGold::AddGold
  功    能：添加金币。
  输入参数：player：玩家身份；amount：增减的金币数量。
  返 回 值：无。
  说    明：在不满足处理条件时提前返回。
 ***************************************************************************/
void EnemyGold::AddGold(PlayerId player, int amount) {
  const auto found = seats_.find(player);
  if (found == seats_.end() || amount <= 0) return;
  auto& seat = found->second;
  const int added =
      std::min(amount, std::numeric_limits<int>::max() - seat.gross);
  seat.gross += added;
  seat.available += added;
}

/***************************************************************************
  函数名称：EnemyGold::Steal
  功    能：记录敌人从玩家处偷取的金币。
  输入参数：thief：偷取金币的敌人；owner：玩家身份；amount：增减的金币数量。
  返 回 值：本次偷取的处理结果。
  说    明：按偷取者和玩家席位区分记录。
 ***************************************************************************/
int EnemyGold::Steal(EntityId thief, PlayerId owner, int amount) {
  const auto found = seats_.find(owner);
  if (found == seats_.end() || amount <= 0) return 0;
  auto& seat = found->second;
  const int taken = std::min({amount, 15, seat.available});
  if (taken == 0) return 0;
  escrow_[thief][owner] += taken;
  seat.available -= taken;
  return taken;
}

/***************************************************************************
  函数名称：EnemyGold::Resolve
  功    能：记录各席位的金币、偷取、返还和逃跑损失。
  输入参数：thief：偷取金币的敌人；escaped：是否逃跑损失。
  返 回 值：无。
  说    明：在不满足处理条件时提前返回。
 ***************************************************************************/
void EnemyGold::Resolve(EntityId thief, bool escaped) {
  const auto found = escrow_.find(thief);
  if (found == escrow_.end()) return;
  // 归还只恢复原本金；可用余额、在托管金额和已逃损失之和始终是 gross。
  for (const auto& [owner, amount] : found->second) {
    auto& seat = seats_.at(owner);
    (escaped ? seat.escaped : seat.available) += amount;
  }
  escrow_.erase(found);
}

/***************************************************************************
  函数名称：EnemyGold::Refund
  功    能：返还指定敌人偷取的金币。
  输入参数：thief：偷取金币的敌人。
  返 回 值：无。
  说    明：按偷取者编号结算，返还时不计入逃跑损失。
 ***************************************************************************/
void EnemyGold::Refund(EntityId thief) { Resolve(thief, false); }
/***************************************************************************
  函数名称：EnemyGold::Escape
  功    能：结算敌人携带金币逃跑的结果。
  输入参数：thief：偷取金币的敌人。
  返 回 值：无。
  说    明：将相应款项计入玩家的逃跑损失。
 ***************************************************************************/
void EnemyGold::Escape(EntityId thief) { Resolve(thief, true); }

/***************************************************************************
  函数名称：EnemyGold::EscapedLoss
  功    能：查询某个席位因敌人逃跑而损失的金币。
  输入参数：owner：玩家身份。
  返 回 值：损失金额，未找到席位时为零。
  说    明：按玩家身份查询席位记录。
 ***************************************************************************/
int EnemyGold::EscapedLoss(PlayerId owner) const {
  const auto found = seats_.find(owner);
  return found == seats_.end() ? 0 : found->second.escaped;
}

/***************************************************************************
  函数名称：EscapeWithGold
  功    能：取得逃跑带有金币。
  输入参数：state：战斗状态，通过引用传入；thief：偷取金币的敌人。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：处理过程中调用 BattleLifecycle::IsClosed、state.findEnemy、enemy->isAlive。
 ***************************************************************************/
StepResult EscapeWithGold(BattleState& state, EntityId thief) {
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  auto* enemy = state.findEnemy(thief);
  if (!enemy) return ActionFault{ActionFaultCode::StateInvariant};
  if (!enemy->isAlive()) return StepCompleted{};

  state.enemyGold.Escape(thief);
  enemy->monsterEscaped = true;
  enemy->hp = 0;
  enemy->block = 0;
  enemy->statuses.clear();
  enemy->plannedMove.reset();
  if (enemy->intent) {
    enemy->intent.reset();
    state.events.Record(EnemyIntentChangedEvent{thief, std::nullopt});
  }
  const auto terminal = BattleLifecycle::CheckOutcome(state);
  if (!std::holds_alternative<StepCompleted>(terminal)) return terminal;
  if (!EnemyReactions::RefreshLiving(state))
    return ActionFault{ActionFaultCode::InvalidEffect};
  return StepCompleted{};
}
}  // namespace cts::battle
