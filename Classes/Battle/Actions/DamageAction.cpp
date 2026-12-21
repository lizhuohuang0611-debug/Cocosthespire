/***************************************************************************
  文件名称：DamageAction.cpp
  功    能：连接伤害结算与死亡、终局规则。
  调用关系：执行器调用 advance；本文件调用 DamageResolver 与 BattleLifecycle。
  说    明：伤害规则负责数值，生命周期规则负责取消普通后续行为。
 ***************************************************************************/
#include "Battle/Actions/DamageAction.h"

#include <variant>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardTriggers.h"
#include "Model/BattleState.h"

namespace cts::battle {

/***************************************************************************
  函数名称：DamageAction::DamageAction
  功    能：保存伤害参数。
  输入参数：source、target、amount、kind：来源、目标、数值、类别。
  返 回 值：无。
  说    明：构造时不修改状态。
 ***************************************************************************/
DamageAction::DamageAction(std::optional<EntityId> source, EntityId target,
                           int amount, DamageKind kind)
    : request_{source, target, amount, kind} {}

/***************************************************************************
  函数名称：DamageAction::advance
  功    能：执行伤害，并处理实际死亡结果。
  输入参数：context：执行上下文；恢复输入：同步行为不用。
  返 回 值：完成、正常取消或故障。
  说    明：先伤害结算，再死亡与终局检查；不直接操作队列。
 ***************************************************************************/
StepResult DamageAction::advance(ActionContext& context,
                                 const ResumeInput&) {
  // 已锁定终局时禁止任何后续普通伤害。
  if (BattleLifecycle::IsClosed(context.state())) {
    return StepCancelChain{};
  }
  // 不直接写 hp -= amount：玩家和敌人都应该遵守同一套伤害规则。
  const DamageResolution resolution =
      DamageResolver::Resolve(context.state(), request_);

  // 解析器若报告内部故障，就将它原样传回执行器。
  // 执行器负责停止当前链、销毁剩余行为；伤害行为不自行管理队列。
  if (const auto* fault = std::get_if<ActionFault>(&resolution)) {
    return *fault;
  }

  // 只有规则结算成功，才读取实际结果并处理死亡。
  auto& state = context.state();
  const auto& hit = std::get<DamageResult>(resolution);
  const auto step = BattleLifecycle::AfterDamage(state, request_, hit);
  if (hit.skipped || !std::holds_alternative<StepCompleted>(step)) return step;
  // 空冠只认角色实际执行的攻击牌单段，不读宣告值，也不受转阶段假击杀影响。
  if (hit.hp_lost >= 15 && request_.kind == DamageKind::Attack && request_.source &&
      state.findEnemy(request_.target)) {
    for (auto& p : state.players) {
      if (p.entity == *request_.source && p.isAlive() && p.drawOnFirstHeavyAttack &&
          p.resolvingCard && p.resolvingClass == CardClass::Attack) {
        p.drawOnFirstHeavyAttack = false;
        context.scheduleFollowUp(std::make_unique<DrawCardsAction>(p.entity, 2));
        break;
      }
    }
  }
  for (const auto& p : state.players) {
    if (!p.isAlive()) continue;
    if (p.entity == request_.target) {
      if (hit.hp_lost) QueueCardTriggers(context, p.entity, CardTiming::LostHp);
      if (request_.kind == DamageKind::Attack && request_.source && state.findEnemy(*request_.source))
        QueueCardTriggers(context, p.entity, CardTiming::Attacked, *request_.source);
    }
    if (request_.kind != DamageKind::Attack || !request_.source) continue;
    // 相持按每段攻击判定；涂毒和调制只认实际穿盾。转阶段后仍是同一实体。
    const auto* enemy = state.findEnemy(request_.target);
    if (!enemy || !enemy->isAlive()) continue;
    QueueCardTriggers(context, p.entity, CardTiming::EnemyAttacked, request_.target);
    if (hit.hp_lost && request_.source == p.entity)
      QueueCardTriggers(context, p.entity, CardTiming::EnemyHit, request_.target);
    if (hit.hp_lost && request_.source != p.entity)
      QueueCardTriggers(context, p.entity, CardTiming::AllyHit, request_.target,
                        CardClass::Other, {}, *request_.source);
  }
  return step;
}

}  // namespace cts::battle
