/***************************************************************************
  文件名称：PotionSystem.cpp
  功    能：实现校验药水使用，处理生成、复活及结算收尾。
  调用关系：TurnManager使用可信药水定义调用；本文件构造根行为并交给执行器。
  说    明：药水不移动卡牌、不支付能量；效果仍由现有行为系统真实结算。
 ***************************************************************************/
#include "Battle/Systems/PotionSystem.h"

#include <algorithm>
#include <memory>
#include <limits>
#include <utility>
#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Battle/Systems/PotionEffectsRuntime.h"
#include "Core/Contracts/StatusIds.h"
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
  /***************************************************************************
    函数名称：PotionRootAction
    功    能：初始化 PotionRootAction 对象，接收效果。
    输入参数：effects：按声明顺序排列的效果，按值移交所有权。
    返 回 值：无。
    说    明：由 PotionRootAction 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit PotionRootAction(std::vector<std::unique_ptr<GameAction>> effects)
      : effects_(std::move(effects)) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进药水根的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.scheduleFollowUp。
   ***************************************************************************/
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
    if (rule.minCount || rule.maxCount) return PlayCardResult::InvalidContent;
    return targets.empty() ? PlayCardResult::Resolved
                           : PlayCardResult::InvalidTarget;
  }
  if (rule.minCount != 1 || rule.maxCount != 1)
    return PlayCardResult::InvalidContent;
  if (targets.size() != 1) return PlayCardResult::InvalidTarget;
  switch (rule.domain) {
    case TargetDomain::Self:
      return targets.front() == actor ? PlayCardResult::Resolved
                                      : PlayCardResult::InvalidTarget;
    case TargetDomain::LivingPlayers:
    case TargetDomain::OtherLivingPlayers: {
      const bool valid = std::any_of(
          state.players.begin(), state.players.end(), [&](const auto& player) {
            return player.entity == targets.front() && player.isAlive() &&
                   (rule.domain != TargetDomain::OtherLivingPlayers ||
                    player.entity != actor);
          });
      return valid ? PlayCardResult::Resolved : PlayCardResult::InvalidTarget;
    }
    case TargetDomain::LivingEnemies: {
      const auto* enemy = state.findEnemy(targets.front());
      return enemy && enemy->canReceiveHostileTarget()
                 ? PlayCardResult::Resolved
                 : PlayCardResult::InvalidTarget;
    }
    default:
      return PlayCardResult::InvalidContent;
  }
}

/***************************************************************************
  类型名称：PotionRandom
  功    能：组织药水随机的均匀索引。
  说    明：继承 DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
class PotionRandom final : public DecisionRandom {
 public:
  /***************************************************************************
    函数名称：PotionRandom
    功    能：初始化 PotionRandom 对象，接收引擎。
    输入参数：engine：生成随机数的引擎。
    返 回 值：无。
    说    明：由 PotionRandom 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit PotionRandom(std::mt19937_64& engine) : engine_(engine) {}
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：覆写基类的 uniformIndex 接口。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    return count ? std::uniform_int_distribution<std::uint32_t>{0, count - 1}(
                       engine_)
                 : 0;
  }

 private:
  std::mt19937_64& engine_;
};

// 神圣树皮只放大数值，不复制目标、一次性钩子或复制整个行为链。
/***************************************************************************
  函数名称：Amplify
  功    能：放大。
  输入参数：potion：药水。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 twice。
 ***************************************************************************/
