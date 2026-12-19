#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICCATALOG_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICCATALOG_H_

#include <array>
#include <optional>
#include <string_view>

#include "Content/CardCatalog.h"

namespace cts::content {

enum class RelicSource { Regular, Shop };

struct RelicInfo {
  battle::RelicDefinitionId id;
  std::string_view code;
  std::string_view name;
  RelicSource source;
  Rarity rarity;
  std::optional<CardPool> character;
  std::string_view effect;
};

constexpr battle::RelicDefinitionId CommonRelic(unsigned n) {
  return battle::RelicDefinitionId{5100u + n};
}
constexpr battle::RelicDefinitionId UncommonRelic(unsigned n) {
  return battle::RelicDefinitionId{5200u + n};
}
constexpr battle::RelicDefinitionId RareRelic(unsigned n) {
  return battle::RelicDefinitionId{5300u + n};
}
constexpr battle::RelicDefinitionId ShopRelic(unsigned n) {
  return battle::RelicDefinitionId{6000u + n};
}

inline constexpr battle::RelicDefinitionId kBrimstone{6101};
inline constexpr battle::RelicDefinitionId kTwistedFunnel{6201};

// 仅用于池耗尽时补位，不属于目录。
inline constexpr battle::RelicDefinitionId kRelicPlaceholder{6999};

const std::array<RelicInfo, 132>& RelicCatalog();
const RelicInfo* FindRelicInfo(battle::RelicDefinitionId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICCATALOG_H_
