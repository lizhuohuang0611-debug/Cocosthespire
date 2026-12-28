/***************************************************************************
  文件名称：EnemyGold.cpp
  功    能：记录各席位的金币、偷取、返还和逃跑损失。
  调用关系：EnemyGoldTests、BattleState 引用本文件的实现，
            主要使用 BattleLifecycle、EnemyReactions、BattleState 中的声明。
  说    明：按偷取者和原属席位分别登记托管金额，退场原因决定款项去向。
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
  功    能：登记席位的开战余额。
  输入参数：player：玩家身份；balance：开战时的金币余额。
  返 回 值：无。
  说    明：将初始金币同时记为总额和可用余额，重复席位或负值抛出 std::invalid_argument。
 ***************************************************************************/
void EnemyGold::AddSeat(PlayerId player, int balance) {
  if (balance < 0 ||
      !seats_.try_emplace(player, Seat{balance, balance}).second) {
    throw std::invalid_argument("Invalid battle gold seat");
  }
}

/***************************************************************************
  函数名称：EnemyGold::AddGold
  功    能：增加指定席位的金币。
  输入参数：player：玩家身份；amount：增减的金币数量。
  返 回 值：无。
  说    明：忽略无效席位及非正增量，按总额上限截取实际增量。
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
  功    能：结算指定敌人托管的金币。
  输入参数：thief：偷取金币的敌人；escaped：是否逃跑损失。
  返 回 值：无。
  说    明：按原属席位返还余额或计入逃跑损失，随后删除托管记录。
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
  功    能：处理敌人携带金币逃跑。
  输入参数：state：战斗状态，通过引用传入；thief：偷取金币的敌人。
  返 回 值：完成、取消当前链或内部故障。
  说    明：登记损失并清理敌人状态及意图，再检查终局和存活敌人的计划。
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
