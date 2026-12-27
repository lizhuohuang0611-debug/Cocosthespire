#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICREGISTRY_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICREGISTRY_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Content/CardCatalog.h"

namespace cts::content {

// 查询身份与来源，不改变任何抽取池。初始替换不与默认初始同时发放。
enum class RelicFamily {
  Starter,
  Replacement,
  Ancient,
  Regular,
  Shop,
  Boss,
  Event
};
enum class RelicSupport { CatalogOnly, Partial, Adventure, Battle };
struct RelicRecord {
  battle::RelicDefinitionId id;
  std::string code;
  std::string_view name;
  RelicFamily family;
  std::optional<CardPool> character;
  Rarity rarity;
  RelicSupport support;
};

// 同一份只读记录，按运行时 ID 或设计编号查询；占位物不是真实遗物。
const std::vector<RelicRecord>& AllRelics();
const RelicRecord* LookupRelic(battle::RelicDefinitionId id);
const RelicRecord* LookupRelic(std::string_view code);

}  // namespace cts::content
#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICREGISTRY_H_
