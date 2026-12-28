/***************************************************************************
  文件名称：AdvancedAttack.cpp
  功    能：实现预检并构造多段攻击、清除格挡及主动结毒行为。
  调用关系：HeroAttackRuntime、RuntimeEffectSystem、AdvancedAttackTests 引用本文件的实现，
            主要使用 ActionContext、StatusActions、BattleLifecycle 中的声明。
  说    明：不展开次数列表，不开新根链；每次只登记当前命中及其续步。
 ***************************************************************************/
#include "Battle/Systems/AdvancedAttack.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/EnemyDefeat.h"
#include "Battle/Systems/HeroAttackRuntime.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

// 只在该规格首次执行时取值；选牌已恢复，前置动作已生效。
/***************************************************************************
  函数名称：RepeatCount
  功    能：取得重复数量。
  输入参数：state：战斗状态；player：玩家状态；attack：当前攻击。
  返 回 值：64 位无符号整数，未取得结果时为空。
  说    明：处理过程中调用 StatusSystem::Stacks。
 ***************************************************************************/
std::optional<std::uint64_t> RepeatCount(const BattleState& state,
                                         const PlayerState& player,
                                         const RepeatedAttackSpec& attack) {
  std::uint64_t base = 0;
  switch (attack.source) {
    case RepeatSource::Fixed:
      break;
    case RepeatSource::X:
      if (player.xValue < 0) return std::nullopt;
      base = static_cast<std::uint64_t>(player.xValue);
      break;
    case RepeatSource::Focus: {
      const auto focus =
          StatusSystem::Stacks(state, player.entity, kFocusStatus);
      if (!focus) return std::nullopt;
      base = static_cast<std::uint64_t>(*focus);
      break;
    }
    case RepeatSource::AttacksBefore:
      base = player.roundHistory.attacksPlayed;
      if (base != 0) --base;  // 出牌历史已包含当前攻击牌。
      break;
    case RepeatSource::TimesHurt:
      base = player.battleHistory.hpLossCount;
      break;
    case RepeatSource::Selected:
      if (player.lastSelection) base = player.lastSelection->cards.size();
      break;
    case RepeatSource::Growing:
    case RepeatSource::Shiv:
    case RepeatSource::EchoKills:
      return 1;  // 暴走的 extra 是下次增伤；回响的后续次数取决于实际击杀。
    case RepeatSource::ConsumeAttack:
      return std::nullopt;  // 工厂将此规则交给单独的攻击行为。
  }
  // 极端历史计数不能回绕成零。真正的执行上限仍由原 ActionExecutor 决定。
  const auto extra = static_cast<std::uint64_t>(attack.extra);
  constexpr auto max_count = std::numeric_limits<std::uint64_t>::max();
  return base > max_count - extra ? max_count : base + extra;
}

// 只修改本次动作持有的攻击副本。先锁定本次基础伤害，再更新下次执行要读的状态。
/***************************************************************************
  函数名称：ScaleHit
  功    能：缩放比例命中。
  输入参数：state：战斗状态，通过引用传入；owner：玩家状态，通过引用传入；attack：当前攻击。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ResolvingAttackInstance。
 ***************************************************************************/
bool ScaleHit(BattleState& state, PlayerState& owner,
              RepeatedAttackSpec& attack) {
  constexpr auto limit = std::numeric_limits<int>::max();
  if (attack.source == RepeatSource::Growing) {
    if (!owner.resolvingCard || owner.piles.resolving.empty() ||
        owner.piles.resolving.back() != *owner.resolvingCard)
      return false;
    for (auto& card : state.cardInstances) {
      if (card.id != *owner.resolvingCard) continue;
      if (card.owner != owner.player || card.attackGrowth < 0 ||
          card.attackGrowth > limit - attack.damage ||
          card.attackGrowth > limit - attack.extra)
        return false;
      attack.damage += card.attackGrowth;
      card.attackGrowth += attack.extra;
      return true;
    }
    return false;
  }
  if (attack.source == RepeatSource::Shiv) {
    const auto* instance = ResolvingAttackInstance(state, owner);
    if (instance && instance->inky)
      attack.afterHit = ApplyStatusSpec{kWeakStatus, 1};
    const bool first = owner.shivPlayedRound != state.stamp.round;
    const auto damage = static_cast<std::int64_t>(attack.damage) +
                        owner.shivBonus + (first ? owner.firstShivBonus : 0);
    if (damage < 0 || damage > limit) return false;
    attack.damage = static_cast<int>(damage);
    // 未安装能力也要记下首次打出，不能在同轮补装幻影之刃后重复领取。
    owner.shivPlayedRound = state.stamp.round;
  }
  return true;
}

