/***************************************************************************
  文件名称：BattleLifecycle.cpp
  功    能：伤害后的死亡退场及终局判断。
  调用关系：DamageAction 调用 AfterDamage；PlayCardSystem 调用 IsClosed。
  说    明：胜利保留在 VictorySettlement，直到后续正式复活与结算模块完成。
 ***************************************************************************/
#include "Battle/Systems/BattleLifecycle.h"

#include <algorithm>

#include "Model/BattleState.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：ClearDeadPlayer
  功    能：清空死亡玩家的本场牌区及卡牌实例。
  输入参数：state：权威战斗；player：死亡玩家。
  返 回 值：无。
  说    明：按 owner 删除实例；其他玩家的牌与永久牌组不受影响。
 ***************************************************************************/
void ClearDeadPlayer(BattleState& state, PlayerState& player) {
  player.ready = true;
  player.piles = CardPiles{};
  auto& cards = state.cardInstances;
  cards.erase(std::remove_if(cards.begin(), cards.end(),
                             [&player](const CardInstance& card) {
                               return card.owner == player.player;
                             }),
              cards.end());
}

}  // namespace

/***************************************************************************
  函数名称：BattleLifecycle::IsClosed
  功    能：检查普通行为是否关闭。
  输入参数：state：只读状态。
  返 回 值：关闭时 true。
  说    明：不依赖 UI 或网络。
 ***************************************************************************/
bool BattleLifecycle::IsClosed(const BattleState& state) {
  return state.phase == BattlePhase::VictorySettlement ||
         state.phase == BattlePhase::Victory ||
         state.phase == BattlePhase::Defeat || state.outcome.has_value();
}

/***************************************************************************
  函数名称：BattleLifecycle::AfterDamage
  功    能：根据实际伤害判断新死亡及终局。
  输入参数：state：原状态；request：本次请求；result：结算结果。
  返 回 值：继续或取消当前行为链。
  说    明：胜利锁定时不提前设置最终 outcome；未来由胜利结算完成。
 ***************************************************************************/
StepResult BattleLifecycle::AfterDamage(BattleState& state,
                                        const DamageRequest& request,
                                        const DamageResult& result) {
  if (!result.skipped) {
    state.events.Record(DamageAppliedEvent{request.source, request.target,
        request.kind, result.block_absorbed, result.hp_lost});
  }
  if (!result.target_died) {
    return StepCompleted{};
  }

  // 玩家死亡和敌人死亡都由 HP 表示；只有玩家需要清理自己的牌区。
  bool actor_died = false;
  for (auto& player : state.players) {
    if (player.entity == request.target) {
      const bool was_ready = player.ready;
      ClearDeadPlayer(state, player);
      state.events.Record(PlayerDiedEvent{player.player});
      if (!was_ready) state.events.Record(ReadyChangedEvent{player.player, true});
      actor_died = request.kind == DamageKind::HpCost &&
                   request.source == request.target;
      break;
    }
  }

  for (auto& enemy : state.enemies) {
    if (enemy.entity != request.target) continue;
    state.events.Record(EnemyDiedEvent{enemy.entity});
    if (enemy.intent) {
      enemy.intent.reset();
      state.events.Record(EnemyIntentChangedEvent{enemy.entity, std::nullopt});
    }
    enemy.plannedMove.reset();
    break;
  }

  // 初始化应保证至少一名玩家与一名敌人；空容器不能被当成全灭。
  const auto alive = [](const auto& entity) { return entity.isAlive(); };
  if (!state.players.empty() &&
      std::none_of(state.players.begin(), state.players.end(), alive)) {
    state.phase = BattlePhase::Defeat;
    state.outcome = BattleOutcome::Defeat;
    state.events.Record(PhaseChangedEvent{state.phase, state.stamp.round});
    state.events.Record(BattleEndedEvent{BattleOutcome::Defeat});
    return StepCancelChain{};
  }
  if (!state.players.empty() && !state.enemies.empty() &&
      std::any_of(state.players.begin(), state.players.end(), alive) &&
      std::none_of(state.enemies.begin(), state.enemies.end(), alive)) {
    state.phase = BattlePhase::VictorySettlement;
    state.events.Record(PhaseChangedEvent{state.phase, state.stamp.round});
    return StepCancelChain{};
  }

  // 烧血导致当前施放者死亡时，队友仍然可以开启下一条根行为链。
  return actor_died ? StepResult{StepCancelChain{}}
                    : StepResult{StepCompleted{}};
}

}  // namespace cts::battle
