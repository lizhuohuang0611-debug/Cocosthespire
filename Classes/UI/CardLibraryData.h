// 卡牌图鉴的只读数据适配：分类、筛选、排序和计数，不修改目录或战斗数据。
#ifndef COCOSTHESPIRE_UI_CARD_LIBRARY_DATA_H_
#define COCOSTHESPIRE_UI_CARD_LIBRARY_DATA_H_

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "Content/CardCatalog.h"

namespace cocosthespire {

enum class CardLibraryTab { All = 0, Ironclad, Silent, Ronin, Public };

struct CardLibraryFilter {
  std::optional<cts::content::CardKind> kind;
  std::optional<cts::content::Rarity> rarity;
  std::optional<bool> multiplayer_only;
  std::string query;
};

const std::vector<CardLibraryTab>& CardLibraryTabs();
std::string CardLibraryTabName(CardLibraryTab tab);
bool CardLibraryTabMatches(CardLibraryTab tab,
                           const cts::content::CardInfo& card);
std::vector<const cts::content::CardInfo*> CardLibraryCards(
    CardLibraryTab tab, const CardLibraryFilter& filter = {});
std::size_t CardLibraryCount(CardLibraryTab tab,
                             const CardLibraryFilter& filter = {});
std::size_t CardLibraryTotalCount();
std::size_t CardLibraryPendingCount();
bool CardLibraryCardIsPending(const cts::content::CardInfo& card);
std::string CardLibraryTypeName(cts::content::CardKind kind);
std::string CardLibraryRarityName(cts::content::Rarity rarity);
std::string CardLibraryPoolName(cts::content::CardPool pool);
std::string CardLibraryCostText(const cts::content::CardInfo& card,
                                bool upgraded);
/// 用于验证角色标签与公共标签的并集覆盖全部目录且没有重复。
bool CardLibraryTabsCoverCatalog();

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_CARD_LIBRARY_DATA_H_
