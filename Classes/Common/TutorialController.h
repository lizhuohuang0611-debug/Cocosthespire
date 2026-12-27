#ifndef COCOSTHESPIRE_COMMON_TUTORIAL_CONTROLLER_H_
#define COCOSTHESPIRE_COMMON_TUTORIAL_CONTROLLER_H_

#include <cstddef>
#include <cstdint>
#include <optional>

#include "Common/BattleApi.h"

namespace cocosthespire {

enum class TutorialStep
{
    Map, Hand, Attack, Status, Guard, EndTurn, NewRound, Victory, Reward,
    EventMap, Event, PotionMap, PotionEvent, FinalMap, PotionUse, FinalVictory,
    Complete, Failed
};

class GameSession;

// Independent of scenes: observes the real solo battle and never submits actions or grants rewards.
class TutorialController
{
public:
    TutorialStep Step() const { return step_; }
    void Observe(const battle::BattleUpdate& update);

    // UI calls these only after the named action succeeds in the designated tutorial room.
    void EnterRoom(const GameSession& session);
    bool LeaveEvent(GameSession& session);
    int TargetNode() const;
    void InspectIntent();
    void InspectStatus();
    void CardRewardResolved(std::size_t before, std::size_t after);
    void LeaveReward();

    void Acknowledge();
    void SkipHint();
    void Fail();

    bool HandReady() const { return hand_ready_; }
    bool NewRoundReady() const { return new_round_ready_; }
    bool IntentInspected() const { return intent_inspected_; }
    bool StatusReady() const { return status_ready_; }
    bool IsFinalBattle() const { return final_battle_; }
    int BlockAbsorbed() const { return block_absorbed_; }
    int HpLost() const { return hp_lost_; }
    bool RewardResolved() const { return reward_resolved_; }
    std::size_t DeckSizeBeforeReward() const { return deck_before_reward_; }
    std::size_t DeckSizeAfterReward() const { return deck_after_reward_; }

private:
    TutorialStep step_ = TutorialStep::Map;
    std::optional<battle::BattleId> battle_;
    std::optional<battle::BattleId> first_battle_;
    battle::BattleVersion version_ = 0;
    battle::EventSequence last_event_ = 0;
    battle::BattlePhase phase_ = battle::BattlePhase::Initialization;
    int previous_block_ = 0;
    bool attack_pending_ = false;
    bool guard_pending_ = false;
    bool hand_ready_ = false;
    bool status_ready_ = false;
    bool final_battle_ = false;
    int previous_tutorial_potions_ = 0;
    bool intent_inspected_ = false;
    bool guard_played_ = false;
    std::optional<std::uint32_t> enemy_round_;
    bool new_round_ready_ = false;
    int block_absorbed_ = 0;
    int hp_lost_ = 0;
    bool reward_resolved_ = false;
    std::size_t deck_before_reward_ = 0;
    std::size_t deck_after_reward_ = 0;
};

} // namespace cocosthespire

#endif // COCOSTHESPIRE_COMMON_TUTORIAL_CONTROLLER_H_
