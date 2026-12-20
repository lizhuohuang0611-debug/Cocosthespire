// 原型用假后端：按契约实现 IBattleFacade，正式版由 A 的 BattleSystem 替换
#ifndef COCOSTHESPIRE_MOCK_MOCK_BATTLE_FACADE_H_
#define COCOSTHESPIRE_MOCK_MOCK_BATTLE_FACADE_H_

#include <string>
#include <vector>

#include "Common/IBattleFacade.h"
#include "Mock/MockContent.h"

namespace cocosthespire {

class MockBattleFacade : public IBattleFacade
{
public:
    MockBattleFacade(const std::vector<CardData>& deck, NodeType node_type, int player_hp,
                     int player_max_hp);

    const BattleViewState& GetState() const override;
    PlayResult PlayCard(int hand_index, int target_enemy_id) override;
    PlayResult EndTurn() override;
    // 原型 Mock 不产生中途选择，仅实现接口。
    PlayResult ChooseCards(const std::vector<int>&) override
    {
        return PlayResult::Fail(PlayCardError::kInvalidTarget, "当前没有等待中的选择");
    }
    PlayResult ChooseTargets(const std::vector<int>&) override
    {
        return PlayResult::Fail(PlayCardError::kInvalidTarget, "当前没有等待中的选择");
    }
    std::vector<BattleEvent> ConsumeEvents() override;
    std::vector<CardViewData> GetPileCards(PileKind pile) const override
    {
        (void)pile;
        return {};
    }
    bool IsOver() const override
    {
        return battle_over_;
    }

private:
    struct EnemyState
    {
        mock::EnemySpec spec;
        int id = 100;
        int hp = 30;
        int block = 0;
        std::vector<StatusStack> statuses;
        IntentView intent;
        bool alive = true;
        int pattern = 0;
    };

    void DrawCards(int count);
    void ShuffleDiscardIntoDraw();
    void StartPlayerTurn();
    void RunEnemyTurn();
    void RefreshIntents();

    void DealDamageToEnemy(EnemyState& enemy, int amount);
    void DealDamageToPlayer(int amount);
    void AddStatus(std::vector<StatusStack>& statuses, StatusType type, int amount);
    int StatusAmount(const std::vector<StatusStack>& statuses, StatusType type) const;
    void TickPoison(std::vector<StatusStack>& statuses, int owner_id, bool player_owner);
    void DecayStatuses(std::vector<StatusStack>& statuses);

    void PushEvent(BattleEventType type, int source, int target, int value,
                   const std::string& text);
    void PushLog(const std::string& text);
    void CheckBattleOver();

    mutable BattleViewState view_;
    std::vector<CardData> draw_pile_;
    std::vector<CardData> discard_pile_;
    std::vector<CardData> hand_;
    std::vector<CardData> exhaust_pile_;
    std::vector<EnemyState> enemies_;
    std::vector<BattleEvent> events_;

    int player_hp_ = 80;
    int player_max_hp_ = 80;
    int player_block_ = 0;
    int energy_ = 3;
    int max_energy_ = 3;
    std::vector<StatusStack> player_statuses_;

    TurnPhase phase_ = TurnPhase::kPlayerTurn;
    int turn_number_ = 1;
    bool battle_over_ = false;
    bool victory_ = false;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_MOCK_MOCK_BATTLE_FACADE_H_
