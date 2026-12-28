/***************************************************************************
  文件名称：EnemyPlanning.cpp
  功    能：实现生成敌方计划及公开意图，执行已确认的招式。
  调用关系：轮初和出牌后刷新；敌人毒伤结算后执行。
  说    明：对应 EnemyPlanning.h 的接口，文件内辅助逻辑服务于生成敌方计划及公开意图，执行已确认的招式。
 ***************************************************************************/
#include "Battle/Systems/EnemyPlanning.h"

#include "Content/Dragon.h"

#include <algorithm>
#include <limits>
#include <random>
#include <stdexcept>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Actions/ResourceActions.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/BossMechanics.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Battle/Systems/StatusSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {
/***************************************************************************
  类型名称：RandomAdapter
  功    能：将本场独立RNG包装成B可用的有限随机接口。
  说    明：拒绝count=0；拒绝采样避免取模偏差，单候选不消耗随机数。
 ***************************************************************************/
class RandomAdapter final : public DecisionRandom {
 public:
  /***************************************************************************
    函数名称：RandomAdapter
    功    能：初始化 RandomAdapter 对象，接收引擎。
    输入参数：engine：生成随机数的引擎。
    返 回 值：无。
    说    明：由 RandomAdapter 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit RandomAdapter(std::mt19937_64& engine) : engine_(engine) {}
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：无候选属于策略错误。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    if (count == 0) throw std::invalid_argument("empty random domain");
    if (count == 1) return 0;
    const std::uint64_t bound = count;
    const auto threshold = (std::uint64_t{0} - bound) % bound;
    std::uint64_t value;
    do {
      value = engine_();
    } while (value < threshold);
    return static_cast<std::uint32_t>(value % bound);
  }

 private:
  std::mt19937_64& engine_;
};

/***************************************************************************
  函数名称：ToView
  功    能：将战斗实体转为不含可写引用的值视图。
  输入参数：entity：玩家或敌人。
  返 回 值：参战实体的公开属性。
  说    明：状态按实际登记顺序复制；死亡实体也提供HP=0供策略判断。
 ***************************************************************************/
template <typename T>
CombatantView ToView(const T& entity) {
  CombatantView view{};
  view.id = entity.entity;
  view.hp = entity.hp;
  view.maxHp = entity.maxHp;
  view.block = entity.block;
  if (entity.isAlive()) {
    for (const auto& status : entity.statuses) {
      view.statuses.push_back(
          {status.type, status.stacks, status.remainingTurns});
    }
  }
  return view;
}

/***************************************************************************
  函数名称：MakeView
  功    能：形成一次策略调用的完整只读决策上下文。
  输入参数：state：战斗状态；enemy：敌人状态；reason：触发处理的原因。
  返 回 值：敌人决策视图。
  说    明：不暴露抽牌顺序和RNG状态。
 ***************************************************************************/
EnemyDecisionView MakeView(const BattleState& state, const EnemyState& enemy,
                           DecisionReason reason) {
  EnemyDecisionView view{};
  view.round = state.stamp.round;
  view.actor = enemy.entity;
  view.reason = reason;
  view.previous = enemy.intent;
  view.phase = enemy.phase;
  view.phaseOpeningPending = enemy.phaseOpeningPending;
  view.lastExecutedMove = enemy.lastExecutedMove;
  view.lastPlayedClass = enemy.lastPlayedClass;
  if (enemy.monster != MonsterMechanic::None)
    view.monsterFacts = EnemyReactions::Facts(state, enemy);
  view.napping =
      StatusSystem::Stacks(state, enemy.entity, kSleepingStatus).value_or(0) >
      0;
  view.completedNaps = enemy.completedNaps;
  view.rage =
      StatusSystem::Stacks(state, enemy.entity, kRageStatus).value_or(0);
  view.crowns =
      StatusSystem::Stacks(state, enemy.entity, kCrownStatus).value_or(0);
  for (const auto& p : state.players) view.players.push_back(ToView(p));
  for (const auto& e : state.enemies) {
    view.enemies.push_back(ToView(e));
    if (e.bossParent != enemy.entity || !e.isAlive()) continue;
    if (e.mechanic == BossMechanic::Hematite) view.hematiteAlive = true;
    if (e.mechanic == BossMechanic::Obsidian) view.obsidianAlive = true;
  }
  return view;
}

/***************************************************************************
  函数名称：FindConfig
  功    能：查找唯一敌人配置。
  输入参数：config：本次操作的配置；enemy：实体编号。
  返 回 值：唯一匹配地址或nullptr。
  说    明：不缓存跨步骤指针。
 ***************************************************************************/
const EnemyTurnConfig* FindConfig(const TurnConfig& config, EntityId enemy) {
  const EnemyTurnConfig* result = nullptr;
  for (const auto& item : config.enemies) {
    if (item.enemy == enemy) {
      if (result) return nullptr;
      result = &item;
    }
  }
  return result;
}

/***************************************************************************
  函数名称：ValidOperation
  功    能：在任何效果执行前验证整份敌人计划。
  输入参数：state：战斗状态；enemy：敌人状态；binding：绑定；op：操作。
  返 回 值：支持且参数合法时true。
  说    明：处理过程中调用 ValidGeneration、state.content->findCard。
 ***************************************************************************/
bool ValidOperation(const BattleState& state, const EnemyState& enemy,
                    TargetBinding binding, const EnemyOperationSpec& op) {
  /***************************************************************************
    类型名称：Op
    功    能：为操作定义类型别名。
    说    明：对应 EnemyOperation，用于战斗规则中的操作。
   ***************************************************************************/
  using Op = EnemyOperation;
  /***************************************************************************
    类型名称：Boss
    功    能：为首领定义类型别名。
    说    明：对应 BossMechanic，用于战斗规则中的首领。
   ***************************************************************************/
  using Boss = BossMechanic;
  if (op.amount < 0) return false;
  if (op.operation == Op::GiveCards || op.operation == Op::TransformCards) {
    if (binding != TargetBinding::IntentTargets || !state.content) return false;
    if (op.operation == Op::GiveCards) {
      return (enemy.mechanic == Boss::Medusa ||
              enemy.mechanic == Boss::Dragon ||
              (enemy.monster == MonsterMechanic::Burn && op.amount == 2 &&
               !op.randomPosition &&
               (op.zone == CardZone::Hand || op.zone == CardZone::Discard))) &&
             ValidGeneration({{{op.card, false}},
                              static_cast<std::uint32_t>(op.amount),
                              op.zone,
                              op.randomPosition},
                             *state.content);
    }
    const auto* from = state.content->findCard(op.card);
    const auto* to = state.content->findCard(op.replacement);
    return enemy.mechanic == Boss::Dragon && from && from->id == op.card &&
           to && to->id == op.replacement && op.card != op.replacement;
  }
  if (op.operation == Op::StealGold)
    return binding == TargetBinding::IntentTargets &&
           enemy.monster == MonsterMechanic::Steal && op.amount == 15;
  if (binding != TargetBinding::Actor) return false;
  switch (op.operation) {
    case Op::SummonOres:
    case Op::SwallowOres:
      return enemy.mechanic == Boss::Taotie;
    case Op::StartNap:
    case Op::Nap:
    case Op::Wake:
      return enemy.mechanic == Boss::Giant;
    case Op::AccumulateRage:
    case Op::Crash:
    case Op::Recover:
      return enemy.mechanic == Boss::Minotaur;
    case Op::Coronate:
      return enemy.mechanic == Boss::Angel && op.amount <= 3;
    case Op::GuardParent:
      return enemy.bossParent && (enemy.mechanic == Boss::CherubA ||
                                  enemy.mechanic == Boss::CherubB);
    case Op::ClearWeakVulnerable:
      return enemy.mechanic == Boss::Medusa ||
             enemy.monster == MonsterMechanic::Shatter;
    case Op::Escape:
      return enemy.monster == MonsterMechanic::Steal && op.amount == 0;
    default:
      return false;
  }
}

/***************************************************************************
  函数名称：ValidPlan
  功    能：检查计划是否合法。
  输入参数：state：战斗状态；enemy：敌人状态；plan：待执行的计划。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 StatusSystem::CanApply、ValidOperation。
 ***************************************************************************/
bool ValidPlan(const BattleState& state, const EnemyState& enemy,
               const EnemyPlan& plan) {
  switch (plan.targetPolicy) {
    case EnemyTargetPolicy::Fixed:
    case EnemyTargetPolicy::RandomLiving:
    case EnemyTargetPolicy::LowestHp:
    case EnemyTargetPolicy::Specified:
    case EnemyTargetPolicy::AllLiving:
      break;
    default:
      return false;
  }
  if (plan.aid.target > EnemySupport::AllOthers || plan.aid.block < 0 ||
      plan.aid.strength < 0 ||
      ((plan.aid.block || plan.aid.strength) &&
       (plan.aid.target == EnemySupport::None ||
        enemy.mechanic != BossMechanic::None)))
    return false;
  std::vector<EntityId> seen;
  for (const auto id : plan.preferredTargets) {
    if (std::find(seen.begin(), seen.end(), id) != seen.end() ||
        std::none_of(state.players.begin(), state.players.end(),
                     [&](const auto& p) { return p.entity == id; }))
      return false;
    seen.push_back(id);
  }
  for (const auto& effect : plan.effects) {
    const auto* primitive = std::get_if<PrimitiveEffectSpec>(&effect);
    if (!primitive) return false;
    const bool actor = primitive->targets == TargetBinding::Actor;
    const bool target = primitive->targets == TargetBinding::IntentTargets;
    if (const auto* damage = std::get_if<DealDamageSpec>(&primitive->effect)) {
      if (!target || damage->amount < 0) return false;
    } else if (const auto* block =
                   std::get_if<GainBlockSpec>(&primitive->effect)) {
      if (!actor || block->amount < 0 ||
          (block->fromMetallicize && enemy.monster != MonsterMechanic::Sleep))
        return false;
    } else if (const auto* status =
                   std::get_if<ApplyStatusSpec>(&primitive->effect)) {
      if ((!actor && !target) ||
          !StatusSystem::CanApply(status->status, status->stacks))
        return false;
    } else if (const auto* remove =
                   std::get_if<RemoveStatusSpec>(&primitive->effect)) {
      if (!actor || remove->count ||
          (remove->status != kDormantStatus &&
           remove->status != kMetallicizeStatus))
        return false;
    } else if (const auto* operation =
                   std::get_if<EnemyOperationSpec>(&primitive->effect)) {
      if (!ValidOperation(state, enemy, primitive->targets, *operation))
        return false;
    } else {
      return false;
    }
  }
  return true;
}

// 新计划在发布或执行前统一规范化一次。
/***************************************************************************
  函数名称：ScaleDefenses
  功    能：缩放比例防御。
  输入参数：plan：待执行的计划；multiplier：以十分之一为单位的倍率分子。
  返 回 值：无。
  说    明：处理过程中调用 ScaleEnemyValue。
 ***************************************************************************/
void ScaleDefenses(EnemyPlan& plan, int multiplier) {
  if (multiplier == kEnemyScalingDenominator) return;
  plan.aid.block = ScaleEnemyValue(plan.aid.block, multiplier);
  for (auto& effect : plan.effects) {
    auto& primitive = std::get<PrimitiveEffectSpec>(effect);
    if (primitive.targets != TargetBinding::Actor) continue;
    if (auto* block = std::get_if<GainBlockSpec>(&primitive.effect)) {
      if (!block->fromMetallicize)
        block->amount = ScaleEnemyValue(block->amount, multiplier);
    } else if (auto* status = std::get_if<ApplyStatusSpec>(&primitive.effect)) {
      if (status->status == kArtifactStatus ||
          status->status == kMetallicizeStatus)
        status->stacks = ScaleEnemyValue(status->stacks, multiplier);
    } else if (auto* operation =
                   std::get_if<EnemyOperationSpec>(&primitive.effect)) {
      if (operation->operation == EnemyOperation::GuardParent)
        operation->amount = ScaleEnemyValue(operation->amount, multiplier);
    }
  }
}

/***************************************************************************
  函数名称：NeedsTargets
  功    能：判断计划是否含目标绑定效果。
  输入参数：plan：已验证计划。
  返 回 值：是否需要玩家目标。
  说    明：纯防御等不消耗目标随机数。
 ***************************************************************************/
bool NeedsTargets(const EnemyPlan& plan) {
  return std::any_of(plan.effects.begin(), plan.effects.end(),
                     [](const auto& e) {
                       return std::get<PrimitiveEffectSpec>(e).targets ==
                              TargetBinding::IntentTargets;
                     });
}

/***************************************************************************
  函数名称：PlanHasAttack
  功    能：按目标策略选择当前存活席位。
  输入参数：plan：待执行的计划。
  返 回 值：固定顺序的实体ID列表，可为空。
  说    明：Fixed取首个合法目标；Specified取全部合法偏好；AllLiving取所有存活席位。
 ***************************************************************************/
bool PlanHasAttack(const EnemyPlan& plan) {
  return std::any_of(plan.effects.begin(), plan.effects.end(),
                     [](const auto& effect) {
                       return std::holds_alternative<DealDamageSpec>(
                           std::get<PrimitiveEffectSpec>(effect).effect);
                     });
}

/***************************************************************************
  函数名称：TargetsAllLiving
  功    能：目标集合全部存活。
  输入参数：state：战斗状态；plan：待执行的计划。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 PlanHasAttack。
 ***************************************************************************/
bool TargetsAllLiving(const BattleState& state, const EnemyPlan& plan) {
  return plan.targetPolicy == EnemyTargetPolicy::AllLiving ||
         (state.enemyHitsAllPlayers && PlanHasAttack(plan));
}

/***************************************************************************
  函数名称：LivingTargets
  功    能：取得存活目标集合。
  输入参数：state：战斗状态。
  返 回 值：实体编号列表。
  说    明：处理过程中调用 player.isAlive。
 ***************************************************************************/
std::vector<EntityId> LivingTargets(const BattleState& state) {
  std::vector<EntityId> targets;
  for (const auto& player : state.players)
    if (player.isAlive()) targets.push_back(player.entity);
  return targets;
}

/***************************************************************************
  函数名称：ChooseTargets
  功    能：回应当前等待中的实体选择。
  输入参数：state：战斗状态；plan：待执行的计划；random：用于候选抽取的随机源。
  返 回 值：本次操作反馈。
  说    明：按界面目标身份提交选择请求。
 ***************************************************************************/
std::vector<EntityId> ChooseTargets(const BattleState& state,
                                    const EnemyPlan& plan,
                                    DecisionRandom& random) {
  if (!NeedsTargets(plan)) return {};
  if (TargetsAllLiving(state, plan)) return LivingTargets(state);
  std::vector<const PlayerState*> living;
  for (const auto& p : state.players) {
    if (p.isAlive()) living.push_back(&p);
  }
  if (living.empty()) return {};
  if (plan.targetPolicy == EnemyTargetPolicy::RandomLiving) {
    return {
        living[random.uniformIndex(static_cast<std::uint32_t>(living.size()))]
            ->entity};
  }
  if (plan.targetPolicy == EnemyTargetPolicy::LowestHp) {
    const auto chosen = std::min_element(
        living.begin(), living.end(),
        [](const auto* a, const auto* b) { return a->hp < b->hp; });
    return {(*chosen)->entity};
  }
  if (plan.targetPolicy == EnemyTargetPolicy::Fixed &&
      plan.preferredTargets.empty()) {
    return {living.front()->entity};
  }
  std::vector<EntityId> result;
  for (const auto id : plan.preferredTargets) {
    if (std::any_of(living.begin(), living.end(),
                    [&](const auto* p) { return p->entity == id; })) {
      result.push_back(id);
      if (plan.targetPolicy == EnemyTargetPolicy::Fixed) break;
    }
  }
  return result;
}

/***************************************************************************
  函数名称：MakeIntent
  功    能：从已验证计划生成可展示的基础效果预览。
  输入参数：view：待补充的公开视图；mechanic：需要判断的特殊机制；plan：待执行的计划；
            targets：按选择顺序提供的目标集合。
  返 回 值：展示给玩家的敌方行动意图。
  说    明：每条效果一项预览；无目标的目标效果不展示为实际攻击。
 ***************************************************************************/
EnemyIntent MakeIntent(const EnemyDecisionView& view, BossMechanic mechanic,
                       const EnemyPlan& plan, std::vector<EntityId> targets) {
  EnemyIntent intent{};
  intent.moveId = plan.moveId;
  intent.targets = std::move(targets);
  for (const auto& effect : plan.effects) {
    const auto& primitive = std::get<PrimitiveEffectSpec>(effect);
    if (primitive.targets == TargetBinding::IntentTargets &&
        intent.targets.empty())
      continue;
    if (const auto* damage = std::get_if<DealDamageSpec>(&primitive.effect)) {
      intent.previews.push_back(
          {IntentKind::Attack, damage->amount, 1, std::nullopt});
    } else if (const auto* block =
                   std::get_if<GainBlockSpec>(&primitive.effect)) {
      intent.previews.push_back(
          {IntentKind::Block, block->amount, 1, std::nullopt});
    } else if (const auto* status =
                   std::get_if<ApplyStatusSpec>(&primitive.effect)) {
      intent.previews.push_back(
          {IntentKind::Status, status->stacks, 1, status->status});
    } else if (const auto* op =
                   std::get_if<EnemyOperationSpec>(&primitive.effect)) {
      /***************************************************************************
        类型名称：Op
        功    能：为操作定义类型别名。
        说    明：对应 EnemyOperation，用于战斗规则中的操作。
       ***************************************************************************/
      using Op = EnemyOperation;
      switch (op->operation) {
        case Op::SummonOres:
          intent.previews.push_back({IntentKind::Special, 2, 1, std::nullopt});
          break;
        case Op::SwallowOres:
          if (view.hematiteAlive)
            intent.previews.push_back(
                {IntentKind::Status, 3, 1, kStrengthStatus});
          if (view.obsidianAlive)
            intent.previews.push_back(
                {IntentKind::Status, 5, 1, kRegenerationStatus});
          if (!view.hematiteAlive && !view.obsidianAlive)
            intent.previews.push_back(
                {IntentKind::Special, 10, 1, std::nullopt});
          break;
        case Op::GuardParent:
          intent.previews.push_back(
              {IntentKind::Block, op->amount, 1, std::nullopt});
          intent.previews.push_back(
              {IntentKind::Special, op->amount, 1, std::nullopt});
          break;
        case Op::StartNap:
          intent.previews.push_back(
              {IntentKind::Special, 0, 1, kSleepingStatus});
          break;
        case Op::Wake:
        case Op::Recover:
          intent.previews.push_back(
              {IntentKind::Special, 0, 1, kStaggeredStatus});
          break;
        case Op::GiveCards:
        case Op::TransformCards:
        case Op::StealGold:
        case Op::Escape:
          intent.previews.push_back(
              {IntentKind::Special, op->amount, 1, std::nullopt});
          break;
        default:
          break;
      }
    }
  }
  if (plan.aid.block)
    intent.previews.push_back(
        {IntentKind::Special, plan.aid.block, 1, std::nullopt});
  if (plan.aid.strength)
    intent.previews.push_back(
        {IntentKind::Special, plan.aid.strength, 1, kStrengthStatus});
  // 观察仍显示本轮攻击；附加 Special.amount 传递当前预计的模仿招式 ID。
  if (mechanic == BossMechanic::Mirror && plan.moveId == 401) {
    const int next = view.lastPlayedClass == CardClass::Skill   ? 403
                     : view.lastPlayedClass == CardClass::Power ? 405
                                                                : 402;
    intent.previews.push_back({IntentKind::Special, next, 1, std::nullopt});
  }
  return intent;
}

/***************************************************************************
  函数名称：RefreshOne
  功    能：规划一个敌人，或保留已有合法计划与目标。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入；policy：策略；
            reason：触发处理的原因；force：是否标志参数，默认为 false。
  返 回 值：成功true；非法计划或策略异常false。
  说    明：只有轮初、新计划或目标失效才调用B的plan；不在每次出牌重抽随机目标。
 ***************************************************************************/
bool RefreshOne(BattleState& state, EnemyState& enemy,
                const IEnemyPolicy& policy, DecisionReason reason,
                bool force = false) {
  if (!enemy.isAlive()) {
    if (enemy.intent) {
      enemy.intent.reset();
      state.events.Record(EnemyIntentChangedEvent{enemy.entity, std::nullopt});
    }
    enemy.plannedMove.reset();
    return true;
  }
  if (reason != DecisionReason::RoundPlanning && !force && enemy.intent &&
      enemy.plannedMove) {
    if (!ValidPlan(state, enemy, *enemy.plannedMove)) return false;
    const auto& targets = enemy.intent->targets;
    if (NeedsTargets(*enemy.plannedMove) &&
        TargetsAllLiving(state, *enemy.plannedMove)) {
      auto living = LivingTargets(state);
      if (targets != living) {
        enemy.intent =
            MakeIntent(MakeView(state, enemy, reason), enemy.mechanic,
                       *enemy.plannedMove, std::move(living));
        state.events.Record(
            EnemyIntentChangedEvent{enemy.entity, enemy.intent});
      }
      return true;
    }
    const bool valid =
        std::all_of(targets.begin(), targets.end(), [&](auto id) {
          return std::any_of(
              state.players.begin(), state.players.end(),
              [&](const auto& p) { return p.entity == id && p.isAlive(); });
        });
    // 空目标也是确定的合法结果，不因每次刷新反复消耗随机数。
    if (valid) return true;
  }
  // 只有计划验证成功才提交 RNG 与计划；防止非法策略消费随机流。
  auto engine = state.enemyDecisionRandom;
  RandomAdapter random(engine);
  try {
    const auto view = MakeView(state, enemy, reason);
    auto plan = policy.plan(view, random);
    if (!ValidPlan(state, enemy, plan)) return false;
    ScaleDefenses(plan, state.enemyScalingMultiplier);
    std::vector<EntityId> targets;
    // 全体攻击不继承旧目标，纯减益也不继承上一招的全体攻击范围。
    if (force && !TargetsAllLiving(state, plan) &&
        !(enemy.plannedMove && TargetsAllLiving(state, *enemy.plannedMove)) &&
        enemy.monster != MonsterMechanic::None && enemy.intent &&
        NeedsTargets(plan) && !enemy.intent->targets.empty() &&
        std::all_of(enemy.intent->targets.begin(), enemy.intent->targets.end(),
                    [&](auto id) {
                      return std::any_of(view.players.begin(),
                                         view.players.end(),
                                         [&](const auto& p) {
                                           return p.id == id && p.hp > 0;
                                         });
                    })) {
      targets = enemy.intent->targets;
    } else {
      targets = ChooseTargets(state, plan, random);
    }
    auto intent = MakeIntent(view, enemy.mechanic, plan, std::move(targets));
    if (enemy.mechanic == BossMechanic::Dragon) {
      const bool asleep =
          StatusSystem::Stacks(state, enemy.entity, kDormantStatus)
              .value_or(0) > 0;
      const bool g1 =
          plan.moveId == static_cast<std::uint32_t>(content::DragonMove::G1);
      if (g1 != asleep) {
        const auto result =
            g1 ? StatusSystem::Apply(state, enemy.entity, enemy.entity,
                                     kDormantStatus, 1)
               : StatusSystem::Remove(state, enemy.entity, kDormantStatus,
                                      std::nullopt);
        if (result == StatusResult::Fault) return false;
      }
    }
    const bool changed =
        !SameIntent(enemy.intent, std::optional<EnemyIntent>{intent});
    enemy.plannedMove = std::move(plan);
    enemy.intent = std::move(intent);
    state.enemyDecisionRandom = engine;
    if (changed)
      state.events.Record(EnemyIntentChangedEvent{enemy.entity, enemy.intent});
  } catch (...) {
    return false;
  }
  return true;
}

/***************************************************************************
  类型名称：ExecuteEnemyOperation
  功    能：封装执行敌人操作所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者、规格。
 ***************************************************************************/
class ExecuteEnemyOperation final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ExecuteEnemyOperation
    功    能：初始化 ExecuteEnemyOperation 对象，接收施放者、目标、规格。
    输入参数：actor：发起效果的实体编号；target：实体编号；spec：待解释的效果规格。
    返 回 值：无。
    说    明：由 ExecuteEnemyOperation 提供，使用当前实例的状态。
   ***************************************************************************/
  ExecuteEnemyOperation(EntityId actor, EntityId target,
                        EnemyOperationSpec spec)
      : actor_(actor), target_(target), spec_(spec) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进执行敌人操作的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findEnemy。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* source = state.findEnemy(actor_);
    if (!source) return Fault();
    if (!source->isAlive()) return StepCompleted{};
    const auto add = [&](StatusTypeId id, int amount) {
      return StatusSystem::Apply(state, actor_, actor_, id, amount) !=
             StatusResult::Fault;
    };
    const auto clear = [&](StatusTypeId id) {
      return StatusSystem::Remove(state, actor_, id, std::nullopt) !=
             StatusResult::Fault;
    };
    const auto set = [&](StatusTypeId id, int amount) {
      const auto current = StatusSystem::Stacks(state, actor_, id);
      if (!current) return false;
      if (*current <= amount) return add(id, amount - *current);
      return StatusSystem::Remove(
                 state, actor_, id,
                 static_cast<std::uint32_t>(*current - amount)) !=
             StatusResult::Fault;
    };
    /***************************************************************************
      类型名称：Op
      功    能：为操作定义类型别名。
      说    明：对应 EnemyOperation，用于战斗规则中的操作。
     ***************************************************************************/
    using Op = EnemyOperation;
    switch (spec_.operation) {
      case Op::SummonOres:
        for (auto& enemy : state.enemies) {
          if (enemy.bossParent != actor_ ||
              !BossMechanics::IsOre(enemy.mechanic) || enemy.isAlive())
            continue;
          enemy.hp = enemy.maxHp;
          enemy.block = 0;
          enemy.statuses.clear();
        }
        break;
      case Op::SwallowOres: {
        bool hematite = false;
        bool obsidian = false;
        for (auto& enemy : state.enemies) {
          if (enemy.bossParent != actor_ ||
              !BossMechanics::IsOre(enemy.mechanic) || !enemy.isAlive())
            continue;
          if (enemy.mechanic == BossMechanic::Hematite)
            hematite = true;
          else
            obsidian = true;
          BossMechanics::RetireOre(state, enemy);
        }
        if (hematite && !add(kStrengthStatus, 3)) return Fault();
        if (obsidian && !add(kRegenerationStatus, 5)) return Fault();
        if (!hematite && !obsidian)
          context.scheduleFollowUp(std::make_unique<DamageAction>(
              actor_, actor_, 10, DamageKind::HpLoss));
        break;
      }
      case Op::StartNap:
        source->completedNaps = 0;
        if (!set(kSleepingStatus, 1)) return Fault();
        break;
      case Op::Nap: {
        const auto sleeping =
            StatusSystem::Stacks(state, actor_, kSleepingStatus);
        if (!sleeping || *sleeping <= 0) return Fault();
        if (++source->completedNaps >= 3 &&
            (!clear(kSleepingStatus) || !set(kStaggeredStatus, 1)))
          return Fault();
        break;
      }
      case Op::Wake:
        if (!clear(kSleepingStatus) || !clear(kStaggeredStatus)) return Fault();
        break;
      case Op::AccumulateRage: {
        const auto rage = StatusSystem::Stacks(state, actor_, kRageStatus);
        if (!rage || *rage > 3 ||
            !set(kRageStatus,
                 std::min(3, *rage + (source->attackHpLostThisMove ? 1 : 2))))
          return Fault();
        break;
      }
      case Op::Crash:
        if (!clear(kRageStatus) || !set(kStaggeredStatus, 1)) return Fault();
        break;
      case Op::Recover:
        if (!clear(kStaggeredStatus)) return Fault();
        break;
      case Op::Coronate:
        if (!set(kCrownStatus, spec_.amount)) return Fault();
        break;
      case Op::GuardParent: {
        if (!source->bossParent) return Fault();
        auto* parent = state.findEnemy(*source->bossParent);
        if (!parent) return Fault();
        if (!parent->isAlive()) return StepCompleted{};
        context.scheduleFollowUp(
            std::make_unique<GainBlockAction>(parent->entity, spec_.amount));
        context.scheduleFollowUp(
            std::make_unique<GainBlockAction>(actor_, spec_.amount));
        break;
      }
      case Op::GiveCards:
      case Op::TransformCards: {
        const auto player =
            std::find_if(state.players.begin(), state.players.end(),
                         [&](const auto& p) { return p.entity == target_; });
        if (!state.content || player == state.players.end()) return Fault();
        if (!player->isAlive()) return StepCompleted{};
        const bool ok =
            spec_.operation == Op::GiveCards
                ? CardMutationSystem::Generate(
                      state, *state.content, {player->player},
                      {{{spec_.card, false}},
                       static_cast<std::uint32_t>(spec_.amount),
                       spec_.zone,
                       spec_.randomPosition})
                : CardMutationSystem::ReplaceInPiles(
                      state, *state.content, player->player, spec_.card,
                      spec_.replacement, player->dragonSeal ? 2u : 0u);
        if (!ok) return Fault();
        break;
      }
      case Op::StealGold: {
        const auto player =
            std::find_if(state.players.begin(), state.players.end(),
                         [&](const auto& p) { return p.entity == target_; });
        if (player == state.players.end()) return Fault();
        if (player->isAlive())
          state.enemyGold.Steal(actor_, player->player, spec_.amount);
        break;
      }
      case Op::Escape:
        return EscapeWithGold(state, actor_);
      case Op::ClearWeakVulnerable:
        if (!clear(kWeakStatus) || !clear(kVulnerableStatus)) return Fault();
        break;
      default:
        return Fault();
    }
    return StepCompleted{};
  }

 private:
  /***************************************************************************
    函数名称：Fault
    功    能：构造内部故障导致的中断结果。
    输入参数：无。
    返 回 值：状态为 Interrupted 的分派结果。
    说    明：调用方据此停止正常结算。
   ***************************************************************************/
  static ActionFault Fault() { return {ActionFaultCode::StateInvariant}; }
  EntityId actor_, target_;
  EnemyOperationSpec spec_;
};

