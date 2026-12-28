/***************************************************************************
  文件名称：CardLibraryData.cpp
  功    能：实现整理图鉴分类、筛选条件和显示信息。
  调用关系：CardLibraryScene、CustomDeckBuilder、CardLibraryTests 引用本文件的实现，
            主要使用 CardDescriptions、Characters 中的声明。
  说    明：对应 CardLibraryData.h 的接口，文件内辅助逻辑服务于整理图鉴分类、筛选条件和显示信息。
 ***************************************************************************/
#include "UI/CardLibraryData.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <string>

#include "Content/CardDescriptions.h"
#include "Content/Characters.h"

namespace cocosthespire {
namespace {

/***************************************************************************
  函数名称：PoolOrder
  功    能：取得候选池顺序。
  输入参数：pool：可选条目的候选池。
  返 回 值：候选池顺序。
  说    明：用于界面控件中的整理图鉴分类、筛选条件和显示信息。
 ***************************************************************************/
int PoolOrder(cts::content::CardPool pool) {
  switch (pool) {
    case cts::content::CardPool::Ironclad:
      return 0;
    case cts::content::CardPool::Silent:
      return 1;
    case cts::content::CardPool::Ronin:
      return 2;
    case cts::content::CardPool::Colorless:
      return 3;
    case cts::content::CardPool::Special:
      return 4;
    case cts::content::CardPool::Event:
      return 5;
  }
  return 6;
}

/***************************************************************************
  函数名称：KindOrder
  功    能：取得类别顺序。
  输入参数：kind：本次操作的类别。
  返 回 值：类别顺序。
  说    明：用于界面控件中的整理图鉴分类、筛选条件和显示信息。
 ***************************************************************************/
int KindOrder(cts::content::CardKind kind) {
  switch (kind) {
    case cts::content::CardKind::Attack:
      return 0;
    case cts::content::CardKind::Skill:
      return 1;
    case cts::content::CardKind::Power:
      return 2;
    case cts::content::CardKind::Status:
      return 3;
    case cts::content::CardKind::Curse:
      return 4;
  }
  return 5;
}

/***************************************************************************
  函数名称：RarityOrder
  功    能：取得稀有度顺序。
  输入参数：rarity：稀有度。
  返 回 值：稀有度顺序。
  说    明：用于界面控件中的整理图鉴分类、筛选条件和显示信息。
 ***************************************************************************/
int RarityOrder(cts::content::Rarity rarity) {
  switch (rarity) {
    case cts::content::Rarity::Basic:
      return 0;
    case cts::content::Rarity::Common:
      return 1;
    case cts::content::Rarity::Uncommon:
      return 2;
    case cts::content::Rarity::Rare:
      return 3;
    case cts::content::Rarity::Ancient:
      return 4;
    case cts::content::Rarity::Special:
      return 5;
  }
  return 6;
}

/***************************************************************************
  函数名称：CharacterNameForPool
  功    能：取得角色名称对应候选池。
  输入参数：pool：可选条目的候选池。
  返 回 值：角色名称对应候选池对应的文本。
  说    明：处理过程中调用 cts::content::Characters。
 ***************************************************************************/
std::string CharacterNameForPool(cts::content::CardPool pool) {
  for (const auto& hero : cts::content::Characters()) {
    if (hero.pool == pool) {
      return std::string(hero.name);
    }
  }
  switch (pool) {
    case cts::content::CardPool::Ironclad:
      return "铁甲战士";
    case cts::content::CardPool::Silent:
      return "静默猎手";
    case cts::content::CardPool::Ronin:
      return "浪人";
    default:
      return "角色";
  }
}

/***************************************************************************
  函数名称：LowerAscii
  功    能：取得下方ASCII。
  输入参数：text：待处理的文本。
  返 回 值：下方ASCII对应的文本。
  说    明：用于界面控件中的整理图鉴分类、筛选条件和显示信息。
 ***************************************************************************/
std::string LowerAscii(std::string text) {
  for (char& ch : text) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return text;
}

/***************************************************************************
  函数名称：ContainsIgnoreCase
  功    能：包含忽略用例。
  输入参数：text：待处理的文本；query：房间发现请求。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 LowerAscii。
 ***************************************************************************/
bool ContainsIgnoreCase(const std::string& text, const std::string& query) {
  if (query.empty()) {
    return true;
  }
  return LowerAscii(text).find(LowerAscii(query)) != std::string::npos;
}

/***************************************************************************
  函数名称：IsStatusOrCurse
  功    能：判断是否状态或诅咒。
  输入参数：card：卡牌目录条目。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于界面控件中的整理图鉴分类、筛选条件和显示信息。
 ***************************************************************************/
bool IsStatusOrCurse(const cts::content::CardInfo& card) {
  return card.kind == cts::content::CardKind::Status ||
         card.kind == cts::content::CardKind::Curse;
}

}  // namespace

/***************************************************************************
  函数名称：CardLibraryTabs
  功    能：取得牌图鉴标签页。
  输入参数：无。
  返 回 值：牌图鉴标签页列表的引用。
  说    明：用于界面控件中的整理图鉴分类、筛选条件和显示信息。
 ***************************************************************************/
const std::vector<CardLibraryTab>& CardLibraryTabs() {
  static const std::vector<CardLibraryTab> tabs{
      CardLibraryTab::All, CardLibraryTab::Ironclad, CardLibraryTab::Silent,
      CardLibraryTab::Ronin, CardLibraryTab::Public};
  return tabs;
}

/***************************************************************************
  函数名称：CardLibraryTabName
  功    能：取得牌图鉴标签页名称。
  输入参数：tab：当前标签页。
  返 回 值：牌图鉴标签页名称对应的文本。
  说    明：处理过程中调用 CharacterNameForPool。
 ***************************************************************************/
std::string CardLibraryTabName(CardLibraryTab tab) {
  switch (tab) {
    case CardLibraryTab::All:
      return "全部";
    case CardLibraryTab::Ironclad:
      return CharacterNameForPool(cts::content::CardPool::Ironclad);
    case CardLibraryTab::Silent:
      return CharacterNameForPool(cts::content::CardPool::Silent);
    case CardLibraryTab::Ronin:
      return CharacterNameForPool(cts::content::CardPool::Ronin);
    case CardLibraryTab::Public:
      return "公共/其他";
  }
  return "全部";
}

/***************************************************************************
  函数名称：CardLibraryTabMatches
  功    能：牌图鉴标签页匹配。
  输入参数：tab：当前标签页；card：卡牌目录条目。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsStatusOrCurse。
 ***************************************************************************/
bool CardLibraryTabMatches(CardLibraryTab tab,
                           const cts::content::CardInfo& card) {
  const bool special = IsStatusOrCurse(card);
  switch (tab) {
    case CardLibraryTab::All:
      return true;
    case CardLibraryTab::Ironclad:
      return card.pool == cts::content::CardPool::Ironclad && !special;
    case CardLibraryTab::Silent:
      return card.pool == cts::content::CardPool::Silent && !special;
    case CardLibraryTab::Ronin:
      return card.pool == cts::content::CardPool::Ronin && !special;
    case CardLibraryTab::Public:
      return card.pool == cts::content::CardPool::Colorless ||
             card.pool == cts::content::CardPool::Special ||
             card.pool == cts::content::CardPool::Event || special;
  }
  return false;
}

/***************************************************************************
  函数名称：CardLibraryCards
  功    能：取得牌图鉴卡牌。
  输入参数：tab：当前标签页；filter：筛选。
  返 回 值：const牌信息列表指针。
  说    明：处理过程中调用 cts::content::CardCatalog、CardLibraryTabMatches、cts::content::DescribeCard。
 ***************************************************************************/
std::vector<const cts::content::CardInfo*> CardLibraryCards(
    CardLibraryTab tab, const CardLibraryFilter& filter) {
  std::vector<const cts::content::CardInfo*> result;
  for (const auto& card : cts::content::CardCatalog()) {
    if (!CardLibraryTabMatches(tab, card)) {
      continue;
    }
    if (filter.kind && card.kind != *filter.kind) {
      continue;
    }
    if (filter.rarity && card.rarity != *filter.rarity) {
      continue;
    }
    if (filter.multiplayer_only &&
        card.multiplayerOnly != *filter.multiplayer_only) {
      continue;
    }
    if (!filter.query.empty()) {
      const std::string name(card.name);
      const std::string description =
          cts::content::DescribeCard(card.id, false);
      if (!ContainsIgnoreCase(name, filter.query) &&
          !ContainsIgnoreCase(description, filter.query)) {
        continue;
      }
    }
    result.push_back(&card);
  }
  std::sort(result.begin(), result.end(), [](const auto* a, const auto* b) {
    const int pa = PoolOrder(a->pool);
    const int pb = PoolOrder(b->pool);
    if (pa != pb) {
      return pa < pb;
    }
    const int ka = KindOrder(a->kind);
    const int kb = KindOrder(b->kind);
    if (ka != kb) {
      return ka < kb;
    }
    const int ra = RarityOrder(a->rarity);
    const int rb = RarityOrder(b->rarity);
    if (ra != rb) {
      return ra < rb;
    }
    return a->id < b->id;
  });
  return result;
}

/***************************************************************************
  函数名称：CardLibraryCount
  功    能：取得牌图鉴数量。
  输入参数：tab：当前标签页；filter：筛选。
  返 回 值：牌图鉴数量。
  说    明：处理过程中调用 CardLibraryCards。
 ***************************************************************************/
std::size_t CardLibraryCount(CardLibraryTab tab,
                             const CardLibraryFilter& filter) {
  return CardLibraryCards(tab, filter).size();
}

/***************************************************************************
  函数名称：CardLibraryTotalCount
  功    能：取得牌图鉴总量数量。
  输入参数：无。
  返 回 值：牌图鉴总量数量。
  说    明：以 cts::content::CardCatalog().size() 为依据。
 ***************************************************************************/
std::size_t CardLibraryTotalCount() {
  return cts::content::CardCatalog().size();
}

/***************************************************************************
  函数名称：CardLibraryPendingCount
  功    能：取得牌图鉴待处理数量。
  输入参数：无。
  返 回 值：牌图鉴待处理数量。
  说    明：处理过程中调用 cts::content::CardCatalog、CardLibraryCardIsPending。
 ***************************************************************************/
std::size_t CardLibraryPendingCount() {
  std::size_t count = 0;
  for (const auto& card : cts::content::CardCatalog()) {
    if (CardLibraryCardIsPending(card)) {
      ++count;
    }
  }
  return count;
}

/***************************************************************************
  函数名称：CardLibraryCardIsPending
  功    能：牌图鉴牌是否为待处理。
  输入参数：card：卡牌目录条目。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 !card.playable.has_value() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool CardLibraryCardIsPending(const cts::content::CardInfo& card) {
  return !card.playable.has_value();
}

/***************************************************************************
  函数名称：CardLibraryTypeName
  功    能：取得牌图鉴类型名称。
  输入参数：kind：本次操作的类别。
  返 回 值：牌图鉴类型名称对应的文本。
  说    明：用于界面控件中的整理图鉴分类、筛选条件和显示信息。
 ***************************************************************************/
std::string CardLibraryTypeName(cts::content::CardKind kind) {
  switch (kind) {
    case cts::content::CardKind::Attack:
      return "攻击";
    case cts::content::CardKind::Skill:
      return "技能";
    case cts::content::CardKind::Power:
      return "能力";
    case cts::content::CardKind::Status:
      return "状态";
    case cts::content::CardKind::Curse:
      return "诅咒";
  }
  return "卡牌";
}

/***************************************************************************
  函数名称：CardLibraryRarityName
  功    能：取得牌图鉴稀有度名称。
  输入参数：rarity：稀有度。
  返 回 值：牌图鉴稀有度名称对应的文本。
  说    明：用于界面控件中的整理图鉴分类、筛选条件和显示信息。
 ***************************************************************************/
std::string CardLibraryRarityName(cts::content::Rarity rarity) {
  switch (rarity) {
    case cts::content::Rarity::Basic:
      return "基础";
    case cts::content::Rarity::Common:
      return "普通";
    case cts::content::Rarity::Uncommon:
      return "罕见";
    case cts::content::Rarity::Rare:
      return "稀有";
    case cts::content::Rarity::Ancient:
      return "先古";
    case cts::content::Rarity::Special:
      return "特殊";
  }
  return "普通";
}

/***************************************************************************
  函数名称：CardLibraryPoolName
  功    能：取得牌图鉴候选池名称。
  输入参数：pool：可选条目的候选池。
  返 回 值：牌图鉴候选池名称对应的文本。
  说    明：处理过程中调用 CharacterNameForPool。
 ***************************************************************************/
std::string CardLibraryPoolName(cts::content::CardPool pool) {
  switch (pool) {
    case cts::content::CardPool::Ironclad:
    case cts::content::CardPool::Silent:
    case cts::content::CardPool::Ronin:
      return CharacterNameForPool(pool);
    case cts::content::CardPool::Colorless:
      return "无色";
    case cts::content::CardPool::Special:
      return "特殊";
    case cts::content::CardPool::Event:
      return "事件";
  }
  return "其他";
}

/***************************************************************************
  函数名称：CardLibraryCostText
  功    能：取得牌图鉴费用文本。
  输入参数：card：卡牌目录条目；upgraded：是否使用升级形态。
  返 回 值：牌图鉴费用文本对应的文本。
  说    明：用于界面控件中的整理图鉴分类、筛选条件和显示信息。
 ***************************************************************************/
std::string CardLibraryCostText(const cts::content::CardInfo& card,
                                bool upgraded) {
  const std::optional<int> cost = upgraded ? card.upgradedCost : card.baseCost;
  if (!cost.has_value()) {
    return "未定";
  }
  if (*cost == cts::content::kXCost) {
    return "X";
  }
  if (*cost == cts::content::kUnplayable) {
    return "不可打出";
  }
  return std::to_string(*cost);
}

/***************************************************************************
  函数名称：CardLibraryTabsCoverCatalog
  功    能：牌图鉴标签页封面目录。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 CardLibraryCards、cts::content::CardCatalog。
 ***************************************************************************/
bool CardLibraryTabsCoverCatalog() {
  std::set<cts::battle::CardDefinitionId> seen;
  for (const CardLibraryTab tab :
       {CardLibraryTab::Ironclad, CardLibraryTab::Silent, CardLibraryTab::Ronin,
        CardLibraryTab::Public}) {
    for (const auto* card : CardLibraryCards(tab)) {
      if (!seen.insert(card->id).second) {
        return false;
      }
    }
  }
  return seen.size() == cts::content::CardCatalog().size();
}

}  // namespace cocosthespire
