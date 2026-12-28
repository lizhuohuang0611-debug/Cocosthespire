/***************************************************************************
  文件名称：MissingColorless.h
  功    能：处理无色牌的特殊操作和触发条件。
  调用关系：CardTriggers、RuntimeEffectSystem 引用本文件的声明，
            主要使用 GameAction、ContentTypes 中的声明。
  说    明：发现候选由内容库提供，恢复时仅接受原请求中的选择。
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
  功    能：构造无色牌特殊操作行为。
  输入参数：actor：发起效果的实体编号；targets：按选择顺序提供的目标集合；spec：待解释的效果规格；
            registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：按操作校验目标、数值和升级标记，非法组合返回空指针。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeColorlessOperation(
    EntityId actor, const std::vector<EntityId>& targets,
    const ColorlessOperationSpec& spec, const ContentRegistry& registry);
/***************************************************************************
  函数名称：ValidColorlessTrigger
  功    能：校验无色牌触发规则。
  输入参数：spec：待解释的效果规格。
  返 回 值：支持该组合时为 true。
  说    明：限制触发时机、响应类型及规格参数。
 ***************************************************************************/
bool ValidColorlessTrigger(const CardTriggerSpec& spec);
/***************************************************************************
  函数名称：RunColorlessTrigger
  功    能：执行无色牌触发响应。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态，通过引用传入；
            spec：待解释的效果规格。
  返 回 值：完成、等待选择、取消当前链或内部故障。
  说    明：先检查终局、持有者和规格，再安排相应效果。
 ***************************************************************************/
StepResult RunColorlessTrigger(ActionContext& context, PlayerState& player,
                               const CardTriggerSpec& spec);

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_MISSING_COLORLESS_H_
