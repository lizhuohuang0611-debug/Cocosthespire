#pragma once

// 原型期客户端：把旧的 MockBattleFacade 包装成契约要求的 IBattleClient。
// A 的 BattleSystem 落地后，用 LocalBattleClient 替换本类，界面代码不变。

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Common/BattleApi.h"
#include "Common/GameTypes.h"
#include "Common/IBattleViewClient.h"
#include "Mock/MockBattleFacade.h"

namespace cocosthespire {

class MockBattleClient : public IBattleViewClient
{
public:
    MockBattleClient(NodeType node_type, const std::vector<CardData>& deck, int player_hp,
                     int player_max_hp);

    battle::CommandId submit(battle::BattleViewStamp observed,
                             battle::BattleCommand command) override;
    std::optional<battle::BattleSnapshot> latestSnapshot() const override;
    std::vector<battle::BattleUpdate> pollUpdates() override;

    // 契约中的 CardView 只有 definition id，卡面文本由内容层提供；
    // 原型期用这张表按定义 id 反查卡牌数据。
    const CardData* FindCard(battle::CardDefinitionId definition) const;
    std::string EnemyName(battle::EntityId entity) const;

private:
    void RefreshSnapshot();
    battle::CommandResult MakeResult(battle::CommandState state, battle::CommandError error);

    std::unique_ptr<MockBattleFacade> core_;
    std::vector<battle::BattleUpdate> pending_;

    battle::BattleId battle_id_{1};
    battle::BattleVersion version_ = 1;
    battle::EventSequence sequence_ = 0;
    battle::CommandId next_command_{1};
    battle::ClientSequence client_sequence_ = 0;

    std::optional<battle::BattleSnapshot> snapshot_;
    std::vector<CardData> hand_cards_;
    std::unordered_map<std::uint64_t, std::string> enemy_names_;
};

}  // namespace cocosthespire
