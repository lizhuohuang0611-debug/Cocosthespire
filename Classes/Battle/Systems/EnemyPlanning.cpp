/***************************************************************************
  文件名称：EnemyPlanning.cpp
  功    能：构造只读决策视图、独立随机选择、计划验证及执行。
  调用关系：轮初和出牌后刷新；敌人毒伤结算后执行。
  说    明：不直接扣血；预览是基础规格数值，实际攻击由 P4 修正。
 ***************************************************************************/
#include "Battle/Systems/EnemyPlanning.h"

#include <algorithm>
#include <limits>
#include <random>
#include <stdexcept>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/StatusSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {
/***************************************************************************
  类型名称：RandomAdapter
  功    能：将本场独立 RNG 包装成 B 可用的有限随机接口。
  说    明：拒绝 count=0；拒绝采样避免取模偏差，单候选不消耗随机数。
 ***************************************************************************/
class RandomAdapter final : public DecisionRandom {
 public:
  explicit RandomAdapter(std::mt19937_64& engine) : engine_(engine) {}
  /***************************************************************************
    函数名称：uniformIndex
    功    能：生成 [0,count) 的均匀索引。
    输入参数：count：候选数。
    返 回 值：随机索引。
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
  返 回 值：CombatantView。
  说    明：状态按实际登记顺序复制；死亡实体也提供 HP=0 供策略判断。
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
      view.statuses.push_back({status.type, status.stacks, status.remainingTurns});
    }
  }
  return view;
}

/***************************************************************************
  函数名称：MakeView
  功    能：形成一次策略调用的完整只读决策上下文。
  输入参数：state、enemy、reason。
  返 回 值：EnemyDecisionView。
  说    明：不暴露抽牌顺序和 RNG 状态。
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
  for (const auto& p : state.players) view.players.push_back(ToView(p));
  for (const auto& e : state.enemies) view.enemies.push_back(ToView(e));
  return view;
}

/***************************************************************************
  函数名称：FindConfig
  功    能：查找唯一敌人配置。
  输入参数：config、enemy。
  返 回 值：唯一匹配地址或 nullptr。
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
  函数名称：ValidPlan
  功    能：在任何效果执行前验证整份敌人计划。
  输入参数：state、plan。
  返 回 值：支持且参数合法时 true。
  说    明：目标只能来自玩家席位；允许死亡的偏好目标，稍后过滤。
 ***************************************************************************/
bool ValidPlan(const BattleState& state, const EnemyPlan& plan) {
  switch (plan.targetPolicy) {
    case EnemyTargetPolicy::Fixed:
    case EnemyTargetPolicy::RandomLiving:
    case EnemyTargetPolicy::LowestHp:
    case EnemyTargetPolicy::Specified:
      break;
    default:
      return false;
  }
  std::vector<EntityId> seen;
  for (const auto id : plan.preferredTargets) {
    if (std::find(seen.begin(), seen.end(), id) != seen.end() ||
        std::none_of(state.players.begin(), state.players.end(),
                     [&](const auto& p) { return p.entity == id; })) return false;
    seen.push_back(id);
  }
  for (const auto& effect : plan.effects) {
    const auto* primitive = std::get_if<PrimitiveEffectSpec>(&effect);
    if (!primitive) return false;
    const bool actor = primitive->targets == TargetBinding::Actor;
    const bool target = primitive->targets == TargetBinding::IntentTargets;
    if (const auto* damage = std::get_if<DealDamageSpec>(&primitive->effect)) {
      if (!target || damage->amount < 0) return false;
    } else if (const auto* block = std::get_if<GainBlockSpec>(&primitive->effect)) {
      if (!actor || block->amount < 0) return false;
    } else if (const auto* status = std::get_if<ApplyStatusSpec>(&primitive->effect)) {
      if ((!actor && !target) || !StatusSystem::CanApply(status->status, status->stacks)) return false;
    } else {
      return false;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：NeedsTargets
  功    能：判断计划是否含目标绑定效果。
  输入参数：plan：已验证计划。
  返 回 值：是否需要玩家目标。
  说    明：纯防御等不消耗目标随机数。
 ***************************************************************************/
bool NeedsTargets(const EnemyPlan& plan) {
  return std::any_of(plan.effects.begin(), plan.effects.end(), [](const auto& e) {
    return std::get<PrimitiveEffectSpec>(e).targets == TargetBinding::IntentTargets;
  });
}

/***************************************************************************
  函数名称：ChooseTargets
  功    能：按目标策略选择当前存活席位。
  输入参数：state、已验证 plan、random。
  返 回 值：固定顺序的实体 ID 列表，可为空。
  说    明：Fixed 有偏好时按其顺序取首个存活者；Specified 取全部合法偏好。
 ***************************************************************************/
std::vector<EntityId> ChooseTargets(const BattleState& state, const EnemyPlan& plan,
                                    DecisionRandom& random) {
  if (!NeedsTargets(plan)) return {};
  std::vector<const PlayerState*> living;
  for (const auto& p : state.players) {
    if (p.isAlive()) living.push_back(&p);
  }
  if (living.empty()) return {};
  if (plan.targetPolicy == EnemyTargetPolicy::RandomLiving) {
    return {living[random.uniformIndex(static_cast<std::uint32_t>(living.size()))]->entity};
  }
  if (plan.targetPolicy == EnemyTargetPolicy::LowestHp) {
    const auto chosen = std::min_element(living.begin(), living.end(),
                                        [](const auto* a, const auto* b) {
      return a->hp < b->hp;
    });
    return {(*chosen)->entity};
  }
  if (plan.targetPolicy == EnemyTargetPolicy::Fixed && plan.preferredTargets.empty()) {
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
  输入参数：plan、targets。
  返 回 值：EnemyIntent。
  说    明：每条效果一项预览；无目标的目标效果不展示为实际攻击。
 ***************************************************************************/
EnemyIntent MakeIntent(const EnemyPlan& plan, std::vector<EntityId> targets) {
  EnemyIntent intent{};
  intent.moveId = plan.moveId;
  intent.targets = std::move(targets);
  for (const auto& effect : plan.effects) {
    const auto& primitive = std::get<PrimitiveEffectSpec>(effect);
    if (primitive.targets == TargetBinding::IntentTargets && intent.targets.empty()) continue;
    if (const auto* damage = std::get_if<DealDamageSpec>(&primitive.effect)) {
      intent.previews.push_back({IntentKind::Attack, damage->amount, 1, std::nullopt});
    } else if (const auto* block = std::get_if<GainBlockSpec>(&primitive.effect)) {
      intent.previews.push_back({IntentKind::Block, block->amount, 1, std::nullopt});
    } else if (const auto* status = std::get_if<ApplyStatusSpec>(&primitive.effect)) {
      intent.previews.push_back({IntentKind::Status, status->stacks, 1, status->status});
    }
  }
  return intent;
}

/***************************************************************************
  函数名称：RefreshOne
  功    能：规划一个敌人，或保留已有合法计划与目标。
  输入参数：state、enemy、policy、reason。
  返 回 值：成功 true；非法计划或策略异常 false。
  说    明：只有轮初、新计划或目标失效才调用 B 的 plan；不在每次出牌重抽随机目标。
 ***************************************************************************/
bool RefreshOne(BattleState& state, EnemyState& enemy, const IEnemyPolicy& policy,
                DecisionReason reason) {
  if (!enemy.isAlive()) {
    if (enemy.intent) {
      enemy.intent.reset();
      state.events.Record(EnemyIntentChangedEvent{enemy.entity, std::nullopt});
    }
    enemy.plannedMove.reset();
    return true;
  }
  if (reason != DecisionReason::RoundPlanning && enemy.intent && enemy.plannedMove) {
    if (!ValidPlan(state, *enemy.plannedMove)) return false;
    const auto& targets = enemy.intent->targets;
    const bool valid = std::all_of(targets.begin(), targets.end(), [&](auto id) {
      return std::any_of(state.players.begin(), state.players.end(),
                         [&](const auto& p) { return p.entity == id && p.isAlive(); });
    });
    // 空目标也是确定的合法结果，不因每次刷新反复消耗随机数。
    if (valid) return true;
  }
  // 只有计划验证成功才提交 RNG 与计划；防止非法策略消费随机流。
  auto engine = state.enemyDecisionRandom;
  RandomAdapter random(engine);
  try {
    auto plan = policy.plan(MakeView(state, enemy, reason), random);
    if (!ValidPlan(state, plan)) return false;
    auto intent = MakeIntent(plan, ChooseTargets(state, plan, random));
    const bool changed = !SameIntent(enemy.intent, std::optional<EnemyIntent>{intent});
    enemy.plannedMove = std::move(plan);
    enemy.intent = std::move(intent);
    state.enemyDecisionRandom = engine;
    if (changed) state.events.Record(EnemyIntentChangedEvent{enemy.entity, enemy.intent});
  } catch (...) {
    return false;
  }
  return true;
}

/***************************************************************************
  函数名称：AppendEffects
  功    能：将已验证的敌人计划展开成有序的基础行为。
  输入参数：enemy、actions：输出行为列表。
  返 回 值：无。
  说    明：按效果声明顺序，再按目标顺序执行；后续已死亡目标由 P4 动作跳过。
 ***************************************************************************/
void AppendEffects(const EnemyState& enemy,
                   std::vector<std::unique_ptr<GameAction>>& actions) {
  for (const auto& effect : enemy.plannedMove->effects) {
    const auto& spec = std::get<PrimitiveEffectSpec>(effect);
    if (const auto* block = std::get_if<GainBlockSpec>(&spec.effect)) {
      actions.push_back(std::make_unique<GainBlockAction>(enemy.entity, block->amount));
      continue;
    }
    const auto targets = spec.targets == TargetBinding::Actor
                             ? std::vector<EntityId>{enemy.entity}
                             : enemy.intent->targets;
    for (const auto target : targets) {
      if (const auto* damage = std::get_if<DealDamageSpec>(&spec.effect)) {
        actions.push_back(std::make_unique<StatusDamageAction>(enemy.entity, target, damage->amount));
      } else if (const auto* status = std::get_if<ApplyStatusSpec>(&spec.effect)) {
        actions.push_back(std::make_unique<ApplyStatusAction>(enemy.entity, target,
                                                             status->status, status->stacks));
      }
    }
  }
}
}  // namespace

/***************************************************************************
  函数名称：EnemyPlanning::Refresh
  功    能：按固定站位刷新所有正式策略敌人。
  输入参数：state、config、reason。
  返 回 值：所有刷新成功为 true。
  说    明：无策略的 P3 测试原型保留原路径。
 ***************************************************************************/
bool EnemyPlanning::Refresh(BattleState& state, const TurnConfig& config,
                            DecisionReason reason) {
  for (auto& enemy : state.enemies) {
    const auto* binding = FindConfig(config, enemy.entity);
    if (!binding) return false;
    if (!enemy.isAlive()) {
      if (enemy.intent) {
        enemy.intent.reset();
        state.events.Record(EnemyIntentChangedEvent{enemy.entity, std::nullopt});
      }
      enemy.plannedMove.reset();
    } else if (binding->policy && !RefreshOne(state, enemy, *binding->policy, reason)) {
      return false;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：RefreshEnemyPlansAction::RefreshEnemyPlansAction / advance
  功    能：在执行器中运行意图刷新。
  输入参数：共享配置、决策时机、执行上下文。
  返 回 值：完成、取消或故障。
  说    明：不直接调用其他行为的 advance。
 ***************************************************************************/
RefreshEnemyPlansAction::RefreshEnemyPlansAction(
    std::shared_ptr<const TurnConfig> config, DecisionReason reason)
    : config_(std::move(config)), reason_(reason) {}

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
  函数名称：ExecuteEnemyPlanAction::ExecuteEnemyPlanAction / advance
  功    能：执行毒伤之后的当前敌人计划。
  输入参数：敌人 ID、共享配置、执行上下文。
  返 回 值：完成、取消或故障。
  说    明：正式计划的所有效果完整结束后，才进入外层的状态衰减。
 ***************************************************************************/
ExecuteEnemyPlanAction::ExecuteEnemyPlanAction(
    EntityId enemy, std::shared_ptr<const TurnConfig> config)
    : enemy_(enemy), config_(std::move(config)) {}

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
      !RefreshOne(state, *enemy, *binding->policy, DecisionReason::BeforeAction)) {
    return ActionFault{ActionFaultCode::InvalidEffect};
  }
  std::vector<std::unique_ptr<GameAction>> actions;
  AppendEffects(*enemy, actions);
  // 强制开场行动由 B 在 phaseOpeningPending=true 时返回；实际执行才消费。
  enemy->phaseOpeningPending = false;
  for (auto& action : actions) context.scheduleFollowUp(std::move(action));
  return StepCompleted{};
}
}  // namespace cts::battle
