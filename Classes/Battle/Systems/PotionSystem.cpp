/***************************************************************************
  文件名称：PotionSystem.cpp
  功    能：实现战斗内用药入口、目标校验与选择恢复。
  调用关系：TurnManager 使用可信药水定义调用；本文件构造根行为并交给执行器。
  说    明：药水不移动卡牌、不支付能量；效果仍由现有行为系统真实结算。
 ***************************************************************************/
#include "Battle/Systems/PotionSystem.h"

#include <algorithm>
#include <memory>
#include <utility>
#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

/***************************************************************************
  类型名称：PotionRootAction
  功    能：把药水效果作为一条根行为链登记，不执行卡牌收尾。
  说    明：效果对象在构造时已完成全部校验；本行为只负责移交后续步骤。
 ***************************************************************************/
class PotionRootAction final : public GameAction {
 public:
  explicit PotionRootAction(std::vector<std::unique_ptr<GameAction>> effects)
      : effects_(std::move(effects)) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    for (auto& effect : effects_) context.scheduleFollowUp(std::move(effect));
    return StepCompleted{};
  }

 private:
  std::vector<std::unique_ptr<GameAction>> effects_;
};

/***************************************************************************
  函数名称：CheckTargets
  功    能：验证药水命令目标与可信目标规则一致。
  输入参数：state：只读战斗；actor：使用者实体；rule：静态规则；targets：命令目标。
  返 回 值：通过、目标非法或内容非法。
  说    明：当前支持无目标、自己、存活玩家与存活敌人，且最多一个目标。
 ***************************************************************************/
PlayCardResult CheckTargets(const BattleState& state, EntityId actor,
                            const TargetRule& rule,
                            const std::vector<EntityId>& targets) {
  if (rule.minCount > rule.maxCount) return PlayCardResult::InvalidContent;
  if (rule.domain == TargetDomain::None) {
    return (rule.minCount == 0 && rule.maxCount == 0 && targets.empty())
        ? PlayCardResult::Resolved : PlayCardResult::InvalidContent;
  }
  if (rule.minCount != 1 || rule.maxCount != 1) return PlayCardResult::InvalidContent;
  if (targets.size() != 1) return PlayCardResult::InvalidTarget;
  switch (rule.domain) {
    case TargetDomain::Self:
      return targets.front() == actor ? PlayCardResult::Resolved
                                      : PlayCardResult::InvalidTarget;
    case TargetDomain::LivingPlayers:
    case TargetDomain::OtherLivingPlayers: {
      const bool valid = std::any_of(state.players.begin(), state.players.end(),
          [&](const auto& player) {
            return player.entity == targets.front() && player.isAlive() &&
                (rule.domain != TargetDomain::OtherLivingPlayers ||
                 player.entity != actor);
          });
      return valid ? PlayCardResult::Resolved : PlayCardResult::InvalidTarget;
    }
    case TargetDomain::LivingEnemies: {
      const auto* enemy = state.findEnemy(targets.front());
      return enemy && enemy->isAlive() ? PlayCardResult::Resolved
                                       : PlayCardResult::InvalidTarget;
    }
    default:
      return PlayCardResult::InvalidContent;
  }
}

}  // namespace

/***************************************************************************
  函数名称：PotionSystem::TryUse
  功    能：在所有前置条件通过后执行一瓶药水的效果链。
  输入参数：executor/player/definition/targets/registry。
  返 回 值：具体结果；可能等待选牌或进入终局锁定。
  说    明：用药窗口与出牌一致：己方行动阶段、存活且尚未 Ready。
 ***************************************************************************/
PlayCardResult PotionSystem::TryUse(ActionExecutor& executor, PlayerId player_id,
                                    const PotionDefinition& definition,
                                    const std::vector<EntityId>& targets,
                                    const ContentRegistry* registry) {
  if (executor.lastFault()) return PlayCardResult::InternalFault;
  if (!executor.canBegin()) return PlayCardResult::Busy;
  auto& state = executor.state();
  if (BattleLifecycle::IsClosed(state)) return PlayCardResult::BattleClosed;
  if (state.phase != BattlePhase::PlayerAction) return PlayCardResult::WrongPhase;
  const auto* player = state.findPlayer(player_id);
  if (!player) return PlayCardResult::UnknownPlayer;
  if (!player->isAlive()) return PlayCardResult::PlayerDead;
  if (player->ready) return PlayCardResult::AlreadyReady;

  const auto target_result = CheckTargets(state, player->entity, definition.targets, targets);
  if (target_result != PlayCardResult::Resolved) return target_result;

  auto resolution = RuntimeEffectSystem::Resolve(
      definition.effects, player->entity, targets, registry, std::nullopt, true);
  auto* effects = std::get_if<std::vector<std::unique_ptr<GameAction>>>(&resolution);
  if (!effects) return PlayCardResult::InvalidContent;

  executor.begin(std::make_unique<PotionRootAction>(std::move(*effects)));
  executor.potion_ = ActionExecutor::PotionContinuation{player_id};
  return Finish(executor);
}

/***************************************************************************
  函数名称：PotionSystem::Finish
  功    能：推进药水行为链并在完成后清除续接记录。
  输入参数：executor：原执行器。
  返 回 值：等待选择、普通完成、失败或终局锁定。
  说    明：等待时保留 potion_，由选择回应继续原链。
 ***************************************************************************/
PlayCardResult PotionSystem::Finish(ActionExecutor& executor) {
  const auto execution = executor.runUntilBlocked();
  if (execution == ExecutorState::Stopped) return PlayCardResult::InternalFault;
  if (execution == ExecutorState::WaitingForChoice) return PlayCardResult::WaitingForChoice;
  if (!executor.potion_) return PlayCardResult::InternalFault;
  executor.potion_.reset();
  auto& state = executor.state();
  if (state.phase == BattlePhase::Defeat) return PlayCardResult::Defeat;
  if (state.phase == BattlePhase::VictorySettlement) return PlayCardResult::VictoryLocked;
  return PlayCardResult::Resolved;
}

}  // namespace cts::battle
