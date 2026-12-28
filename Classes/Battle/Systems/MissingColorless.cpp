/***************************************************************************
  文件名称：MissingColorless.cpp
  功    能：实现处理无色牌的特殊操作和触发条件。
  调用关系：CardTriggers、RuntimeEffectSystem 引用本文件的实现，
            主要使用 ActionContext、GainBlockAction、BattleLifecycle 中的声明。
  说    明：对应 MissingColorless.h 的接口，文件内辅助逻辑服务于处理无色牌的特殊操作和触发条件。
 ***************************************************************************/
#include "Battle/Systems/MissingColorless.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {
/***************************************************************************
  类型名称：Op
  功    能：为操作定义类型别名。
  说    明：对应 ColorlessOperation，用于战斗规则中的操作。
 ***************************************************************************/
using Op = ColorlessOperation;
/***************************************************************************
  类型名称：Pool
  功    能：为候选池定义类型别名。
  说    明：对应 ColorlessPool，用于战斗规则中的候选池。
 ***************************************************************************/
using Pool = ColorlessPool;
/***************************************************************************
  类型名称：Response
  功    能：为响应定义类型别名。
  说    明：对应 CardResponse，用于战斗规则中的响应。
 ***************************************************************************/
using Response = CardResponse;
/***************************************************************************
  类型名称：Timing
  功    能：为触发时机定义类型别名。
  说    明：对应 CardTiming，用于战斗规则中的触发时机。
 ***************************************************************************/
using Timing = CardTiming;

constexpr std::size_t kColorlessCount = 58;
constexpr std::size_t kDiscoveryCount = 3;
constexpr std::uint32_t kFirstDiscoveryOption = 0x70000000;
constexpr auto kInvalid = ActionFault{ActionFaultCode::InvalidEffect};
constexpr auto kStateFault = ActionFault{ActionFaultCode::StateInvariant};
constexpr auto kBadContinuation =
    ActionFault{ActionFaultCode::InvalidContinuation};

/***************************************************************************
  函数名称：Candidates
  功    能：筛选当前条件下可用的候选项。
  输入参数：state：战斗状态；player：玩家状态；registry：供查找定义和规则的内容注册表；
            source：操作来源；original：变换前的原始条目，默认为 {}。
  返 回 值：牌生成条目列表。
  说    明：处理过程中调用 registry.colorlessPool。
 ***************************************************************************/
std::vector<CardGenerationEntry> Candidates(const BattleState& state,
                                            const PlayerState& player,
                                            const ContentRegistry& registry,
                                            Pool source,
                                            CardDefinitionId original = {}) {
  auto pool = registry.colorlessPool(source, player.potionCharacter,
                                     state.players.size() > 1, original);
  if (source == Pool::Transform) {
    pool.erase(std::remove_if(pool.begin(), pool.end(),
                              [&](const auto& entry) {
                                return entry.definition == original ||
                                       entry.upgraded ||
                                       !ValidTransform({entry}, registry);
                              }),
               pool.end());
  }
  return pool;
}

/***************************************************************************
  函数名称：Generate
  功    能：生成战斗状态。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；
            registry：供查找定义和规则的内容注册表；source：操作来源；count：本次处理的数量；
            upgraded：是否使用升级形态，默认为 false。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：处理过程中调用 Candidates、CardMutationSystem::Generate。
 ***************************************************************************/
StepResult Generate(BattleState& state, PlayerState& player,
                    const ContentRegistry& registry, Pool source,
                    std::uint32_t count, bool upgraded = false) {
  auto pool = Candidates(state, player, registry, source);
  // 完整无色牌池是 58 种；缺失定义是装配错误，不重抽也不缩小概率分母。
  if (source == Pool::AllColorless && pool.size() != kColorlessCount)
    return kInvalid;
  if (pool.empty()) return StepCompleted{};
  if (upgraded) {
    // 先由内容按基础费用筛选，再升级这些候选；无升级形态不能伪造。
    pool.erase(std::remove_if(pool.begin(), pool.end(),
                              [&](const auto& entry) {
                                const auto* def =
                                    registry.findCard(entry.definition);
                                return !def || !def->upgraded;
                              }),
               pool.end());
    if (pool.empty()) return StepCompleted{};
    for (auto& entry : pool) entry.upgraded = true;
  }
  return CardMutationSystem::Generate(state, registry, {player.player},
                                      {std::move(pool), count})
             ? StepResult{StepCompleted{}}
             : StepResult{kInvalid};
}

