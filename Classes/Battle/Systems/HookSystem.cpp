/***************************************************************************
  文件名称：HookSystem.cpp
  功    能：实现校验并分派角色和遗物的战斗钩子。
  调用关系：HookDispatchAction由TurnManager登记；
            RunHookAction使用EffectResolver。
  说    明：开战允许敌方群体状态；钩子仍禁止攻击、自伤和等待选择。
 ***************************************************************************/

#include "Battle/Systems/HookSystem.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/EffectResolver.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"
#include "Battle/Systems/RuntimeEffectSystem.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：Seat
  功    能：根据实体ID查找唯一玩家席位。
  输入参数：state：战斗状态；owner：实体编号。
  返 回 值：席位索引或nullopt。
  说    明：钩子目前只属于角色和遗物拥有者，不归敌人。
 ***************************************************************************/
std::optional<std::size_t> Seat(const BattleState& state, EntityId owner) {
  std::optional<std::size_t> result;
  for (std::size_t i = 0; i < state.players.size(); ++i) {
    if (state.players[i].entity == owner) {
      if (result) {
        return std::nullopt;
      }
      result = i;
    }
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
StepResult Fault() { return ActionFault{ActionFaultCode::InvalidEffect}; }

/***************************************************************************
  类型名称：RunHookAction
  功    能：执行已经排好顺序的一条钩子。
  说    明：执行时重新检查所属角色的存活状态，并解析本条规格。
 ***************************************************************************/
class RunHookAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：RunHookAction
    功    能：复制本条注册数据。
    输入参数：hook：可信注册。
    返 回 值：无。
    说    明：避免保存注册vector元素地址。
   ***************************************************************************/
  explicit RunHookAction(RegisteredHook hook) : hook_(std::move(hook)) {}

  /***************************************************************************
    函数名称：advance
    功    能：在实际时机解析本条钩子并登记派生效果。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：所有派生效果先执行，之后才轮到下一个注册项。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    const auto seat = Seat(state, hook_.owner);
    if (!seat) {
      return Fault();
    }
    if (!state.players[*seat].isAlive()) {
      return StepCompleted{};
    }
    auto resolved = RuntimeEffectSystem::Resolve(
        hook_.hook.effects, hook_.owner, {}, hook_.registry, hook_.hook.point);
    auto* actions =
        std::get_if<std::vector<std::unique_ptr<GameAction>>>(&resolved);
    if (!actions) {
      return Fault();
    }
    for (auto& action : *actions) {
      context.scheduleFollowUp(std::move(action));
    }
    return StepCompleted{};
  }

 private:
  RegisteredHook hook_;
};
}  // namespace

/***************************************************************************
  函数名称：HookSystem::Valid
  功    能：校验所有登记钩子。
  输入参数：state：战斗状态；hooks：配置列表。
  返 回 值：是否可执行。
  说    明：未知时机、无归属、非法效果均拒绝。
 ***************************************************************************/
bool HookSystem::Valid(const BattleState& state,
                       const std::vector<RegisteredHook>& hooks) {
  for (const auto& registered : hooks) {
    if (!Seat(state, registered.owner)) {
      return false;
    }
    switch (registered.hook.point) {
      case HookPoint::BattleStarted:
      case HookPoint::TurnStarting:
      case HookPoint::CardResolved:
      case HookPoint::TurnEnding:
      case HookPoint::AfterNormalDraw:
        break;
      default:
        return false;
    }
    if (std::holds_alternative<ActionFault>(RuntimeEffectSystem::Resolve(
            registered.hook.effects, registered.owner, {}, registered.registry,
            registered.hook.point)) /* CTS_P48B_HOOKS */) {
      return false;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：HookDispatchAction::HookDispatchAction
  功    能：保存本次触发条件。
  输入参数：hooks：注册列表；point：当前处理位置；owner：可选实体。
  返 回 值：无。
  说    明：配置在所有动作之间共享。
 ***************************************************************************/
HookDispatchAction::HookDispatchAction(
    std::shared_ptr<const std::vector<RegisteredHook>> hooks, HookPoint point,
    std::optional<EntityId> owner)
    : hooks_(std::move(hooks)), point_(point), owner_(owner) {}

/***************************************************************************
  函数名称：HookDispatchAction::advance
  功    能：收集并排列本次符合条件的钩子。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成、取消或故障。
  说    明：优先级低者先；同值按固定席位，再按原注册顺序。
 ***************************************************************************/
StepResult HookDispatchAction::advance(ActionContext& context,
                                       const ResumeInput&) {
  auto& state = context.state();
  if (BattleLifecycle::IsClosed(state)) {
    return StepCancelChain{};
  }
  if (!hooks_ || !HookSystem::Valid(state, *hooks_) ||
      (point_ != HookPoint::BattleStarted && !owner_) ||
      (owner_ && !Seat(state, *owner_))) {
    return Fault();
  }
  std::vector<std::size_t> indices;
  for (std::size_t i = 0; i < hooks_->size(); ++i) {
    const auto& entry = (*hooks_)[i];
    if (entry.hook.point == point_ && (!owner_ || entry.owner == *owner_)) {
      indices.push_back(i);
    }
  }
  std::stable_sort(indices.begin(), indices.end(),
                   [&](std::size_t a, std::size_t b) {
                     const auto& lhs = (*hooks_)[a];
                     const auto& rhs = (*hooks_)[b];
                     if (lhs.hook.priority != rhs.hook.priority) {
                       return lhs.hook.priority < rhs.hook.priority;
                     }
                     return *Seat(state, lhs.owner) < *Seat(state, rhs.owner);
                   });
  for (const auto index : indices) {
    context.scheduleFollowUp(std::make_unique<RunHookAction>((*hooks_)[index]));
  }
  return StepCompleted{};
}

}  // namespace cts::battle
