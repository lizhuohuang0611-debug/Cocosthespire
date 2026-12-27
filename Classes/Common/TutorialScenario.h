#pragma once

#include "Content/Events/EventCatalog.h"
#include "Content/Potions/PotionCatalog.h"

namespace cocosthespire {

// Preserve the generated first encounter and battle seed. The route follows
// existing edges; only the two middle nodes change type in tutorial mode.
inline constexpr unsigned kTutorialSeed = 236;
inline constexpr int kTutorialNode = 0;
inline constexpr int kTutorialRelicNode = 1;
inline constexpr int kTutorialPotionNode = 2;
inline constexpr int kTutorialFinalNode = 25;
inline constexpr auto kTutorialRelicEvent = cts::content::EventId::Y03;
inline constexpr auto kTutorialPotionEvent = cts::content::EventId::T04;
inline constexpr cts::battle::RelicDefinitionId kTutorialRelic{4003};
inline constexpr auto kTutorialPotion = cts::content::PotionId::MutagenicOil;
inline constexpr std::size_t kTutorialEventOption = 0;

} // namespace cocosthespire
