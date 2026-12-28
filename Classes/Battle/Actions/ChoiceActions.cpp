/***************************************************************************
  文件名称：ChoiceActions.cpp
  功    能：实现在需要玩家选择时挂起行为并接收恢复输入。
  调用关系：ActionExecutor多态推进RequestChoiceAction及其子行为。
  说    明：合法回应先验证，再移动；无候选跳过这对效果。
 ***************************************************************************/
#include "Battle/Actions/ChoiceActions.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardTriggers.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {
/***************************************************************************
  类型名称：MoveChosenCardsAction
  功    能：消费已经验证的选择值，按声明顺序移动手牌。
  说    明：只由匹配的RequestChoiceAction创建；不接受外部命令。
 ***************************************************************************/
class MoveChosenCardsAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：MoveChosenCardsAction
    功    能：保存回应与去向。
    输入参数：selection：已校验选择；destination：移动后的目标牌区。
    返 回 值：无。
    说    明：按值持有，避免悬空。
   ***************************************************************************/
  MoveChosenCardsAction(ChoiceSelection selection, CardZone destination)
      : selection_(std::move(selection)), destination_(destination) {}
  /***************************************************************************
    函数名称：advance
    功    能：调用批量牌区移动规则。
    输入参数：context：真实战斗；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成或故障。
    说    明：失败不继续后续效果。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    if (BattleLifecycle::IsClosed(context.state())) return StepCancelChain{};
    auto& state = context.state();
    auto* owner = state.findPlayer(selection_.owner);
    const auto source = ChoiceSourceZone(selection_.rule.domain);
    if (!owner || !source) return ActionFault{ActionFaultCode::StateInvariant};
    CardSelectionRecord record{*source, destination_, {}};
    for (const auto& value : selection_.values) {
      const auto* id = std::get_if<CardInstanceId>(&value);
      if (!id) return ActionFault{ActionFaultCode::InvalidContinuation};
      record.cards.push_back(*id);
    }
    if (MoveSelectedHandCards(state, selection_, destination_) !=
        ChoiceMoveResult::Moved) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    owner->lastSelection = std::move(record);
    OnSelectionMoved(context, *owner);
    return StepCompleted{};
  }

 private:
  ChoiceSelection selection_;
  CardZone destination_;
};
}  // namespace

/***************************************************************************
  函数名称：RequestChoiceAction::RequestChoiceAction
  功    能：保存参数。
  输入参数：actor：发起效果的实体编号；rule：限制候选和选择数量的规则；destination：移动后的目标牌区；
            allowed_definitions：允许出现的卡牌定义集合；
            allowed_instances：允许选择的实例集合；
            exclude_deck_bound：是否排除绑定永久牌组的牌。
  返 回 值：无。
  说    明：候选到执行时才生成。
 ***************************************************************************/
RequestChoiceAction::RequestChoiceAction(
    EntityId actor, TargetRule rule, std::optional<CardZone> destination,
    std::optional<std::vector<CardDefinitionId>> allowed_definitions,
    std::optional<std::vector<CardInstanceId>> allowed_instances,
    bool exclude_deck_bound)
    : actor_(actor),
      rule_(rule),
      destination_(destination),
      allowed_definitions_(std::move(allowed_definitions)),
      allowed_instances_(std::move(allowed_instances)),
      exclude_deck_bound_(exclude_deck_bound ||
                          destination == CardZone::Exhaust) {}

/***************************************************************************
  函数名称：RequestChoiceAction::advance
  功    能：先请求，后恢复。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；input：首次执行标记、选择结果或跳过标记。
  返 回 值：等待、完成或故障。
  说    明：跳过标记不产生移牌，合法回应只生成一次移牌。
 ***************************************************************************/
StepResult RequestChoiceAction::advance(ActionContext& context,
                                        const ResumeInput& input) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  if (!requested_) {
    if (!std::holds_alternative<std::monostate>(input)) {
      return ActionFault{ActionFaultCode::InvalidContinuation};
    }
    PlayerState* actor = nullptr;
    for (auto& player : state.players) {
      if (player.entity != actor_) continue;
      if (actor) return ActionFault{ActionFaultCode::StateInvariant};
      actor = &player;
    }
    if (!actor || !actor->isAlive()) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    owner_ = actor->player;
    const auto source = ChoiceSourceZone(rule_.domain);
    if (!source) return ActionFault{ActionFaultCode::InvalidEffect};
    // 无候选、满手、选 0 张均为本组空结果，不能读到上一组。
    actor->lastSelection = CardSelectionRecord{*source, destination_, {}};
    if (destination_ == CardZone::Hand) {
      if (actor->piles.hand.size() > CardPiles::kMaxHandSize)
        return ActionFault{ActionFaultCode::StateInvariant};
      const auto space = CardPiles::kMaxHandSize - actor->piles.hand.size();
      if (space < rule_.minCount || space == 0) return StepCompleted{};
      rule_.maxCount = static_cast<std::uint8_t>(
          std::min<std::size_t>(rule_.maxCount, space));
    }
    requested_ = true;
    return WaitForChoice{owner_,
                         rule_,
                         std::move(allowed_definitions_),
                         std::move(allowed_instances_),
                         {},
                         exclude_deck_bound_};
  }
  if (std::holds_alternative<ChoiceSkipped>(input)) return StepCompleted{};
  const auto* selection = std::get_if<ChoiceSelection>(&input);
  if (!selection || selection->owner != owner_ ||
      selection->battle != state.stamp.battle ||
      selection->rule.domain != rule_.domain ||
      selection->rule.minCount != rule_.minCount ||
      selection->rule.maxCount != rule_.maxCount) {
    return ActionFault{ActionFaultCode::InvalidContinuation};
  }
  if (!selection->values.empty()) {
    if (destination_) {
      context.scheduleFollowUp(
          std::make_unique<MoveChosenCardsAction>(*selection, *destination_));
    } else {
      auto* owner = state.findPlayer(owner_);
      const auto source = ChoiceSourceZone(rule_.domain);
      if (!owner || !source)
        return ActionFault{ActionFaultCode::StateInvariant};
      CardSelectionRecord record{*source, std::nullopt, {}};
      for (const auto& value : selection->values) {
        const auto* id = std::get_if<CardInstanceId>(&value);
        if (!id) return ActionFault{ActionFaultCode::InvalidContinuation};
        record.cards.push_back(*id);
      }
      owner->lastSelection = std::move(record);
    }
  }
  return StepCompleted{};
}
}  // namespace cts::battle
