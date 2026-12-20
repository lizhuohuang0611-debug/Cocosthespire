#pragma once

// 过渡适配器：把契约的 IBattleClient 包装成界面层现有的 IBattleFacade。
// 目的：契约落地前界面不改动；A 的 LocalBattleClient 到位后替换构造参数即可。
// 后续应把 BattleScene 直接改为消费 BattleSnapshot，删除本适配器。

#include <memory>
#include <unordered_map>
#include <vector>

#include "Common/IBattleFacade.h"
#include "Common/IBattleViewClient.h"

namespace cocosthespire {

class BattleFacadeAdapter : public IBattleFacade
{
public:
    explicit BattleFacadeAdapter(std::unique_ptr<IBattleViewClient> client);

    const BattleViewState& GetState() const override;
    PlayResult PlayCard(int hand_index, int target_enemy_id) override;
    PlayResult EndTurn() override;
    PlayResult ChooseCards(const std::vector<int>& card_instance_ids) override;
    PlayResult ChooseTargets(const std::vector<int>& entity_ids) override;
    std::vector<BattleEvent> ConsumeEvents() override;
    std::vector<CardViewData> GetPileCards(PileKind pile) const override;
    bool IsOver() const override;

private:
    PlayResult Submit(battle::BattleCommand command);
    void ApplyUpdates(std::vector<battle::BattleUpdate> updates);
    void ConvertSnapshot(const battle::BattleSnapshot& snapshot) const;
    void AppendBlockDiff(const battle::BattleSnapshot& snapshot);
    void AppendEvent(const battle::BattleEvent& event, const battle::BattleSnapshot& snapshot);

    std::unique_ptr<IBattleViewClient> client_;
    mutable BattleViewState view_;
    std::vector<BattleEvent> events_;
    mutable bool over_ = false;
    mutable bool victory_ = false;
    int prev_player_block_ = -1;
    std::unordered_map<int, int> prev_enemy_block_;
};

}  // namespace cocosthespire
