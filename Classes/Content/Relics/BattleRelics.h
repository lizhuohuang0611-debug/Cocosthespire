#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BATTLERELICS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BATTLERELICS_H_

#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 仅提供已可完整结算的通用战斗遗物。初始遗物仍由角色注册表处理。
const battle::RelicDefinition* FindBattleRelic(battle::RelicDefinitionId id);
const battle::IContentRule* FindRelicRule(battle::ContentRuleId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BATTLERELICS_H_
