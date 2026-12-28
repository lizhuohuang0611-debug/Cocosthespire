/***************************************************************************
  文件名称：MissingColorless.h
  功    能：声明用于处理无色牌的特殊操作和触发条件的接口和数据类型。
  调用关系：CardTriggers、RuntimeEffectSystem 引用本文件的声明，
            主要使用 GameAction、ContentTypes 中的声明。
  说    明：具体实现位于 MissingColorless.cpp，调用方通过本文件使用战斗规则接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_MISSING_COLORLESS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_MISSING_COLORLESS_H_

#include <memory>
#include <vector>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {
class ActionContext;
class ContentRegistry;
struct PlayerState;

/***************************************************************************
  函数名称：MakeColorlessOperation
  功    能：构造无色牌操作。
  输入参数：actor：发起效果的实体编号；targets：按选择顺序提供的目标集合；spec：待解释的效果规格；
            registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的处理无色牌的特殊操作和触发条件。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeColorlessOperation(
    EntityId actor, const std::vector<EntityId>& targets,
    const ColorlessOperationSpec& spec, const ContentRegistry& registry);
/***************************************************************************
  函数名称：ValidColorlessTrigger
  功    能：检查无色牌触发器是否合法。
  输入参数：spec：待解释的效果规格。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战斗规则中的处理无色牌的特殊操作和触发条件。
 ***************************************************************************/
bool ValidColorlessTrigger(const CardTriggerSpec& spec);
/***************************************************************************
  函数名称：RunColorlessTrigger
  功    能：执行无色牌触发器。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态，通过引用传入；
            spec：待解释的效果规格。
  返 回 值：当前步骤的完成、等待、取消或故障结果。
  说    明：用于战斗规则中的处理无色牌的特殊操作和触发条件。
 ***************************************************************************/
StepResult RunColorlessTrigger(ActionContext& context, PlayerState& player,
                               const CardTriggerSpec& spec);

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_MISSING_COLORLESS_H_