bool Amplify(PotionDefinition& potion) {
  const auto twice = [](auto& n) {
    /***************************************************************************
      类型名称：Number
      功    能：为编号定义类型别名。
      说    明：对应 std::decay_t<decltype(n)>，用于战斗规则中的编号。
     ***************************************************************************/
    using Number = std::decay_t<decltype(n)>;
    if (n > std::numeric_limits<Number>::max() / 2 ||
        n < std::numeric_limits<Number>::min() / 2)
      return false;
    n *= 2;
    return true;
  };
  for (auto& effect : potion.effects) {
    if (auto* custom = std::get_if<CustomEffectSpec>(&effect)) {
      for (auto& n : custom->arguments)
        if (!twice(n)) return false;
      continue;
    }
    const auto& binding = std::get<PrimitiveEffectSpec>(effect).targets;
    const auto ok = std::visit(
        [&](auto& rule) -> bool {
          /***************************************************************************
            类型名称：T
            功    能：为T定义类型别名。
            说    明：对应 std::decay_t<decltype(rule)>，用于战斗规则中的T。
           ***************************************************************************/
          using T = std::decay_t<decltype(rule)>;
          if constexpr (std::is_same_v<T, DirectDamageSpec> ||
                        std::is_same_v<T, GainBlockSpec> ||
                        std::is_same_v<T, GainEnergySpec> ||
                        std::is_same_v<T, HealSpec>)
            return twice(rule.amount);
          else if constexpr (std::is_same_v<T, DrawCardsSpec> ||
                             std::is_same_v<T, GenerateCardsSpec> ||
                             std::is_same_v<T, AutoPlaySpec>)
            return twice(rule.count);
          else if constexpr (std::is_same_v<T, ApplyStatusSpec>) {
            if (binding == TargetBinding::Actor &&
                rule.status == kVulnerableStatus)
              return true;  // 一瓶酒的代价。
            return twice(rule.stacks);
          }
          return true;
        },
        std::get<PrimitiveEffectSpec>(effect).effect);
    if (!ok) return false;
  }
  return twice(potion.runtimeAmount);
}

}  // namespace

/***************************************************************************
  函数名称：PotionSystem::TryUse
  功    能：在所有前置条件通过后执行一瓶药水的效果链。
  输入参数：executor：绑定当前战斗的行为执行器；player_id：玩家编号；definition：内容库中的定义；
            targets：按选择顺序提供的目标集合；registry：供查找定义和规则的内容注册表；
            slot：目标槽位的索引。
  返 回 值：具体结果；可能等待选牌或进入终局锁定。
  说    明：用药窗口与出牌一致：己方行动阶段、存活且尚未Ready。
 ***************************************************************************/
PlayCardResult PotionSystem::TryUse(ActionExecutor& executor,
                                    PlayerId player_id,
                                    const PotionDefinition& definition,
                                    const std::vector<EntityId>& targets,
                                    const ContentRegistry* registry,
                                    std::optional<std::uint32_t> slot) {
  if (executor.lastFault()) return PlayCardResult::InternalFault;
  if (!executor.canBegin()) return PlayCardResult::Busy;
  auto& state = executor.state();
  if (BattleLifecycle::IsClosed(state)) return PlayCardResult::BattleClosed;
  if (state.phase != BattlePhase::PlayerAction)
    return PlayCardResult::WrongPhase;
  auto* player = state.findPlayer(player_id);
  if (!player) return PlayCardResult::UnknownPlayer;
  if (!player->isAlive()) return PlayCardResult::PlayerDead;
  if (player->ready) return PlayCardResult::AlreadyReady;

  if (!definition.active) return PlayCardResult::ConditionNotMet;
  if (player->potionCapacity) {
    if (!slot) {
      const auto found = std::find(player->potions.begin(),
                                   player->potions.end(), definition.id);
      if (found == player->potions.end())
        return PlayCardResult::ConditionNotMet;
      slot = static_cast<std::uint32_t>(found - player->potions.begin());
    }
    if (*slot >= player->potions.size() ||
        player->potions[*slot] != definition.id)
      return PlayCardResult::ConditionNotMet;
  } else if (slot)
    return PlayCardResult::ConditionNotMet;

  EntityId recipient = player->entity;
  PlayerId beneficiary = player_id;
  if (definition.canAid) {
    if (!targets.empty()) {
      const auto check = CheckTargets(
          state, player->entity, {TargetDomain::LivingPlayers, 1, 1}, targets);
      if (check != PlayCardResult::Resolved) return check;
      for (const auto& seat : state.players)
        if (seat.entity == targets.front()) {
          recipient = seat.entity;
          beneficiary = seat.player;
          break;
        }
    }
  } else {
    const auto check =
        CheckTargets(state, player->entity, definition.targets, targets);
    if (check != PlayCardResult::Resolved) return check;
  }

  auto effective = definition;
  if (player->sacredBark && !Amplify(effective))
    return PlayCardResult::InvalidContent;
  const auto& resolvedTargets =
      definition.canAid ? std::vector<EntityId>{} : targets;
  if (definition.canAid)
    effective.canAid = false;  // 受益者已被校验并绑定为效果主体。
  // 资源变化以受益者为执行者，绑定 Actor 的状态则归于实际使用药水的玩家。
  auto resolution = RuntimeEffectSystem::Resolve(
      effective.effects, recipient, resolvedTargets, registry, std::nullopt,
      true, false, false, player->entity);
  auto* effects =
      std::get_if<std::vector<std::unique_ptr<GameAction>>>(&resolution);
  if (!effects) return PlayCardResult::InvalidContent;
  std::unique_ptr<GameAction> extra;
  const auto prepared = PotionEffectsRuntime::Prepare(
      state, beneficiary, effective, resolvedTargets, registry, extra);
  if (prepared != PlayCardResult::Resolved) return prepared;
  if (extra) effects->push_back(std::move(extra));

  // 先预检可兑现的补满结果，再原子消费旧瓶；失败会保留原库存与随机流。
  if (definition.runtimeEffect == PotionRuntimeEffect::FillSlots) {
    if (!slot || !player->canGainPotion || !registry)
      return PlayCardResult::ConditionNotMet;
    auto next = player->potions;
    auto engine = player->potionRandom;
    PotionRandom random(engine);
    next.erase(next.begin() + *slot);
    while (next.size() < player->potionCapacity) {
      const auto id = registry->rollPotion(player->potionCharacter, random);
      if (!id) return PlayCardResult::InvalidContent;
      next.push_back(*id);
    }
    player->potions = std::move(next);
    player->potionRandom = engine;
  } else if (slot)
    player->potions.erase(player->potions.begin() + *slot);
  executor.begin(std::make_unique<PotionRootAction>(std::move(*effects)));
  executor.potion_ = ActionExecutor::PotionContinuation{player_id};
  return Finish(executor);
}

