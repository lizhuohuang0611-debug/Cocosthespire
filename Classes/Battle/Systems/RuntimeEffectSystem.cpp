/***************************************************************************
  文件名称：RuntimeEffectSystem.cpp
  功    能：延迟求值内容规则、构造只读快照并校验派生基础规格。
  调用关系：出牌和钩子入口准备行为，执行器推进内部 CustomRuleAction。
  说    明：不引入全局上下文；规则不可直接获得 BattleState 或 ActionContext。
 ***************************************************************************/
#include "Battle/Systems/RuntimeEffectSystem.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ChoiceActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

// 限制一次内容规则展开规模，避免内容错误生成无界行为列表。
constexpr std::size_t kMaxRuleEffects = 128;
constexpr std::size_t kMaxRuleArguments = 128;

/***************************************************************************
  函数名称：SafeHookPrimitive
  功    能：验证钩子中允许的基础效果。
  输入参数：spec：基础规格。
  返 回 值：允许则 true。
  说    明：延续 P4 约束，不能通过自定义规则绕开自伤或跨实体限制。
 ***************************************************************************/
bool SafeHookPrimitive(const PrimitiveEffectSpec& spec, HookPoint point) {
  if (point == HookPoint::BattleStarted && spec.targets == TargetBinding::AllLivingEnemies &&
      std::holds_alternative<ApplyStatusSpec>(spec.effect)) return true;
  return spec.targets == TargetBinding::Actor &&
         (std::holds_alternative<GainBlockSpec>(spec.effect) ||
          std::holds_alternative<DrawCardsSpec>(spec.effect) ||
          std::holds_alternative<ApplyStatusSpec>(spec.effect) ||
          std::holds_alternative<GainEnergySpec>(spec.effect) ||
          std::holds_alternative<HealSpec>(spec.effect) ||
          std::holds_alternative<RemoveStatusSpec>(spec.effect) ||
          std::holds_alternative<AdjustNormalDrawSpec>(spec.effect));
}

/***************************************************************************
  函数名称：MakeCombatant
  功    能：从一个实际实体复制决策所需数据。
  输入参数：entity：玩家或敌人。
  返 回 值：独立 CombatantView。
  说    明：不将实际状态容器或指针交给内容提供者。
 ***************************************************************************/
template <typename T>
CombatantView MakeCombatant(const T& entity) {
  CombatantView result{};
  result.id = entity.entity;
  result.hp = entity.hp;
  result.maxHp = entity.maxHp;
  result.block = entity.block;
  for (const auto& status : entity.statuses) {
    result.statuses.push_back(
        {status.type, status.stacks, status.remainingTurns});
  }
  return result;
}

/***************************************************************************
  函数名称：BuildReadView
  功    能：在规则实际执行时构造完整只读值视图。
  输入参数：state、registry、actor、targets、hook。
  返 回 值：有效视图或 nullopt。
  说    明：仅本人的手牌可见；费用取实际普通或升级定义，暂无临时费用覆盖。
 ***************************************************************************/
