/***************************************************************************
  文件名称：BattleRelics.h
  功    能：声明用于查询可用于战斗的遗物定义及触发规则的接口和数据类型。
  调用关系：BattleContent、RelicPool、BattleRelicTests 引用本文件的声明，
            主要使用 ContentProvider 中的声明。
  说    明：具体实现位于 BattleRelics.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BATTLERELICS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BATTLERELICS_H_

#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 常规、商店和首领遗物的战斗钩子。初始遗物由角色注册表处理；
// 通用首领遗物的局外代价及 BG18 的战斗类型筛选由冒险层处理。
/***************************************************************************
  函数名称：FindBattleRelic
  功    能：查找战斗遗物。
  输入参数：id：遗物定义编号。
  返 回 值：遗物及其触发配置指针。
  说    明：用于游戏内容中的查询可用于战斗的遗物定义及触发规则。
 ***************************************************************************/
const battle::RelicDefinition* FindBattleRelic(battle::RelicDefinitionId id);
/***************************************************************************
  函数名称：FindRelicRule
  功    能：查找遗物规则。
  输入参数：id：待定位的内容规则编号。
  返 回 值：I内容规则指针。
  说    明：用于游戏内容中的查询可用于战斗的遗物定义及触发规则。
 ***************************************************************************/
const battle::IContentRule* FindRelicRule(battle::ContentRuleId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BATTLERELICS_H_