/***************************************************************************
  函数名称：Selected
  功    能：计算卡牌实例编号中的选中。
  输入参数：state：战斗状态；player：玩家状态；domain：允许选择的目标范围；
            input：首次执行标记、选择结果或跳过标记。
  返 回 值：对应的卡牌实例编号指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
const CardInstanceId* Selected(const BattleState& state,
                               const PlayerState& player, TargetDomain domain,
                               const ResumeInput& input) {
  const auto* selection = std::get_if<ChoiceSelection>(&input);
  if (!selection || selection->battle != state.stamp.battle ||
      selection->owner != player.player ||
      selection->request == ChoiceRequestId{} ||
      selection->rule.domain != domain || selection->rule.minCount != 1 ||
      selection->rule.maxCount != 1 || selection->values.size() != 1)
    return nullptr;
  return std::get_if<CardInstanceId>(&selection->values.front());
}

/***************************************************************************
  类型名称：ColorlessAction
  功    能：封装无色牌所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者、规格、发现。
 ***************************************************************************/
class ColorlessAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ColorlessAction
    功    能：初始化 ColorlessAction 对象，接收施放者、目标、规格。
    输入参数：actor：发起效果的实体编号；target：实体编号；spec：待解释的效果规格；
              registry：供查找定义和规则的内容注册表。
    返 回 值：无。
    说    明：由 ColorlessAction 提供，使用当前实例的状态。
   ***************************************************************************/
  ColorlessAction(EntityId actor, EntityId target, ColorlessOperationSpec spec,
                  const ContentRegistry& registry)
      : actor_(actor), target_(target), spec_(spec), registry_(registry) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进无色牌的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；input：首次执行标记、选择结果或跳过标记。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、seat->isAlive。
   ***************************************************************************/
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto seat = std::find_if(
        state.players.begin(), state.players.end(),
        [&](const auto& player) { return player.entity == actor_; });
    if (seat == state.players.end()) return kStateFault;
    if (!seat->isAlive()) return StepCompleted{};
    switch (spec_.operation) {
      case Op::Discover:
        return Discover(state, *seat, input);
      case Op::RandomColorless:
        return Generate(state, *seat, registry_, Pool::AllColorless,
                        spec_.amount);
      case Op::Jackpot:
        return Generate(state, *seat, registry_, Pool::Jackpot, 3,
                        spec_.upgraded);
      case Op::DamageBlock: {
        // 每次重放都清空 playDamage。直接攻击先于此攻击附带的触发伤害写入；
        // 若重放的原目标已退场，不能从上一段或别的目标借用数值。
        const auto hit =
            std::find_if(seat->playDamage.begin(), seat->playDamage.end(),
                         [&](const auto& damage) {
                           return damage.kind == DamageKind::Attack &&
                                  damage.target == target_;
                         });
        if (hit == seat->playDamage.end()) return StepCompleted{};
        const auto effective =
            static_cast<std::int64_t>(hit->blockAbsorbed) + hit->hpLost;
        if (effective < 0 || effective > std::numeric_limits<int>::max())
          return kStateFault;
        if (effective)
          context.scheduleFollowUp(std::make_unique<GainBlockAction>(
              actor_, static_cast<int>(effective), true));
        return StepCompleted{};
      }
    }
    return kInvalid;
  }

 private:
  /***************************************************************************
    函数名称：Discover
    功    能：获取发现信息。
    输入参数：state：战斗状态，通过引用传入；seat：当前席位；input：首次执行标记、选择结果或跳过标记。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 Candidates、ValidGeneration、card_detail::RandomIndex。
   ***************************************************************************/
  StepResult Discover(BattleState& state, PlayerState& seat,
                      const ResumeInput& input) {
    constexpr TargetRule rule{TargetDomain::GeneratedCards, 1, 1};
    if (discovery_.empty()) {
      if (!std::holds_alternative<std::monostate>(input))
        return kBadContinuation;
      auto pool = Candidates(state, seat, registry_, Pool::Discovery);
      if (pool.size() < kDiscoveryCount) return StepCompleted{};
      if (!ValidGeneration({pool, 1}, registry_)) return kInvalid;
      auto random = seat.effectRandom;
      for (std::size_t i = 0; i < kDiscoveryCount; ++i) {
        const auto index = card_detail::RandomIndex(random, pool.size());
        const auto& entry = pool[index];
        if (entry.upgraded) return kInvalid;
        discovery_.push_back({CardInstanceId{kFirstDiscoveryOption + i},
                              entry.definition, false, 0});
        pool.erase(pool.begin() + index);
      }
      // 候选只有会话内的显示 ID；直到选中才造牌，不占用任何真实牌区或实例编号。
      seat.effectRandom = random;
      return WaitForChoice{seat.player, rule, std::nullopt, std::nullopt,
                           discovery_};
    }
    const auto* id = Selected(state, seat, rule.domain, input);
    if (!id) return kBadContinuation;
    const auto option =
        std::find_if(discovery_.begin(), discovery_.end(),
                     [&](const auto& card) { return card.id == *id; });
    if (option == discovery_.end()) return kBadContinuation;
    // 先应用零费修正，再生成事件中的实例视图。
    if (!CardMutationSystem::Generate(
            state, registry_, {seat.player}, {{{option->definition, false}}, 1},
            CardMutationSystem::GeneratedModifier::FreeThisTurn))
      return kInvalid;
    return StepCompleted{};
  }

  EntityId actor_, target_;
  ColorlessOperationSpec spec_;
  const ContentRegistry& registry_;
  std::vector<CardView> discovery_;
};