std::optional<EffectReadView> BuildReadView(
    const BattleState& state, const ContentRegistry& registry, EntityId actor,
    const std::vector<EntityId>& targets, std::optional<HookPoint> hook) {
  EffectReadView view{};
  view.stamp = state.stamp;
  view.phase = state.phase;
  view.actor = actor;
  view.hook = hook;
  view.targets = targets;
  const PlayerState* owner = nullptr;
  for (const auto& player : state.players) {
    view.players.push_back(MakeCombatant(player));
    view.combatants.push_back(view.players.back());
    if (player.entity == actor) {
      if (owner) {
        return std::nullopt;
      }
      owner = &player;
    }
  }
  for (const auto& enemy : state.enemies) {
    view.enemies.push_back(MakeCombatant(enemy));
    view.combatants.push_back(view.enemies.back());
  }
  if (!owner) {
    return std::nullopt;  // 本阶段只接入玩家卡牌和玩家钩子。
  }
  view.roundHistory = owner->roundHistory;
  view.previousRoundHistory = owner->previousRoundHistory;
  view.battleHistory = owner->battleHistory;
  // 仅当本次牌仍在 Resolving 时暴露支付和实例。CardResolved 属于后置触发。
  if (owner->resolvingCard && std::find(owner->piles.resolving.begin(),
      owner->piles.resolving.end(), *owner->resolvingCard) != owner->piles.resolving.end()) {
    view.resolvingCard = owner->resolvingCard;
    view.paidEnergy = owner->paidEnergy;
    view.resolvingHandIndex = owner->resolvingHandIndex;
  }
  view.lastDrawn = owner->lastDrawn;
  view.lastDamage = owner->lastDamage;
  view.ownEnergy = owner->energy;
  view.blockBeforeTurn = owner->blockBeforeTurn;
  view.normalDrawPending = owner->normalDrawPending;
  view.ownDrawCount = owner->piles.draw.size();
  view.ownDiscardCount = owner->piles.discard.size();
  view.ownExhaustCount = owner->piles.exhaust.size();
  for (const auto id : owner->piles.hand) {
    const CardInstance* instance = nullptr;
    for (const auto& candidate : state.cardInstances) {
      if (candidate.id == id) {
        if (instance) {
          return std::nullopt;
        }
        instance = &candidate;
      }
    }
    if (!instance || instance->owner != owner->player) {
      return std::nullopt;
    }
    const auto* definition = registry.findCard(instance->definition);
    if (!definition || definition->id != instance->definition ||
        (instance->upgraded && !definition->upgraded)) {
      return std::nullopt;
    }
    const auto& form = instance->upgraded ? *definition->upgraded
                                          : definition->base;
    if (form.energyCost < 0 ||
        std::any_of(view.ownHand.begin(), view.ownHand.end(),
                    [id](const auto& card) { return card.id == id; })) {
      return std::nullopt;
    }
    view.ownHand.push_back({id, instance->definition, instance->upgraded,
                           form.energyCost});
  }
  // 规则只能读自己的实际牌堆。费用仍为固定定义费用，未支持实例动态改费。
  const auto read_pile = [&](const auto& ids, std::vector<CardView>& output) {
    for (const auto id : ids) {
      const auto it = std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
          [id](const auto& c) { return c.id == id; });
      if (it == state.cardInstances.end() || it->owner != owner->player) return false;
      const auto* def = registry.findCard(it->definition);
      if (!def || def->id != it->definition || (it->upgraded && !def->upgraded)) return false;
      const auto& form = it->upgraded ? *def->upgraded : def->base;
      output.push_back({id, it->definition, it->upgraded, form.energyCost});
    }
    return true;
  };
  if (!read_pile(owner->piles.draw, view.ownDraw) ||
      !read_pile(owner->piles.discard, view.ownDiscard) ||
      !read_pile(owner->piles.exhaust, view.ownExhaust) ||
      !read_pile(owner->lastDrawn, view.lastDrawnCards)) return std::nullopt;
  if (view.resolvingCard && owner->lastSelection) {
    const auto& record = *owner->lastSelection;
    CardSelectionReadResult result{record.source, record.destination, {}};
    if (!read_pile(record.cards, result.cards)) return std::nullopt;
    view.lastSelection = std::move(result);
  }
  return view;
}

/***************************************************************************
  类型名称：CustomRuleAction
  功    能：保存自定义规则请求，执行时才读取当前状态并求值。
  说    明：结果只能是基础规格，不支持递归自定义规则或中途选择。
 ***************************************************************************/
class CustomRuleAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：CustomRuleAction
    功    能：保存请求、来源、目标和可信注册表。
    输入参数：spec、actor、targets、registry、hook。
    返 回 值：无。
    说    明：参数按值保存；注册表由开战装配方保证整场有效。
   ***************************************************************************/
  CustomRuleAction(CustomEffectSpec spec, EntityId actor,
                   std::vector<EntityId> targets,
                   const ContentRegistry& registry,
                   std::optional<HookPoint> hook)
      : spec_(std::move(spec)), actor_(actor), targets_(std::move(targets)),
        registry_(registry), hook_(hook) {}

  /***************************************************************************
    函数名称：advance
    功    能：构造最新视图，调用规则并预检本批派生效果。
    输入参数：context：执行环境；恢复输入未使用。
    返 回 值：完成、正常取消或内部故障。
    说    明：全部派生规格通过后才登记；不回滚前面已执行的兄弟行为。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    const auto alive = StatusSystem::IsAlive(state, actor_);
    if (!alive) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    if (!*alive) {
      return StepCompleted{};
    }
    try {
      const auto* rule = registry_.findRule(spec_.rule);
      if (!rule) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      const auto view = BuildReadView(state, registry_, actor_, targets_, hook_);
      if (!view) {
        return ActionFault{ActionFaultCode::StateInvariant};
      }
      const auto primitives = rule->evaluate(*view, spec_.arguments);
      if (primitives.size() > kMaxRuleEffects) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      std::vector<EffectSpec> effects;
      effects.reserve(primitives.size());
      for (const auto& primitive : primitives) {
        effects.emplace_back(primitive);
      }
      // 不再次传入注册表：派生结果只能经过基础效果解析路径。
      auto result = RuntimeEffectSystem::Resolve(effects, actor_, targets_,
                                                 nullptr, hook_);
      auto* actions = std::get_if<std::vector<std::unique_ptr<GameAction>>>(
          &result);
      if (!actions) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      for (auto& action : *actions) {
        context.scheduleFollowUp(std::move(action));
      }
      return StepCompleted{};
    } catch (...) {
      // 内容提供者抛出的异常不得逃逸到 UI 或网络调用者。
      return ActionFault{ActionFaultCode::InvalidEffect};
    }
  }

 private:
  CustomEffectSpec spec_;
  EntityId actor_;
  std::vector<EntityId> targets_;
  const ContentRegistry& registry_;
  std::optional<HookPoint> hook_;
};

/***************************************************************************
  类型名称：AutomaticCardSelectionAction
  功    能：在真实执行时调用房主自动选择规则。
  说    明：不读取 UI 或网络，不打开选择会话。
 ***************************************************************************/
class AutomaticCardSelectionAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：AutomaticCardSelectionAction
    功    能：保存可信规格和施放者。
    输入参数：actor、spec。
    返 回 值：无。
    说    明：不提前取候选。
   ***************************************************************************/
  AutomaticCardSelectionAction(EntityId actor, AutomaticCardSelectionSpec spec)
      : actor_(actor), spec_(std::move(spec)) {}

  /***************************************************************************
    函数名称：advance
    功    能：完成一次实际自动选择及可选移牌。
    输入参数：context、恢复输入（不使用）。
    返 回 值：完成、取消或内部故障。
    说    明：终局不追加效果；只操作施放者自己的牌区。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    for (const auto& player : state.players) {
      if (player.entity != actor_) continue;
      if (!player.isAlive()) return StepCompleted{};
      return ApplyAutomaticCardSelection(state, player.player, spec_) ==
                     ChoiceMoveResult::Moved
                 ? StepResult{StepCompleted{}}
                 : StepResult{ActionFault{ActionFaultCode::StateInvariant}};
    }
    return ActionFault{ActionFaultCode::StateInvariant};
  }
 private:
  EntityId actor_;
  AutomaticCardSelectionSpec spec_;
};

}  // namespace

/***************************************************************************
  函数名称：RuntimeEffectSystem::Resolve
  功    能：在不执行任何效果的情况下建立有序行为列表。
  输入参数：effects、actor、targets、registry、hook。
  返 回 值：待执行行为或 InvalidEffect。
  说    明：每个自定义请求独立占据一个行为位置；静态未知规则提前拒绝。
 ***************************************************************************/
EffectResolution RuntimeEffectSystem::Resolve(
    const std::vector<EffectSpec>& effects, EntityId actor,
    const std::vector<EntityId>& targets, const ContentRegistry* registry,
    std::optional<HookPoint> hook, bool allow_choice) {
  std::vector<std::unique_ptr<GameAction>> actions;
  for (std::size_t i = 0; i < effects.size(); ++i) {
    const auto& effect = effects[i];
    if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&effect)) {
      // P4.8C2 仅允许卡牌中紧邻的请求与移牌配对。
      // 消费步骤由请求行为的子计划执行，避免跨选择泄露旧结果。
      if (const auto* request = std::get_if<RequestChoiceSpec>(&primitive->effect)) {
        if (!allow_choice || hook || primitive->targets != TargetBinding::Actor ||
            !IsCardChoiceDomain(request->rule.domain) ||
            request->rule.minCount > request->rule.maxCount || i + 1 >= effects.size()) {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        const auto* next = std::get_if<PrimitiveEffectSpec>(&effects[i + 1]);
        const auto* move = next ? std::get_if<MoveChosenCardsSpec>(&next->effect) : nullptr;
        if (!move || next->targets != TargetBinding::ChoiceTargets ||
            (!move->selectOnly &&
             ((move->destination != CardZone::Discard &&
               move->destination != CardZone::Exhaust &&
               move->destination != CardZone::Draw && move->destination != CardZone::Hand) ||
              ChoiceSourceZone(request->rule.domain) == move->destination))) {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        actions.push_back(std::make_unique<RequestChoiceAction>(
            actor, request->rule,
            move->selectOnly ? std::nullopt : std::optional<CardZone>(move->destination),
            request->allowedDefinitions));
        ++i;
        continue;
      }
      if (const auto* automatic = std::get_if<AutomaticCardSelectionSpec>(
              &primitive->effect)) {
        if (hook || primitive->targets != TargetBinding::Actor ||
            !ValidAutomaticCardSelection(*automatic)) {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        actions.push_back(std::make_unique<AutomaticCardSelectionAction>(
            actor, *automatic));
        continue;
      }
      // 常规补牌数量只允许在指定轮初钩子修正；不允许卡牌直接修改。
      if (std::holds_alternative<AdjustNormalDrawSpec>(primitive->effect) &&
          hook != HookPoint::TurnStarting) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      if (hook && !SafeHookPrimitive(*primitive, *hook)) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      auto resolved = EffectResolver::Resolve({effect}, actor, targets, !hook.has_value());
      auto* batch = std::get_if<std::vector<std::unique_ptr<GameAction>>>(
          &resolved);
      if (!batch) {
        return std::get<ActionFault>(resolved);
      }
      for (auto& action : *batch) {
        actions.push_back(std::move(action));
      }
      continue;
    }
    const auto* custom = std::get_if<CustomEffectSpec>(&effect);
    if (!custom || !registry || custom->arguments.size() > kMaxRuleArguments) {
      return ActionFault{ActionFaultCode::InvalidEffect};
    }
    try {
      if (!registry->findRule(custom->rule)) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
    } catch (...) {
      return ActionFault{ActionFaultCode::InvalidEffect};
    }
    actions.push_back(std::make_unique<CustomRuleAction>(
        *custom, actor, targets, *registry, hook));
  }
  return EffectResolution{std::move(actions)};
}

}  // namespace cts::battle
