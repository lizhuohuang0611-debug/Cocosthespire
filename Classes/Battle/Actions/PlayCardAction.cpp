/***************************************************************************
  文件名称：PlayCardAction.cpp
  功    能：实现组织单次出牌的扣费、效果执行和归堆。
  调用关系：PlayCardSystem、BattleEventTests 引用本文件的实现，
            主要使用 ActionContext、ActionExecutor、BattleLifecycle 中的声明。
  说    明：对应 PlayCardAction.h 的接口，文件内辅助逻辑服务于组织单次出牌的扣费、效果执行和归堆。
 ***************************************************************************/
#include "Battle/Actions/PlayCardAction.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <utility>
#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/BossMechanics.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Battle/Systems/EnemyCards.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

// 自动子牌可在选牌中挂起。只保存外层读视图的临时输入，不回滚实际资源、历史或随机流。
/***************************************************************************
  类型名称：RestoreParentPlay
  功    能：封装恢复父级出牌所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、执行、牌。
 ***************************************************************************/
class RestoreParentPlay final : public ActionFinalizer {
 public:
  /***************************************************************************
    函数名称：RestoreParentPlay
    功    能：初始化 RestoreParentPlay 对象，接收p。
    输入参数：p：玩家状态参数。
    返 回 值：无。
    说    明：由 RestoreParentPlay 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit RestoreParentPlay(PlayerState& p)
      : owner(p.player),
        execution(p.executionNumber),
        card(p.resolvingCard),
        index(p.resolvingHandIndex),
        kind(p.resolvingClass),
        paid(p.paidEnergy),
        x(p.xValue),
        selection(std::move(p.lastSelection)),
        drawn(std::move(p.lastDrawn)),
        before(std::move(p.lastDrawnBeforeMutation)),
        damage(p.lastDamage),
        hits(std::move(p.playDamage)) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进恢复父级出牌的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 Restore、context.state。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    if (!Restore(context.state()))
      return ActionFault{ActionFaultCode::StateInvariant};
    return StepCompleted{};
  }

  /***************************************************************************
    函数名称：cancel
    功    能：计算取消结果中的取消。
    输入参数：state：战斗状态，通过引用传入。
    返 回 值：取消结果。
    说    明：处理过程中调用 Restore、BattleLifecycle::IsClosed、state.findPlayer。
   ***************************************************************************/
  CancelResult cancel(BattleState& state) override {
    if (!Restore(state)) return CancelResult::Fault;
    // 轮初自动出牌付血退场时，保留存活队友的回合准备；终局则始终逐层清理。
    if (!card && !BattleLifecycle::IsClosed(state) &&
        !state.findPlayer(owner)->isAlive()) {
      return CancelResult::ResumeParent;
    }
    return CancelResult::Unwind;
  }

 private:
  /***************************************************************************
    函数名称：Restore
    功    能：恢复。
    输入参数：state：战斗状态，通过引用传入。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 state.findPlayer、player->isAlive。
   ***************************************************************************/
  bool Restore(BattleState& state) {
    auto* player = state.findPlayer(owner);
    if (!player) return false;
    if (!player->isAlive()) return true;
    auto& p = *player;
    // 多层自动打出可能已经移除被选过或抽过的能力牌。不能把失效 ID 交回父牌。
    const auto gone = [&](CardInstanceId id) {
      return std::none_of(state.cardInstances.begin(),
                          state.cardInstances.end(),
                          [id](const auto& c) { return c.id == id; });
    };
    // 实时修饰只接收仍存在的 ID；冻结的卡面须保留整组（如弃掉的奇巧能力也计入弃牌数）。
    drawn.erase(std::remove_if(drawn.begin(), drawn.end(), gone), drawn.end());
    if (selection) {
      auto& ids = selection->cards;
      ids.erase(std::remove_if(ids.begin(), ids.end(), gone), ids.end());
    }
    p.executionNumber = execution;
    p.resolvingCard = card;
    p.resolvingHandIndex = index;
    p.resolvingClass = kind;
    p.paidEnergy = paid;
    p.xValue = x;
    p.lastSelection = std::move(selection);
    p.lastDrawn = std::move(drawn);
    p.lastDrawnBeforeMutation = std::move(before);
    p.lastDamage = damage;
    p.playDamage = std::move(hits);
    return true;
  }

  PlayerId owner;
  std::uint64_t execution;
  std::optional<CardInstanceId> card;
  std::optional<std::size_t> index;
  CardClass kind;
  int paid, x;
  std::optional<CardSelectionRecord> selection;
  std::vector<CardInstanceId> drawn;
  std::optional<std::vector<CardView>> before;
  std::optional<DamageReadResult> damage;
  std::vector<DamageReadResult> hits;
};

