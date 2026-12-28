/***************************************************************************
  文件名称：BossMechanics.h
  功    能：声明用于处理首领转阶段、矿石和巨龙贪婪等专属规则的接口和数据类型。
  调用关系：PlayCardAction、BattleLifecycle、BattleSystem 引用本文件的声明，
            主要使用 ContentProvider 中的声明。
  说    明：具体实现位于 BossMechanics.cpp，调用方通过本文件使用战斗规则接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BOSS_MECHANICS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BOSS_MECHANICS_H_

#include <optional>

#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

class ActionContext;
struct BattleState;
struct DamageRequest;
struct DamageResult;
struct EnemyState;
struct TurnConfig;

namespace BossMechanics {
/***************************************************************************
  函数名称：IsOre
  功    能：判断是否矿石。
  输入参数：mechanic：需要判断的特殊机制。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
bool IsOre(BossMechanic mechanic);
/***************************************************************************
  函数名称：RetireOre
  功    能：退场矿石。
  输入参数：state：战斗状态，通过引用传入；ore：矿石。
  返 回 值：无。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
void RetireOre(BattleState& state, EnemyState& ore);
/***************************************************************************
  函数名称：Initialize
  功    能：初始化。
  输入参数：state：战斗状态，通过引用传入；config：本次操作的配置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
bool Initialize(BattleState& state, const TurnConfig& config);
/***************************************************************************
  函数名称：AfterDamage
  功    能：之后伤害。
  输入参数：state：战斗状态，通过引用传入；request：本次请求；result：上一步的处理结果。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
bool AfterDamage(BattleState& state, const DamageRequest& request,
                 const DamageResult& result);
/***************************************************************************
  函数名称：AfterEnemyDeath
  功    能：之后敌人死亡。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
bool AfterEnemyDeath(BattleState& state, EnemyState& enemy);
/***************************************************************************
  函数名称：RecordCardPlay
  功    能：记录牌出牌。
  输入参数：state：战斗状态，通过引用传入；type：卡牌类别。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
bool RecordCardPlay(BattleState& state, CardClass type);
/***************************************************************************
  函数名称：BeginRound
  功    能：开始轮次。
  输入参数：state：战斗状态，通过引用传入。
  返 回 值：无。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
void BeginRound(BattleState& state);
// 仅在确认回合结束时调用。巨龙清除旧格挡后再获得返回的格挡值。
/***************************************************************************
  函数名称：SettleDragonGreed
  功    能：结算巨龙贪婪。
  输入参数：state：战斗状态，通过引用传入。
  返 回 值：数值，未取得结果时为空。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
std::optional<int> SettleDragonGreed(BattleState& state);
/***************************************************************************
  函数名称：QueueDragonGreedBlock
  功    能：队列巨龙贪婪格挡。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；enemy：敌人状态；block：格挡值。
  返 回 值：无。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
void QueueDragonGreedBlock(ActionContext& context, const EnemyState& enemy,
                           int block);
/***************************************************************************
  函数名称：BeforeMove
  功    能：之前移动。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；enemy：敌人状态。
  返 回 值：无。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
void BeforeMove(ActionContext& context, const EnemyState& enemy);
/***************************************************************************
  函数名称：BeforeHandDamage
  功    能：之前手牌伤害。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份。
  返 回 值：无。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
void BeforeHandDamage(ActionContext& context, PlayerId owner);
}  // namespace BossMechanics
}  // namespace cts::battle

#endif
