#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BATTLERELICS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BATTLERELICS_H_

#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 常规、商店和首领遗物的战斗钩子。初始遗物由角色注册表处理；
// 通用首领遗物的局外代价及 BG18 的战斗类型筛选由冒险层处理。
const battle::RelicDefinition* FindBattleRelic(battle::RelicDefinitionId id);
const battle::IContentRule* FindRelicRule(battle::ContentRuleId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BATTLERELICS_H_
