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
std::string DescribeCard(battle::CardDefinitionId id, bool upgraded = false);
inline std::string DescribeCard(battle::DeckEntry entry) {
  return DescribeCard(entry.definition, entry.upgraded);
}

// 本次出牌中从 0 开始的第几组选牌（不是请求 ID）；无对应选择时返回空串。
// live 为房主当前规则，按实际可选范围生成提示；来源或数量不匹配时不猜用途。
std::string DescribeCardChoice(battle::CardDefinitionId id, bool upgraded,
                               std::size_t choiceIndex = 0,
                               const battle::TargetRule* live = nullptr);
// 只有快照而无可靠出牌上下文时，仍可显示正确的牌区和数量。
std::string DescribeCardChoice(const battle::TargetRule& rule);

// 状态名称和悬停说明均使用 Core 的 StatusTypeId。
std::string StatusName(battle::StatusTypeId id);
std::string DescribeStatus(battle::StatusTypeId id);
// 公开战斗状态的悬停文本，使用实际数值、倒计时与触发进度。
std::string DescribeStatus(battle::StatusTypeId id, int amount,
                           std::optional<std::uint32_t> remainingTurns);
std::string PlayerAbilityBadgeAmount(battle::StatusTypeId id, int amount);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CARDDESCRIPTIONS_H_