/***************************************************************************
  类型名称：EntropyChoice
  功    能：封装随机选择所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、请求。
 ***************************************************************************/
class EntropyChoice final : public GameAction {
 public:
  /***************************************************************************
    函数名称：EntropyChoice
    功    能：初始化 EntropyChoice 对象，接收持有者。
    输入参数：owner：玩家身份。
    返 回 值：无。
    说    明：由 EntropyChoice 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit EntropyChoice(PlayerId owner) : owner_(owner) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进随机选择的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；input：首次执行标记、选择结果或跳过标记。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
   ***************************************************************************/
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* owner = state.findPlayer(owner_);
    if (!owner || !state.content) return kStateFault;
    if (!owner->isAlive()) return StepCompleted{};
    const auto& registry = *state.content;
    constexpr TargetRule rule{TargetDomain::OwnHand, 1, 1};
    if (!requested_) {
      if (!std::holds_alternative<std::monostate>(input))
        return kBadContinuation;
      std::vector<CardInstanceId> eligible;
      for (const auto id : owner->piles.hand) {
        const auto* card = ChoiceSourceCard(state, owner_, id, CardZone::Hand);
        if (!card) return kStateFault;
        const auto* definition = registry.findCard(card->definition);
        if (!definition || (card->upgraded && !definition->upgraded))
          return kStateFault;
        const auto& form =
            card->upgraded ? *definition->upgraded : definition->base;
        if (!form.deckBound && !form.battleOnly &&
            !Candidates(state, *owner, registry, Pool::Transform,
                        card->definition)
                 .empty())
          eligible.push_back(id);
      }
      if (eligible.empty()) return StepCompleted{};
      requested_ = true;
      return WaitForChoice{owner_, rule, std::nullopt, std::move(eligible)};
    }
    if (std::holds_alternative<ChoiceSkipped>(input)) return StepCompleted{};
    const auto* selected = Selected(state, *owner, rule.domain, input);
    if (!selected) return kBadContinuation;
    const auto* card =
        ChoiceSourceCard(state, owner_, *selected, CardZone::Hand);
    if (!card) return kStateFault;
    auto replacements =
        Candidates(state, *owner, registry, Pool::Transform, card->definition);
    if (replacements.empty()) return StepCompleted{};
    auto random = owner->effectRandom;
    const auto pick =
        replacements[card_detail::RandomIndex(random, replacements.size())];
    // 不覆盖外层的选择结果。变牌统一保留同一个实例位置并冻结实抽历史，重置卡面修饰。
    if (!card_detail::FreezeHistory(state, *owner, registry))
      return kStateFault;
    auto savedSelection = std::move(owner->lastSelection);
    owner->lastSelection =
        CardSelectionRecord{CardZone::Hand, std::nullopt, {*selected}};
    const bool transformed =
        CardMutationSystem::Transform(state, registry, owner_, {pick});
    owner->lastSelection = std::move(savedSelection);
    if (!transformed) return kInvalid;
    owner->effectRandom = random;
    return StepCompleted{};
  }

 private:
  PlayerId owner_;
  bool requested_ = false;
};
}  // namespace