/***************************************************************************
  函数名称：PotionSystem::Generate
  功    能：生成。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；wine：是否葡萄酒。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 player.isAlive、state.content->potionWine、state.content->rollPotion。
 ***************************************************************************/
bool PotionSystem::Generate(BattleState& state, PlayerState& player,
                            bool wine) {
  if (!player.isAlive() || !player.canGainPotion ||
      player.potions.size() >= player.potionCapacity)
    return true;
  if (!state.content) return false;
  PotionRandom random(player.potionRandom);
  const auto id =
      wine ? state.content->potionWine(player.potionCharacter)
           : state.content->rollPotion(player.potionCharacter, random);
  if (!id || !state.content->canHoldPotion(player.potionCharacter, *id))
    return false;
  player.potions.push_back(*id);
  return true;
}

/***************************************************************************
  函数名称：PotionSystem::TryRevive
  功    能：尝试复活。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 state.content->findPotion、state.events.Record。
 ***************************************************************************/
bool PotionSystem::TryRevive(BattleState& state, PlayerState& player) {
  if (player.hp != 0 || player.maxHp <= 0) return false;
  int percent = 0;
  if (state.content) {
    for (auto it = player.potions.begin(); it != player.potions.end(); ++it) {
      const auto* definition = state.content->findPotion(*it);
      if (!definition || definition->revivalPercent <= 0) continue;
      percent = definition->revivalPercent * (player.sacredBark ? 2 : 1);
      player.potions.erase(it);
      break;
    }
  }
  if (!percent && player.lizardTail && !player.lizardTailSpent) {
    player.lizardTailSpent = true;
    percent = 50;
  }
  if (!percent) return false;
  player.hp = static_cast<int>(std::max<std::int64_t>(
      1, static_cast<std::int64_t>(player.maxHp) * percent / 100));
  state.events.Record(
      PlayerRevivedEvent{player.player, player.hp, player.maxHp});
  return true;
}

/***************************************************************************
  函数名称：PotionSystem::Finish
  功    能：推进药水行为链并在完成后清除续接记录。
  输入参数：executor：原执行器。
  返 回 值：等待选择、普通完成、失败或终局锁定。
  说    明：等待时保留potion_，由选择回应继续原链。
 ***************************************************************************/
PlayCardResult PotionSystem::Finish(ActionExecutor& executor) {
  const auto execution = executor.runUntilBlocked();
  if (execution == ExecutorState::Stopped) return PlayCardResult::InternalFault;
  if (execution == ExecutorState::WaitingForChoice)
    return PlayCardResult::WaitingForChoice;
  if (!executor.potion_) return PlayCardResult::InternalFault;
  executor.potion_.reset();
  auto& state = executor.state();
  if (state.phase == BattlePhase::Defeat) return PlayCardResult::Defeat;
  if (state.phase == BattlePhase::VictorySettlement)
    return PlayCardResult::VictoryLocked;
  return PlayCardResult::Resolved;
}

}  // namespace cts::battle
