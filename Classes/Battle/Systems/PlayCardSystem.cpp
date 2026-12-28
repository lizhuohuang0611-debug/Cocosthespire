/***************************************************************************
  文件名称：PlayCardSystem.cpp
  功    能：实现校验出牌、安排自动打出并恢复中途选择。
  调用关系：AutoPlaySystem、PotionEffectsRuntime、PotionSystem 引用本文件的实现，
            主要使用 ActionContext、ActionExecutor、PlayCardAction 中的声明。
  说    明：对应 PlayCardSystem.h 的接口，文件内辅助逻辑服务于校验出牌、安排自动打出并恢复中途选择。
 ***************************************************************************/
#include "Battle/Systems/PlayCardSystem.h"

#include <algorithm>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/PlayCardAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/PotionSystem.h"
#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：CheckTargets
  功    能：检查目标集合。
  输入参数：state：战斗状态；actor：发起效果的实体编号；rule：限制候选和选择数量的规则；
            targets：按选择顺序提供的目标集合。
  返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
  说    明：处理过程中调用 state.findEnemy、enemy->canReceiveHostileTarget。
 ***************************************************************************/
PlayCardResult CheckTargets(const BattleState& state, EntityId actor,
                            const TargetRule& rule,
                            const std::vector<EntityId>& targets) {
  if (rule.domain == TargetDomain::None && rule.minCount == 0 &&
      rule.maxCount == 0) {
    return targets.empty() ? PlayCardResult::Resolved
                           : PlayCardResult::InvalidTarget;
  }
  if ((rule.domain != TargetDomain::LivingEnemies &&
       rule.domain != TargetDomain::LivingPlayers &&
       rule.domain != TargetDomain::Self &&
       rule.domain != TargetDomain::OtherLivingPlayers) ||
      rule.minCount != 1 || rule.maxCount != 1)
    return PlayCardResult::InvalidContent;
  if (targets.size() != 1) return PlayCardResult::InvalidTarget;
  if (rule.domain == TargetDomain::Self) {
    return targets.front() == actor ? PlayCardResult::Resolved
                                    : PlayCardResult::InvalidTarget;
  }
  if (rule.domain == TargetDomain::LivingPlayers ||
      rule.domain == TargetDomain::OtherLivingPlayers) {
    const bool valid = std::any_of(
        state.players.begin(), state.players.end(), [&](const auto& p) {
          return p.entity == targets.front() && p.isAlive() &&
                 (rule.domain != TargetDomain::OtherLivingPlayers ||
                  p.entity != actor);
        });
    return valid ? PlayCardResult::Resolved : PlayCardResult::InvalidTarget;
  }
  const auto* enemy = state.findEnemy(targets.front());
  return enemy && enemy->canReceiveHostileTarget()
             ? PlayCardResult::Resolved
             : PlayCardResult::InvalidTarget;
}

// 手动和自动入口只在来源、免能量与指定消耗上不同；预检均在移牌、消费资格之前。
/***************************************************************************
  类型名称：PreparedPlay
  功    能：为已准备出牌定义类型别名。
  说    明：通过 variant 保存一个分支，调用方按实际类型访问。
 ***************************************************************************/
using PreparedPlay = std::variant<PlayCardResult, std::unique_ptr<GameAction>>;
/***************************************************************************
  函数名称：Prepare
  功    能：准备战斗状态。
  输入参数：state：战斗状态；player：玩家状态；instance：实例；definition：卡牌定义；
            form：卡牌当前形态；targets：按选择顺序提供的目标集合；
            registry：供查找定义和规则的内容注册表；automatic_from：自动来源；
            force_exhaust：是否强制将牌移入消耗区；after_finish：结算完成后的处理，
            按值移交所有权，默认为 nullptr。
  返 回 值：已准备出牌。
  说    明：处理过程中调用 CardCostSystem::Quote、CheckTargets、StatusSystem::Stacks。
 ***************************************************************************/
