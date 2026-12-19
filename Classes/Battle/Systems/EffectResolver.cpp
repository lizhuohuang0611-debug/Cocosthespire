/***************************************************************************
  文件名称：EffectResolver.cpp
  功    能：将基础效果转换为待执行的行为对象。
  调用关系：PlayCardSystem 在扣费前解析；PlayCardAction 登记效果。
  说    明：全体敌人的伤害与状态在执行时按站位展开，不在解析时确定目标。
 ***************************************************************************/

#include "Battle/Systems/EffectResolver.h"

#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"

namespace cts::battle
{
  namespace
  {
    /***************************************************************************
      类型名称：AllLivingEnemiesAction
      功    能：将一段群体伤害或状态展开为按站位登记的单体行为。
      说    明：只保存施放者和已预检的规格；前一段结算后才读取存活敌人。
     ***************************************************************************/
    class AllLivingEnemiesAction final : public GameAction
    {
      using Effect = std::variant<DealDamageSpec, ApplyStatusSpec>;

    public:
      AllLivingEnemiesAction(EntityId actor, Effect effect)
          : actor_(actor), effect_(effect) {}

      StepResult advance(ActionContext &context, const ResumeInput &) override
      {
        const auto &state = context.state();
        if (BattleLifecycle::IsClosed(state))
        {
          return StepCancelChain{};
        }
        // 子行为及其派生伤害均先于下一段效果执行，沿用单体的修正和终局规则。
        for (const auto &enemy : state.enemies)
        {
          if (!enemy.isAlive())
          {
            continue;
          }
          if (const auto *damage = std::get_if<DealDamageSpec>(&effect_))
          {
            context.scheduleFollowUp(std::make_unique<StatusDamageAction>(
                actor_, enemy.entity, damage->amount));
          }
          else
          {
            const auto &status = std::get<ApplyStatusSpec>(effect_);
            context.scheduleFollowUp(std::make_unique<ApplyStatusAction>(
                actor_, enemy.entity, status.status, status.stacks));
          }
        }
        return StepCompleted{};
      }

    private:
      EntityId actor_;
      Effect effect_;
    };
  } // namespace

  /***************************************************************************
    函数名称：EffectResolver::Resolve
    功    能：按声明顺序构造攻击、状态、烧血、抽牌或格挡行为。
    输入参数：effects：效果规格；actor：施放者；command_targets：命令目标。
    返 回 值：行为列表或 InvalidEffect。
    说    明：只有 CommandTargets 读取命令目标，允许同一张牌先单体再全体。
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
        if (damage->amount < 0)
        {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        if (primitive->targets == TargetBinding::AllLivingEnemies)
        {
          actions.push_back(std::make_unique<AllLivingEnemiesAction>(actor, *damage));
          continue;
        }
        if (primitive->targets != TargetBinding::CommandTargets ||
            command_targets.size() != 1)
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
      }
      else if (const auto *status =
                   std::get_if<ApplyStatusSpec>(&primitive->effect))
      {
        // CTS_P4_RESOLVER：在扣费前检查状态类型、层数和目标绑定。
        if (!StatusSystem::IsSupported(status->status) || status->stacks < 0)
        {
          return ActionFault{ActionFaultCode::InvalidEffect};
        }
        if (primitive->targets == TargetBinding::AllLivingEnemies)
        {
          actions.push_back(std::make_unique<AllLivingEnemiesAction>(actor, *status));
          continue;
        }
        EntityId target = actor;
        if (primitive->targets == TargetBinding::CommandTargets &&
            command_targets.size() == 1)
        {
          target = command_targets.front();
        }
        else if (primitive->targets != TargetBinding::Actor)
        {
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
