/***************************************************************************
  文件名称：EnemyReactions.h
  功    能：声明用于处理敌方受击、死亡、出牌和行动前后的反应的接口和数据类型。
  调用关系：PlayCardAction、BattleLifecycle、BattleSystem 引用本文件的声明，
            主要使用 ContentProvider 中的声明。
  说    明：具体实现位于 EnemyReactions.cpp，调用方通过本文件使用战斗规则接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYREACTIONS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYREACTIONS_H_

#include <cstddef>
#include <cstdint>

#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
struct BattleState;
struct EnemyState;
struct DamageRequest;
struct DamageResult;

namespace EnemyReactions {
/***************************************************************************
  函数名称：OpeningHp
  功    能：开场生命值。
  输入参数：definition：内容库中的定义；seed：用于复现随机序列的种子；slot：目标槽位的索引；
            playerCount：参与人数；multiplier：以十分之一为单位的倍率分子，
            默认为 kEnemyScalingDenominator。
  返 回 值：开场生命值。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
int OpeningHp(const EnemyDefinition& definition, std::uint64_t seed,
              std::size_t slot, std::size_t playerCount,
              int multiplier = kEnemyScalingDenominator);
// 已扣格挡并应用无实体；只限制本段实际失血，不提前提交状态或改预告。
/***************************************************************************
  函数名称：LimitHpLoss
  功    能：取得上限生命值损失。
  输入参数：enemy：敌人状态；hpLoss：生命值损失。
  返 回 值：上限生命值损失。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
int LimitHpLoss(const EnemyState& enemy, int hpLoss);
// 倒影总是归属于站位在它之前的最近剑士，即使该剑士已死亡。
/***************************************************************************
  函数名称：MirrorLeader
  功    能：取得镜像首领。
  输入参数：state：战斗状态；mirror：镜像。
  返 回 值：敌人状态指针。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
const EnemyState* MirrorLeader(const BattleState& state,
                               const EnemyState& mirror);
/***************************************************************************
  函数名称：BeginRound
  功    能：开始轮次。
  输入参数：state：战斗状态，通过引用传入。
  返 回 值：无。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
void BeginRound(BattleState& state);
/***************************************************************************
  函数名称：BaseEnergy
  功    能：取得基础值能量。
  输入参数：state：战斗状态；base：修正前的基础值。
  返 回 值：基础值能量。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
int BaseEnergy(const BattleState& state, int base);
/***************************************************************************
  函数名称：RecordCardPlay
  功    能：记录牌出牌。
  输入参数：state：战斗状态，通过引用传入；card：卡牌实例编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
bool RecordCardPlay(BattleState& state, CardInstanceId card);
/***************************************************************************
  函数名称：Facts
  功    能：收集敌人决策所需的当前战斗信息。
  输入参数：state：战斗状态；enemy：敌人状态。
  返 回 值：怪物事实。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
MonsterFacts Facts(const BattleState& state, const EnemyState& enemy);
/***************************************************************************
  函数名称：ReplansOnBoardChange
  功    能：重新规划处理战局变化。
  输入参数：mechanic：需要判断的特殊机制。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
bool ReplansOnBoardChange(MonsterMechanic mechanic);
/***************************************************************************
  函数名称：RefreshLiving
  功    能：刷新存活。
  输入参数：state：战斗状态，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
bool RefreshLiving(BattleState& state);
/***************************************************************************
  函数名称：AfterDamage
  功    能：之后伤害。
  输入参数：state：战斗状态，通过引用传入；request：本次请求；hit：本次命中。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
bool AfterDamage(BattleState& state, const DamageRequest& request,
                 const DamageResult& hit);
/***************************************************************************
  函数名称：AfterEnemyDeath
  功    能：之后敌人死亡。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
bool AfterEnemyDeath(BattleState& state, const EnemyState& enemy);
/***************************************************************************
  函数名称：BeforeMove
  功    能：之前移动。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入；plan：待执行的计划。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
bool BeforeMove(BattleState& state, EnemyState& enemy, const EnemyPlan& plan);
/***************************************************************************
  函数名称：AfterMove
  功    能：之后移动。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入；move：移动。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理敌方受击、死亡、出牌和行动前后的反应。
 ***************************************************************************/
bool AfterMove(BattleState& state, EnemyState& enemy, std::uint32_t move);
}  // namespace EnemyReactions
}  // namespace cts::battle

#endif
