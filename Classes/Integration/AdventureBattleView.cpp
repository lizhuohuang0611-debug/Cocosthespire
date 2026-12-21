#include "Integration/AdventureBattleView.h"

#include <string>
#include <utility>

#include "Content/CardCatalog.h"

namespace cocosthespire {

AdventureBattleView::AdventureBattleView(cts::content::AdventureBattleClient& client,
                                         const std::vector<std::string>& enemy_names)
    : client_(client)
{
    BuildEnemyNames(enemy_names);
}

void AdventureBattleView::BuildEnemyNames(const std::vector<std::string>& names)
{
    const auto snapshot = client_.latestSnapshot();
    if (!snapshot)
    {
        return;
    }
    for (std::size_t i = 0; i < snapshot->enemies.size(); ++i)
    {
        const std::uint64_t entity = static_cast<std::uint64_t>(snapshot->enemies[i].combatant.id);
        if (i < names.size() && !names[i].empty())
        {
            enemy_names_[entity] = names[i];
        }
        else
        {
            enemy_names_[entity] = "敌人 " + std::to_string(i + 1);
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
    return client_.pollUpdates();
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
    const auto it = enemy_names_.find(static_cast<std::uint64_t>(entity));
    return it == enemy_names_.end() ? "敌人" : it->second;
}

std::vector<battle::CardView> AdventureBattleView::PileCards(battle::CardZone zone) const
{
    return client_.pileCards(zone);
}

} // namespace cocosthespire
