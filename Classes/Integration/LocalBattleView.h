#pragma once

// 真实单机客户端：包装 A 的 LocalBattleClient，提供界面所需的卡面文本与敌人名称。

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Common/IBattleViewClient.h"
#include "Core/Contracts/LocalBattleClient.h"

namespace cocosthespire {

class LocalBattleView final : public IBattleViewClient
{
public:
    LocalBattleView(const battle::ContentRegistry& content, const battle::BattleSetup& setup);

    battle::CommandId submit(battle::BattleViewStamp observed,
                             battle::BattleCommand command) override;
    std::optional<battle::BattleSnapshot> latestSnapshot() const override;
    std::vector<battle::BattleUpdate> pollUpdates() override;

    const CardData* FindCard(battle::CardDefinitionId definition) const override;
    std::string EnemyName(battle::EntityId entity) const override;

    bool started() const { return started_; }
    const std::string& start_error() const { return start_error_; }

private:
    void BuildCardCache() const;

    const battle::ContentRegistry& content_;
    battle::LocalBattleClient client_;
    bool started_ = false;
    std::string start_error_;
    mutable std::unordered_map<std::uint32_t, CardData> card_cache_;
    mutable bool cache_ready_ = false;
};

} // namespace cocosthespire
