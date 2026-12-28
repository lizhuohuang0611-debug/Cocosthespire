/***************************************************************************
  文件名称：ResourceActions.cpp
  功    能：实现处理能量、治疗、移除状态与常规抽牌数调整。
  调用关系：GroupEffectAction、StatusActions、CardTriggers 引用本文件的实现，
            主要使用 ActionContext、BattleLifecycle、StatusSystem 中的声明。
  说    明：所有行为先校验后写入；不直接推进回合或执行器。
 ***************************************************************************/
#include "Battle/Actions/ResourceActions.h"

#include <algorithm>
#include <limits>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：FindPlayerEntity
  功    能：根据战斗实体ID查找唯一玩家，同时排除重复敌人ID。
  输入参数：state：战斗状态，通过引用传入；target：实体编号。
  返 回 值：玩家指针；未知、非玩家或重复ID返回空。
  说    明：只在单次行为中使用，不保存跨步骤引用。
 ***************************************************************************/
PlayerState* FindPlayerEntity(BattleState& state, EntityId target) {
  PlayerState* result = nullptr;
  for (auto& player : state.players) {
    if (player.entity == target) {
      if (result) return nullptr;
      result = &player;
    }
  }
  for (const auto& enemy : state.enemies) {
    if (enemy.entity == target) return nullptr;
  }
  return result;
}

/***************************************************************************
  函数名称：Fault
  功    能：构造内部故障导致的中断结果。
  输入参数：无。
  返 回 值：状态为 Interrupted 的分派结果。
  说    明：调用方据此停止正常结算。
 ***************************************************************************/
StepResult Fault() { return ActionFault{ActionFaultCode::StateInvariant}; }

}  // namespace

/***************************************************************************
  函数名称：GainEnergyAction::advance
  功    能：在存活目标上应用实际回能并登记事件。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成、取消或故障。
  说    明：基础能量不变；检查上界后再加。
 ***************************************************************************/
StepResult GainEnergyAction::advance(ActionContext& context,
                                     const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  auto* player = FindPlayerEntity(state, target_);
  if (!player || amount_ < 0 || player->energy < 0) return Fault();
  if (!player->isAlive() || amount_ == 0) return StepCompleted{};
  if (amount_ > std::numeric_limits<std::int32_t>::max() - player->energy) {
    return Fault();
  }
  player->energy += amount_;
  state.events.Record(EnergyGainedEvent{player->player, amount_});
  return StepCompleted{};
}

/***************************************************************************
  函数名称：HealAction::advance
  功    能：计算实际恢复量并修改当前生命值。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成、取消或故障。
  说    明：不允许普通治疗复活；使用差值避免先加后溢出。
 ***************************************************************************/
StepResult HealAction::advance(ActionContext& context, const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  auto* player = FindPlayerEntity(state, target_);
  if (!player || amount_ < 0 || player->maxHp <= 0 || player->hp < 0 ||
      player->hp > player->maxHp)
    return Fault();
  if (!player->isAlive()) return StepCompleted{};
  const auto actual =
      std::min<std::int32_t>(amount_, player->maxHp - player->hp);
  if (actual == 0) return StepCompleted{};
  player->hp += actual;
  state.events.Record(HpHealedEvent{player->player, actual});
  return StepCompleted{};
}

/***************************************************************************
  函数名称：RemoveStatusAction::advance
  功    能：执行指定状态清除或减层。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成、取消或故障。
  说    明：事件由状态系统统一记录。
 ***************************************************************************/
StepResult RemoveStatusAction::advance(ActionContext& context,
                                       const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  if (const auto* enemy = state.findEnemy(target_);
      enemy && enemy->dragonTransitionGuard && source_ && *source_ != target_)
    return StepCompleted{};
  if (StatusSystem::Remove(state, target_, type_, count_) ==
      StatusResult::Fault) {
    return Fault();
  }
  return StepCompleted{};
}

/***************************************************************************
  函数名称：AdjustNormalDrawAction::advance
  功    能：修改已初始化的常规补牌数量。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成、取消或故障。
  说    明：允许负中间值，最终在实际补牌前一次封底；不影响额外抽牌。
 ***************************************************************************/
StepResult AdjustNormalDrawAction::advance(ActionContext& context,
                                           const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
  auto* player = FindPlayerEntity(state, target_);
  if (!player) return Fault();
  if (!player->isAlive()) return StepCompleted{};
  if (!player->normalDrawPending) return Fault();
  constexpr std::int64_t limit = std::numeric_limits<std::uint32_t>::max();
  const auto next =
      *player->normalDrawPending + static_cast<std::int64_t>(delta_);
  if (next < -limit || next > limit) return Fault();
  player->normalDrawPending = next;
  return StepCompleted{};
}

}  // namespace cts::battle
