/***************************************************************************
  文件名称：EffectResolver.cpp
  功    能：将基础效果转换为待执行的行为对象。
  调用关系：PlayCardSystem 在扣费前解析；PlayCardAction 登记效果。
  说    明：支持单目标攻击、Actor 烧血、Actor 抽牌与 Actor 格挡；其他规格明确拒绝。
 ***************************************************************************/

#include "Battle/Systems/EffectResolver.h"

#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/StatusSystem.h"

namespace cts::battle
{

  /***************************************************************************
    函数名称：EffectResolver::Resolve
    功    能：按声明顺序构造攻击、烧血、抽牌或格挡行为。
    输入参数：effects：效果规格；actor：施放者；command_targets：命令目标。
    返 回 值：行为列表或 InvalidEffect。
    说    明：抽牌绑定 Actor，不要求命令目标为空（攻击兼抽牌卡可以有敌人目标）。
   ***************************************************************************/
  EffectResolution EffectResolver::Resolve(
      const std::vector<EffectSpec> &effects, EntityId actor,
      const std::vector<EntityId> &command_targets)
  {
    std::vector<std::unique_ptr<GameAction>> actions;
    for (const auto &effect : effects)
    {
      const auto *primitive = std::get_if<PrimitiveEffectSpec>(&effect);
      if (!primitive)
      {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      if (const auto *damage = std::get_if<DealDamageSpec>(&primitive->effect))
      {
        if (primitive->targets != TargetBinding::CommandTargets ||
            command_targets.size() != 1 || damage->amount < 0)
        {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        actions.push_back(std::make_unique<StatusDamageAction>(
            actor, command_targets.front(), damage->amount));
      }
      else if (const auto *cost =
                   std::get_if<PayHpSpec>(&primitive->effect))
      {
        if (primitive->targets != TargetBinding::Actor || cost->amount < 0)
        {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        actions.push_back(std::make_unique<DamageAction>(
            actor, actor, cost->amount, DamageKind::HpCost));
      }
      else if (const auto *draw =
                   std::get_if<DrawCardsSpec>(&primitive->effect))
      {
        if (primitive->targets != TargetBinding::Actor)
        {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        // 只保存施放者及张数。执行时才读取实时牌堆和随机状态。
        actions.push_back(std::make_unique<DrawCardsAction>(actor, draw->count));
      } else if (const auto* status =
                   std::get_if<ApplyStatusSpec>(&primitive->effect)) {
      // CTS_P4_RESOLVER：在扣费前检查状态类型、层数和目标绑定。
      if (!StatusSystem::IsSupported(status->status) || status->stacks < 0) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      EntityId target = actor;
      if (primitive->targets == TargetBinding::CommandTargets &&
          command_targets.size() == 1) {
        target = command_targets.front();
      } else if (primitive->targets != TargetBinding::Actor) {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
      actions.push_back(std::make_unique<ApplyStatusAction>(
          actor, target, status->status, status->stacks));
    }
      else if (const auto* block =
                     std::get_if<GainBlockSpec>(&primitive->effect))
      {
        if (primitive->targets != TargetBinding::Actor || block->amount < 0)
        {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        // 格挡作用于施放者；实际加值发生在执行器推进时。
        actions.push_back(std::make_unique<GainBlockAction>(actor, block->amount));
      }
      else
      {
        return ActionFault{ActionFaultCode::InvalidEffect};
      }
    }
    return EffectResolution{std::move(actions)};
  }

} // namespace cts::battle
