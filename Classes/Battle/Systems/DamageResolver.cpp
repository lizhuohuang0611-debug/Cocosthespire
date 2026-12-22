// 文件职责：实现伤害规则，包括查找目标、吸收格挡、扣血和死亡判定。
// 调用关系：DamageAction 调用本文件的 Resolve()，它通过引用修改
// BattleState 中的真实实体，返回实际结算结果供后续事件系统使用。

#include "Battle/Systems/DamageResolver.h"

#include <algorithm>

#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

// 玩家和敌人都拥有 HP、最大 HP 和格挡，因此共享同一个计算函数。
// hp 和 block 是原对象成员的引用；给它们赋值就会修改真实战斗状态。
// 这样无需为两个状态结构体引入共同父类，也不需要复制伤害公式。
DamageResolution ApplyToTarget(int& hp, int max_hp, int& block,
                               const DamageRequest& request, bool intangible, const EnemyState* enemy = nullptr) {
  // 不合法的数据属于核心内部故障，不尝试偷偷修正它。
  if (max_hp <= 0 || hp < 0 || hp > max_hp || block < 0) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }

  DamageResult result;
  // 目标可能在前一个行为中死亡。此时跳过，而不是再次扣血。
  if (hp == 0) {
    result.skipped = true;
    return result;
  }

  // 只有普通攻击消耗格挡；中毒与 HP 消耗直接影响生命值。
  if (request.kind == DamageKind::Attack || request.kind == DamageKind::NonAttack ||
      request.kind == DamageKind::Retaliation) {
    result.block_absorbed = std::min(block, request.amount);
  }
  const int remaining = request.amount - result.block_absorbed;
  // 无实体：格挡照常吸收，实际生命损失每次最多 1 点。
  const int limited = intangible ? std::min(remaining, 1) : remaining;

  // 实际扣血不能大于当前 HP，否则会出现负数生命值。
  // 先计算全部结果，再统一写回，避免在计算途中改变状态。
  result.hp_lost = std::min(hp, limited);
  if (enemy) result.hp_lost = EnemyReactions::LimitHpLoss(*enemy, result.hp_lost);
  block -= result.block_absorbed;
  hp -= result.hp_lost;
  // 前面已经排除了死亡目标，因此这里的 0 HP 表示本次新死亡。
  result.target_died = (hp == 0);
  return result;
}

}  // namespace

DamageResolution DamageResolver::Resolve(BattleState& state,
                                         const DamageRequest& request) {
  // 行为应由已校验的命令或效果产生。负数伤害不是治疗，属于错误效果。
  if (request.amount < 0) {
    return ActionFault{ActionFaultCode::InvalidEffect};
  }
  switch (request.kind) {
    case DamageKind::Attack:
    case DamageKind::Poison:
    case DamageKind::HpCost:
    case DamageKind::NonAttack:
    case DamageKind::HpLoss:
    case DamageKind::Retaliation:
      break;
    default:
      return ActionFault{ActionFaultCode::InvalidEffect};
  }

  // DamageRequest 使用 EntityId，而不是 PlayerId，因为玩家和敌人
  // 都可以受到伤害。这里从当前状态重新查找，而不是使用旧指针。
  // 战斗初始化应保证同场 EntityId 唯一；本阶段沿用这个不变量。
  const auto intangible = StatusSystem::Stacks(state, request.target, kIntangibleStatus);
  const bool limited = intangible && *intangible > 0;
  for (auto& player : state.players) {
    if (player.entity == request.target) {
      return ApplyToTarget(player.hp, player.maxHp, player.block, request, limited);
    }
  }
  for (auto& enemy : state.enemies) {
    if (enemy.entity == request.target) {
      return ApplyToTarget(enemy.hp, enemy.maxHp, enemy.block, request, limited, &enemy);
    }
  }

  // 目标已经死亡和目标 ID 根本不存在是不同的问题：前者正常跳过，
  // 后者说明已进入执行器的内部行为引用了本场不存在的实体。
  return ActionFault{ActionFaultCode::StateInvariant};
}

}  // namespace cts::battle
