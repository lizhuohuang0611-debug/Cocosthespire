/***************************************************************************
  文件名称：PileOperations.cpp
  功    能：实现将牌堆操作规格转换为战斗行为。
  调用关系：CardTriggers、RuntimeEffectSystem、PileCardsTests 引用本文件的实现，
            主要使用 ActionContext、ChoiceActions、BattleLifecycle 中的声明。
  说    明：对应 PileOperations.h 的接口，文件内辅助逻辑服务于将牌堆操作规格转换为战斗行为。
 ***************************************************************************/
#include "Battle/Systems/PileOperations.h"

#include <algorithm>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ChoiceActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {
/***************************************************************************
  类型名称：Op
  功    能：为操作定义类型别名。
  说    明：对应 PileOperation，用于战斗规则中的操作。
 ***************************************************************************/
using Op = PileOperation;
/***************************************************************************
  类型名称：Ids
  功    能：为编号集合定义类型别名。
  说    明：对应 std::vector<CardInstanceId>，用于战斗规则中的编号集合。
 ***************************************************************************/
using Ids = std::vector<CardInstanceId>;

// 定义池使用稳定 ID 顺序。只验证引用，不递归展开候选的效果（天选也能取回天选）。
/***************************************************************************
  函数名称：Valid
  功    能：检查是否合法。
  输入参数：spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 ids->begin、ids->end、registry.findCard。
 ***************************************************************************/
bool Valid(const PileOperationSpec& spec, const ContentRegistry& registry) {
  const bool generate = spec.operation == Op::GenerateAttack;
  if (!generate && !spec.multiplayer.empty()) return false;
  if (!generate && spec.operation != Op::FetchRare && !spec.allowed.empty())
    return false;
  switch (spec.operation) {
    case Op::Bottom:
      return spec.amount == 0;
    case Op::CopyTop:
    case Op::ReturnAttack:
    case Op::FetchSkills:
      return spec.amount == 1;
    case Op::FetchAttacks:
    case Op::SampleDraw:
    case Op::Nightmare:
      return spec.amount > 0 && spec.amount <= 128;
    case Op::FetchRare:
    case Op::GenerateAttack:
      break;
    default:
      return false;
  }
  if (spec.amount != (generate ? 1 : 0) || spec.allowed.empty() ||
      spec.allowed.size() > 4096 ||
      spec.multiplayer.size() >= spec.allowed.size())
    return false;
  for (const auto* ids : {&spec.allowed, &spec.multiplayer}) {
    if (!std::is_sorted(ids->begin(), ids->end()) ||
        std::adjacent_find(ids->begin(), ids->end()) != ids->end())
      return false;
  }
  if (!std::includes(spec.allowed.begin(), spec.allowed.end(),
                     spec.multiplayer.begin(), spec.multiplayer.end()))
    return false;
  for (const auto id : spec.allowed) {
    const auto* def = registry.findCard(id);
    if (!def || def->id != id ||
        (generate &&
         (def->base.cardClass != CardClass::Attack || def->base.unplayable)))
      return false;
  }
  return true;
}

// 只打乱候选副本的前 count 项，不改变实际牌堆；同定义的不同 ID 各占一个位置。
/***************************************************************************
  函数名称：Sample
  功    能：采样编号集合。
  输入参数：ids：待处理的标识集合；random：用于候选抽取的随机源；count：本次处理的数量。
  返 回 值：无。
  说    明：处理过程中调用 card_detail::RandomIndex、ids.resize。
 ***************************************************************************/
void Sample(Ids& ids, std::mt19937_64& random, std::size_t count) {
  count = std::min(count, ids.size());
  for (std::size_t i = 0; i < count; ++i) {
    const auto index = i + card_detail::RandomIndex(random, ids.size() - i);
    std::swap(ids[i], ids[index]);
  }
  ids.resize(count);
}

/***************************************************************************
  函数名称：SelectedHand
  功    能：选中手牌。
  输入参数：player：玩家状态。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的将牌堆操作规格转换为战斗行为。
 ***************************************************************************/
bool SelectedHand(const PlayerState& player) {
  return player.lastSelection &&
         player.lastSelection->source == CardZone::Hand &&
         !player.lastSelection->destination;
}

/***************************************************************************
  函数名称：Bottom
  功    能：底部。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；
            registry：供查找定义和规则的内容注册表。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 SelectedHand、CardCostSystem::Modify、CardPileSystem::Move。
 ***************************************************************************/
bool Bottom(BattleState& state, PlayerState& player,
            const ContentRegistry& registry) {
  if (!SelectedHand(player)) return false;
  // 以真实仅选结果修改固定费实例，费用系统同时冻结选择前卡面并排除 X 和禁打牌。
  if (!CardCostSystem::Modify(state, player.entity,
                              {CardSet::LastSelection, CardChange::CostFree,
                               ChangeDuration::NextPlay},
                              registry))
    return false;
  auto& draw = player.piles.draw;
  for (const auto id : player.lastSelection->cards) {
    if (CardPileSystem::Move(state, player.player, id, CardZone::Hand,
                             CardZone::Draw, false) != CardMoveResult::Moved)
      return false;
    // back 是堆顶。依次把刚放入的牌移到最底，原堆抽完后先抽到第一张所选牌。
    std::rotate(draw.begin(), draw.end() - 1, draw.end());
  }
  player.lastSelection->destination = CardZone::Draw;
  return true;
}

