/***************************************************************************
  文件名称：PlayCardSystem.cpp
  功    能：实现最小同步出牌入口：身份、费用、目标及效果预检查。
  调用关系：未来 BattleSystem 使用可信定义调用；本文件构造 PlayCardAction 并交给执行器。
  说    明：仅支持无目标或单存活敌人的出牌规则及现有伤害/烧血规格；其他内容明确拒绝。
 ***************************************************************************/
#include "Battle/Systems/PlayCardSystem.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/PlayCardAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/EffectResolver.h"
#include "Battle/Systems/PotionSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"
#include "Battle/Systems/RuntimeEffectSystem.h"

namespace cts::battle {
namespace {

/***************************************************************************
  类型名称：FinalizeVictoryCardAction
  功    能：胜利锁定后仅整理正在结算的那张牌。
  说    明：与普通收尾区别开；它是 P1 临时的终局整理行为，
    不触发 CardResolved，也不执行复活或发布事件。
 ***************************************************************************/
class FinalizeVictoryCardAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：FinalizeVictoryCardAction
    功    能：保存需要整理的牌及去向。
    输入参数：player/card：身份；destination：目标牌区。
    返 回 值：无（构造函数）。
    说    明：构造时不移动牌。
   ***************************************************************************/
  FinalizeVictoryCardAction(PlayerId player, CardInstanceId card,
                           CardZone destination)
      : player_(player), card_(card), destination_(destination) {}