// 兄弟动作按依赖顺序完成：伤害及派生动作 -> 同目标附加状态 -> 下个目标。
/***************************************************************************
  函数名称：ScheduleHit
  功    能：安排命中。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；target：实体编号；
            attack：当前攻击；card_attack：是否按卡牌攻击处理。
  返 回 值：无。
  说    明：处理过程中调用 context.scheduleFollowUp。
 ***************************************************************************/
void ScheduleHit(ActionContext& context, EntityId actor, EntityId target,
                 const RepeatedAttackSpec* attack, bool card_attack) {
  if (!attack) {
    context.scheduleFollowUp(std::make_unique<PoisonTickAction>(
        target, PoisonTickAction::Trigger::Extra));
    return;
  }
  context.scheduleFollowUp(std::make_unique<StatusDamageAction>(
      actor, target, attack->damage, DamageKind::Attack, card_attack));
  if (attack->afterHit) {
    // ApplyStatusAction 在实际执行时跳过已死亡目标，不再选择目标。
    const auto& status = *attack->afterHit;
    context.scheduleFollowUp(std::make_unique<ApplyStatusAction>(
        actor, target, status.status, status.stacks));
  }
}

/***************************************************************************
  类型名称：AdvancedAttackAction
  功    能：封装高级攻击所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者、命令目标、规格。
 ***************************************************************************/
class AdvancedAttackAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：AdvancedAttackAction
    功    能：初始化 AdvancedAttackAction 对象，接收施放者、命令目标、规格。
    输入参数：actor：发起效果的实体编号；command_target：命令目标；spec：待解释的效果规格；
              card_attack：是否按卡牌攻击处理。
    返 回 值：无。
    说    明：由 AdvancedAttackAction 提供，使用当前实例的状态。
   ***************************************************************************/
  AdvancedAttackAction(EntityId actor, EntityId command_target,
                       const PrimitiveEffectSpec& spec, bool card_attack)
      : actor_(actor),
        command_target_(command_target),
        spec_(spec),
        card_attack_(card_attack) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进高级攻击的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、owner->isAlive。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    PlayerState* owner = nullptr;
    for (auto& player : state.players) {
      if (player.entity != actor_) continue;
      if (owner) return ActionFault{ActionFaultCode::StateInvariant};
      owner = &player;
    }
    if (!owner) return ActionFault{ActionFaultCode::StateInvariant};
    if (!owner->isAlive()) return StepCompleted{};

    auto* attack = std::get_if<RepeatedAttackSpec>(&spec_.effect);
    if (!remaining_ && attack && attack->source == RepeatSource::Shiv) {
      // 刀扇仅改变这次小刀的目标域，原命令目标只是占位；整轮共用一次首刀增伤。
      const auto fan = StatusSystem::Stacks(state, actor_, kFanStatus);
      if (!fan) return ActionFault{ActionFaultCode::StateInvariant};
      if (*fan > 0) spec_.targets = TargetBinding::AllLivingEnemies;
    }
    if (spec_.targets == TargetBinding::CommandTargets) {
      auto* enemy = state.findEnemy(command_target_);
      if (!enemy) return ActionFault{ActionFaultCode::InvalidEffect};
      // 重放时原目标可能已经死亡；暴走仍完成本次成长，但不改选目标。
      if (enemy->dragonTransitionGuard ||
          (!enemy->isAlive() &&
           (!attack || attack->source != RepeatSource::Growing)))
        return StepCompleted{};
      if (std::holds_alternative<ClearBlockSpec>(spec_.effect)) {
        if (enemy->block < 0)
          return ActionFault{ActionFaultCode::StateInvariant};
        enemy->block = 0;
        return StepCompleted{};
      }
    }

    if (!remaining_) {
      remaining_ = attack ? RepeatCount(state, *owner, *attack) : 1;
      if (!remaining_ || (attack && !ScaleHit(state, *owner, *attack)))
        return ActionFault{ActionFaultCode::StateInvariant};
    }
    if (echo_hit_) {
      // 本次命中是调度前游标后的第一条伤害，忽略此前各段和随后派生的伤害。
      // 真击杀或亲手打入食尸鬼假死各加一整轮；巨龙转阶段不计。
      if (*echo_hit_ < owner->playDamage.size()) {
        const auto& hit = owner->playDamage[*echo_hit_];
        if (hit.target == echo_target_ && hit.kind == DamageKind::Attack &&
            (hit.killed || hit.causedGhoulFeign)) {
          if (inside_sweep_)
            ++sweep_->kills;
          else if (*remaining_ != std::numeric_limits<std::uint64_t>::max())
            ++*remaining_;
        }
      }
      echo_hit_.reset();
    }
    if (!inside_sweep_ && sweep_) {
      if (!sweep_->hit) return StepCompleted{};
      *remaining_ +=
          std::min(sweep_->kills,
                   std::numeric_limits<std::uint64_t>::max() - *remaining_);
      sweep_.reset();
    }
    if (*remaining_ == 0) return StepCompleted{};

    // 链接者的复仇按一次站位扫击结算；扫击中的重查、每段触发和回响记录保持不变。
    if (!inside_sweep_ && next_enemy_ == 0 &&
        spec_.targets == TargetBinding::AllLivingEnemies &&
        EnemyDefeat::NeedsBatch(state)) {
      sweep_ = std::make_shared<SweepResult>();
      --*remaining_;
      auto sweep = std::make_unique<AdvancedAttackAction>(*this);
      sweep->inside_sweep_ = true;
      sweep->remaining_ = 1;
      std::vector<std::unique_ptr<GameAction>> actions;
      actions.push_back(std::move(sweep));
      EnemyDefeat::ScheduleBatch(context, std::move(actions));
      context.scheduleFollowUp(std::make_unique<AdvancedAttackAction>(*this));
      return StepCompleted{};
    }

    // 群攻按站位逐个重查；随机段仅收集本段合格敌人，不按攻击次数分配。
    const auto start = next_enemy_;
    next_enemy_ = 0;
    std::optional<EntityId> target;
    std::vector<EntityId> candidates;
    for (std::size_t i = start; i < state.enemies.size(); ++i) {
      const auto& enemy = state.enemies[i];
      if (!enemy.canReceiveHostileTarget() ||
          (spec_.targets == TargetBinding::CommandTargets &&
           enemy.entity != command_target_))
        continue;
      if (attack && attack->requiredStatus) {
        const auto stacks = StatusSystem::EffectiveStacks(
            state, enemy.entity, *attack->requiredStatus);
        if (!stacks) return ActionFault{ActionFaultCode::StateInvariant};
        if (*stacks == 0) continue;
      }
      if (spec_.targets == TargetBinding::RandomLivingEnemy) {
        candidates.push_back(enemy.entity);
        continue;
      }
      target = enemy.entity;
      if (spec_.targets == TargetBinding::AllLivingEnemies &&
          i + 1 < state.enemies.size())
        next_enemy_ = i + 1;
      break;
    }
    if (!candidates.empty()) {
      target = candidates[card_detail::RandomIndex(owner->effectRandom,
                                                   candidates.size())];
    }
    if (target) {
      if (inside_sweep_) sweep_->hit = true;
      if (attack && attack->source == RepeatSource::EchoKills) {
        echo_hit_ = owner->playDamage.size();
        echo_target_ = *target;
      }
      ScheduleHit(context, actor_, *target, attack, card_attack_);
    } else if (start == 0) {
      return StepCompleted{};  // 整段没有合格目标，后续空段也无需调度。
    }

    // 群攻只有整轮扫完才扣一次；尾部全是死亡或不合格目标也算扫完。
    if (next_enemy_ == 0) --*remaining_;
    if (*remaining_ != 0 || echo_hit_) {
      context.scheduleFollowUp(std::make_unique<AdvancedAttackAction>(*this));
    }
    return StepCompleted{};
  }

 private:
  /***************************************************************************
    类型名称：SweepResult
    功    能：汇总清扫的处理结果。
    说    明：包含 hit、kills 字段。
   ***************************************************************************/
  struct SweepResult {
    bool hit = false;
    std::uint64_t kills = 0;
  };

  EntityId actor_;
  EntityId command_target_;
  PrimitiveEffectSpec spec_;
  bool card_attack_;
  std::optional<std::uint64_t> remaining_;
  std::optional<std::size_t> echo_hit_;
  EntityId echo_target_{};
  std::size_t next_enemy_ = 0;
  std::shared_ptr<SweepResult> sweep_;
  bool inside_sweep_ = false;
};

}  // namespace

