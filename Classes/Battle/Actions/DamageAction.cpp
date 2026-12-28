/***************************************************************************
  文件名称：DamageAction.cpp
  功    能：实现按伤害请求逐次结算命中、触发反应和死亡处理。
  调用关系：执行器调用advance；本文件调用DamageResolver与BattleLifecycle。
  说    明：伤害规则负责数值，生命周期规则负责取消普通后续行为。
 ***************************************************************************/
#include "Battle/Actions/DamageAction.h"

#include <algorithm>
#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/EnemyDefeat.h"
#include "Model/BattleState.h"

namespace cts::battle {

/***************************************************************************
  函数名称：DamageAction::DamageAction
  功    能：保存伤害参数。
  输入参数：source：操作来源；target：实体编号；amount：本次数值变化量；kind：来源、目标、数值、类别。
  返 回 值：无。
  说    明：构造时不修改状态。
 ***************************************************************************/
DamageAction::DamageAction(std::optional<EntityId> source, EntityId target,
                           int amount, DamageKind kind)
    : request_{source, target, amount, kind} {}

/***************************************************************************
  函数名称：DamageAction::advance
  功    能：执行伤害，并处理实际死亡结果。
  输入参数：context：执行上下文；未命名的恢复输入：本步不读取选择结果。
  返 回 值：完成、正常取消或故障。
  说    明：先伤害结算，再死亡与终局检查；不直接操作队列。
 ***************************************************************************/
StepResult DamageAction::advance(ActionContext& context, const ResumeInput&) {
  const auto step = ResolveHit(context, request_);
  if (!std::holds_alternative<StepCompleted>(step)) return step;
  return EnemyDefeat::AfterDamage(context);
}

// 爆炸由已归零的桶触发，但数值、死亡处理与牌触发器仍走同一条路径。
/***************************************************************************
  函数名称：DamageAction::ResolveHit
  功    能：计算步骤结果中的结算命中。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；request：本次请求。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：处理过程中调用 BattleLifecycle::IsClosed、context.state、DamageResolver::Resolve。
 ***************************************************************************/
StepResult DamageAction::ResolveHit(ActionContext& context,
                                    const DamageRequest& request) {
  // 已锁定终局时禁止任何后续普通伤害。
  if (BattleLifecycle::IsClosed(context.state())) {
    return StepCancelChain{};
  }
  // 不直接写 hp -= amount：玩家和敌人都应该遵守同一套伤害规则。
  const DamageResolution resolution =
      DamageResolver::Resolve(context.state(), request);

  // 解析器若报告内部故障，就将它原样传回执行器。
  // 执行器负责停止当前链、销毁剩余行为；伤害行为不自行管理队列。
  if (const auto* fault = std::get_if<ActionFault>(&resolution)) {
    return *fault;
  }

  // 只有规则结算成功，才读取实际结果并处理死亡。
  auto& state = context.state();
  const auto& hit = std::get<DamageResult>(resolution);
  if (!hit.skipped) EventRelicRuntime::OnDamageResolved(state, request, hit);
  const auto step = BattleLifecycle::AfterDamage(state, request, hit);
  if (hit.skipped || !std::holds_alternative<StepCompleted>(step)) return step;
  // 空冠只认角色实际执行的攻击牌单段，不读宣告值，也不受转阶段假击杀影响。
  if (hit.hp_lost >= 15 && request.kind == DamageKind::Attack &&
      request.source && state.findEnemy(request.target)) {
    for (auto& p : state.players) {
      if (p.entity == *request.source && p.isAlive() &&
          p.drawOnFirstHeavyAttack && p.resolvingCard &&
          p.resolvingClass == CardClass::Attack) {
        p.drawOnFirstHeavyAttack = false;
        context.scheduleFollowUp(
            std::make_unique<DrawCardsAction>(p.entity, 2));
        break;
      }
    }
  }
  for (const auto& p : state.players) {
    if (!p.isAlive()) continue;
    if (p.entity == request.target) {
      if (hit.hp_lost) QueueCardTriggers(context, p.entity, CardTiming::LostHp);
      if (!request.deferredFocusLoss && request.kind == DamageKind::Attack &&
          request.source && state.findEnemy(*request.source))
        QueueCardTriggers(context, p.entity, CardTiming::Attacked,
                          *request.source);
    }
    if (request.kind != DamageKind::Attack || !request.source ||
        request.source == state.defeatBatch.explosionSource)
      continue;
    // 玩家/队友的逐段攻击响应不由炸药桶击中其他敌人触发。
    // 涂毒和调制只认实际穿盾。转阶段后仍是同一实体。
    const auto* enemy = state.findEnemy(request.target);
    if (enemy && request.source != p.entity &&
        std::any_of(state.players.begin(), state.players.end(),
                    [&](const auto& ally) {
                      return ally.isAlive() && ally.entity == *request.source;
                    }))
      QueueCardTriggers(context, p.entity, CardTiming::AllyAttackSegment,
                        request.target, CardClass::Other, {}, *request.source);
    if (!enemy || !enemy->isAlive()) continue;
    QueueCardTriggers(context, p.entity, CardTiming::EnemyAttacked,
                      request.target);
    if (hit.hp_lost && request.source == p.entity)
      QueueCardTriggers(context, p.entity, CardTiming::EnemyHit,
                        request.target);
    if (hit.hp_lost && request.source != p.entity)
      QueueCardTriggers(context, p.entity, CardTiming::AllyHit, request.target,
                        CardClass::Other, {}, *request.source);
  }
  return step;
}

}  // namespace cts::battle