// 原牌只有一个收尾，位于所有执行及其子计划之后。取消时只做归宿，不再触发消耗等效果。
/***************************************************************************
  类型名称：FinishPlayCardAction
  功    能：封装结束出牌牌所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存玩家、牌、去向。
 ***************************************************************************/
class FinishPlayCardAction final : public ActionFinalizer {
 public:
  /***************************************************************************
    函数名称：FinishPlayCardAction
    功    能：初始化 FinishPlayCardAction 对象，接收玩家、牌、去向。
    输入参数：player：玩家身份；card：卡牌实例编号；destination：移动后的目标牌区；power：是否能力。
    返 回 值：无。
    说    明：由 FinishPlayCardAction 提供，使用当前实例的状态。
   ***************************************************************************/
  FinishPlayCardAction(PlayerId player, CardInstanceId card,
                       CardZone destination, bool power)
      : player_(player),
        card_(card),
        destination_(destination),
        power_(power) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进结束出牌牌的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 Finish、context.state。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    if (!Finish(context.state(), &context))
      return ActionFault{ActionFaultCode::StateInvariant};
    return StepCompleted{};
  }

  /***************************************************************************
    函数名称：cancel
    功    能：在行为链取消时处理已登记的收尾。
    输入参数：state：战斗状态，通过引用传入。
    返 回 值：继续向外取消、恢复父计划或报告故障的处理结果。
    说    明：处理过程中调用 Finish。
   ***************************************************************************/
  CancelResult cancel(BattleState& state) override {
    return Finish(state, nullptr) ? CancelResult::Unwind : CancelResult::Fault;
  }

 private:
  /***************************************************************************
    函数名称：Finish
    功    能：结束。
    输入参数：state：战斗状态，通过引用传入；context：当前行为访问状态及登记后续效果的上下文。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 state.findPlayer、player->isAlive、resolving.pop_back。
   ***************************************************************************/
  bool Finish(BattleState& state, ActionContext* context) {
    auto* player = state.findPlayer(player_);
    if (!player) return false;
    player->executionNumber = 0;
    player->resolvingClass = CardClass::Other;
    if (!player->isAlive()) {
      // 死亡处理已经移除了本人的全部实例，不能恢复任一层临时出牌上下文。
      player->resolvingCard.reset();
      player->paidEnergy = player->xValue = 0;
      player->playDamage.clear();
      return true;
    }
    auto& resolving = player->piles.resolving;
    if (player->resolvingCard != card_ || resolving.empty() ||
        resolving.back() != card_) {
      return false;
    }
    auto& cards = state.cardInstances;
    const auto it = std::find_if(cards.begin(), cards.end(),
                                 [&](const auto& c) { return c.id == card_; });
    if (it == cards.end() || it->owner != player_) return false;
    if (power_ && !it->exhaustOnPlay) {
      // 普通能力直接退场；若实例被明确赋予消耗（如剑鞘打击的副本），仍按该标记归宿。
      resolving.pop_back();
      cards.erase(it);
    } else {
      // 消耗标记可在结算中获得；终局取消只清理牌区，不再执行怀旧置顶。
      auto to = destination_;
      if (it->exhaustOnPlay) to = CardZone::Exhaust;
      if (to == CardZone::Draw &&
          (!context || BattleLifecycle::IsClosed(state)))
        to = CardZone::Discard;
      if (CardPileSystem::Move(state, player_, card_, CardZone::Resolving,
                               to) != CardMoveResult::Moved)
        return false;
      if (context && to == CardZone::Exhaust)
        OnCardExhausted(*context, player->entity, card_);
    }
    player->resolvingCard.reset();
    player->resolvingHandIndex.reset();
    player->lastSelection.reset();
    player->paidEnergy = player->xValue = 0;
    return true;
  }

  PlayerId player_;
  CardInstanceId card_;
  CardZone destination_;
  bool power_;
};

/***************************************************************************
  类型名称：ReplayAction
  功    能：封装回放所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存玩家、牌、选项。
 ***************************************************************************/
class ReplayAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ReplayAction
    功    能：初始化 ReplayAction 对象，接收玩家、牌、选项。
    输入参数：player：玩家身份；card：卡牌实例编号；options：本次操作的可选设置。
    返 回 值：无。
    说    明：由 ReplayAction 提供，使用当前实例的状态。
   ***************************************************************************/
  ReplayAction(PlayerId player, CardInstanceId card, PlayCardOptions options)
      : player_(player), card_(card), options_(std::move(options)) {}
  /***************************************************************************
    函数名称：advance
    功    能：推进回放的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：覆写基类的 advance 接口。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override;

 private:
  PlayerId player_;
  CardInstanceId card_;
  PlayCardOptions options_;
};

// 每次实际执行时才更新计数；在此之前战斗可能已经结束，不能预记整组次数。
/***************************************************************************
  函数名称：BeginExecution
  功    能：开始执行。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态，通过引用传入；
            card：卡牌实例编号；paid：已支付；options：本次操作的可选设置；
            effects：按声明顺序排列的效果，按值移交所有权。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 EventRelicRuntime::OnCardExecutionStarted、context.events、context.state。
 ***************************************************************************/
