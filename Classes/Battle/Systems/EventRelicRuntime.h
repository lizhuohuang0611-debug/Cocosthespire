/***************************************************************************
  文件名称：EventRelicRuntime.h
  功    能：维护事件遗物的战斗内计数及触发效果。
  调用关系：StatusActions、TurnManager、PlayerState 引用本文件的声明，
            主要使用 Ids、ContentProvider 中的声明。
  说    明：具体实现位于 EventRelicRuntime.cpp，调用方通过本文件使用战斗规则接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EVENT_RELIC_RUNTIME_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EVENT_RELIC_RUNTIME_H_

#include <cstdint>
#include <optional>
#include <vector>

#include "Common/Ids.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

class ActionContext;
struct BattleState;
struct DamageRequest;
struct DamageResult;
struct PlayerState;

// 每席位独立，开战从配置复制所有权；资格和临时状态均不跨战。
/***************************************************************************
  类型名称：EventRelicState
  功    能：保存事件遗物状态相关的持有的、提灯Used、转换标记。
  说    明：包含 owned、lanternUsed、shiftTag、saltCrystalUsed、saltCrystalReady 等字段。
 ***************************************************************************/
struct EventRelicState {
  /***************************************************************************
    类型名称：ShiftTag
    功    能：区分转换标记的取值。
    说    明：取值包括 WaitingForStrike、WaitingForDefend、Spent。
   ***************************************************************************/
  enum class ShiftTag { WaitingForStrike, WaitingForDefend, Spent };
  /***************************************************************************
    类型名称：AttackSegments
    功    能：保存攻击分段相关的执行、数量。
    说    明：包含 execution、count 字段。
   ***************************************************************************/
  struct AttackSegments {
    std::uint64_t execution;
    int count = 0;
  };

  std::uint8_t owned = 0;
  bool lanternUsed = false;
  ShiftTag shiftTag = ShiftTag::WaitingForStrike;
  bool saltCrystalUsed = false;
  bool saltCrystalReady = false;
  std::uint64_t saltCrystalExecution = 0;
  std::optional<CardInstanceId> slowNeedleCard;
  bool slowNeedleOffered = false;
  std::uint32_t gearRound = 0;
  std::vector<AttackSegments> gearAttacks;
  bool featherBraceUsed = false;
  std::uint32_t ashSealRound = 0;
};

namespace EventRelicRuntime {

// 仅正式专属遗物；临时事件收益及 ER06/ER08 继续使用原有路径。
/***************************************************************************
  函数名称：Install
  功    能：安装事件遗物状态。
  输入参数：relics：遗物；id：遗物定义编号。
  返 回 值：无。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
void Install(EventRelicState& relics, RelicDefinitionId id);

// 传本次实际洗回的批次，不传当前抽牌堆的其他实例。
/***************************************************************************
  函数名称：QueueAfterReshuffle
  功    能：队列之后重洗。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份；shuffled：是否发生洗牌。
  返 回 值：无。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
void QueueAfterReshuffle(ActionContext& context, PlayerId owner,
                         const std::vector<CardInstanceId>& shuffled);
/***************************************************************************
  函数名称：OnEnergyPaid
  功    能：处理能量已支付时的回调。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态，通过引用传入；
            before：变化前的数据；after：变化后的数据。
  返 回 值：无。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
void OnEnergyPaid(ActionContext& context, PlayerState& player, int before,
                  int after);

// 每次实际执行（含自动出牌、重放）有独立 executionNumber。收尾必须排在其重放之前。
/***************************************************************************
  函数名称：OnCardExecutionStarted
  功    能：处理牌执行开始时的回调。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态，通过引用传入；
            card：卡牌实例编号；kind：本次操作的类别。
  返 回 值：无。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
void OnCardExecutionStarted(ActionContext& context, PlayerState& player,
                            CardInstanceId card, CardClass kind);
/***************************************************************************
  函数名称：QueueCardExecutionFinished
  功    能：队列牌执行完成。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态；kind：本次操作的类别。
  返 回 值：无。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
void QueueCardExecutionFinished(ActionContext& context,
                                const PlayerState& player, CardClass kind);

// 仅真实牌面攻击，在已经算出攻击修正、实际扣盾扣血之前调用；返回本段最终请求值。
/***************************************************************************
  函数名称：CardAttackDamage
  功    能：取得牌攻击伤害。
  输入参数：state：战斗状态，通过引用传入；actor：发起效果的实体编号；target：实体编号；
            amount：本次数值变化量。
  返 回 值：牌攻击伤害。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
int CardAttackDamage(BattleState& state, EntityId actor, EntityId target,
                     int amount);
/***************************************************************************
  函数名称：OnDamageResolved
  功    能：处理伤害结算完成时的回调。
  输入参数：state：战斗状态，通过引用传入；request：本次请求；result：上一步的处理结果。
  返 回 值：无。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
void OnDamageResolved(BattleState& state, const DamageRequest& request,
                      const DamageResult& result);

// 在回合末手牌伤害后选牌；清手时保留选中的实例，虚无仍按既有优先级处理。
/***************************************************************************
  函数名称：QueueEndTurn
  功    能：队列结束回合。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份。
  返 回 值：无。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
void QueueEndTurn(ActionContext& context, PlayerId owner);
/***************************************************************************
  函数名称：RetainsForCleanup
  功    能：保留对应清理。
  输入参数：player：玩家状态；card：卡牌实例编号；round：当前轮次。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
bool RetainsForCleanup(const PlayerState& player, CardInstanceId card,
                       std::uint32_t round);
/***************************************************************************
  函数名称：OnTurnStarting
  功    能：处理回合开始时的回调。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
void OnTurnStarting(BattleState& state, PlayerState& player,
                    const std::vector<CardDefinition>& cards);

// 调用点必须是主动消耗且实际移动成功；不用于虚无或清理。
/***************************************************************************
  函数名称：OnActiveExhaust
  功    能：处理活跃消耗时的回调。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号。
  返 回 值：无。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
void OnActiveExhaust(ActionContext& context, EntityId actor,
                     CardInstanceId card);

}  // namespace EventRelicRuntime
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EVENT_RELIC_RUNTIME_H_
