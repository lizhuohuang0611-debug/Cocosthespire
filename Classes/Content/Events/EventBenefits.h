#ifndef COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTBENEFITS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTBENEFITS_H_

#include <cstddef>
#include <optional>

#include "Content/Events/EventRun.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 仅供本场战斗装配，不进入永久遗物或掉落池。option 为事件目录的零基下标。
// 下场收益也能用于巨龙战；F 系仅限 dragon=true。未支持或在局外结算的选项返回空。
std::optional<battle::RelicDefinitionId> EventBenefitRelic(EventId id, std::size_t option, bool dragon);
const battle::RelicDefinition* FindEventBenefit(battle::RelicDefinitionId id);
const battle::IContentRule* FindEventBenefitRule(battle::ContentRuleId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTBENEFITS_H_
