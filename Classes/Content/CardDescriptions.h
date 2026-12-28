/***************************************************************************
  文件名称：CardDescriptions.h
  功    能：声明用于生成卡牌、选项及状态的中文说明的接口和数据类型。
  调用关系：BattleFacadeAdapter、GameSession、AdvancedCardsTests 引用本文件的声明，
            主要使用 CardCatalog 中的声明。
  说    明：具体实现位于 CardDescriptions.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_CARDDESCRIPTIONS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_CARDDESCRIPTIONS_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "Content/CardCatalog.h"

namespace cts::content {

// 战斗手牌、奖励、商店与牌组共用的 UTF-8 纯文本。显示基础值及条件，不预测实际伤害。
// 无效 ID、未发布、无升级形态分别返回说明，不回退到基础版。可用性仍查 CanPlayForm。
/***************************************************************************
  函数名称：DescribeCard
  功    能：生成牌的说明文本。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态，默认为 false。
  返 回 值：用于界面展示的中文说明。
  说    明：用于游戏内容中的生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
std::string DescribeCard(battle::CardDefinitionId id, bool upgraded = false);
/***************************************************************************
  函数名称：DescribeCard
  功    能：生成牌的说明文本。
  输入参数：entry：当前记录。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 DescribeCard。
 ***************************************************************************/
inline std::string DescribeCard(battle::DeckEntry entry) {
  return DescribeCard(entry.definition, entry.upgraded);
}

// 本次出牌中从 0 开始的第几组选牌（不是请求 ID）；无对应选择时返回空串。
// live 为房主当前规则，按实际可选范围生成提示；来源或数量不匹配时不猜用途。
/***************************************************************************
  函数名称：DescribeCardChoice
  功    能：生成牌选择的说明文本。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态；choiceIndex：选择索引，默认为 0；
            live：存活，默认为 nullptr。
  返 回 值：用于界面展示的中文说明。
  说    明：用于游戏内容中的生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
std::string DescribeCardChoice(battle::CardDefinitionId id, bool upgraded,
                               std::size_t choiceIndex = 0,
                               const battle::TargetRule* live = nullptr);
// 只有快照而无可靠出牌上下文时，仍可显示正确的牌区和数量。
/***************************************************************************
  函数名称：DescribeCardChoice
  功    能：生成牌选择的说明文本。
  输入参数：rule：限制候选和选择数量的规则。
  返 回 值：用于界面展示的中文说明。
  说    明：用于游戏内容中的生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
std::string DescribeCardChoice(const battle::TargetRule& rule);

// 状态名称和悬停说明均使用 Core 的 StatusTypeId。
/***************************************************************************
  函数名称：StatusName
  功    能：取得状态名称。
  输入参数：id：状态类型编号。
  返 回 值：状态名称对应的文本。
  说    明：用于游戏内容中的生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
std::string StatusName(battle::StatusTypeId id);
/***************************************************************************
  函数名称：DescribeStatus
  功    能：生成状态的说明文本。
  输入参数：id：状态类型编号。
  返 回 值：用于界面展示的中文说明。
  说    明：用于游戏内容中的生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
std::string DescribeStatus(battle::StatusTypeId id);
// 公开战斗状态的悬停文本，使用实际数值、倒计时与触发进度。
/***************************************************************************
  函数名称：DescribeStatus
  功    能：生成状态的说明文本。
  输入参数：id：状态类型编号；amount：本次数值变化量；remainingTurns：剩余回合。
  返 回 值：用于界面展示的中文说明。
  说    明：用于游戏内容中的生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
std::string DescribeStatus(battle::StatusTypeId id, int amount,
                           std::optional<std::uint32_t> remainingTurns);
/***************************************************************************
  函数名称：PlayerAbilityBadgeAmount
  功    能：玩家能力徽章数值。
  输入参数：id：状态类型编号；amount：本次数值变化量。
  返 回 值：玩家能力徽章数值对应的文本。
  说    明：用于游戏内容中的生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
std::string PlayerAbilityBadgeAmount(battle::StatusTypeId id, int amount);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CARDDESCRIPTIONS_H_
