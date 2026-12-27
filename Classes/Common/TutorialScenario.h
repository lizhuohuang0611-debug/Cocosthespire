#pragma once

#include "Content/Events/EventCatalog.h"
#include "Content/Potions/PotionCatalog.h"

namespace cocosthespire {

// 保留首场遭遇和战斗种子，沿已有路线前进。教程只修改两个中间节点的类型。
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

}  // namespace cocosthespire