PreparedPlay Prepare(const BattleState& state, const PlayerState& player,
                     const CardInstance& instance,
                     const CardDefinition& definition, const CardForm& form,
                     const std::vector<EntityId>& targets,
                     const ContentRegistry* registry,
                     std::optional<CardZone> automatic_from, bool force_exhaust,
                     std::unique_ptr<GameAction> after_finish = nullptr) {
  const bool automatic = automatic_from.has_value();
  if (form.energyCost < 0 || instance.replay < 0 || instance.replay > 32) {
    return PlayCardResult::InvalidContent;
  }
  if (form.unplayable) return PlayCardResult::ConditionNotMet;
  const int cost =
      automatic ? 0 : CardCostSystem::Quote(player, instance, form, &state);
  if (cost < 0) return PlayCardResult::InvalidContent;
  if (player.energy < cost) return PlayCardResult::InsufficientEnergy;
  const auto target_result =
      CheckTargets(state, player.entity, form.playTargets, targets);
  if (target_result != PlayCardResult::Resolved) return target_result;

  switch (form.playCondition) {
    case PlayCondition::None:
      break;
    case PlayCondition::OwnDrawEmpty:
      // 仅堆顶自动牌本身仍占据抽牌堆一格，其他来源都要求真正的空堆。
      if (player.piles.draw.size() !=
          (automatic_from == CardZone::Draw ? 1u : 0u)) {
        return PlayCardResult::ConditionNotMet;
      }
      break;
    default:
      return PlayCardResult::InvalidContent;
  }

  PlayCardOptions options;
  options.automaticFrom = automatic_from;
  options.kind = form.cardClass;
  options.xCost = form.xCost;
  options.registry = registry;
  options.repeats = instance.replay + player.potionNextCardReplays;
  // 士兵炖汤沿用药水的名称判定，与地狱狂徒的内容标签是两个规则。
  if (definition.displayName.find("打击") != std::string::npos) {
    const auto layers =
        StatusSystem::Stacks(state, player.entity, kReplayStrikeStatus);
    if (!layers || *layers < 0 || *layers > 16)
      return PlayCardResult::InvalidContent;
    options.repeats += *layers;
  }
  if (form.cardClass == CardClass::Attack && player.replayFirstAttack)
    ++options.repeats;
  if ((form.cardClass == CardClass::Attack && player.replayAttacks > 0) ||
      (form.cardClass == CardClass::Skill && player.replaySkills > 0))
    ++options.repeats;
  if (options.repeats > 0) options.targets = targets;

  int available_hp = player.hp;
  for (const auto& effect : form.effects) {
    const auto* spec = std::get_if<PrimitiveEffectSpec>(&effect);
    if (spec && spec->targets == TargetBinding::CommandPlayer &&
        form.playTargets.domain != TargetDomain::LivingPlayers &&
        form.playTargets.domain != TargetDomain::Self &&
        form.playTargets.domain != TargetDomain::OtherLivingPlayers)
      return PlayCardResult::InvalidContent;
    if (spec && spec->targets == TargetBinding::OtherLivingEnemies &&
        form.playTargets.domain != TargetDomain::LivingEnemies)
      return PlayCardResult::InvalidContent;
    const auto* hp = spec ? std::get_if<PayHpSpec>(&spec->effect) : nullptr;
    if (hp) {
      if (hp->amount < 0) return PlayCardResult::InvalidContent;
      // 手动出牌原有的致死付血语义不变。自动出牌不允许透支付血，恰好付清仍会死亡。
      if (automatic) {
        if (hp->amount > available_hp) return PlayCardResult::ConditionNotMet;
        available_hp -= hp->amount;
      }
    } else if (options.repeats > 0) {
      options.replayEffects.push_back(effect);
    }
  }
  // 首次保留全部效果及声明次序；后续按值重建时不再执行牌面付血。
  auto resolution = RuntimeEffectSystem::Resolve(
      form.effects, player.entity, targets, registry, std::nullopt, true,
      form.cardClass == CardClass::Attack);
  auto* effects =
      std::get_if<std::vector<std::unique_ptr<GameAction>>>(&resolution);
  if (!effects) return PlayCardResult::InvalidContent;
  const bool corrupted =
      player.corruption && form.cardClass == CardClass::Skill;
  const auto destination = (force_exhaust || corrupted || form.exhaustOnPlay ||
                            instance.exhaustOnPlay)
                               ? CardZone::Exhaust
                               : CardZone::Discard;
  return std::make_unique<PlayCardAction>(
      player.player, instance.id, cost, destination, std::move(*effects),
      std::move(after_finish), std::move(options));
}