bool BeginExecution(ActionContext& context, PlayerState& player,
                    CardInstanceId card, int paid, PlayCardOptions options,
                    std::vector<std::unique_ptr<GameAction>> effects) {
  player.paidEnergy = paid;
  player.resolvingClass = options.kind;
  player.lastSelection.reset();
  player.lastDrawn.clear();
  player.lastDrawnBeforeMutation.reset();
  player.lastDamage.reset();
  player.playDamage.clear();
  for (auto* history : {&player.roundHistory, &player.battleHistory}) {
    ++history->cardsPlayed;
    switch (options.kind) {
      case CardClass::Attack:
        ++history->attacksPlayed;
        break;
      case CardClass::Skill:
        ++history->skillsPlayed;
        break;
      case CardClass::Power:
        ++history->powersPlayed;
        break;
      case CardClass::Other:
        break;
    }
  }
  player.executionNumber = player.battleHistory.cardsPlayed;
  EventRelicRuntime::OnCardExecutionStarted(context, player, card,
                                            options.kind);
  if (options.kind == CardClass::Attack) {
    if (player.attackDexterity > 0) player.attackDexterity = 0;
    if (player.roundHistory.attacksPlayed == 3)
      player.thirdAttackExecution = player.executionNumber;
  }
  context.events().RecordCardPlayed(context.state(), player.player, card, paid);
  if (!BossMechanics::RecordCardPlay(context.state(), options.kind) ||
      !EnemyReactions::RecordCardPlay(context.state(), card))
    return false;
  for (auto& effect : effects) context.scheduleFollowUp(std::move(effect));
  if (!player.triggers.empty()) {
    context.scheduleFollowUp(
        MakePlayedTrigger(player.entity, options.kind, card));
  }
  EventRelicRuntime::QueueCardExecutionFinished(context, player, options.kind);
  if (options.repeats > 0) {
    --options.repeats;
    context.scheduleFollowUp(std::make_unique<ReplayAction>(
        player.player, card, std::move(options)));
  }
  return true;
}

/***************************************************************************
  函数名称：ReplayAction::advance
  功    能：推进回放的当前步骤。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
 ***************************************************************************/
StepResult ReplayAction::advance(ActionContext& context, const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  auto* player = state.findPlayer(player_);
  if (!player) return ActionFault{ActionFaultCode::StateInvariant};
  if (!player->isAlive()) return StepCancelChain{};
  if (player->resolvingCard != card_)
    return ActionFault{ActionFaultCode::StateInvariant};
  // 不再校验首次目标的存活，也不重新选敌。各基础行为跳过死亡目标，独立效果照常执行。
  auto result = RuntimeEffectSystem::Resolve(
      options_.replayEffects, player->entity, options_.targets,
      options_.registry, std::nullopt, true,
      options_.kind == CardClass::Attack);
  auto* effects =
      std::get_if<std::vector<std::unique_ptr<GameAction>>>(&result);
  if (!effects) return ActionFault{ActionFaultCode::InvalidEffect};
  if (!BeginExecution(context, *player, card_, 0, std::move(options_),
                      std::move(*effects)))
    return ActionFault{ActionFaultCode::InvalidEffect};
  return StepCompleted{};
}

}  // namespace

/***************************************************************************
  函数名称：PlayCardAction::PlayCardAction
  功    能：初始化 PlayCardAction 对象，接收玩家、牌、费用。
  输入参数：player：玩家身份；card：卡牌实例编号；cost：本次所需的费用；destination：移动后的目标牌区；
            effects：按声明顺序排列的效果，按值移交所有权；after_finish：结算完成后的处理，
            按值移交所有权；options：本次操作的可选设置。
  返 回 值：无。
  说    明：由 PlayCardAction 提供，使用当前实例的状态。
 ***************************************************************************/
PlayCardAction::PlayCardAction(PlayerId player, CardInstanceId card, int cost,
                               CardZone destination,
                               std::vector<std::unique_ptr<GameAction>> effects,
                               std::unique_ptr<GameAction> after_finish,
                               PlayCardOptions options)
    : player_(player),
      card_(card),
      cost_(cost),
      destination_(destination),
      effects_(std::move(effects)),
      after_finish_(std::move(after_finish)),
      options_(std::move(options)) {}

