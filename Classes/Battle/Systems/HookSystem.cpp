/***************************************************************************
  文件名称：HookSystem.cpp
  功    能：实现安全基础钩子校验、优先级排序和逐个执行。
  调用关系：HookDispatchAction 由 TurnManager 登记；RunHookAction 使用 EffectResolver。
  说    明：当前不实现自定义内容规则、等待选择、自伤钩子或跨实体效果。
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

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：Seat
  功    能：根据实体 ID 查找唯一玩家席位。
  输入参数：state：战斗；owner：实体。
  返 回 值：席位索引或 nullopt。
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
  函数名称：Supported
  功    能：检查当前钩子允许的基础效果。
  输入参数：effect：内容定义的效果规格。
  返 回 值：支持则 true。
  说    明：只允许 Actor 自身的非致死效果；将来需支持局部取消再扩展。
 ***************************************************************************/
bool Supported(const EffectSpec& effect) {
  const auto* primitive = std::get_if<PrimitiveEffectSpec>(&effect);
  if (!primitive || primitive->targets != TargetBinding::Actor) {
    return false;
  }
  if (const auto* block = std::get_if<GainBlockSpec>(&primitive->effect)) {
    return block->amount >= 0;
  }
  if (std::holds_alternative<DrawCardsSpec>(primitive->effect)) {
    return true;
  }
  if (const auto* status = std::get_if<ApplyStatusSpec>(&primitive->effect)) {
    return status->stacks >= 0 && StatusSystem::IsSupported(status->status);
  }
  return false;
}

/***************************************************************************
  函数名称：Fault
  功    能：生成内部故障。
  输入参数：无。
  返 回 值：ActionFault。
  说    明：可信内容无效时停止本场。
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
    说    明：避免保存注册 vector 元素地址。
   ***************************************************************************/
  explicit RunHookAction(RegisteredHook hook) : hook_(std::move(hook)) {}

  /***************************************************************************
    函数名称：advance
    功    能：在实际时机解析本条钩子并登记派生效果。
    输入参数：context：战斗；恢复输入不用。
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
    auto resolved = EffectResolver::Resolve(hook_.hook.effects, hook_.owner, {});
    auto* actions = std::get_if<std::vector<std::unique_ptr<GameAction>>>(
        &resolved);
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
  输入参数：state：战斗；hooks：配置列表。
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
        break;
      default:
        return false;
    }
    if (!std::all_of(registered.hook.effects.begin(),
                     registered.hook.effects.end(), Supported)) {
      return false;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：HookDispatchAction::HookDispatchAction
  功    能：保存本次触发条件。
  输入参数：hooks：注册列表；point：时机；owner：可选实体。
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
  输入参数：context：战斗；恢复输入不用。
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
  std::stable_sort(indices.begin(), indices.end(), [&](std::size_t a,
                                                       std::size_t b) {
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
