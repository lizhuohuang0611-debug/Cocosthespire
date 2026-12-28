/***************************************************************************
  文件名称：GainBlockAction.cpp
  功    能：实现根据目标和效果参数结算格挡。
  调用关系：ActionExecutor调用GainBlockAction::advance。
  说    明：状态修改发生在执行器内；敌人和玩家使用同一格挡规则。
 ***************************************************************************/

#include "Battle/Actions/GainBlockAction.h"

#include <algorithm>
#include <limits>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {

/***************************************************************************
  函数名称：GainBlockAction::GainBlockAction
  功    能：初始化行为参数。
  输入参数：target：实体编号；amount：本次数值变化量；card_modifier：是否应用卡牌修正。
  返 回 值：无。
  说    明：ID和数值按值保存。
 ***************************************************************************/
GainBlockAction::GainBlockAction(EntityId target, std::int32_t amount,
                                 bool card_modifier)
    : target_(target), amount_(amount), card_modifier_(card_modifier) {}

/***************************************************************************
  函数名称：GainBlockAction::advance
  功    能：找到唯一目标，检查数值后增加格挡。
  输入参数：context：执行上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成、取消或故障。
  说    明：通过int指针指向原始block字段，不保存跨行为引用。
 ***************************************************************************/
StepResult GainBlockAction::advance(ActionContext& context,
                                    const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) {
    return StepCancelChain{};
  }
  if (amount_ < 0) {
    return ActionFault{ActionFaultCode::InvalidEffect};
  }
  int* block = nullptr;
  PlayerState* recipient = nullptr;
  bool alive = false;
  // EntityId 同时覆盖双方玩家和敌人，因此统一检查是否唯一。
  for (auto& player : state.players) {
    if (player.entity == target_) {
      if (block) {
        return ActionFault{ActionFaultCode::StateInvariant};
      }
      recipient = &player;
      block = &player.block;
      alive = player.isAlive();
    }
  }
  for (auto& enemy : state.enemies) {
    if (enemy.entity == target_) {
      if (block) {
        return ActionFault{ActionFaultCode::StateInvariant};
      }
      block = &enemy.block;
      alive = enemy.isAlive();
    }
  }
  if (!block || *block < 0) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }
  if (!alive) {
    return StepCompleted{};
  }
  // 在执行加法前检查上界，避免有符号整数溢出。
  std::int64_t actual = amount_;
  if (card_modifier_) {
    const auto dexterity =
        StatusSystem::EffectiveStacks(state, target_, kDexterityStatus);
    const auto frail =
        StatusSystem::EffectiveStacks(state, target_, kFrailStatus);
    const auto temporary = StatusSystem::EffectiveStacks(
        state, target_, kTemporaryDexterityStatus);
    if (!dexterity || !frail || !temporary)
      return ActionFault{ActionFaultCode::StateInvariant};
    // 调节气息跨轮保留，不能写入轮末清除的临时敏捷或永久属性。
    const int bonus = recipient ? recipient->attackDexterity : 0;
    actual =
        std::max<std::int64_t>(0, actual + *dexterity + *temporary + bonus);
    if (*frail > 0) actual = actual * 3 / 4;
  }
  if (!actual) return StepCompleted{};
  const auto round = state.stamp.round;
  const bool first = recipient && round && card_modifier_ &&
                     recipient->firstCardBlock &&
                     recipient->firstBlockRound != round;
  if (recipient && round) {
    if (card_modifier_ && recipient->noCardBlockUntil >= round)
      return StepCompleted{};
    if (recipient->doubleBlockRound == round) actual *= 2;
    if (first) actual *= 2;
  }
  if (actual > std::numeric_limits<int>::max() - *block) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }
  *block += static_cast<int>(actual);
  if (first) recipient->firstBlockRound = round;
  QueueCardTriggers(context, target_, CardTiming::GainedBlock);
  return StepCompleted{};
}

}  // namespace cts::battle
