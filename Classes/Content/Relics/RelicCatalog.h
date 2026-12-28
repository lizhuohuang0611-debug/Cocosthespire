/***************************************************************************
  文件名称：RelicCatalog.h
  功    能：声明用于按来源与稀有度登记常规遗物的接口和数据类型。
  调用关系：GameSession、RelicInfo、AdventureResources 引用本文件的声明，
            主要使用 CardCatalog 中的声明。
  说    明：具体实现位于 RelicCatalog.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICCATALOG_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICCATALOG_H_

#include <array>
#include <optional>
#include <string_view>

#include "Content/CardCatalog.h"

namespace cts::content {

/***************************************************************************
  类型名称：RelicSource
  功    能：区分遗物来源的取值。
  说    明：取值包括 Regular、Shop。
 ***************************************************************************/
enum class RelicSource { Regular, Shop };

/***************************************************************************
  类型名称：RelicInfo
  功    能：保存遗物信息相关的编号、错误码、名称。
  说    明：包含 id、code、name、source、rarity 等字段。
 ***************************************************************************/
struct RelicInfo {
  battle::RelicDefinitionId id;
  std::string_view code;
  std::string_view name;
  RelicSource source;
  Rarity rarity;
  std::optional<CardPool> character;
  std::string_view effect;
};

/***************************************************************************
  函数名称：CommonRelic
  功    能：取得普通遗物。
  输入参数：n：数值参数。
  返 回 值：遗物定义编号。
  说    明：用于游戏内容中的按来源与稀有度登记常规遗物。
 ***************************************************************************/
constexpr battle::RelicDefinitionId CommonRelic(unsigned n) {
  return battle::RelicDefinitionId{5100u + n};
}
/***************************************************************************
  函数名称：UncommonRelic
  功    能：取得罕见遗物。
  输入参数：n：数值参数。
  返 回 值：遗物定义编号。
  说    明：用于游戏内容中的按来源与稀有度登记常规遗物。
 ***************************************************************************/
constexpr battle::RelicDefinitionId UncommonRelic(unsigned n) {
  return battle::RelicDefinitionId{5200u + n};
}
/***************************************************************************
  函数名称：RareRelic
  功    能：取得稀有遗物。
  输入参数：n：数值参数。
  返 回 值：遗物定义编号。
  说    明：用于游戏内容中的按来源与稀有度登记常规遗物。
 ***************************************************************************/
constexpr battle::RelicDefinitionId RareRelic(unsigned n) {
  return battle::RelicDefinitionId{5300u + n};
}
/***************************************************************************
  函数名称：ShopRelic
  功    能：取得商店遗物。
  输入参数：n：数值参数。
  返 回 值：遗物定义编号。
  说    明：用于游戏内容中的按来源与稀有度登记常规遗物。
 ***************************************************************************/
constexpr battle::RelicDefinitionId ShopRelic(unsigned n) {
  return battle::RelicDefinitionId{6000u + n};
}

inline constexpr battle::RelicDefinitionId kBrimstone{6101};
inline constexpr battle::RelicDefinitionId kTwistedFunnel{6201};

// 仅用于池耗尽时补位，不属于目录。
inline constexpr battle::RelicDefinitionId kRelicPlaceholder{6999};

/***************************************************************************
  函数名称：RelicCatalog
  功    能：取得遗物目录。
  输入参数：无。
  返 回 值：array遗物信息132的引用。
  说    明：用于游戏内容中的按来源与稀有度登记常规遗物。
 ***************************************************************************/
const std::array<RelicInfo, 132>& RelicCatalog();
/***************************************************************************
  函数名称：FindRelicInfo
  功    能：查找遗物信息。
  输入参数：id：遗物定义编号。
  返 回 值：遗物信息指针。
  说    明：用于游戏内容中的按来源与稀有度登记常规遗物。
 ***************************************************************************/
const RelicInfo* FindRelicInfo(battle::RelicDefinitionId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICCATALOG_H_