/***************************************************************************
  函数名称：HasFan
  功    能：检查是否存在扇形。
  输入参数：state：战斗状态；actor：发起效果的实体编号；form：卡牌当前形态。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 StatusSystem::Stacks。
 ***************************************************************************/
bool HasFan(const BattleState& state, EntityId actor, const CardForm& form) {
  return form.shivTag &&
         StatusSystem::Stacks(state, actor, kFanStatus).value_or(0) > 0;
}

// 小刀的底层规格仍需单体绑定。刀扇生效时固定用首名存活敌人占位，不消耗随机数；
// 真正的全体范围由小刀攻击动作在执行时读取。
/***************************************************************************
  函数名称：FanBinding
  功    能：取得扇形绑定。
  输入参数：state：战斗状态。
  返 回 值：实体编号列表。
  说    明：处理过程中调用 enemy.canReceiveHostileTarget。
 ***************************************************************************/
std::vector<EntityId> FanBinding(const BattleState& state) {
  for (const auto& enemy : state.enemies)
    if (enemy.canReceiveHostileTarget()) return {enemy.entity};
  return {};
}

/***************************************************************************
  函数名称：AutoTargets
  功    能：取得自动目标集合。
  输入参数：state：战斗状态；actor：发起效果的实体编号；domain：允许选择的目标范围；
            random：用于候选抽取的随机源。
  返 回 值：实体编号列表。
  说    明：处理过程中调用 enemy.canReceiveHostileTarget、p.isAlive、card_detail::RandomIndex。
 ***************************************************************************/
std::vector<EntityId> AutoTargets(const BattleState& state, EntityId actor,
                                  TargetDomain domain,
                                  std::mt19937_64& random) {
  if (domain == TargetDomain::None) return {};
  if (domain == TargetDomain::Self) return {actor};
  std::vector<EntityId> candidates;
  if (domain == TargetDomain::LivingEnemies) {
    for (const auto& enemy : state.enemies) {
      if (enemy.canReceiveHostileTarget()) candidates.push_back(enemy.entity);
    }
  } else if (domain == TargetDomain::LivingPlayers ||
             domain == TargetDomain::OtherLivingPlayers) {
    for (const auto& p : state.players) {
      if (p.isAlive() &&
          (domain != TargetDomain::OtherLivingPlayers || p.entity != actor)) {
        candidates.push_back(p.entity);
      }
    }
  }
  if (candidates.empty()) return {};
  return {candidates[card_detail::RandomIndex(random, candidates.size())]};
}

}  // namespace

/***************************************************************************
  函数名称：PlayCardSystem::QueueTopCard
  功    能：队列堆顶牌。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份；
            force_exhaust：是否强制将牌移入消耗区；registry：供查找定义和规则的内容注册表。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：处理过程中调用 context.state、state.findPlayer、QueueAutomatic。
 ***************************************************************************/
StepResult PlayCardSystem::QueueTopCard(ActionContext& context, PlayerId owner,
                                        bool force_exhaust,
                                        const ContentRegistry& registry) {
  auto& state = context.state();
  auto* player = state.findPlayer(owner);
  if (!player || player->piles.draw.empty())
    return ActionFault{ActionFaultCode::StateInvariant};
  return QueueAutomatic(context, owner, player->piles.draw.back(),
                        CardZone::Draw, registry, std::nullopt, force_exhaust);
}

/***************************************************************************
  函数名称：PlayCardSystem::QueueAutomatic
  功    能：计算步骤结果中的队列自动。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份；card：卡牌实例编号；
            source：牌区；registry：供查找定义和规则的内容注册表；target：效果作用的目标；
            force_exhaust：是否强制将牌移入消耗区。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
 ***************************************************************************/
