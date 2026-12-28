/***************************************************************************
  文件名称：AutoPlaySystem.h
  功    能：根据触发条件选择卡牌并安排自动打出。
  调用关系：CardTriggers、RuntimeEffectSystem、TurnManager 引用本文件的声明，
            主要使用 GameAction、ContentProvider 中的声明。
  说    明：自动出牌从实际牌区读取实例，结算时使用当前目标和牌面。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_AUTO_PLAY_SYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_AUTO_PLAY_SYSTEM_H_

#include <memory>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

// 在当前行为链中逐张尝试堆顶牌。useX 时首次执行读取所属出牌的 X，加上 count。
// 不进入手牌、不扣能量；选牌等待和剩余张数由原执行器的计划栈保存。
/***************************************************************************
  函数名称：MakeAutoPlayAction
  功    能：构造自动出牌行为。
  输入参数：actor：发起效果的实体编号；spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：按固定张数或 X 值决定次数，保留结算后消耗选项。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeAutoPlayAction(EntityId actor,
                                               AutoPlaySpec spec,
                                               const ContentRegistry& registry);

// 仅由主动选弃、实抽及相应的轮末/牌面响应登记；子计划执行时重验原实例和牌区。
/***************************************************************************
  函数名称：QueueSly
  功    能：安排被弃置的奇巧牌自动打出。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号。
  返 回 值：无。
  说    明：检查当前牌面及实例的本场和本轮标记。
 ***************************************************************************/
void QueueSly(ActionContext& context, EntityId actor, CardInstanceId card);
/***************************************************************************
  函数名称：QueueDrawnStrike
  功    能：安排刚抽到的打击牌自动打出。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号。
  返 回 值：无。
  说    明：要求玩家存活且已启用自动打击，按牌面标签识别。
 ***************************************************************************/
void QueueDrawnStrike(ActionContext& context, EntityId actor,
                      CardInstanceId card);
/***************************************************************************
  函数名称：QueueExhaustedAtEnd
  功    能：安排轮末从消耗区自动出牌。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号。
  返 回 值：无。
  说    明：只处理带轮末自动打出标记的实例。
 ***************************************************************************/
void QueueExhaustedAtEnd(ActionContext& context, EntityId actor);
/***************************************************************************
  函数名称：QueueRandomAttack
  功    能：随机安排一张攻击牌自动打出。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号。
  返 回 值：无。
  说    明：从符合条件的实例中用持有者的效果随机流抽取，无候选时跳过。
 ***************************************************************************/
void QueueRandomAttack(ActionContext& context, EntityId actor);
/***************************************************************************
  函数名称：QueueExhaustedShivs
  功    能：安排消耗区中的小刀攻击目标。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；target：实体编号；
            upgrade：是否采用升级效果。
  返 回 值：无。
  说    明：按要求先升级可升级的小刀，执行时重新检查目标保护状态。
 ***************************************************************************/
void QueueExhaustedShivs(ActionContext& context, EntityId actor,
                         EntityId target, bool upgrade);

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_AUTO_PLAY_SYSTEM_H_
