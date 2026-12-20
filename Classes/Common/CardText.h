#pragma once

// 卡面说明：战斗、奖励、牌组和事件选牌共用同一份文本生成逻辑。

#include <string>

#include "Common/BattleApi.h"
#include "Content/CardCatalog.h"
#include "Core/Contracts/ContentTypes.h"

namespace cocosthespire {

/// 按正式卡牌定义生成卡面说明；upgraded 决定使用升级形态。
std::string DescribeCard(const cts::content::CardInfo& info, bool upgraded);

/// 直接描述一个卡牌形态（主要用于测试和复用）。
std::string DescribeCardForm(const battle::CardForm& form);

/// 状态编号对应的中文名。
std::string StatusDisplayName(battle::StatusTypeId id);

} // namespace cocosthespire
