#pragma once

// 正式单机战斗视图：把 AdventureBattleClient 适配为界面使用的 IBattleViewClient。

#include <cstdint>
#include <functional>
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
                        const std::vector<battle::EnemyDefinitionId>& lineup,
                        std::function<void(const battle::BattleUpdate&)> observer = {});

    battle::CommandId submit(battle::BattleViewStamp observed,
                             battle::BattleCommand command) override;
    std::optional<battle::BattleSnapshot> latestSnapshot() const override;
    std::vector<battle::BattleUpdate> pollUpdates() override;

    const CardData* FindCard(battle::CardDefinitionId definition) const override;
    const CardData* FindCardForm(battle::CardDefinitionId definition, bool upgraded) const override;
    std::string EnemyName(battle::EntityId entity) const override;
    bool EnemyIsBoss(battle::EntityId entity, int max_hp) const override;
    std::vector<battle::CardView> PileCards(battle::CardZone zone) const override;

private:
    const CardData* BuildCard(battle::CardDefinitionId definition, bool upgraded) const;

    cts::content::AdventureBattleClient& client_;
    std::function<void(const battle::BattleUpdate&)> observer_;
    mutable std::unordered_map<std::uint32_t, CardData> card_cache_;
    mutable std::unordered_map<std::uint32_t, CardData> upgraded_card_cache_;
    struct EnemyInfo
    {
        std::string name;
        bool is_boss;
    };
    std::unordered_map<battle::EntityId, EnemyInfo> enemies_;
};

} // namespace cocosthespire
