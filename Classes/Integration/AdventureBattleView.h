#pragma once

// 正式单机战斗视图：把 AdventureBattleClient 适配为界面使用的 IBattleViewClient。

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Common/IBattleViewClient.h"
#include "Content/AdventureBattleClient.h"

namespace cocosthespire {

class AdventureBattleView final : public IBattleViewClient
{
public:
    AdventureBattleView(cts::content::AdventureBattleClient& client,
                        const std::vector<std::string>& enemy_names);

    battle::CommandId submit(battle::BattleViewStamp observed,
                             battle::BattleCommand command) override;
    std::optional<battle::BattleSnapshot> latestSnapshot() const override;
    std::vector<battle::BattleUpdate> pollUpdates() override;

    const CardData* FindCard(battle::CardDefinitionId definition) const override;
    const CardData* FindCardForm(battle::CardDefinitionId definition, bool upgraded) const override;
    std::string EnemyName(battle::EntityId entity) const override;
    std::vector<battle::CardView> PileCards(battle::CardZone zone) const override;

private:
    void BuildEnemyNames(const std::vector<std::string>& names);
    const CardData* BuildCard(battle::CardDefinitionId definition, bool upgraded) const;

    cts::content::AdventureBattleClient& client_;
    mutable std::unordered_map<std::uint32_t, CardData> card_cache_;
    mutable std::unordered_map<std::uint32_t, CardData> upgraded_card_cache_;
    std::unordered_map<std::uint64_t, std::string> enemy_names_;
};

} // namespace cocosthespire
