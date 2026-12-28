/***************************************************************************
  文件名称：PileOperations.h
  功    能：声明用于将牌堆操作规格转换为战斗行为的接口和数据类型。
  调用关系：CardTriggers、RuntimeEffectSystem、PileCardsTests 引用本文件的声明，
            主要使用 GameAction、ContentProvider 中的声明。
  说    明：具体实现位于 PileOperations.cpp，调用方通过本文件使用战斗规则接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PILEOPERATIONS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PILEOPERATIONS_H_

#include <memory>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
// 预检只读静态规格和可信定义，非法返回空。牌区、容量、随机流在行为执行时读取。
/***************************************************************************
  函数名称：MakePileOperation
  功    能：构造牌堆操作。
  输入参数：actor：发起效果的实体编号；spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的将牌堆操作规格转换为战斗行为。
 ***************************************************************************/
std::unique_ptr<GameAction> MakePileOperation(EntityId actor,
                                              const PileOperationSpec& spec,
                                              const ContentRegistry& registry);
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PILEOPERATIONS_H_