StepResult PlayCardSystem::QueueAutomatic(ActionContext& context,
                                          PlayerId owner, CardInstanceId card,
                                          CardZone source,
                                          const ContentRegistry& registry,
                                          std::optional<EntityId> target,
                                          bool force_exhaust) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  auto* player = state.findPlayer(owner);
  if (!player) return ActionFault{ActionFaultCode::StateInvariant};
  if (!player->isAlive()) return StepCompleted{};
  const auto& piles = player->piles;
  if (source == CardZone::Draw) {
    if (piles.draw.empty() || piles.draw.back() != card)
      return ActionFault{ActionFaultCode::StateInvariant};
  } else {
    // 触发与实际执行之间可能插入洗牌、检索和其他子牌，不能改找同名实例。
    const auto* pile = source == CardZone::Hand      ? &piles.hand
                       : source == CardZone::Discard ? &piles.discard
                       : source == CardZone::Exhaust ? &piles.exhaust
                                                     : nullptr;
    if (!pile) return ActionFault{ActionFaultCode::StateInvariant};
    if (std::find(pile->begin(), pile->end(), card) == pile->end())
      return StepCompleted{};
  }
  const auto it =
      std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                   [card](const auto& c) { return c.id == card; });
  if (it == state.cardInstances.end() || it->owner != owner) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }
  const auto* definition = registry.findCard(it->definition);
  if (!definition || definition->id != it->definition ||
      (it->upgraded && !definition->upgraded)) {
    return ActionFault{ActionFaultCode::InvalidEffect};
  }
  const auto& form = it->upgraded ? *definition->upgraded : definition->base;
  auto random = player->effectRandom;
  // 指定目标交由 Prepare 重验；死亡后不换敌。刀扇覆盖指定目标与自动选敌。
  std::vector<EntityId> targets;
  if (HasFan(state, player->entity, form))
    targets = FanBinding(state);
  else if (target)
    targets.push_back(*target);
  else
    targets =
        AutoTargets(state, player->entity, form.playTargets.domain, random);
  // 临时守卫阻止选取目标时，自动打出的单目标牌留在原牌区，抽牌与出牌均不记为失败。
  if (form.playTargets.domain == TargetDomain::LivingEnemies &&
      std::any_of(state.enemies.begin(), state.enemies.end(),
                  [&](const auto& enemy) {
                    return enemy.dragonTransitionGuard &&
                           (targets.empty() || enemy.entity == targets.front());
                  }))
    return StepCompleted{};
  auto prepared = Prepare(state, *player, *it, *definition, form, targets,
                          &registry, source, force_exhaust);
  if (auto* action = std::get_if<std::unique_ptr<GameAction>>(&prepared)) {
    context.scheduleFollowUp(std::move(*action));
    player->effectRandom = random;
  } else if (source == CardZone::Draw) {
    // 仅翻堆顶的请求会弃掉失败牌且不补抽；事件指定的实例仍留在原区。
    if (CardPileSystem::Move(state, owner, card, CardZone::Draw,
                             CardZone::Discard) != CardMoveResult::Moved)
      return ActionFault{ActionFaultCode::StateInvariant};
  }
  return StepCompleted{};
}

/***************************************************************************
  函数名称：PlayCardSystem::TryPlay
  功    能：计算出牌结果中的尝试出牌。
  输入参数：executor：绑定当前战斗的行为执行器；player_id：玩家编号；card：卡牌实例编号；
            definition：卡牌定义；targets：按选择顺序提供的目标集合；
            registry：供查找定义和规则的内容注册表；after_finish：结算完成后的处理，
            按值移交所有权。
  返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
  说    明：处理过程中调用 executor.lastFault、executor.canBegin、executor.state。
 ***************************************************************************/