/***************************************************************************
  函数名称：Fetch
  功    能：读取。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；spec：待解释的效果规格；
            registry：供查找定义和规则的内容注册表。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pile.rbegin、pile.rend、ChoiceSourceCard。
 ***************************************************************************/
bool Fetch(BattleState& state, PlayerState& player,
           const PileOperationSpec& spec, const ContentRegistry& registry) {
  const bool returning = spec.operation == Op::ReturnAttack;
  const auto source = returning ? CardZone::Discard : CardZone::Draw;
  auto& pile = returning ? player.piles.discard : player.piles.draw;
  Ids ids;
  // 天选按原堆从顶到底检索。按牌型检索则先筛选真实实例，再无放回抽样。
  const auto kind =
      spec.operation == Op::FetchSkills ? CardClass::Skill : CardClass::Attack;
  for (auto it = pile.rbegin(); it != pile.rend(); ++it) {
    const auto* card = ChoiceSourceCard(state, player.player, *it, source);
    if (!card) return false;
    const auto* def = registry.findCard(card->definition);
    if (!def || def->id != card->definition ||
        (card->upgraded && !def->upgraded))
      return false;
    const auto& form = card->upgraded ? *def->upgraded : def->base;
    if (spec.operation == Op::FetchRare
            ? std::binary_search(spec.allowed.begin(), spec.allowed.end(),
                                 card->definition)
            : form.cardClass == kind)
      ids.push_back(*it);
  }
  if (ids.empty()) return true;
  if (spec.operation != Op::FetchRare)
    Sample(ids, player.effectRandom, spec.amount);
  if (returning) {
    // 轮初的自动选择不能覆盖外层选择；只升级本次确实命中的弃牌实例。
    if (!card_detail::FreezeHistory(state, player, registry)) return false;
    auto saved = std::move(player.lastSelection);
    player.lastSelection = CardSelectionRecord{source, std::nullopt, ids};
    if (!CardCostSystem::Modify(state, player.entity,
                                {CardSet::LastSelection, CardChange::Upgrade,
                                 ChangeDuration::Battle},
                                registry))
      return false;
    player.lastSelection = std::move(saved);
  }
  for (const auto id : ids) {
    const auto to = player.piles.hand.size() == CardPiles::kMaxHandSize
                        ? CardZone::Discard
                        : CardZone::Hand;
    if (source == to) {
      // 弃牌返手时若手满，升级后的原牌仍归弃牌堆末尾，不虚构一次入手或弃牌。
      const auto pos = std::find(pile.begin(), pile.end(), id);
      if (pos == pile.end()) return false;
      std::rotate(pos, pos + 1, pile.end());
    } else if (CardPileSystem::Move(state, player.player, id, source, to,
                                    false) != CardMoveResult::Moved)
      return false;
  }
  return true;
}

// 两种复制都只保留定义和本场升级，不固化仅本轮升级，也不继承费用、重放等修饰。
/***************************************************************************
  函数名称：Snapshot
  功    能：快照卡牌实例。
  输入参数：card：卡牌实例。
  返 回 值：牌生成条目。
  说    明：用于战斗规则中的将牌堆操作规格转换为战斗行为。
 ***************************************************************************/
CardGenerationEntry Snapshot(const CardInstance& card) {
  return {card.definition, card.upgraded && !card.upgradeTurn};
}

/***************************************************************************
  函数名称：Generate
  功    能：生成。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；spec：待解释的效果规格；
            registry：供查找定义和规则的内容注册表。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ChoiceSourceCard、CardPileSystem::IsDeckBound、Snapshot。
 ***************************************************************************/
bool Generate(BattleState& state, PlayerState& player,
              const PileOperationSpec& spec, const ContentRegistry& registry) {
  GenerateCardsSpec generate;
  if (spec.operation == Op::CopyTop) {
    if (player.piles.draw.empty()) return true;
    const auto* top = ChoiceSourceCard(
        state, player.player, player.piles.draw.back(), CardZone::Draw);
    if (!top) return false;
    if (CardPileSystem::IsDeckBound(state, *top)) return true;
    generate.pool.push_back(Snapshot(*top));
    generate.inky = top->inky;
  } else {
    for (const auto id : spec.allowed) {
      if (state.players.size() == 1 &&
          std::binary_search(spec.multiplayer.begin(), spec.multiplayer.end(),
                             id))
        continue;
      generate.pool.push_back({id, false});
    }
  }
  // 创建实例时同时将修正写入公开的卡牌视图。
  /***************************************************************************
    类型名称：Modifier
    功    能：为修正定义类型别名。
    说    明：对应 CardMutationSystem::GeneratedModifier，用于战斗规则中的修正。
   ***************************************************************************/
  using Modifier = CardMutationSystem::GeneratedModifier;
  return CardMutationSystem::Generate(
      state, registry, {player.player}, generate,
      spec.operation == Op::CopyTop ? Modifier::ExhaustOnPlay
                                    : Modifier::FreeThisTurn);
}

