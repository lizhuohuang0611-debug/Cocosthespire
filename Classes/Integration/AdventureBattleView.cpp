#include "Integration/AdventureBattleView.h"

#include <algorithm>
#include <string>
#include <utility>

#include "Content/CardCatalog.h"
#include "Integration/EnemyDisplayInfo.h"

namespace cocosthespire {

AdventureBattleView::AdventureBattleView(cts::content::AdventureBattleClient& client,
                                         const std::vector<battle::EnemyDefinitionId>& lineup,
                                         std::function<void(const battle::BattleUpdate&)> observer)
    : client_(client), observer_(std::move(observer))
{
    const auto snapshot = client_.latestSnapshot();
    if (!snapshot)
    {
        return;
    }
    for (std::size_t i = 0; i < std::min(snapshot->enemies.size(), lineup.size()); ++i)
    {
        const auto entity = snapshot->enemies[i].combatant.id;
        // 初始快照含沉睡/未唤出的实体；此处按原始槽绑定身份，不按存活者重编号。
        const auto info = ResolveEnemyDisplayInfo(lineup[i]);
        if (!info.name.empty())
        {
            enemies_.emplace(entity, EnemyInfo{std::string(info.name), info.is_boss});
        }
    }
}

battle::CommandId AdventureBattleView::submit(battle::BattleViewStamp observed,
                                               battle::BattleCommand command)
{
    return client_.submit(observed, std::move(command));
}

std::optional<battle::BattleSnapshot> AdventureBattleView::latestSnapshot() const
{
    return client_.latestSnapshot();
}

std::vector<battle::BattleUpdate> AdventureBattleView::pollUpdates()
{
    auto updates = client_.pollUpdates();
    if (observer_)
        for (const auto& update : updates) observer_(update);
    return updates;
}

const CardData* AdventureBattleView::BuildCard(battle::CardDefinitionId definition,
                                                bool upgraded) const
{
    const auto* info = cts::content::FindCardInfo(definition);
    if (info == nullptr || !info->CanPlayForm(upgraded))
    {
        return nullptr;
    }
    CardData data = ToCardData(*info, upgraded);
    auto& cache = upgraded ? upgraded_card_cache_ : card_cache_;
    return &cache.emplace(data.definition_id, std::move(data)).first->second;
}

const CardData* AdventureBattleView::FindCard(battle::CardDefinitionId definition) const
{
    return FindCardForm(definition, false);
}

const CardData* AdventureBattleView::FindCardForm(battle::CardDefinitionId definition,
                                                   bool upgraded) const
{
    const std::uint32_t key = static_cast<std::uint32_t>(definition);
    auto& cache = upgraded ? upgraded_card_cache_ : card_cache_;
    const auto found = cache.find(key);
    if (found != cache.end())
    {
        return &found->second;
    }
    return BuildCard(definition, upgraded);
}

std::string AdventureBattleView::EnemyName(battle::EntityId entity) const
{
    const auto it = enemies_.find(entity);
    return it == enemies_.end() ? "敌人" : it->second.name;
}

bool AdventureBattleView::EnemyIsBoss(battle::EntityId entity, int max_hp) const
{
    const auto it = enemies_.find(entity);
    return it == enemies_.end() ? IBattleViewClient::EnemyIsBoss(entity, max_hp) : it->second.is_boss;
}

std::vector<battle::CardView> AdventureBattleView::PileCards(battle::CardZone zone) const
{
    return client_.pileCards(zone);
}

} // namespace cocosthespire
