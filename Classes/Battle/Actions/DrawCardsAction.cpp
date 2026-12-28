/***************************************************************************
  文件名称：DrawCardsAction.cpp
  功    能：实现推进抽牌请求并安排洗牌及溢出处理。
  调用关系：EffectResolver创建根抽牌动作；执行器推进，动作登记下一步。
  说    明：抽一张或溢出一张后剩余减一；洗牌不减少请求，且必须先于续接行为执行。
 ***************************************************************************/

#include "Battle/Actions/DrawCardsAction.h"

#include <memory>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ReshuffleAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Model/BattleState.h"

namespace cts::battle {

/***************************************************************************
  函数名称：DrawCardsAction::DrawCardsAction
  功    能：初始化请求。
  输入参数：actor：施放者实体；remaining：待抽数量；normal_draw：是否常规抽牌；
            continuation：是否续执行；until_hand_full：是否直到手牌已满。
  返 回 值：无。
  说    明：行为对象只保存值，不保存容器指针。
 ***************************************************************************/
DrawCardsAction::DrawCardsAction(EntityId actor, std::uint32_t remaining,
                                 bool normal_draw, bool continuation,
                                 bool until_hand_full)
    : actor_(actor),
      normal_draw_(normal_draw),
      continuation_(continuation),
      until_hand_full_(until_hand_full),
      remaining_(remaining) {}

/***************************************************************************
  函数名称：DrawCardsAction::advance
  功    能：推进一张牌或安排一次洗牌后续接。
  输入参数：context：执行器提供的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成或内部故障。
  说    明：续接是新的行为对象，当前对象完成即销毁；不重复扣费或解析整张牌。
 ***************************************************************************/
StepResult DrawCardsAction::advance(ActionContext& context,
                                    const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) {
    return StepCompleted{};
  }

  // EffectResolver 传入 EntityId；牌区系统使用 PlayerId。
  // 在执行时完成映射，而不是保留创建时的玩家指针。
  PlayerState* owner = nullptr;
  for (auto& player : state.players) {
    if (player.entity == actor_) {
      if (owner) {
        return ActionFault{ActionFaultCode::StateInvariant};
      }
      owner = &player;
    }
  }
  if (!owner) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }
  if (!continuation_) {
    owner->lastDrawn.clear();
    owner->lastDrawnBeforeMutation.reset();
  }
  if (remaining_ == 0 ||
      (owner->noDrawRound && owner->noDrawRound == state.stamp.round))
    return StepCompleted{};
  const auto player = owner->player;
  const bool allow_overflow = !normal_draw_ && !until_hand_full_;
  switch (DrawSystem::Inspect(state, player, remaining_, allow_overflow)) {
    case DrawStep::Stop:
      return StepCompleted{};
    case DrawStep::Fault:
      return ActionFault{ActionFaultCode::StateInvariant};
    case DrawStep::DrawOne: {
      const auto drawn = owner->piles.draw.back();
      auto more = remaining_ > 1 ? std::make_unique<DrawCardsAction>(
                                       actor_, remaining_ - 1, normal_draw_,
                                       true, until_hand_full_)
                                 : nullptr;
      if (!DrawSystem::DrawOne(state, player)) {
        return ActionFault{ActionFaultCode::StateInvariant};
      }
      owner->lastDrawn.push_back(drawn);
      if (normal_draw_) {
        ++owner->roundHistory.normalDrawn;
        ++owner->battleHistory.normalDrawn;
      } else {
        ++owner->roundHistory.extraDrawn;
        ++owner->battleHistory.extraDrawn;
      }
      OnRealDraw(context, *owner, drawn);
      if (more) context.scheduleFollowUp(std::move(more));
      return StepCompleted{};
    }
    case DrawStep::DiscardOverflow:
      if (!DrawSystem::DiscardOverflow(state, player)) {
        return ActionFault{ActionFaultCode::StateInvariant};
      }
      if (remaining_ > 1) {
        context.scheduleFollowUp(std::make_unique<DrawCardsAction>(
            actor_, remaining_ - 1, normal_draw_, true, until_hand_full_));
      }
      return StepCompleted{};
    case DrawStep::Reshuffle:
      // 两项是同一父步骤的兄弟行为：先洗牌，后继续原剩余数。
      context.scheduleFollowUp(std::make_unique<ReshuffleAction>(player));
      context.scheduleFollowUp(std::make_unique<DrawCardsAction>(
          actor_, remaining_, normal_draw_, true, until_hand_full_));
      return StepCompleted{};
  }
  return ActionFault{ActionFaultCode::StateInvariant};
}

}  // namespace cts::battle
