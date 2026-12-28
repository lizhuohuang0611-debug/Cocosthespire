/***************************************************************************
  文件名称：EventRelicRuntime.h
  功    能：维护事件遗物的战斗内计数及触发效果。
  调用关系：StatusActions、TurnManager、PlayerState 引用本文件的声明，
            主要使用 Ids、ContentProvider 中的声明。
  说    明：遗物计数由各席位独立维护，出牌相关效果按执行序号区分重放。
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

/***************************************************************************
  类型名称：EventRelicState
  功    能：保存单个席位的事件遗物进度。
  说    明：持有标记跨轮保留，触发次数和执行序号按各遗物的生效范围记录。
 ***************************************************************************/
struct EventRelicState {
  /***************************************************************************
    类型名称：ShiftTag
    功    能：记录交替出牌的触发进度。
    说    明：先等待打击，再等待防御，完成后标记已用。
   ***************************************************************************/
  enum class ShiftTag { WaitingForStrike, WaitingForDefend, Spent };
  /***************************************************************************
    类型名称：AttackSegments
    功    能：记录一次攻击执行的分段计数。
    说    明：用执行序号区分同一实例的重放和嵌套出牌。
   ***************************************************************************/
  struct AttackSegments {
    std::uint64_t execution;
    int count = 0;
  };

  std::uint8_t owned = 0;
  bool lanternUsed = false;
  ShiftTag shiftTag = ShiftTag::WaitingForStrike;
  // 完全格挡后准备加成，下一次攻击绑定执行序号供各段共用。
  bool saltCrystalUsed = false;
  bool saltCrystalReady = false;
  std::uint64_t saltCrystalExecution = 0;
  // 第 2 轮选牌并保留，下一轮开始时消费所选编号。
  std::optional<CardInstanceId> slowNeedleCard;
  bool slowNeedleOffered = false;
  // 记录上次触发轮次及待完成的攻击，嵌套出牌按执行序号分别计数。
  std::uint32_t gearRound = 0;
  std::vector<AttackSegments> gearAttacks;
  bool featherBraceUsed = false;
  std::uint32_t ashSealRound = 0;
};

namespace EventRelicRuntime {

// 仅正式专属遗物；临时事件收益及 ER06/ER08 继续使用原有路径。
/***************************************************************************
  函数名称：Install
  功    能：登记事件遗物的持有状态。
  输入参数：relics：遗物；id：遗物定义编号。
  返 回 值：无。
  说    明：按遗物编号设置对应标记，后续由各战斗时机触发。
 ***************************************************************************/
void Install(EventRelicState& relics, RelicDefinitionId id);

// 传本次实际洗回的批次，不传当前抽牌堆的其他实例。
/***************************************************************************
  函数名称：QueueAfterReshuffle
  功    能：安排洗牌后的灯笼选牌。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份；shuffled：是否发生洗牌。
  返 回 值：无。
  说    明：要求持有者存活且尚未使用灯笼，候选限于本次洗入的牌。
 ***************************************************************************/
void QueueAfterReshuffle(ActionContext& context, PlayerId owner,
                         const std::vector<CardInstanceId>& shuffled);
/***************************************************************************
  函数名称：OnEnergyPaid
  功    能：检查支付能量后的羽饰防护。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态，通过引用传入；
            before：变化前的数据；after：变化后的数据。
  返 回 值：无。
  说    明：能量从正值降至零时触发一次格挡。
 ***************************************************************************/
void OnEnergyPaid(ActionContext& context, PlayerState& player, int before,
                  int after);

// 每次实际执行（含自动出牌、重放）有独立 executionNumber。收尾必须排在其重放之前。
/***************************************************************************
  函数名称：OnCardExecutionStarted
  功    能：更新出牌开始时的遗物状态。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态，通过引用传入；
            card：卡牌实例编号；kind：本次操作的类别。
  返 回 值：无。
  说    明：为下一次攻击绑定盐晶加成，并按初始牌类型推进交替记录。
 ***************************************************************************/
void OnCardExecutionStarted(ActionContext& context, PlayerState& player,
                            CardInstanceId card, CardClass kind);
/***************************************************************************
  函数名称：QueueCardExecutionFinished
  功    能：登记齿轮遗物的攻击收尾。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态；kind：本次操作的类别。
  返 回 值：无。
  说    明：按执行序号统计攻击段数，每轮最多触发一次。
 ***************************************************************************/
void QueueCardExecutionFinished(ActionContext& context,
                                const PlayerState& player, CardClass kind);

// 仅真实牌面攻击，在已经算出攻击修正、实际扣盾扣血之前调用；返回本段最终请求值。
/***************************************************************************
  函数名称：CardAttackDamage
  功    能：处理攻击牌的遗物伤害修正。
  输入参数：state：战斗状态，通过引用传入；actor：发起效果的实体编号；target：实体编号；
            amount：本次数值变化量。
  返 回 值：牌攻击伤害。
  说    明：仅对有效攻击实例和存活敌人计数，按执行序号应用盐晶加成。
 ***************************************************************************/
int CardAttackDamage(BattleState& state, EntityId actor, EntityId target,
                     int amount);
/***************************************************************************
  函数名称：OnDamageResolved
  功    能：检查完全格挡后的盐晶触发条件。
  输入参数：state：战斗状态，通过引用传入；request：本次请求；result：上一步的处理结果。
  返 回 值：无。
  说    明：仅正值攻击全部被格挡且未损失生命时检查持有者。
 ***************************************************************************/
void OnDamageResolved(BattleState& state, const DamageRequest& request,
                      const DamageResult& result);

// 在回合末手牌伤害后选牌；清手时保留选中的实例，虚无仍按既有优先级处理。
/***************************************************************************
  函数名称：QueueEndTurn
  功    能：安排第 2 轮结束时的慢针选牌。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份。
  返 回 值：无。
  说    明：仅为符合条件的存活持有者登记选牌行为。
 ***************************************************************************/
void QueueEndTurn(ActionContext& context, PlayerId owner);
/***************************************************************************
  函数名称：RetainsForCleanup
  功    能：判断选中的牌是否在轮末保留。
  输入参数：player：玩家状态；card：卡牌实例编号；round：当前轮次。
  返 回 值：满足保留条件时为 true。
  说    明：仅第 2 轮保留慢针选中的实例。
 ***************************************************************************/
bool RetainsForCleanup(const PlayerState& player, CardInstanceId card,
                       std::uint32_t round);
/***************************************************************************
  函数名称：OnTurnStarting
  功    能：处理慢针选中卡牌的费用变化。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：第 3 轮读取并清除所选编号，仍在手牌且允许固定费用时追加修正。
 ***************************************************************************/
void OnTurnStarting(BattleState& state, PlayerState& player,
                    const std::vector<CardDefinition>& cards);

// 调用点必须是主动消耗且实际移动成功；不用于虚无或清理。
/***************************************************************************
  函数名称：OnActiveExhaust
  功    能：处理主动消耗状态牌后的遗物格挡。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号。
  返 回 值：无。
  说    明：敌方行动和终局不触发，同一轮仅首次符合条件的消耗生效。
 ***************************************************************************/
void OnActiveExhaust(ActionContext& context, EntityId actor,
                     CardInstanceId card);

}  // namespace EventRelicRuntime
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EVENT_RELIC_RUNTIME_H_
