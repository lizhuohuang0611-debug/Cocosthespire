/***************************************************************************
  文件名称：RelicRegistry.h
  功    能：汇总遗物来源、支持范围及查询入口。
  调用关系：GameSession、RelicInfo、BattleContent 引用本文件的声明，
            主要使用 CardCatalog 中的声明。
  说    明：具体实现位于 RelicRegistry.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICREGISTRY_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICREGISTRY_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Content/CardCatalog.h"

namespace cts::content {

// 查询身份与来源，不改变任何抽取池。初始替换不与默认初始同时发放。
/***************************************************************************
  类型名称：RelicFamily
  功    能：区分遗物类别的取值。
  说    明：取值包括 Starter、Replacement、Ancient、Regular、Shop 等。
 ***************************************************************************/
enum class RelicFamily {
  Starter,
  Replacement,
  Ancient,
  Regular,
  Shop,
  Boss,
  Event
};
/***************************************************************************
  类型名称：RelicSupport
  功    能：区分遗物支援的取值。
  说    明：取值包括 CatalogOnly、Partial、Adventure、Battle。
 ***************************************************************************/
enum class RelicSupport { CatalogOnly, Partial, Adventure, Battle };
/***************************************************************************
  类型名称：RelicRecord
  功    能：保存遗物记录相关的编号、错误码、名称。
  说    明：包含 id、code、name、family、character 等字段。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：AllRelics
  功    能：取得全部遗物。
  输入参数：无。
  返 回 值：遗物记录列表的引用。
  说    明：用于游戏内容中的汇总遗物来源、支持范围及查询入口。
 ***************************************************************************/
const std::vector<RelicRecord>& AllRelics();
/***************************************************************************
  函数名称：LookupRelic
  功    能：计算遗物记录中的查询遗物。
  输入参数：id：遗物定义编号。
  返 回 值：遗物记录指针。
  说    明：用于游戏内容中的汇总遗物来源、支持范围及查询入口。
 ***************************************************************************/
const RelicRecord* LookupRelic(battle::RelicDefinitionId id);
/***************************************************************************
  函数名称：LookupRelic
  功    能：计算遗物记录中的查询遗物。
  输入参数：code：用于区分错误或状态的编号。
  返 回 值：遗物记录指针。
  说    明：用于游戏内容中的汇总遗物来源、支持范围及查询入口。
 ***************************************************************************/
const RelicRecord* LookupRelic(std::string_view code);

}  // namespace cts::content
#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICREGISTRY_H_