/***************************************************************************
  函数名称：ValidAdvancedAttack
  功    能：检查高级攻击是否合法。
  输入参数：spec：待解释的效果规格。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 StatusSystem::IsSupported、StatusSystem::CanApply。
 ***************************************************************************/
bool ValidAdvancedAttack(const PrimitiveEffectSpec& spec) {
  const bool single = spec.targets == TargetBinding::CommandTargets;
  const bool all = spec.targets == TargetBinding::AllLivingEnemies;
  if (std::holds_alternative<ClearBlockSpec>(spec.effect)) return single;
  if (std::holds_alternative<TriggerPoisonSpec>(spec.effect))
    return single || all;
  const auto* attack = std::get_if<RepeatedAttackSpec>(&spec.effect);
  if (!attack ||
      (!single && !all && spec.targets != TargetBinding::RandomLivingEnemy) ||
      attack->damage < 0 || attack->extra < 0)
    return false;
  switch (attack->source) {
    case RepeatSource::Fixed:
    case RepeatSource::X:
    case RepeatSource::Focus:
    case RepeatSource::AttacksBefore:
    case RepeatSource::TimesHurt:
    case RepeatSource::Selected:
      break;
    case RepeatSource::Growing:
      if (!single || !attack->extra) return false;
      break;
    case RepeatSource::Shiv:
      if (!single || attack->extra) return false;
      break;
    case RepeatSource::ConsumeAttack:
      return single && attack->extra == 2 && !attack->afterHit &&
             !attack->requiredStatus;
    case RepeatSource::EchoKills:
      if (!all || attack->extra) return false;
      break;
    default:
      return false;
  }
  return (!attack->requiredStatus ||
          StatusSystem::IsSupported(*attack->requiredStatus)) &&
         (!attack->afterHit ||
          StatusSystem::CanApply(attack->afterHit->status,
                                 attack->afterHit->stacks));
}

/***************************************************************************
  函数名称：MakeAdvancedAttack
  功    能：构造高级攻击。
  输入参数：actor：发起效果的实体编号；targets：按选择顺序提供的目标集合；spec：待解释的效果规格；
            card_attack：是否按卡牌攻击处理。
  返 回 值：由调用方独占的战斗行为对象，无法构造时返回 nullptr。
  说    明：处理过程中调用 ValidAdvancedAttack、MakeConsumeAttack。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeAdvancedAttack(
    EntityId actor, const std::vector<EntityId>& targets,
    const PrimitiveEffectSpec& spec, bool card_attack) {
  if (!ValidAdvancedAttack(spec)) return nullptr;
  EntityId target{};
  if (spec.targets == TargetBinding::CommandTargets) {
    if (targets.size() != 1 || targets.front() == actor) return nullptr;
    target = targets.front();
  }
  const auto* attack = std::get_if<RepeatedAttackSpec>(&spec.effect);
  if (attack && attack->source == RepeatSource::ConsumeAttack)
    return MakeConsumeAttack(actor, target, attack->damage);
  return std::make_unique<AdvancedAttackAction>(actor, target, spec,
                                                card_attack);
}

}  // namespace cts::battle