/***************************************************************************
  类型名称：PileAction
  功    能：封装牌堆所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者、规格。
 ***************************************************************************/
class PileAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PileAction
    功    能：初始化 PileAction 对象，接收施放者、规格、注册表。
    输入参数：actor：发起效果的实体编号；spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
    返 回 值：无。
    说    明：由 PileAction 提供，使用当前实例的状态。
   ***************************************************************************/
  PileAction(EntityId actor, const PileOperationSpec& spec,
             const ContentRegistry& registry)
      : actor_(actor), spec_(spec), registry_(registry) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进牌堆的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    const auto invalid = ActionFault{ActionFaultCode::StateInvariant};
    PlayerState* player = nullptr;
    for (auto& seat : state.players) {
      if (seat.entity != actor_) continue;
      if (player) return invalid;
      player = &seat;
    }
    if (!player || state.findPlayer(player->player) != player ||
        player->piles.hand.size() > CardPiles::kMaxHandSize)
      return invalid;
    if (!player->isAlive()) return StepCompleted{};

    switch (spec_.operation) {
      case Op::SampleDraw: {
        auto ids = player->piles.draw;
        const auto count = static_cast<std::size_t>(spec_.amount);
        if (ids.size() > count) Sample(ids, player->effectRandom, count);
        // 交给正式选择会话生成并复核候选；拒绝回应时不重抽，也不公开原堆顺序。
        const auto to = player->piles.hand.size() == CardPiles::kMaxHandSize
                            ? CardZone::Discard
                            : CardZone::Hand;
        context.scheduleFollowUp(std::make_unique<RequestChoiceAction>(
            actor_, TargetRule{TargetDomain::OwnDraw, 1, 1}, to, std::nullopt,
            std::move(ids)));
        break;
      }
      case Op::Nightmare: {
        if (!SelectedHand(*player)) return invalid;
        const auto& ids = player->lastSelection->cards;
        if (ids.empty()) break;
        if (ids.size() != 1) return invalid;
        const auto* selected = ChoiceSourceCard(state, player->player,
                                                ids.front(), CardZone::Hand);
        if (!selected) return invalid;
        if (CardPileSystem::IsDeckBound(state, *selected)) break;
        CardTriggerSpec delayed{CardTiming::TurnStart, CardResponse::Generate,
                                spec_.amount};
        delayed.delay = 1;
        delayed.once = true;
        delayed.generated = Snapshot(*selected);
        delayed.generatedInky = selected->inky;
        auto action = MakeCardRuleAction(
            actor_, {}, {TargetBinding::Actor, delayed}, registry_);
        if (!action) return ActionFault{ActionFaultCode::InvalidEffect};
        context.scheduleFollowUp(std::move(action));
        break;
      }
      case Op::CopyTop:
      case Op::GenerateAttack:
        if (!Generate(state, *player, spec_, registry_)) return invalid;
        break;
      case Op::Bottom:
      case Op::FetchAttacks:
      case Op::FetchSkills:
      case Op::FetchRare:
      case Op::ReturnAttack: {
        // 本批只可能在手、抽、弃之间转移；失败时不提交部分移动、事件或随机数。
        BattleState staged = state;
        auto& seat = *staged.findPlayer(player->player);
        if (spec_.operation == Op::Bottom
                ? !Bottom(staged, seat, registry_)
                : !Fetch(staged, seat, spec_, registry_))
          return invalid;
        using std::swap;
        swap(state.events, staged.events);
        swap(state.cardInstances, staged.cardInstances);
        swap(player->piles, seat.piles);
        swap(player->effectRandom, seat.effectRandom);
        swap(player->lastSelection, seat.lastSelection);
        swap(player->lastDrawnBeforeMutation, seat.lastDrawnBeforeMutation);
        break;
      }
    }
    return StepCompleted{};
  }

 private:
  EntityId actor_;
  PileOperationSpec spec_;
  const ContentRegistry& registry_;
};
}  // namespace

/***************************************************************************
  函数名称：MakePileOperation
  功    能：构造牌堆操作。
  输入参数：actor：发起效果的实体编号；spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象，无法构造时返回 nullptr。
  说    明：处理过程中调用 Valid。
 ***************************************************************************/
std::unique_ptr<GameAction> MakePileOperation(EntityId actor,
                                              const PileOperationSpec& spec,
                                              const ContentRegistry& registry) {
  if (!Valid(spec, registry)) return nullptr;
  return std::make_unique<PileAction>(actor, spec, registry);
}
}  // namespace cts::battle
