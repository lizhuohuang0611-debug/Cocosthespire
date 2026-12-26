#include "UI/CardLibraryData.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <string>

#include "Content/CardDescriptions.h"
#include "Content/Characters.h"

namespace cocosthespire {
namespace {

int PoolOrder(cts::content::CardPool pool)
{
    switch (pool)
    {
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

int KindOrder(cts::content::CardKind kind)
{
    switch (kind)
    {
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

int RarityOrder(cts::content::Rarity rarity)
{
    switch (rarity)
    {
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

std::string CharacterNameForPool(cts::content::CardPool pool)
{
    for (const auto& hero : cts::content::Characters())
    {
        if (hero.pool == pool)
        {
            return std::string(hero.name);
        }
    }
    switch (pool)
    {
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

std::string LowerAscii(std::string text)
{
    for (char& ch : text)
    {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return text;
}

bool ContainsIgnoreCase(const std::string& text, const std::string& query)
{
    if (query.empty())
    {
        return true;
    }
    return LowerAscii(text).find(LowerAscii(query)) != std::string::npos;
}

bool IsStatusOrCurse(const cts::content::CardInfo& card)
{
    return card.kind == cts::content::CardKind::Status ||
           card.kind == cts::content::CardKind::Curse;
}

}  // namespace

const std::vector<CardLibraryTab>& CardLibraryTabs()
{
    static const std::vector<CardLibraryTab> tabs{
        CardLibraryTab::All, CardLibraryTab::Ironclad, CardLibraryTab::Silent,
        CardLibraryTab::Ronin, CardLibraryTab::Public};
    return tabs;
}

std::string CardLibraryTabName(CardLibraryTab tab)
{
    switch (tab)
    {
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

bool CardLibraryTabMatches(CardLibraryTab tab, const cts::content::CardInfo& card)
{
    const bool special = IsStatusOrCurse(card);
    switch (tab)
    {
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

std::vector<const cts::content::CardInfo*> CardLibraryCards(
    CardLibraryTab tab, const CardLibraryFilter& filter)
{
    std::vector<const cts::content::CardInfo*> result;
    for (const auto& card : cts::content::CardCatalog())
    {
        if (!CardLibraryTabMatches(tab, card))
        {
            continue;
        }
        if (filter.kind && card.kind != *filter.kind)
        {
            continue;
        }
        if (filter.rarity && card.rarity != *filter.rarity)
        {
            continue;
        }
        if (filter.multiplayer_only && card.multiplayerOnly != *filter.multiplayer_only)
        {
            continue;
        }
        if (!filter.query.empty())
        {
            const std::string name(card.name);
            const std::string description = cts::content::DescribeCard(card.id, false);
            if (!ContainsIgnoreCase(name, filter.query) &&
                !ContainsIgnoreCase(description, filter.query))
            {
                continue;
            }
        }
        result.push_back(&card);
    }
    std::sort(result.begin(), result.end(), [](const auto* a, const auto* b) {
        const int pa = PoolOrder(a->pool);
        const int pb = PoolOrder(b->pool);
        if (pa != pb)
        {
            return pa < pb;
        }
        const int ka = KindOrder(a->kind);
        const int kb = KindOrder(b->kind);
        if (ka != kb)
        {
            return ka < kb;
        }
        const int ra = RarityOrder(a->rarity);
        const int rb = RarityOrder(b->rarity);
        if (ra != rb)
        {
            return ra < rb;
        }
        return a->id < b->id;
    });
    return result;
}

std::size_t CardLibraryCount(CardLibraryTab tab, const CardLibraryFilter& filter)
{
    return CardLibraryCards(tab, filter).size();
}

std::size_t CardLibraryTotalCount()
{
    return cts::content::CardCatalog().size();
}

std::size_t CardLibraryPendingCount()
{
    std::size_t count = 0;
    for (const auto& card : cts::content::CardCatalog())
    {
        if (CardLibraryCardIsPending(card))
        {
            ++count;
        }
    }
    return count;
}

bool CardLibraryCardIsPending(const cts::content::CardInfo& card)
{
    return !card.playable.has_value();
}

std::string CardLibraryTypeName(cts::content::CardKind kind)
{
    switch (kind)
    {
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

std::string CardLibraryRarityName(cts::content::Rarity rarity)
{
    switch (rarity)
    {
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

std::string CardLibraryPoolName(cts::content::CardPool pool)
{
    switch (pool)
    {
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

std::string CardLibraryCostText(const cts::content::CardInfo& card, bool upgraded)
{
    const std::optional<int> cost = upgraded ? card.upgradedCost : card.baseCost;
    if (!cost.has_value())
    {
        return "未定";
    }
    if (*cost == cts::content::kXCost)
    {
        return "X";
    }
    if (*cost == cts::content::kUnplayable)
    {
        return "不可打出";
    }
    return std::to_string(*cost);
}

bool CardLibraryTabsCoverCatalog()
{
    std::set<cts::battle::CardDefinitionId> seen;
    for (const CardLibraryTab tab :
         {CardLibraryTab::Ironclad, CardLibraryTab::Silent, CardLibraryTab::Ronin,
          CardLibraryTab::Public})
    {
        for (const auto* card : CardLibraryCards(tab))
        {
            if (!seen.insert(card->id).second)
            {
                return false;
            }
        }
    }
    return seen.size() == cts::content::CardCatalog().size();
}

}  // namespace cocosthespire