/***************************************************************************
  函数名称：MakeColorlessOperation
  功    能：构造无色牌操作。
  输入参数：actor：发起效果的实体编号；targets：按选择顺序提供的目标集合；spec：待解释的效果规格；
            registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象，无法构造时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeColorlessOperation(
    EntityId actor, const std::vector<EntityId>& targets,
    const ColorlessOperationSpec& spec, const ContentRegistry& registry) {
  switch (spec.operation) {
    case Op::Discover:
      if (!targets.empty() || spec.amount || spec.upgraded) return nullptr;
      break;
    case Op::RandomColorless:
      if (!targets.empty() || (spec.amount != 1 && spec.amount != 2) ||
          spec.upgraded)
        return nullptr;
      break;
    case Op::DamageBlock:
      if (targets.size() != 1 || targets.front() == actor || spec.amount ||
          spec.upgraded)
        return nullptr;
      break;
    case Op::Jackpot:
      if (targets.size() != 1 || targets.front() == actor || spec.amount)
        return nullptr;
      break;
    default:
      return nullptr;
  }
  return std::make_unique<ColorlessAction>(
      actor, targets.empty() ? EntityId{} : targets.front(), spec, registry);
}

/***************************************************************************
  函数名称：ValidColorlessTrigger
  功    能：检查无色牌触发器是否合法。
  输入参数：spec：待解释的效果规格。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool ValidColorlessTrigger(const CardTriggerSpec& spec) {
  if (spec.amount != 1 || spec.interval != 1 || spec.delay || spec.once ||
      spec.thisTurn || spec.growth ||
      spec.generated.definition != CardDefinitionId{} ||
      spec.generated.upgraded)
    return false;
  switch (spec.response) {
    case Response::Magnetism:
      return spec.timing == Timing::TurnStart &&
             spec.filter == CardClass::Other;
    case Response::Calamity:
      return spec.timing == Timing::Played && spec.filter == CardClass::Attack;
    case Response::Entropy:
      return spec.timing == Timing::AfterDraw &&
             spec.filter == CardClass::Other;
    default:
      return false;
  }
}

/***************************************************************************
  函数名称：RunColorlessTrigger
  功    能：执行无色牌触发器。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态，通过引用传入；
            spec：待解释的效果规格。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、player.isAlive。
 ***************************************************************************/
StepResult RunColorlessTrigger(ActionContext& context, PlayerState& player,
                               const CardTriggerSpec& spec) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  if (!player.isAlive()) return StepCompleted{};
  if (!state.content || !ValidColorlessTrigger(spec)) return kInvalid;
  switch (spec.response) {
    case Response::Magnetism:
      return Generate(state, player, *state.content, Pool::AllColorless, 1);
    case Response::Calamity:
      return Generate(state, player, *state.content, Pool::Attacks, 1);
    case Response::Entropy:
      context.scheduleFollowUp(std::make_unique<EntropyChoice>(player.player));
      return StepCompleted{};
    default:
      return kInvalid;
  }
}

}  // namespace cts::battle
