/***************************************************************************
  文件名称：AutoPlaySystem.h
  功    能：声明用于根据触发条件选择卡牌并安排自动打出的接口和数据类型。
  调用关系：CardTriggers、RuntimeEffectSystem、TurnManager 引用本文件的声明，
            主要使用 GameAction、ContentProvider 中的声明。
  说    明：具体实现位于 AutoPlaySystem.cpp，调用方通过本文件使用战斗规则接口。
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
  说    明：用于战斗规则中的根据触发条件选择卡牌并安排自动打出。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeAutoPlayAction(EntityId actor,
                                               AutoPlaySpec spec,
                                               const ContentRegistry& registry);

// 仅由主动选弃、实抽及相应的轮末/牌面响应登记；子计划执行时重验原实例和牌区。
/***************************************************************************
  函数名称：QueueSly
  功    能：队列狡猾。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号。
  返 回 值：无。
  说    明：用于战斗规则中的根据触发条件选择卡牌并安排自动打出。
 ***************************************************************************/
void QueueSly(ActionContext& context, EntityId actor, CardInstanceId card);
/***************************************************************************
  函数名称：QueueDrawnStrike
  功    能：队列已抽到的牌打击。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号。
  返 回 值：无。
  说    明：用于战斗规则中的根据触发条件选择卡牌并安排自动打出。
 ***************************************************************************/
void QueueDrawnStrike(ActionContext& context, EntityId actor,
                      CardInstanceId card);
/***************************************************************************
  函数名称：QueueExhaustedAtEnd
  功    能：队列已消耗位于结束。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号。
  返 回 值：无。
  说    明：用于战斗规则中的根据触发条件选择卡牌并安排自动打出。
 ***************************************************************************/
void QueueExhaustedAtEnd(ActionContext& context, EntityId actor);
/***************************************************************************
  函数名称：QueueRandomAttack
  功    能：队列随机攻击。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号。
  返 回 值：无。
  说    明：用于战斗规则中的根据触发条件选择卡牌并安排自动打出。
 ***************************************************************************/
void QueueRandomAttack(ActionContext& context, EntityId actor);
/***************************************************************************
  函数名称：QueueExhaustedShivs
  功    能：队列已消耗小刀。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；target：实体编号；
            upgrade：是否采用升级效果。
  返 回 值：无。
  说    明：用于战斗规则中的根据触发条件选择卡牌并安排自动打出。
 ***************************************************************************/
void QueueExhaustedShivs(ActionContext& context, EntityId actor,
                         EntityId target, bool upgrade);

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_AUTO_PLAY_SYSTEM_H_
