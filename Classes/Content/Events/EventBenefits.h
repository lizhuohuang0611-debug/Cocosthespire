/***************************************************************************
  文件名称：EventBenefits.h
  功    能：声明用于把事件收益转换为战斗配置及特殊规则的接口和数据类型。
  调用关系：AdventureRewards、AdventureRun、BattleContent 引用本文件的声明，
            主要使用 EventRun、ContentProvider 中的声明。
  说    明：具体实现位于 EventBenefits.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTBENEFITS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTBENEFITS_H_

#include <cstddef>
#include <optional>
#include <vector>

#include "Content/Events/EventRun.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 仅供本场战斗装配，不进入永久遗物或掉落池。option 为事件目录的零基下标。
// 下场收益也能用于巨龙战；F 系仅限 dragon=true。未支持或在局外结算的选项返回空。
/***************************************************************************
  函数名称：EventBenefitRelic
  功    能：取得事件收益遗物。
  输入参数：id：事件编号；option：选项下标；dragon：是否为巨龙战。
  返 回 值：遗物定义编号，未取得结果时为空。
  说    明：用于游戏内容中的把事件收益转换为战斗配置及特殊规则。
 ***************************************************************************/
std::optional<battle::RelicDefinitionId> EventBenefitRelic(EventId id,
                                                           std::size_t option,
                                                           bool dragon);
// 每点收益装配一个仅对持有者首轮生效的钩子，可与事件或其他斩杀叠加。
/***************************************************************************
  函数名称：AppendCardBenefits
  功    能：追加牌收益。
  输入参数：relics：遗物；energy：能量；draw：抽牌。
  返 回 值：无。
  说    明：用于游戏内容中的把事件收益转换为战斗配置及特殊规则。
 ***************************************************************************/
void AppendCardBenefits(std::vector<battle::RelicDefinitionId>& relics,
                        int energy, int draw);
/***************************************************************************
  函数名称：FindEventBenefit
  功    能：查找事件收益。
  输入参数：id：遗物定义编号。
  返 回 值：遗物及其触发配置指针。
  说    明：用于游戏内容中的把事件收益转换为战斗配置及特殊规则。
 ***************************************************************************/
const battle::RelicDefinition* FindEventBenefit(battle::RelicDefinitionId id);
/***************************************************************************
  函数名称：FindEventBenefitRule
  功    能：查找事件收益规则。
  输入参数：id：待定位的内容规则编号。
  返 回 值：I内容规则指针。
  说    明：用于游戏内容中的把事件收益转换为战斗配置及特殊规则。
 ***************************************************************************/
const battle::IContentRule* FindEventBenefitRule(battle::ContentRuleId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTBENEFITS_H_