/***************************************************************************
  函数名称：AppendEffects
  功    能：将已验证的敌人计划展开成有序的基础行为。
  输入参数：enemy：敌人状态；actions：输出行为列表。
  返 回 值：无。
  说    明：用于战斗规则中的生成敌方计划及公开意图，执行已确认的招式。
 ***************************************************************************/
void AppendEffects(const EnemyState& enemy,
                   std::vector<std::unique_ptr<GameAction>>& actions) {
  const auto& effects = enemy.plannedMove->effects;
  for (std::size_t i = 0; i < effects.size(); ++i) {
    const auto& spec = std::get<PrimitiveEffectSpec>(effects[i]);
    // 正式 Boss 连段在同一席位完整执行，再更换席位；之后才进入塞牌或状态阶段。
    if (enemy.mechanic != BossMechanic::None &&
        std::holds_alternative<DealDamageSpec>(spec.effect)) {
      auto end = i + 1;
      while (end < effects.size() &&
             std::holds_alternative<DealDamageSpec>(
                 std::get<PrimitiveEffectSpec>(effects[end]).effect))
        ++end;
      for (const auto target : enemy.intent->targets) {
        for (auto n = i; n < end; ++n) {
          const auto& hit = std::get<DealDamageSpec>(
              std::get<PrimitiveEffectSpec>(effects[n]).effect);
          actions.push_back(std::make_unique<StatusDamageAction>(
              enemy.entity, target, hit.amount));
        }
      }
      i = end - 1;
      continue;
    }
    if (const auto* block = std::get_if<GainBlockSpec>(&spec.effect)) {
      actions.push_back(
          std::make_unique<GainBlockAction>(enemy.entity, block->amount));
      continue;
    }
    if (const auto* remove = std::get_if<RemoveStatusSpec>(&spec.effect)) {
      actions.push_back(std::make_unique<RemoveStatusAction>(
          enemy.entity, remove->status, remove->count));
      continue;
    }
    const auto targets = spec.targets == TargetBinding::Actor
                             ? std::vector<EntityId>{enemy.entity}
                             : enemy.intent->targets;
    for (const auto target : targets) {
      if (const auto* damage = std::get_if<DealDamageSpec>(&spec.effect)) {
        actions.push_back(std::make_unique<StatusDamageAction>(
            enemy.entity, target, damage->amount));
      } else if (const auto* status =
                     std::get_if<ApplyStatusSpec>(&spec.effect)) {
        actions.push_back(std::make_unique<ApplyStatusAction>(
            enemy.entity, target, status->status, status->stacks));
      } else if (const auto* operation =
                     std::get_if<EnemyOperationSpec>(&spec.effect)) {
        actions.push_back(std::make_unique<ExecuteEnemyOperation>(
            enemy.entity, target, *operation));
      }
    }
  }
}
}  // namespace