/***************************************************************************
  函数名称：PlayCardAction::advance
  功    能：推进出牌牌的当前步骤。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：处理过程中调用 context.state、state.findPlayer、options_.automaticFrom.value_or。
 ***************************************************************************/
StepResult PlayCardAction::advance(ActionContext& context, const ResumeInput&) {
  auto& state = context.state();
  auto* player = state.findPlayer(player_);
  const bool automatic = options_.automaticFrom.has_value();
  const auto source = options_.automaticFrom.value_or(CardZone::Hand);
  if (!player || !player->isAlive() || BattleLifecycle::IsClosed(state) ||
      cost_ < 0 || player->energy < cost_ || (automatic && cost_ != 0) ||
      (!automatic &&
       (player->ready || state.phase != BattlePhase::PlayerAction)) ||
      (destination_ != CardZone::Discard &&
       destination_ != CardZone::Exhaust)) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }

  std::optional<std::size_t> index;
  if (source == CardZone::Hand) {
    const auto& hand = player->piles.hand;
    const auto pos = std::find(hand.begin(), hand.end(), card_);
    if (pos == hand.end()) return ActionFault{ActionFaultCode::StateInvariant};
    index = static_cast<std::size_t>(std::distance(hand.begin(), pos));
  } else if (source == CardZone::Draw) {
    const auto& draw = player->piles.draw;
    if (draw.empty() || draw.back() != card_)
      return ActionFault{ActionFaultCode::StateInvariant};
  }
  // 父牌暂停期间子牌可能升级、变化或移除实例；保留选择/抽牌时的卡面。
  if (automatic &&
      (!options_.registry ||
       !card_detail::FreezeHistory(state, *player, *options_.registry))) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }
  const auto infection =
      index ? EnemyCards::CaptureInfection(state, *player, *index)
            : EnemyCards::HandInfection{};
  if (CardPileSystem::Move(state, player_, card_, source,
                           CardZone::Resolving) != CardMoveResult::Moved)
    return ActionFault{ActionFaultCode::StateInvariant};

  // 以离手/入结算顺序占用本轮首次资格，不能被先收尾的子牌抢走。消耗仍占用资格。
  if (player->returnFirstCard &&
      player->returnedCardRound != state.stamp.round &&
      (options_.kind == CardClass::Attack ||
       options_.kind == CardClass::Skill)) {
    player->returnedCardRound = state.stamp.round;
    if (destination_ == CardZone::Discard) destination_ = CardZone::Draw;
  }
  auto finish = std::make_unique<FinishPlayCardAction>(
      player_, card_, destination_, options_.kind == CardClass::Power);
  std::unique_ptr<RestoreParentPlay> restore;
  if (automatic) restore = std::make_unique<RestoreParentPlay>(*player);
  auto instance =
      std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                   [&](const auto& c) { return c.id == card_; });
  CardCostSystem::Paid(*instance);
  if (options_.kind == CardClass::Attack) {
    if (player->replayAttacks > 0) --player->replayAttacks;
    player->replayFirstAttack = false;
    if (!options_.xCost && player->freeAttacks > 0) --player->freeAttacks;
  } else if (options_.kind == CardClass::Skill) {
    // 谋划专家只改变此次真正打出的实例，并将已获得的本轮奇巧延长到战斗结束。
    if (player->slySkills) {
      instance->sly = true;
      instance->slyTurn = false;
    }
    if (player->replaySkills > 0) --player->replaySkills;
    if (!options_.xCost && player->freeSkills > 0) --player->freeSkills;
  }
  player->potionNextCardReplays = 0;
  player->resolvingCard = card_;
  player->resolvingHandIndex = index;
  player->xValue = options_.xCost ? player->energy : 0;
  const int beforeEnergy = player->energy;
  player->energy -= cost_;
  EventRelicRuntime::OnEnergyPaid(context, *player, beforeEnergy,
                                  player->energy);
  EnemyCards::ScheduleInfection(context, player_, infection);
  const bool paidFixed = !automatic && !options_.xCost && cost_ >= 2;
  if (!BeginExecution(context, *player, card_, cost_, std::move(options_),
                      std::move(effects_)))
    return ActionFault{ActionFaultCode::InvalidEffect};
  context.scheduleFollowUp(std::move(finish));
  if (paidFixed)
    context.scheduleFollowUp(MakePaidFixedCardTrigger(player->entity));
  // 完成消耗等归堆派生效果后才恢复父牌，子牌触发的抽牌不能覆盖父牌的历史。
  if (restore) context.scheduleFollowUp(std::move(restore));
  if (after_finish_) context.scheduleFollowUp(std::move(after_finish_));
  return StepCompleted{};
}

}  // namespace cts::battle
