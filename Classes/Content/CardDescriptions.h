#ifndef COCOSTHESPIRE_CLASSES_CONTENT_CARDDESCRIPTIONS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_CARDDESCRIPTIONS_H_

#include <cstddef>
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
// 用于弹窗标题，合法候选和实际可选数量仍以 pendingChoice 为准。
std::string DescribeCardChoice(battle::CardDefinitionId id, bool upgraded,
                               std::size_t choiceIndex = 0);

// 状态名称和悬停说明均使用 Core 的 StatusTypeId。
std::string StatusName(battle::StatusTypeId id);
std::string DescribeStatus(battle::StatusTypeId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CARDDESCRIPTIONS_H_
