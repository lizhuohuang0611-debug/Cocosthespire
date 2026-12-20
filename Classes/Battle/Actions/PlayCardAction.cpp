/***************************************************************************
  文件名称：PlayCardAction.cpp
  功    能：实现扣费、移牌和效果链的登记。
  调用关系：执行器调用根行为 advance，再依次推进效果和内部收尾行为。
  说    明：正常收尾一定晚于所有效果及其派生行为；取消时普通收尾也被丢弃。
 ***************************************************************************/
#include "Battle/Actions/PlayCardAction.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

/***************************************************************************
  类型名称：FinishPlayCardAction
  功    能：执行普通出牌收尾。
  说    明：只在本 cpp 内可见；不会被外部模块创建。
 ***************************************************************************/
class FinishPlayCardAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：FinishPlayCardAction
    功    能：保存结算区的牌和目的区。
    输入参数：player/card：身份；destination：弃牌或消耗区。
    返 回 值：无。
    说    明：不立即移动。
   ***************************************************************************/
  FinishPlayCardAction(PlayerId player, CardInstanceId card,
                       CardZone destination)
      : player_(player), card_(card), destination_(destination) {}

  /***************************************************************************
    函数名称：advance
    功    能：将已完成所有效果的牌从结算区移走。
    输入参数：context：权威状态；恢复输入不用。
    返 回 值：完成或内部故障。
    说    明：此行为是效果列表的最后一个兄弟步骤。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    if (CardPileSystem::Move(context.state(), player_, card_,
                             CardZone::Resolving, destination_) !=
        CardMoveResult::Moved) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    return StepCompleted{};
  }

 private:
  PlayerId player_;
  CardInstanceId card_;
  CardZone destination_;
};

}  // namespace

/***************************************************************************
  函数名称：PlayCardAction::PlayCardAction
  功    能：保存已经准备好的出牌参数。
  输入参数：player/card/cost/destination/effects：身份、费用、目的区、效果。
  返 回 值：无。
  说    明：std::move 转移效果列表的独占所有权。
 ***************************************************************************/
PlayCardAction::PlayCardAction(
    PlayerId player, CardInstanceId card, int cost, CardZone destination,
    std::vector<std::unique_ptr<GameAction>> effects,
    std::unique_ptr<GameAction> after_finish)
    : player_(player), card_(card), cost_(cost), destination_(destination),
      effects_(std::move(effects)),
      after_finish_(std::move(after_finish)) {}

/***************************************************************************
  函数名称：PlayCardAction::advance
  功    能：将合法出牌变为已生效的根步骤。
  输入参数：context：当前战斗及后续计划；恢复输入不用。
  返 回 值：完成或内部故障。
  说    明：先登记局部后续计划，再移牌扣费；执行器只在根行为成功时提交计划。
 ***************************************************************************/
StepResult PlayCardAction::advance(ActionContext& context,
                                   const ResumeInput&) {
  auto& state = context.state();
  auto* player = state.findPlayer(player_);
  if (BattleLifecycle::IsClosed(state) ||
      state.phase != BattlePhase::PlayerAction || !player ||
      !player->isAlive() || player->ready || cost_ < 0 ||
      player->energy < cost_ ||
      (destination_ != CardZone::Discard &&
       destination_ != CardZone::Exhaust)) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }

  // 先分配收尾对象及登记计划。若分配失败，尚未扣费或移牌。
  auto finish = std::make_unique<FinishPlayCardAction>(
      player_, card_, destination_);
  for (auto& effect : effects_) {
    context.scheduleFollowUp(std::move(effect));
  }
  context.scheduleFollowUp(std::move(finish));
  if (after_finish_) context.scheduleFollowUp(std::move(after_finish_));

  // 在离手前获取实际位置，不能用实例 ID 推断手牌下标。
  const auto position = std::find(player->piles.hand.begin(),
                                  player->piles.hand.end(), card_);
  if (position == player->piles.hand.end()) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }
  const auto hand_index = static_cast<std::size_t>(
      std::distance(player->piles.hand.begin(), position));
  // 只有移牌成功才扣费；Move 会检查唯一归属及源区。
  if (CardPileSystem::Move(state, player_, card_, CardZone::Hand,
                           CardZone::Resolving) != CardMoveResult::Moved) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }
  player->energy -= cost_;
  ++player->roundHistory.cardsPlayed;
  ++player->battleHistory.cardsPlayed;
  player->resolvingCard = card_;
  player->resolvingHandIndex = hand_index;
  player->lastSelection.reset();
  player->paidEnergy = cost_;
  player->lastDrawn.clear();
  player->lastDrawnBeforeMutation.reset();
  player->lastDamage.reset();
  state.events.RecordCardPlayed(state, player_, card_, cost_);
  return StepCompleted{};
}

}  // namespace cts::battle
