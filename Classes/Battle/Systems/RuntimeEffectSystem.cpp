/***************************************************************************
  文件名称：RuntimeEffectSystem.cpp
  功    能：实现根据运行时状态解析效果并构造后续行为。
  调用关系：出牌和钩子入口准备行为，执行器推进内部CustomRuleAction。
  说    明：不引入全局上下文；规则不可直接获得BattleState或ActionContext。
 ***************************************************************************/
#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Battle/Systems/PotionSystem.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ChoiceActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/AdvancedAttack.h"
#include "Battle/Systems/AutoPlaySystem.h"
#include "Battle/Systems/PileOperations.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/MissingColorless.h"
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
  输入参数：spec：基础规格；point：当前处理位置。
  返 回 值：允许则true。
  说    明：用于战斗规则中的根据运行时状态解析效果并构造后续行为。
 ***************************************************************************/
bool SafeHookPrimitive(const PrimitiveEffectSpec& spec, HookPoint point) {
  if (point == HookPoint::BattleStarted &&
      spec.targets == TargetBinding::AllLivingEnemies &&
      std::holds_alternative<ApplyStatusSpec>(spec.effect))
    return true;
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
  返 回 值：独立CombatantView。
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
  输入参数：state：战斗状态；registry：供查找定义和规则的内容注册表；actor：发起效果的实体编号；
            targets：按选择顺序提供的目标集合；hook：当前触发的钩子。
  返 回 值：有效视图或nullopt。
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
  for (const auto& player : state.players)
    view.teamExhausted += player.battleHistory.cardsExhausted;
  // 仅当本次牌仍在 Resolving 时暴露支付和实例。CardResolved 属于后置触发。
  if (owner->resolvingCard &&
      std::find(owner->piles.resolving.begin(), owner->piles.resolving.end(),
                *owner->resolvingCard) != owner->piles.resolving.end()) {
    view.resolvingCard = owner->resolvingCard;
    view.paidEnergy = owner->paidEnergy;
    view.xValue = owner->xValue;
    view.playDamage = owner->playDamage;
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
    const auto& form =
        instance->upgraded ? *definition->upgraded : definition->base;
    if (form.energyCost < 0 ||
        std::any_of(
            view.ownHand.begin(), view.ownHand.end(),
            [id](const auto& card) { return card.id == id; })) {
      return std::nullopt;
    }
    view.ownHand.push_back(CardCostSystem::Project(
        *instance, form,
        CardCostSystem::Quote(*owner, *instance, form, &state)));
  }
  // 各区都读取同一实际报价；抽入或变化前冻结的历史不随费用变动。
  const auto read_pile = [&](const auto& ids, std::vector<CardView>& output) {
    for (const auto id : ids) {
      const auto it =
          std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                       [id](const auto& c) { return c.id == id; });
      if (it == state.cardInstances.end() || it->owner != owner->player)
        return false;
      const auto* def = registry.findCard(it->definition);
      if (!def || def->id != it->definition || (it->upgraded && !def->upgraded))
        return false;
      const auto& form = it->upgraded ? *def->upgraded : def->base;
      output.push_back(CardCostSystem::Project(
          *it, form, CardCostSystem::Quote(*owner, *it, form, &state)));
    }
    return true;
  };
  if (!read_pile(owner->piles.draw, view.ownDraw) ||
      !read_pile(owner->piles.discard, view.ownDiscard) ||
      !read_pile(owner->piles.exhaust, view.ownExhaust))
    return std::nullopt;
  if (owner->lastDrawnBeforeMutation) {
    view.lastDrawnCards = *owner->lastDrawnBeforeMutation;
  } else if (!read_pile(owner->lastDrawn, view.lastDrawnCards)) {
    return std::nullopt;
  }
  if (view.resolvingCard && owner->lastSelection) {
    const auto& record = *owner->lastSelection;
    CardSelectionReadResult result{record.source, record.destination, {}};
    if (record.viewsBeforeMutation) {
      result.cards = *record.viewsBeforeMutation;
    } else if (!read_pile(record.cards, result.cards)) {
      return std::nullopt;
    }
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
    输入参数：spec：待解释的效果规格；actor：发起效果的实体编号；targets：按选择顺序提供的目标集合；
              registry：供查找定义和规则的内容注册表；hook：当前触发的钩子；
              card_attack：是否按卡牌攻击处理；card_modifier：是否应用卡牌修正。
    返 回 值：无。
    说    明：参数按值保存；注册表由开战装配方保证整场有效。
   ***************************************************************************/
  CustomRuleAction(CustomEffectSpec spec, EntityId actor,
                   std::vector<EntityId> targets,
                   const ContentRegistry& registry,
                   std::optional<HookPoint> hook, bool card_attack,
                   bool card_modifier)
      : spec_(std::move(spec)),
        actor_(actor),
        targets_(std::move(targets)),
        registry_(registry),
        hook_(hook),
        card_attack_(card_attack),
        card_modifier_(card_modifier) {}

  /***************************************************************************
    函数名称：advance
    功    能：构造最新视图，调用规则并预检本批派生效果。
    输入参数：context：执行环境；未命名的恢复输入：本步不读取选择结果。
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
      const auto view =
          BuildReadView(state, registry_, actor_, targets_, hook_);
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
      // effects 仅由 PrimitiveEffectSpec 组成，不可能递归自定义规则。
      // 造牌规格需要可信注册表验证新定义；仍禁止通过此路径开启选择请求。
      auto result = RuntimeEffectSystem::Resolve(effects, actor_, targets_,
                                                 &registry_, hook_, false,
                                                 card_attack_, card_modifier_);
      auto* actions =
          std::get_if<std::vector<std::unique_ptr<GameAction>>>(&result);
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
  bool card_attack_, card_modifier_;
};

/***************************************************************************
  类型名称：AutomaticCardSelectionAction
  功    能：在真实执行时调用房主自动选择规则。
  说    明：不读取UI或网络，不打开选择会话。
 ***************************************************************************/
class AutomaticCardSelectionAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：AutomaticCardSelectionAction
    功    能：保存可信规格和施放者。
    输入参数：actor：发起效果的实体编号；spec：待解释的效果规格。
    返 回 值：无。
    说    明：不提前取候选。
   ***************************************************************************/
  AutomaticCardSelectionAction(EntityId actor, AutomaticCardSelectionSpec spec)
      : actor_(actor), spec_(std::move(spec)) {}

  /***************************************************************************
    函数名称：advance
    功    能：完成一次实际自动选择及可选移牌。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或内部故障。
    说    明：终局不追加效果；只操作施放者自己的牌区。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    for (auto& player : state.players) {
      if (player.entity != actor_) continue;
      if (!player.isAlive()) return StepCompleted{};
      if (ApplyAutomaticCardSelection(state, player.player, spec_) !=
          ChoiceMoveResult::Moved)
        return ActionFault{ActionFaultCode::StateInvariant};
      OnSelectionMoved(context, player);
      return StepCompleted{};
    }
    return ActionFault{ActionFaultCode::StateInvariant};
  }

 private:
  EntityId actor_;
  AutomaticCardSelectionSpec spec_;
};

/***************************************************************************
  类型名称：CardMutationAction
  功    能：在权威结算点调用造牌、复制或变牌规则。
  说    明：生成可面向全体存活玩家；复制和变化仅操作本人实例。
 ***************************************************************************/
class CardMutationAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：CardMutationAction
    功    能：按值保存规格与目标绑定，借用整场有效的可信注册表。
    输入参数：actor：发起效果的实体编号；spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
    返 回 值：无。
    说    明：构造时不生成实例或消耗随机数。
   ***************************************************************************/
  CardMutationAction(EntityId actor, PrimitiveEffectSpec spec,
                     const ContentRegistry& registry)
      : actor_(actor), spec_(std::move(spec)), registry_(registry) {}

  /***************************************************************************
    函数名称：advance
    功    能：按真实存活席位执行完整批次。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或内部故障。
    说    明：任何批处理失败停止原链，不伪造抽牌或移牌事件。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    const PlayerState* owner = nullptr;
    for (const auto& player : state.players) {
      if (player.entity != actor_) continue;
      if (owner) return ActionFault{ActionFaultCode::StateInvariant};
      owner = &player;
    }
    if (!owner) return ActionFault{ActionFaultCode::StateInvariant};
    if (!owner->isAlive()) return StepCompleted{};
    bool ok = false;
    if (const auto* generate = std::get_if<GenerateCardsSpec>(&spec_.effect)) {
      std::vector<PlayerId> owners;
      if (spec_.targets == TargetBinding::AllLivingPlayers) {
        for (const auto& player : state.players) {
          if (player.isAlive()) owners.push_back(player.player);
        }
      } else {
        owners.push_back(owner->player);
      }
      ok = CardMutationSystem::Generate(state, registry_, owners, *generate);
    } else if (const auto* copy = std::get_if<CopyCardsSpec>(&spec_.effect)) {
      ok = CardMutationSystem::Copy(state, registry_, owner->player, *copy);
    } else if (const auto* change =
                   std::get_if<TransformSelectedCardsSpec>(&spec_.effect)) {
      ok = CardMutationSystem::Transform(state, registry_, owner->player,
                                         *change);
    }
    return ok ? StepResult{StepCompleted{}}
              : StepResult{ActionFault{ActionFaultCode::InvalidEffect}};
  }

 private:
  EntityId actor_;
  PrimitiveEffectSpec spec_;
  const ContentRegistry& registry_;
};

/***************************************************************************
  类型名称：GeneratePotionAction
  功    能：封装生成药水所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者、葡萄酒。
 ***************************************************************************/
class GeneratePotionAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：GeneratePotionAction
    功    能：初始化 GeneratePotionAction 对象，接收施放者、葡萄酒。
    输入参数：actor：发起效果的实体编号；wine：是否葡萄酒。
    返 回 值：无。
    说    明：由 GeneratePotionAction 提供，使用当前实例的状态。
   ***************************************************************************/
  GeneratePotionAction(EntityId actor, bool wine)
      : actor_(actor), wine_(wine) {}
  /***************************************************************************
    函数名称：advance
    功    能：推进生成药水的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、PotionSystem::Generate。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    for (auto& player : state.players)
      if (player.entity == actor_) {
        if (PotionSystem::Generate(state, player, wine_))
          return StepCompleted{};
        break;
      }
    return ActionFault{ActionFaultCode::InvalidEffect};
  }

 private:
  EntityId actor_;
  bool wine_;
};
}  // namespace

/***************************************************************************
  函数名称：RuntimeEffectSystem::Resolve
  功    能：在不执行任何效果的情况下建立有序行为列表。
  输入参数：effects：按声明顺序排列的效果；actor：发起效果的实体编号；targets：按选择顺序提供的目标集合；
            registry：供查找定义和规则的内容注册表；hook：当前触发的钩子；
            allow_choice：是否允许选择；card_attack：是否按卡牌攻击处理；
            card_modifier：是否应用卡牌修正；
            actor_status_source：施放者状态的来源实体。
  返 回 值：待执行行为或InvalidEffect。
  说    明：每个自定义请求独立占据一个行为位置；静态未知规则提前拒绝。
 ***************************************************************************/
EffectResolution RuntimeEffectSystem::Resolve(
    const std::vector<EffectSpec>& effects, EntityId actor,
    const std::vector<EntityId>& targets, const ContentRegistry* registry,
    std::optional<HookPoint> hook, bool allow_choice, bool card_attack,
    bool card_modifier, std::optional<EntityId> actor_status_source) {
  std::vector<std::unique_ptr<GameAction>> actions;
  for (std::size_t i = 0; i < effects.size(); ++i) {
    const auto& effect = effects[i];
    if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&effect)) {
      // P4.8C2 仅允许卡牌中紧邻的请求与移牌配对。
      // 消费步骤由请求行为的子计划执行，避免跨选择泄露旧结果。
      if (const auto* request =
              std::get_if<RequestChoiceSpec>(&primitive->effect)) {
        if (!allow_choice || hook ||
            primitive->targets != TargetBinding::Actor ||
            !ChoiceSourceZone(request->rule.domain) ||
            request->rule.minCount > request->rule.maxCount ||
            i + 1 >= effects.size()) {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        const auto* next = std::get_if<PrimitiveEffectSpec>(&effects[i + 1]);
        const auto* move =
            next ? std::get_if<MoveChosenCardsSpec>(&next->effect) : nullptr;
        if (!move || next->targets != TargetBinding::ChoiceTargets ||
            (!move->selectOnly &&
             ((move->destination != CardZone::Discard &&
               move->destination != CardZone::Exhaust &&
               move->destination != CardZone::Draw &&
               move->destination != CardZone::Hand) ||
              ChoiceSourceZone(request->rule.domain) == move->destination))) {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        const auto* later =
            i + 2 < effects.size()
                ? std::get_if<PrimitiveEffectSpec>(&effects[i + 2])
                : nullptr;
        const auto* pile =
            later ? std::get_if<PileOperationSpec>(&later->effect) : nullptr;
        const bool copying = move->selectOnly && pile &&
                             pile->operation == PileOperation::Nightmare;
        actions.push_back(std::make_unique<RequestChoiceAction>(
            actor, request->rule,
            move->selectOnly ? std::nullopt
                             : std::optional<CardZone>(move->destination),
            request->allowedDefinitions, std::nullopt, copying));
        ++i;
        continue;
      }
      if (const auto* automatic =
              std::get_if<AutomaticCardSelectionSpec>(&primitive->effect)) {
        if (hook || primitive->targets != TargetBinding::Actor ||
            !ValidAutomaticCardSelection(*automatic)) {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        actions.push_back(
            std::make_unique<AutomaticCardSelectionAction>(actor, *automatic));
        continue;
      }
      // 新增牌效仍须先通过完整规格预检，不允许传统遗物钩子绕过安全白名单。
      const auto& value = primitive->effect;
      if (const auto* operation = std::get_if<ColorlessOperationSpec>(&value)) {
        if (!registry || hook || !allow_choice ||
            primitive->targets != TargetBinding::Actor)
          return ActionFault{ActionFaultCode::InvalidEffect};
        auto action =
            MakeColorlessOperation(actor, targets, *operation, *registry);
        if (!action) return ActionFault{ActionFaultCode::InvalidEffect};
        actions.push_back(std::move(action));
        continue;
      }
      if (const auto* potion = std::get_if<GeneratePotionSpec>(&value)) {
        if (hook || !registry || primitive->targets != TargetBinding::Actor)
          return ActionFault{ActionFaultCode::InvalidEffect};
        actions.push_back(
            std::make_unique<GeneratePotionAction>(actor, potion->wine));
        continue;
      }
      if (std::holds_alternative<RepeatedAttackSpec>(value) ||
          std::holds_alternative<ClearBlockSpec>(value) ||
          std::holds_alternative<TriggerPoisonSpec>(value)) {
        auto action =
            MakeAdvancedAttack(actor, targets, *primitive, card_attack);
        if (hook || !action) return ActionFault{ActionFaultCode::InvalidEffect};
        actions.push_back(std::move(action));
        continue;
      }
      if (const auto* pile = std::get_if<PileOperationSpec>(&value)) {
        const bool eventFetch = hook == HookPoint::AfterNormalDraw &&
                                pile->operation == PileOperation::FetchSkills;
        if (!registry || (!eventFetch && (hook || !allow_choice)) ||
            primitive->targets != TargetBinding::Actor)
          return ActionFault{ActionFaultCode::InvalidEffect};
        if (pile->operation == PileOperation::Bottom ||
            pile->operation == PileOperation::Nightmare) {
          const auto* prev =
              i >= 2 ? std::get_if<PrimitiveEffectSpec>(&effects[i - 2])
                     : nullptr;
          const auto* req =
              prev ? std::get_if<RequestChoiceSpec>(&prev->effect) : nullptr;
          const auto* moved =
              i ? std::get_if<PrimitiveEffectSpec>(&effects[i - 1]) : nullptr;
          const auto* move =
              moved ? std::get_if<MoveChosenCardsSpec>(&moved->effect)
                    : nullptr;
          if (!req || req->rule.domain != TargetDomain::OwnHand || !move ||
              !move->selectOnly ||
              req->rule.maxCount > CardPiles::kMaxHandSize ||
              (pile->operation == PileOperation::Nightmare &&
               (req->rule.minCount != 1 || req->rule.maxCount != 1)))
            return ActionFault{ActionFaultCode::InvalidEffect};
        }
        auto action = MakePileOperation(actor, *pile, *registry);
        if (!action) return ActionFault{ActionFaultCode::InvalidEffect};
        actions.push_back(std::move(action));
        continue;
      }
      if (const auto* auto_play = std::get_if<AutoPlaySpec>(&value)) {
        if (!registry || hook || !allow_choice ||
            primitive->targets != TargetBinding::Actor ||
            auto_play->count > 128 || (!auto_play->useX && !auto_play->count))
          return ActionFault{ActionFaultCode::InvalidEffect};
        actions.push_back(MakeAutoPlayAction(actor, *auto_play, *registry));
        continue;
      }
      if (std::holds_alternative<CardTriggerSpec>(value) ||
          std::holds_alternative<ModifyCardsSpec>(value) ||
          std::holds_alternative<ShuffleDiscardSpec>(value) ||
          std::holds_alternative<WeakenXSpec>(value)) {
        const auto* trigger = std::get_if<CardTriggerSpec>(&value);
        const bool eventTrigger =
            trigger && primitive->targets == TargetBinding::Actor &&
            ((hook == HookPoint::BattleStarted && trigger->once &&
              trigger->interval == 1 && !trigger->delay &&
              trigger->amount == 2 &&
              ((trigger->timing == CardTiming::Shuffled &&
                trigger->response == CardResponse::Draw) ||
               (trigger->timing == CardTiming::PaidFixedCard &&
                trigger->response == CardResponse::Energy))) ||
             (hook == HookPoint::TurnStarting &&
              trigger->timing == CardTiming::Immediate &&
              trigger->response == CardResponse::ReplayFirstAttack &&
              trigger->amount == 1));
        if (!registry || (!eventTrigger && (hook || !allow_choice)))
          return ActionFault{ActionFaultCode::InvalidEffect};
        auto action = MakeCardRuleAction(actor, targets, *primitive, *registry);
        if (!action) return ActionFault{ActionFaultCode::InvalidEffect};
        actions.push_back(std::move(action));
        continue;
      }
      // P8-G：结构预检只检查显式定义身份/形态，不递归展开造牌目标。
      const auto* generate = std::get_if<GenerateCardsSpec>(&primitive->effect);
      const auto* copy = std::get_if<CopyCardsSpec>(&primitive->effect);
      const auto* change =
          std::get_if<TransformSelectedCardsSpec>(&primitive->effect);
      if (generate || copy || change) {
        // 开战/补牌后仅可向本人发一张显式获准的确切卡牌形态。
        if (hook) {
          if (!registry || !generate ||
              primitive->targets != TargetBinding::Actor ||
              generate->destination != CardZone::Hand ||
              generate->randomPosition || generate->count != 1 ||
              generate->pool.size() != 1)
            return ActionFault{ActionFaultCode::InvalidEffect};
          const auto entry = generate->pool.front();
          const auto* def = registry->findCard(entry.definition);
          if (!def || (entry.upgraded && !def->upgraded))
            return ActionFault{ActionFaultCode::InvalidEffect};
          const auto& form = entry.upgraded ? *def->upgraded : def->base;
          if (!((*hook == HookPoint::AfterNormalDraw && !entry.upgraded &&
                 form.afterDrawGeneration) ||
                (*hook == HookPoint::BattleStarted &&
                 form.battleStartGeneration)))
            return ActionFault{ActionFaultCode::InvalidEffect};
        }
        if (!registry ||
            (primitive->targets != TargetBinding::Actor &&
             !(generate &&
               primitive->targets == TargetBinding::AllLivingPlayers)) ||
            (generate &&
             (!ValidGeneration(*generate, *registry) ||
              (primitive->targets == TargetBinding::AllLivingPlayers &&
               generate->count > 64))) ||
            (copy && !ValidCopy(*copy)) ||
            (change && !ValidTransform(*change, *registry))) {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        actions.push_back(
            std::make_unique<CardMutationAction>(actor, *primitive, *registry));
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
      auto resolved = EffectResolver::Resolve(
          {effect}, actor, targets, !hook.has_value() && card_modifier,
          card_attack, actor_status_source);
      auto* batch =
          std::get_if<std::vector<std::unique_ptr<GameAction>>>(&resolved);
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
        *custom, actor, targets, *registry, hook, card_attack, card_modifier));
  }
  return EffectResolution{std::move(actions)};
}

}  // namespace cts::battle