/***************************************************************************
  函数名称：EnemyPlanning::Refresh
  功    能：按固定站位刷新所有正式策略敌人。
  输入参数：state：战斗状态，通过引用传入；config：本次操作的配置；reason：触发处理的原因。
  返 回 值：所有刷新成功为true。
  说    明：处理过程中调用 FindConfig、enemy.isAlive、state.events.Record。
 ***************************************************************************/
bool EnemyPlanning::Refresh(BattleState& state, const TurnConfig& config,
                            DecisionReason reason) {
  for (auto& enemy : state.enemies) {
    const auto* binding = FindConfig(config, enemy.entity);
    if (!binding) return false;
    if (!enemy.isAlive()) {
      if (enemy.intent) {
        enemy.intent.reset();
        state.events.Record(
            EnemyIntentChangedEvent{enemy.entity, std::nullopt});
      }
      enemy.plannedMove.reset();
    } else if (!BossMechanics::IsOre(enemy.mechanic) && binding->policy &&
               !RefreshOne(
                   state, enemy, *binding->policy, reason,
                   reason == DecisionReason::BoardChanged &&
                       enemy.monsterActionRound != state.stamp.round &&
                       EnemyReactions::ReplansOnBoardChange(enemy.monster))) {
      return false;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：EnemyPlanning::RefreshMonster
  功    能：刷新怪物。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 enemy.isAlive、RefreshOne。
 ***************************************************************************/
bool EnemyPlanning::RefreshMonster(BattleState& state, EnemyState& enemy) {
  if (!enemy.monsterPolicy || !enemy.isAlive() || !enemy.intent ||
      enemy.monsterActionRound == state.stamp.round ||
      (state.phase != BattlePhase::PlayerAction &&
       state.phase != BattlePhase::EndTurnSettlement &&
       state.phase != BattlePhase::EnemyAction))
    return true;
  return RefreshOne(state, enemy, *enemy.monsterPolicy,
                    DecisionReason::BoardChanged, true);
}

/***************************************************************************
  函数名称：EnemyPlanning::RefreshBoss
  功    能：刷新首领。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 RefreshOne。
 ***************************************************************************/
bool EnemyPlanning::RefreshBoss(BattleState& state, EnemyState& enemy) {
  if (!enemy.bossPolicy || !state.stamp.round) return true;
  return RefreshOne(state, enemy, *enemy.bossPolicy,
                    DecisionReason::BoardChanged, true);
}

/***************************************************************************
  函数名称：RefreshEnemyPlansAction::RefreshEnemyPlansAction
  功    能：初始化 RefreshEnemyPlansAction 对象，接收配置、原因。
  输入参数：config：本次操作的配置；reason：触发处理的原因。
  返 回 值：无。
  说    明：由 RefreshEnemyPlansAction 提供，使用当前实例的状态。
 ***************************************************************************/
RefreshEnemyPlansAction::RefreshEnemyPlansAction(
    std::shared_ptr<const TurnConfig> config, DecisionReason reason)
    : config_(std::move(config)), reason_(reason) {}

/***************************************************************************
  函数名称：RefreshEnemyPlansAction::advance
  功    能：推进刷新敌人计划的当前步骤。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、EnemyPlanning::Refresh。
 ***************************************************************************/
StepResult RefreshEnemyPlansAction::advance(ActionContext& context,
                                            const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  if (!config_ || !EnemyPlanning::Refresh(state, *config_, reason_)) {
    return ActionFault{ActionFaultCode::InvalidEffect};
  }
  return StepCompleted{};
}

/***************************************************************************
  函数名称：ExecuteEnemyPlanAction::ExecuteEnemyPlanAction
  功    能：初始化 ExecuteEnemyPlanAction 对象，接收敌人、配置。
  输入参数：enemy：实体编号；config：本次操作的配置。
  返 回 值：无。
  说    明：由 ExecuteEnemyPlanAction 提供，使用当前实例的状态。
 ***************************************************************************/
ExecuteEnemyPlanAction::ExecuteEnemyPlanAction(
    EntityId enemy, std::shared_ptr<const TurnConfig> config)
    : enemy_(enemy), config_(std::move(config)) {}

namespace {
/***************************************************************************
  类型名称：FinishMonsterMove
  功    能：封装结束怪物移动所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存实体、移动。
 ***************************************************************************/
class FinishMonsterMove final : public GameAction {
 public:
  /***************************************************************************
    函数名称：FinishMonsterMove
    功    能：初始化 FinishMonsterMove 对象，接收实体、移动。
    输入参数：entity：参与本次结算的实体；move：移动。
    返 回 值：无。
    说    明：由 FinishMonsterMove 提供，使用当前实例的状态。
   ***************************************************************************/
  FinishMonsterMove(EntityId entity, std::uint32_t move)
      : entity_(entity), move_(move) {}
  /***************************************************************************
    函数名称：advance
    功    能：推进结束怪物移动的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、state.findEnemy、EnemyReactions::AfterMove。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    auto* enemy = state.findEnemy(entity_);
    if (!enemy || !EnemyReactions::AfterMove(state, *enemy, move_))
      return ActionFault{ActionFaultCode::StateInvariant};
    return StepCompleted{};
  }

 private:
  EntityId entity_;
  std::uint32_t move_;
};
}  // namespace

/***************************************************************************
  函数名称：ExecuteEnemyPlanAction::advance
  功    能：推进执行敌人计划的当前步骤。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findEnemy。
 ***************************************************************************/
StepResult ExecuteEnemyPlanAction::advance(ActionContext& context,
                                           const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  auto* enemy = state.findEnemy(enemy_);
  if (!config_ || !enemy || state.phase != BattlePhase::EnemyAction) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }
  if (!enemy->isAlive()) {
    if (enemy->intent) {
      enemy->intent.reset();
      state.events.Record(EnemyIntentChangedEvent{enemy->entity, std::nullopt});
    }
    enemy->plannedMove.reset();
    return StepCompleted{};
  }
  const auto* binding = FindConfig(*config_, enemy_);
  if (!binding || !binding->policy ||
      !RefreshOne(state, *enemy, *binding->policy, DecisionReason::BeforeAction,
                  EnemyReactions::ReplansOnBoardChange(enemy->monster))) {
    return ActionFault{ActionFaultCode::InvalidEffect};
  }
  std::vector<std::unique_ptr<GameAction>> actions;
  AppendEffects(*enemy, actions);
  const auto& aid = enemy->plannedMove->aid;
  if (aid.target != EnemySupport::None) {
    for (std::size_t slot = 0; slot < state.enemies.size(); ++slot) {
      const auto& other = state.enemies[slot];
      if (!other.isAlive() || other.entity == enemy->entity ||
          (aid.target == EnemySupport::First && slot != 0) ||
          (aid.target == EnemySupport::Second && slot != 1))
        continue;
      if (aid.block)
        actions.push_back(
            std::make_unique<GainBlockAction>(other.entity, aid.block));
      if (aid.strength)
        actions.push_back(std::make_unique<ApplyStatusAction>(
            enemy->entity, other.entity, kStrengthStatus, aid.strength));
    }
  }
  if (enemy->monster != MonsterMechanic::None &&
      !EnemyReactions::BeforeMove(state, *enemy, *enemy->plannedMove))
    return ActionFault{ActionFaultCode::StateInvariant};
  BossMechanics::BeforeMove(context, *enemy);
  // 强制开场行动由 B 在 phaseOpeningPending=true 时返回；实际执行才消费。
  enemy->phaseOpeningPending = false;
  enemy->lastExecutedMove = enemy->plannedMove->moveId;
  enemy->attackHpLostThisMove = false;
  for (auto& action : actions) context.scheduleFollowUp(std::move(action));
  if (enemy->monster != MonsterMechanic::None) {
    context.scheduleFollowUp(
        std::make_unique<FinishMonsterMove>(enemy_, enemy->lastExecutedMove));
  }
  return StepCompleted{};
}
}  // namespace cts::battle
