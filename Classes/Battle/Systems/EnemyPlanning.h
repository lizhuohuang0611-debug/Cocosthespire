/***************************************************************************
  文件名称：EnemyPlanning.h
  功    能：声明用于生成敌方计划及公开意图，执行已确认的招式的接口和数据类型。
  调用关系：TurnManager在轮初、出牌后及敌人行动起点调用。
  说    明：B提供只读策略；A决定合法目标并安排具体行为。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYPLANNING_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYPLANNING_H_

#include <memory>
#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
struct TurnConfig;
struct BattleState;
struct EnemyState;

/***************************************************************************
  类型名称：EnemyPlanning
  功    能：提供只读决策上下文和计划刷新规则。
  说    明：独立RNG由BattleState持有，只有房主消耗。
 ***************************************************************************/
class EnemyPlanning {
 public:
  /***************************************************************************
    函数名称：Refresh
    功    能：更新正式策略敌人的计划和意图，清除死亡敌人缓存。
    输入参数：state：权威战斗；config：只读配置；reason：触发处理的原因。
    返 回 值：成功true；可信计划无效false。
    说    明：RoundPlanning新规划；BoardChanged保留仍合法的目标。
   ***************************************************************************/
  static bool Refresh(BattleState& state, const TurnConfig& config,
                      DecisionReason reason);
  /***************************************************************************
    函数名称：RefreshBoss
    功    能：刷新首领。
    输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 EnemyPlanning 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static bool RefreshBoss(BattleState& state, EnemyState& enemy);
  /***************************************************************************
    函数名称：RefreshMonster
    功    能：刷新怪物。
    输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 EnemyPlanning 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static bool RefreshMonster(BattleState& state, EnemyState& enemy);
};

/***************************************************************************
  类型名称：RefreshEnemyPlansAction
  功    能：在依赖计划中刷新敌人意图。
  说    明：不执行敌人攻击。
 ***************************************************************************/
class RefreshEnemyPlansAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：RefreshEnemyPlansAction
    功    能：保存配置与刷新时机。
    输入参数：config：本次操作的配置；reason：触发处理的原因。
    返 回 值：无。
    说    明：配置共享所有权。
   ***************************************************************************/
  RefreshEnemyPlansAction(std::shared_ptr<const TurnConfig> config,
                          DecisionReason reason);
  /***************************************************************************
    函数名称：advance
    功    能：执行意图刷新。
    输入参数：context：权威状态；input：首次执行标记、选择结果或跳过标记。
    返 回 值：完成、取消或故障。
    说    明：终局跳过。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  std::shared_ptr<const TurnConfig> config_;
  DecisionReason reason_;
};

/***************************************************************************
  类型名称：ExecuteEnemyPlanAction
  功    能：执行某个敌人的当前计划。
  说    明：毒伤结束后执行；目标失效时重新规划，再按规格顺序登记。
 ***************************************************************************/
class ExecuteEnemyPlanAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ExecuteEnemyPlanAction
    功    能：绑定敌人与可信策略配置。
    输入参数：enemy：实体编号；config：本次操作的配置。
    返 回 值：无。
    说    明：不缓存实体地址。
   ***************************************************************************/
  ExecuteEnemyPlanAction(EntityId enemy,
                         std::shared_ptr<const TurnConfig> config);
  /***************************************************************************
    函数名称：advance
    功    能：检查存活和意图，安排真实效果。
    输入参数：context：权威状态；input：首次执行标记、选择结果或跳过标记。
    返 回 值：完成、取消或故障。
    说    明：未找到合法目标时只跳过目标效果；Actor效果仍执行。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  EntityId enemy_;
  std::shared_ptr<const TurnConfig> config_;
};
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYPLANNING_H_
