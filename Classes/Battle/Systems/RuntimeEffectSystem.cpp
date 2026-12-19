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
  说    明：开战可以施加全体敌人状态；不允许钩子直接攻击、付血或要求选牌。
 ***************************************************************************/
bool SafeHookPrimitive(const PrimitiveEffectSpec& spec, HookPoint point) {
  if (point == HookPoint::BattleStarted && spec.targets == TargetBinding::AllLivingEnemies) {
    return std::holds_alternative<ApplyStatusSpec>(spec.effect);
  }
  return spec.targets == TargetBinding::Actor &&
         (std::holds_alternative<GainBlockSpec>(spec.effect) ||
          std::holds_alternative<DrawCardsSpec>(spec.effect) ||
          std::holds_alternative<ApplyStatusSpec>(spec.effect));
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
    view.combatants.push_back(MakeCombatant(player));
    if (player.entity == actor) {
      if (owner) {
        return std::nullopt;
      }
      owner = &player;
    }
  }
  for (const auto& enemy : state.enemies) {
    view.combatants.push_back(MakeCombatant(enemy));
  }
  if (!owner) {
    return std::nullopt;  // 本阶段只接入玩家卡牌和玩家钩子。
  }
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
            request->rule.domain != TargetDomain::OwnHand ||
            request->rule.minCount > request->rule.maxCount || i + 1 >= effects.size()) {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        const auto* next = std::get_if<PrimitiveEffectSpec>(&effects[i + 1]);
        const auto* move = next ? std::get_if<MoveChosenCardsSpec>(&next->effect) : nullptr;
        if (!move || next->targets != TargetBinding::ChoiceTargets ||
            (move->destination != CardZone::Discard &&
             move->destination != CardZone::Exhaust)) {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        actions.push_back(std::make_unique<RequestChoiceAction>(
            actor, request->rule, move->destination));
        ++i;
        continue;
      }
      if (hook && !SafeHookPrimitive(*primitive, *hook)) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      auto resolved = EffectResolver::Resolve({effect}, actor, targets);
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