PlayCardResult PlayCardSystem::TryPlay(
    ActionExecutor& executor, PlayerId player_id, CardInstanceId card,
    const CardDefinition& definition, const std::vector<EntityId>& targets,
    const ContentRegistry* registry, std::unique_ptr<GameAction> after_finish) {
  if (executor.lastFault()) return PlayCardResult::InternalFault;
  if (!executor.canBegin()) return PlayCardResult::Busy;
  auto& state = executor.state();
  if (BattleLifecycle::IsClosed(state)) return PlayCardResult::BattleClosed;
  if (state.phase != BattlePhase::PlayerAction)
    return PlayCardResult::WrongPhase;
  auto* player = state.findPlayer(player_id);
  if (!player) return PlayCardResult::UnknownPlayer;
  if (player->maxHp <= 0 || player->hp < 0 || player->hp > player->maxHp ||
      player->block < 0 || player->energy < 0) {
    executor.stopForFault(ActionFaultCode::StateInvariant);
    return PlayCardResult::InternalFault;
  }
  if (!player->isAlive()) return PlayCardResult::PlayerDead;
  if (player->ready) return PlayCardResult::AlreadyReady;

  const CardInstance* instance = nullptr;
  for (const auto& candidate : state.cardInstances) {
    if (candidate.id != card) continue;
    if (instance) {
      executor.stopForFault(ActionFaultCode::StateInvariant);
      return PlayCardResult::InternalFault;
    }
    instance = &candidate;
  }
  if (!instance) return PlayCardResult::UnknownCard;
  if (instance->owner != player_id) return PlayCardResult::WrongOwner;
  const auto& hand = player->piles.hand;
  if (std::find(hand.begin(), hand.end(), card) == hand.end())
    return PlayCardResult::CardNotInHand;
  if (instance->definition != definition.id ||
      (instance->upgraded && !definition.upgraded)) {
    return PlayCardResult::InvalidContent;
  }
  const auto& form =
      instance->upgraded ? *definition.upgraded : definition.base;
  std::vector<EntityId> bound;
  std::optional<std::mt19937_64> random;
  const auto& rule = form.playTargets;
  if (HasFan(state, player->entity, form)) {
    if (!targets.empty()) return PlayCardResult::InvalidTarget;
    bound = FanBinding(state);
  } else if (rule.domain == TargetDomain::LivingEnemies && rule.minCount == 1 &&
             rule.maxCount == 1 &&
             StatusSystem::EffectiveStacks(state, player->entity,
                                           kRandomAimStatus)
                     .value_or(0) > 0) {
    // 兼容仍显式选敌的命令，但不允许客户端借此指定目标或绕过目标校验。
    if (!targets.empty() && CheckTargets(state, player->entity, rule,
                                         targets) != PlayCardResult::Resolved) {
      return PlayCardResult::InvalidTarget;
    }
    random = player->effectRandom;
    bound = AutoTargets(state, player->entity, rule.domain, *random);
  } else {
    bound = targets;
  }
  auto prepared =
      Prepare(state, *player, *instance, definition, form, bound, registry,
              std::nullopt, false, std::move(after_finish));
  if (const auto* rejected = std::get_if<PlayCardResult>(&prepared))
    return *rejected;
  if (random) player->effectRandom = *random;
  executor.begin(std::move(std::get<std::unique_ptr<GameAction>>(prepared)));
  executor.play_ = player_id;
  return Finish(executor);
}

/***************************************************************************
  函数名称：PlayCardSystem::Finish
  功    能：推进当前出牌链并整理结算结果。
  输入参数：executor：绑定当前战斗的行为执行器。
  返 回 值：本次出牌的完成、等待选择或故障状态。
  说    明：执行器等待时保留出牌进度，完成后清除当前出牌标记。
 ***************************************************************************/
PlayCardResult PlayCardSystem::Finish(ActionExecutor& executor) {
  const auto execution = executor.runUntilBlocked();
  if (execution == ExecutorState::Stopped) return PlayCardResult::InternalFault;
  if (execution == ExecutorState::WaitingForChoice)
    return PlayCardResult::WaitingForChoice;
  if (!executor.play_) return PlayCardResult::InternalFault;
  const auto player_id = *executor.play_;
  executor.play_.reset();
  const auto& state = executor.state();
  // 取消时执行器已经从内到外清理每张仍在 Resolving 的牌，不再启动第二条根链。
  if (state.phase == BattlePhase::Defeat) return PlayCardResult::Defeat;
  if (state.phase == BattlePhase::VictorySettlement)
    return PlayCardResult::VictoryLocked;
  const auto* actor = state.findPlayer(player_id);
  return actor && actor->isAlive() ? PlayCardResult::Resolved
                                   : PlayCardResult::ActorDied;
}

/***************************************************************************
  函数名称：PlayCardSystem::Resume
  功    能：根据玩家的选择回应恢复行为链。
  输入参数：executor：绑定当前战斗的行为执行器；battle：战斗场次；request：选择请求编号；
            owner：玩家身份；values：按选择顺序提交的选项。
  返 回 值：回应校验及原操作的推进结果。
  说    明：校验失败时不推进，成功后按出牌或用药路径继续。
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