  /***************************************************************************
    函数名称：advance
    功    能：在胜利结算阶段执行一次终局移牌。
    输入参数：context：当前战斗；恢复输入不用。
    返 回 值：完成或内部故障。
    说    明：不允许在普通阶段执行这项终局整理。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (state.phase != BattlePhase::VictorySettlement ||
        CardPileSystem::Move(state, player_, card_, CardZone::Resolving,
                             destination_) != CardMoveResult::Moved) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    return StepCompleted{};
  }

 private:
  PlayerId player_;
  CardInstanceId card_;
  CardZone destination_;
};

/***************************************************************************
  函数名称：CheckTargets
  功    能：验证当前支持的目标规则和目标值。
  输入参数：state：只读战斗；rule：静态规则；targets：命令选项。
  返 回 值：Resolved 表示通过，否则为 InvalidContent 或 InvalidTarget。
  说    明：未支持的规则不能伪装成有效操作；暂只支持无目标和单敌人。
 ***************************************************************************/
PlayCardResult CheckTargets(const BattleState& state, EntityId actor, const TargetRule& rule,
                            const std::vector<EntityId>& targets) {
  if (rule.domain == TargetDomain::None && rule.minCount == 0 &&
      rule.maxCount == 0) {
    return targets.empty() ? PlayCardResult::Resolved
                           : PlayCardResult::InvalidTarget;
  }
  if ((rule.domain != TargetDomain::LivingEnemies && rule.domain != TargetDomain::LivingPlayers &&
       rule.domain != TargetDomain::Self && rule.domain != TargetDomain::OtherLivingPlayers) || rule.minCount != 1 || rule.maxCount != 1) {
    return PlayCardResult::InvalidContent;
  }
  if (targets.size() != 1) {
    return PlayCardResult::InvalidTarget;
  }
  if (rule.domain == TargetDomain::Self) {
    return targets.front() == actor ? PlayCardResult::Resolved : PlayCardResult::InvalidTarget;
  }
  if (rule.domain == TargetDomain::LivingPlayers || rule.domain == TargetDomain::OtherLivingPlayers) {
    const bool valid = std::any_of(state.players.begin(), state.players.end(), [&](const auto& p) {
      return p.entity == targets.front() && p.isAlive() &&
          (rule.domain != TargetDomain::OtherLivingPlayers || p.entity != actor);
    });
    return valid ? PlayCardResult::Resolved : PlayCardResult::InvalidTarget;
  }
  const auto* enemy = state.findEnemy(targets.front());
  return enemy && enemy->isAlive() ? PlayCardResult::Resolved
                                    : PlayCardResult::InvalidTarget;
}

}  // namespace

/***************************************************************************
  函数名称：PlayCardSystem::TryPlay
  功    能：在所有前置条件通过后执行一条出牌链。
  输入参数：executor/player/card/definition/targets：执行器、玩家、卡牌、可信定义、目标。
  返 回 值：具体出牌结果。
  说    明：不从客户端接受卡牌定义；未来由内容注册表查出并传入。
 ***************************************************************************/
PlayCardResult PlayCardSystem::TryPlay(
    ActionExecutor& executor, PlayerId player_id, CardInstanceId card,
    const CardDefinition& definition, const std::vector<EntityId>& targets, const ContentRegistry* registry,
    std::unique_ptr<GameAction> after_finish) {
  if (executor.lastFault()) {
    return PlayCardResult::InternalFault;
  }
  if (!executor.canBegin()) {
    return PlayCardResult::Busy;
  }
  auto& state = executor.state();
  if (BattleLifecycle::IsClosed(state)) {
    return PlayCardResult::BattleClosed;
  }
  if (state.phase != BattlePhase::PlayerAction) {
    return PlayCardResult::WrongPhase;
  }
  const auto* player = state.findPlayer(player_id);
  if (!player) {
    return PlayCardResult::UnknownPlayer;
  }
  // 这些值由核心维护，不是玩家可以直接提交的参数。
  if (player->maxHp <= 0 || player->hp < 0 ||
      player->hp > player->maxHp || player->block < 0 || player->energy < 0) {
    executor.stopForFault(ActionFaultCode::StateInvariant);
    return PlayCardResult::InternalFault;
  }
  if (!player->isAlive()) {
    return PlayCardResult::PlayerDead;
  }
  if (player->ready) {
    return PlayCardResult::AlreadyReady;
  }

  // 实例 ID 用来选中实际的一张牌；定义 ID 决定读取哪份内容数据。
  const CardInstance* instance = nullptr;
  for (const auto& candidate : state.cardInstances) {
    if (candidate.id == card) {
      if (instance) {
        executor.stopForFault(ActionFaultCode::StateInvariant);
        return PlayCardResult::InternalFault;
      }
      instance = &candidate;
    }
  }
  if (!instance) {
    return PlayCardResult::UnknownCard;
  }
  if (instance->owner != player_id) {
    return PlayCardResult::WrongOwner;
  }
  const auto& hand = player->piles.hand;
  if (std::find(hand.begin(), hand.end(), card) == hand.end()) {
    return PlayCardResult::CardNotInHand;
  }
  if (instance->definition != definition.id ||
      (instance->upgraded && !definition.upgraded)) {
    return PlayCardResult::InvalidContent;
  }
  const auto& form =
      instance->upgraded ? *definition.upgraded : definition.base;
  if (form.energyCost < 0) {
    return PlayCardResult::InvalidContent;
  }
  if (player->energy < form.energyCost) {
    return PlayCardResult::InsufficientEnergy;
  }
  const auto target_result = CheckTargets(state, player->entity, form.playTargets, targets);
  if (target_result != PlayCardResult::Resolved) {
    return target_result;
  }

  // 条件不满足是正常规则拒绝，不进入行为队列，也不推进随机流。
  switch (form.playCondition) {
    case PlayCondition::None:
      break;
    case PlayCondition::OwnDrawEmpty:
      if (!player->piles.draw.empty()) {
        return PlayCardResult::ConditionNotMet;
      }
      break;
    default:
      return PlayCardResult::InvalidContent;
  }

  for (const auto& effect : form.effects) {
    const auto* spec = std::get_if<PrimitiveEffectSpec>(&effect);
    if (spec && spec->targets == TargetBinding::CommandPlayer &&
        form.playTargets.domain != TargetDomain::LivingPlayers &&
        form.playTargets.domain != TargetDomain::Self &&
        form.playTargets.domain != TargetDomain::OtherLivingPlayers) return PlayCardResult::InvalidContent;
    if (spec && spec->targets == TargetBinding::OtherLivingEnemies &&
        form.playTargets.domain != TargetDomain::LivingEnemies) return PlayCardResult::InvalidContent;
  }
  // 在扣费前构造完整效果列表，避免后一个非法效果导致半张牌生效。
  // 士兵炖汤：名称含「打击」的牌获得重放，实际多执行对应次数，仍只支付一次费用。
  int replays = 0;
  if (definition.displayName.find("打击") != std::string::npos) {
    const auto layers = StatusSystem::Stacks(state, player->entity, kReplayStrikeStatus);
    if (!layers) {
      executor.stopForFault(ActionFaultCode::StateInvariant);
      return PlayCardResult::InternalFault;
    }
    replays = std::max(0, *layers);
    if (replays > 16) return PlayCardResult::InvalidContent;
  }
  std::vector<EffectSpec> resolved_effects;
  if (replays == 0) {
    resolved_effects = form.effects;
  } else {
    resolved_effects.reserve(form.effects.size() * static_cast<std::size_t>(replays + 1));
    for (int i = 0; i <= replays; ++i) {
      resolved_effects.insert(resolved_effects.end(), form.effects.begin(), form.effects.end());
    }
  }
  auto resolution = RuntimeEffectSystem::Resolve(resolved_effects, player->entity, targets, registry,
                                                 std::nullopt, true);
  auto* effects = std::get_if<std::vector<std::unique_ptr<GameAction>>>(
      &resolution);
  if (!effects) {
    return PlayCardResult::InvalidContent;
  }
  const auto destination = form.exhaustOnPlay ? CardZone::Exhaust
                                              : CardZone::Discard;
  executor.begin(std::make_unique<PlayCardAction>(
      player_id, card, form.energyCost, destination, std::move(*effects),
      std::move(after_finish)));
  executor.play_ = ActionExecutor::PlayContinuation{player_id, card, destination};
  return Finish(executor);
}

/***************************************************************************
  函数名称：PlayCardSystem::Finish
  功    能：推进并在链最终完成时处理死亡或胜利收尾。
  输入参数：executor：原执行器。
  返 回 值：出牌结果（可能等待）。
  说    明：暂停时保留收尾元数据；完成时取出并清除。
 ***************************************************************************/
PlayCardResult PlayCardSystem::Finish(ActionExecutor& executor) {
  const auto execution = executor.runUntilBlocked();
  if (execution == ExecutorState::Stopped) return PlayCardResult::InternalFault;
  if (execution == ExecutorState::WaitingForChoice) return PlayCardResult::WaitingForChoice;
  if (!executor.play_) return PlayCardResult::InternalFault;
  const auto saved = *executor.play_;
  executor.play_.reset();
  const auto player_id = saved.player;
  const auto card = saved.card;
  const auto destination = saved.destination;
  auto& state = executor.state();

  // 重新按 ID 查找，避免使用跨行为保存的容器元素地址。
  if (state.phase == BattlePhase::Defeat) {
    return PlayCardResult::Defeat;
  }
  if (state.phase == BattlePhase::VictorySettlement) {
    // 胜利取消了普通收尾。此处仅将胜利牌移出结算区，作为终局整理；
    // 不执行其余效果、触发或复活。正式胜利结算尚未接入。
    executor.begin(std::make_unique<FinalizeVictoryCardAction>(
        player_id, card, destination));
    if (executor.runUntilBlocked() == ExecutorState::Stopped) {
      return PlayCardResult::InternalFault;
    }
    return PlayCardResult::VictoryLocked;
  }
  const auto* actor = state.findPlayer(player_id);
  if (!actor || !actor->isAlive()) {
    // 死亡处理已删除其本场实例和牌区，不再尝试移动已经不存在的牌。
    return PlayCardResult::ActorDied;
  }
  return PlayCardResult::Resolved;
}

/***************************************************************************
  函数名称：PlayCardSystem::Resume
  功    能：接受匹配选择并推进出牌。
  输入参数：executor、battle、request、owner、values。
  返 回 值：校验与出牌结果。
  说    明：拒绝时保留等待，合法时完成或继续等待。
 ***************************************************************************/
PlayResumeResult PlayCardSystem::Resume(
    ActionExecutor& executor, BattleId battle, ChoiceRequestId request,
    PlayerId owner, const std::vector<ChoiceOption>& values) {
  if (!executor.play_ && !executor.potion_) {
    return {ChoiceReplyResult::NoPending, std::nullopt};
  }
  const auto reply = executor.submitChoice(battle, request, owner, values);
  if (reply != ChoiceReplyResult::Accepted) return {reply, std::nullopt};
  if (executor.play_) return {reply, Finish(executor)};
  return {reply, PotionSystem::Finish(executor)};
}

}  // namespace cts::battle
