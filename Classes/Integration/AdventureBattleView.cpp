#include "Integration/AdventureBattleView.h"

#include <algorithm>
#include <string>
#include <utility>

#include "Content/CardCatalog.h"
#include "Content/Dragon.h"
#include "Content/Monsters.h"
#include "Content/StageBoss.h"

namespace cocosthespire {

AdventureBattleView::AdventureBattleView(cts::content::AdventureBattleClient& client,
                                         const std::vector<battle::EnemyDefinitionId>& lineup)
    : client_(client)
{
    using namespace cts::content;
    const auto snapshot = client_.latestSnapshot();
    if (!snapshot)
    {
        return;
    }
    const auto& bosses = StageBosses();
    for (std::size_t i = 0; i < std::min(snapshot->enemies.size(), lineup.size()); ++i)
    {
        const auto definition = lineup[i];
        const auto entity = snapshot->enemies[i].combatant.id;
        // 初始快照含沉睡/未唤出的实体；此处按原始槽绑定身份，不按存活者重编号。
        if (const auto name = BossEnemyName(definition); !name.empty())
        {
            const bool main_boss = std::any_of(bosses.begin(), bosses.end(), [definition](const auto& boss) {
                return boss.solo.id == definition || boss.duo.id == definition;
            });
            enemies_.emplace(entity, EnemyInfo{std::string(name), main_boss});
        }
        else if (definition == DragonDefinition(1)->id || definition == DragonDefinition(2)->id)
        {
            enemies_.emplace(entity, EnemyInfo{"巨龙", true});
        }
        else if (const auto* monster = MonsterForDefinition(definition))
        {
            enemies_.emplace(entity, EnemyInfo{std::string(monster->name), false});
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
