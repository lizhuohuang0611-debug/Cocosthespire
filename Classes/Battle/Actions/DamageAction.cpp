// 文件职责：实现伤害行为的构造和执行函数，连接通用执行框架与伤害规则。
// 调用关系：ActionExecutor 调用 advance()；本文件取得 ActionContext
// 引用的 BattleState，交给 DamageResolver 修改，再返回完成或故障。

#include "Battle/Actions/DamageAction.h"

#include <variant>

#include "Battle/Actions/ActionContext.h"

namespace cts::battle {

DamageAction::DamageAction(std::optional<EntityId> source, EntityId target,
                           int amount, DamageKind kind)
    : request_{source, target, amount, kind} {}

StepResult DamageAction::advance(ActionContext& context,
                                 const ResumeInput&) {
  // 不直接写 hp -= amount：玩家和敌人都应该遵守同一套伤害规则。
  const DamageResolution resolution =
      DamageResolver::Resolve(context.state(), request_);

  // 解析器若报告内部故障，就将它原样传回执行器。
  // 执行器负责停止当前链、销毁剩余行为；伤害行为不自行管理队列。
  if (const auto* fault = std::get_if<ActionFault>(&resolution)) {
    return *fault;
  }

  // P0.4 已计算实际扣血、格挡及新死亡，但事件系统尚未接入。
  // 后续在此读取 DamageResult，记录 DamageAppliedEvent 并进行死亡、
  // 终局及出牌链取消处理。本阶段不伪造事件，也不提前锁定胜负。
  // 目标已死亡而被跳过，同样属于一次正常结束的行为。
  return StepCompleted{};
}

}  // namespace cts::battle
