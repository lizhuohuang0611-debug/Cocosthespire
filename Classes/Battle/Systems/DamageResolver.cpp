/***************************************************************************
  文件名称：DamageResolver.cpp
  功    能：实现伤害请求校验、目标查找与生命和格挡结算。
  调用关系：DamageAction 调用 Resolve，伤害结算读取状态和敌方反应规则。
  说    明：玩家和敌人共用实际扣血逻辑，结算结果供后续事件及死亡处理使用。
 ***************************************************************************/
#include "Battle/Systems/DamageResolver.h"

#include <algorithm>

#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：ApplyToTarget
  功    能：对已定位的玩家或敌人结算伤害。
  输入参数：hp：当前生命值的引用；max_hp：生命上限；block：当前格挡的引用；request：伤害请求；
            intangible：是否受无实体保护；state：本场战斗状态；player：玩家目标，默认空；
            enemy：敌人目标，默认空。
  返 回 值：实际伤害结果或内部故障。
  说    明：通过生命和格挡的引用写回真实状态，双方共用伤害公式。
 ***************************************************************************/
DamageResolution ApplyToTarget(int& hp, int max_hp, int& block,
                               const DamageRequest& request, bool intangible,
                               BattleState& state,
                               PlayerState* player = nullptr,
                               const EnemyState* enemy = nullptr) {
  // 不合法的数据属于核心内部故障，不尝试偷偷修正它。
  if (max_hp <= 0 || hp < 0 || hp > max_hp || block < 0) {
    return ActionFault{ActionFaultCode::StateInvariant};
  }

  DamageResult result;
  // 死亡或处于换阶段保护的目标都不结算伤害，但后者仍然存活、可以行动。
  if (hp == 0 || (enemy && enemy->dragonTransitionGuard)) {
    result.skipped = true;
    return result;
  }

  // 普通攻击、非攻击伤害和反击可消耗格挡，延迟结算的专注损失绕过此步骤。
  if (!request.deferredFocusLoss && (request.kind == DamageKind::Attack ||
                                     request.kind == DamageKind::NonAttack ||
                                     request.kind == DamageKind::Retaliation)) {
    result.block_absorbed = std::min(block, request.amount);
  }
  const int remaining = request.amount - result.block_absorbed;
  // 无实体：格挡照常吸收，实际生命损失每次最多 1 点。
  const int limited = intangible && !request.deferredFocusLoss
                          ? std::min(remaining, 1)
                          : remaining;
  const bool deferred = player && RoninCardRuntime::DeferEnemyAttack(
                                      state, *player, request, limited);

  // 实际扣血不能大于当前 HP，否则会出现负数生命值。
  // 先计算全部结果，再统一写回，避免在计算途中改变状态。
  result.hp_lost = deferred ? 0 : std::min(hp, limited);
  if (enemy)
    result.hp_lost = EnemyReactions::LimitHpLoss(*enemy, result.hp_lost);
  if (enemy && enemy->monster == MonsterMechanic::Swordsman &&
      result.hp_lost >= 4) {
    for (auto& mirror : state.enemies) {
      if (mirror.monster != MonsterMechanic::Mirror || !mirror.isAlive() ||
          mirror.dragonTransitionGuard ||
          EnemyReactions::MirrorLeader(state, mirror) != enemy)
        continue;
      if (mirror.hp > mirror.maxHp || mirror.block < 0)
        return ActionFault{ActionFaultCode::StateInvariant};
      // 分伤以剑士扣盾、减伤及当前生命上限后的实际失血为基数；不再应用倒影的防御。
      const int shared = std::min(mirror.hp, result.hp_lost / 4);
      result.hp_lost -= shared;
      mirror.hp -= shared;
      result.shared = SharedHpLoss{mirror.entity, shared, mirror.hp == 0};
      break;
    }
  }
  block -= result.block_absorbed;
  hp -= result.hp_lost;
  // 前面已经排除了死亡目标，因此这里的 0 HP 表示本次新死亡。
  result.target_died = (hp == 0);
  return result;
}

}  // namespace

/***************************************************************************
  函数名称：DamageResolver::Resolve
  功    能：按伤害类别处理格挡、生命损失及伤害结果。
  输入参数：state：战斗状态，通过引用传入；request：本次请求。
  返 回 值：伤害结算。
  说    明：处理过程中调用 StatusSystem::Stacks、ApplyToTarget。
 ***************************************************************************/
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
  const auto intangible =
      StatusSystem::Stacks(state, request.target, kIntangibleStatus);
  const bool limited = intangible && *intangible > 0;
  for (auto& player : state.players) {
    if (player.entity == request.target) {
      const auto card_intangible =
          StatusSystem::Stacks(state, request.target, kCardIntangibleStatus);
      const bool card_limited = card_intangible && *card_intangible > 0 &&
                                request.kind != DamageKind::HpLoss &&
                                request.kind != DamageKind::HpCost;
      return ApplyToTarget(player.hp, player.maxHp, player.block, request,
                           limited || card_limited, state, &player);
    }
  }
  for (auto& enemy : state.enemies) {
    if (enemy.entity == request.target) {
      return ApplyToTarget(enemy.hp, enemy.maxHp, enemy.block, request, limited,
                           state, nullptr, &enemy);
    }
  }

  // 目标已经死亡和目标 ID 根本不存在是不同的问题：前者正常跳过，
  // 后者说明已进入执行器的内部行为引用了本场不存在的实体。
  return ActionFault{ActionFaultCode::StateInvariant};
}

}  // namespace cts::battle
