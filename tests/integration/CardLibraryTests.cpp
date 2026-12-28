/***************************************************************************
  文件名称：CardLibraryTests.cpp
  功    能：验证牌图鉴相关的行为和边界条件。
  调用关系：CTest目标cts_card_library_tests，链接cts_content。
  说    明：不依赖Cocos、存档、网络或战斗实例。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "Common/GameTypes.h"
#include "Content/CardCatalog.h"
#include "Content/CardDescriptions.h"
#include "UI/CardLibraryData.h"

namespace {
using namespace cts::content;
using namespace cocosthespire;

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

/***************************************************************************
  函数名称：CheckCostText
  功    能：验证费用文本的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、CardLibraryCostText、view.CostLabel。
 ***************************************************************************/
void CheckCostText() {
  CardInfo zero{};
  zero.baseCost = 0;
  zero.upgradedCost = 0;
  Require(CardLibraryCostText(zero, false) == "0" &&
              CardLibraryCostText(zero, true) == "0",
          "零费用不能与缺省费用混淆");

  CardInfo x{};
  x.baseCost = kXCost;
  Require(CardLibraryCostText(x, false) == "X", "X 费用文本错误");

  CardInfo unplayable{};
  unplayable.baseCost = kUnplayable;
  Require(CardLibraryCostText(unplayable, false) == "不可打出",
          "不可打出费用文本错误");

  CardInfo missing{};
  Require(CardLibraryCostText(missing, false) == "未定", "缺省费用文本错误");

  CardInfo upgraded{};
  upgraded.upgradedCost = 1;
  Require(CardLibraryCostText(upgraded, false) == "未定" &&
              CardLibraryCostText(upgraded, true) == "1",
          "升级费用与基础费用未区分");

  CardViewData view;
  view.cost = 0;
  view.cost_missing = false;
  view.unplayable = false;
  view.x_cost = false;
  Require(view.CostLabel() == "0", "卡面零费用文本错误");
  view.cost_missing = true;
  Require(view.CostLabel() == "—", "卡面缺省费用文本错误");
  view.cost_missing = false;
  view.unplayable = true;
  Require(view.CostLabel() == "禁打", "卡面不可打出文本错误");
  view.unplayable = false;
  view.x_cost = true;
  Require(view.CostLabel() == "X", "卡面 X 费用文本错误");
}

/***************************************************************************
  函数名称：CheckFilters
  功    能：验证筛选条件的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardLibraryCards、Require、CardLibraryCount。
 ***************************************************************************/
void CheckFilters() {
  for (const CardKind kind :
       {CardKind::Attack, CardKind::Skill, CardKind::Power, CardKind::Status,
        CardKind::Curse}) {
    CardLibraryFilter filter;
    filter.kind = kind;
    const auto cards = CardLibraryCards(CardLibraryTab::All, filter);
    Require(CardLibraryCount(CardLibraryTab::All, filter) == cards.size(),
            "按类型筛选计数不一致");
    for (const auto* card : cards) {
      Require(card->kind == kind, "按类型筛选返回了错误卡牌");
    }
  }

  for (const Rarity rarity : {Rarity::Basic, Rarity::Common, Rarity::Uncommon,
                              Rarity::Rare, Rarity::Ancient, Rarity::Special}) {
    CardLibraryFilter filter;
    filter.rarity = rarity;
    const auto cards = CardLibraryCards(CardLibraryTab::All, filter);
    Require(CardLibraryCount(CardLibraryTab::All, filter) == cards.size(),
            "按稀有度筛选计数不一致");
    for (const auto* card : cards) {
      Require(card->rarity == rarity, "按稀有度筛选返回了错误卡牌");
    }
  }

  for (const bool multiplayer : {false, true}) {
    CardLibraryFilter filter;
    filter.multiplayer_only = multiplayer;
    const auto cards = CardLibraryCards(CardLibraryTab::All, filter);
    Require(CardLibraryCount(CardLibraryTab::All, filter) == cards.size(),
            "按联机专属筛选计数不一致");
    for (const auto* card : cards) {
      Require(card->multiplayerOnly == multiplayer,
              "按联机专属筛选返回了错误卡牌");
    }
  }

  if (!CardCatalog().empty()) {
    const std::string query(CardCatalog().front().name);
    CardLibraryFilter filter;
    filter.query = query;
    const auto cards = CardLibraryCards(CardLibraryTab::All, filter);
    Require(!cards.empty(), "按名称搜索没有命中已知卡牌");
    for (const auto* card : cards) {
      const std::string name(card->name);
      const std::string description = DescribeCard(card->id, false);
      Require(name.find(query) != std::string::npos ||
                  description.find(query) != std::string::npos,
              "搜索结果不包含查询文本");
    }
  }
}

/***************************************************************************
  函数名称：CheckTabs
  功    能：验证标签页的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、CardLibraryTotalCount、CardCatalog。
 ***************************************************************************/
void CheckTabs() {
  Require(CardLibraryTotalCount() == CardCatalog().size(),
          "总卡数与目录不一致");
  Require(CardLibraryTabsCoverCatalog(),
          "角色/公共标签的并集未覆盖全部目录或存在重复");

  const std::vector<CardLibraryTab> partition{
      CardLibraryTab::Ironclad, CardLibraryTab::Silent, CardLibraryTab::Ronin,
      CardLibraryTab::Public};
  std::size_t sum = 0;
  std::set<cts::battle::CardDefinitionId> seen;
  for (const CardLibraryTab tab : partition) {
    const auto cards = CardLibraryCards(tab);
    sum += cards.size();
    for (const auto* card : cards) {
      Require(CardLibraryTabMatches(tab, *card),
              "标签返回了不属于该标签的卡牌");
      Require(seen.insert(card->id).second, "角色/公共标签之间存在重复卡牌");
    }
  }
  Require(sum == CardCatalog().size(), "角色/公共标签数量之和与目录不一致");
  Require(CardLibraryCards(CardLibraryTab::All).size() == CardCatalog().size(),
          "全部标签未包含全部目录");

  std::size_t pending = 0;
  for (const auto& card : CardCatalog()) {
    if (!card.playable.has_value()) {
      ++pending;
    }
  }
  Require(CardLibraryPendingCount() == pending, "未实装数量与目录不一致");
}

}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行牌图鉴相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckTabs();
    CheckFilters();
    CheckCostText();
    std::cout << "[PASS] card library: " << CardLibraryTotalCount()
              << " cards, " << CardLibraryPendingCount() << " pending\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
