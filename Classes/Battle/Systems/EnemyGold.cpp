#include "Battle/Systems/EnemyGold.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Model/BattleState.h"

namespace cts::battle {
void EnemyGold::AddSeat(PlayerId player, int balance) {
  if (balance < 0 ||
      !seats_.try_emplace(player, Seat{balance, balance}).second) {
    throw std::invalid_argument("Invalid battle gold seat");
  }
}

void EnemyGold::AddGold(PlayerId player, int amount) {
  const auto found = seats_.find(player);
  if (found == seats_.end() || amount <= 0) return;
  auto& seat = found->second;
  const int added =
      std::min(amount, std::numeric_limits<int>::max() - seat.gross);
  seat.gross += added;
  seat.available += added;
}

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

void EnemyGold::Refund(EntityId thief) { Resolve(thief, false); }
void EnemyGold::Escape(EntityId thief) { Resolve(thief, true); }

int EnemyGold::EscapedLoss(PlayerId owner) const {
  const auto found = seats_.find(owner);
  return found == seats_.end() ? 0 : found->second.escaped;
}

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
