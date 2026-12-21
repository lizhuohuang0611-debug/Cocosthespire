#include "Integration/OnlineBattleView.h"

#include <string>
#include <utility>

#include "Content/CardCatalog.h"

namespace cocosthespire {

OnlineBattleView::OnlineBattleView(battle::IBattleClient& client)
    : client_(client)
{
}

battle::CommandId OnlineBattleView::submit(battle::BattleViewStamp observed,
                                            battle::BattleCommand command)
{
    return client_.submit(observed, std::move(command));
}

std::optional<battle::BattleSnapshot> OnlineBattleView::latestSnapshot() const
{
    return client_.latestSnapshot();
}

std::vector<battle::BattleUpdate> OnlineBattleView::pollUpdates()
{
    return client_.pollUpdates();
}

const CardData* OnlineBattleView::BuildCard(battle::CardDefinitionId definition,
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

const CardData* OnlineBattleView::FindCard(battle::CardDefinitionId definition) const
{
    return FindCardForm(definition, false);
}

const CardData* OnlineBattleView::FindCardForm(battle::CardDefinitionId definition,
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

std::string OnlineBattleView::EnemyName(battle::EntityId entity) const
{
    const auto snapshot = client_.latestSnapshot();
    if (snapshot)
    {
        for (std::size_t i = 0; i < snapshot->enemies.size(); ++i)
        {
            if (snapshot->enemies[i].combatant.id == entity)
            {
                return "敌人 " + std::to_string(i + 1);
            }
        }
    }
    return "敌人";
}

}  // namespace cocosthespire
