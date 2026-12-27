// 战斗界面：组装 HUD、把手势翻译成命令、按事件播动画
#ifndef COCOSTHESPIRE_SCENES_BATTLE_SCENE_H_
#define COCOSTHESPIRE_SCENES_BATTLE_SCENE_H_

#include <deque>
#include <memory>
#include <optional>
#include <vector>

#include "cocos2d.h"
#include "Common/BossTestConfig.h"
#include "Common/GameSession.h"
#include "Common/IBattleFacade.h"
#include "UI/BattleLogView.h"
#include "UI/EnergyOrb.h"
#include "UI/HealthBar.h"
#include "UI/IntentBadge.h"
#include "UI/StatusRow.h"

namespace cocosthespire {

class HandLayout;
class FlatButton;
class PotionBar;
class RelicBar;
class RunRecap;
class TutorialOverlay;
struct TutorialRunContext;

class BattleScene : public cocos2d::Layer
{
public:
    static BattleScene* Create(std::shared_ptr<TutorialRunContext> tutorial = {});
    static BattleScene* CreateOnline();
    static BattleScene* CreateBossTest(const BossTestConfig& config);
    bool init() override;
    void onEnter() override;
    void onExit() override;

private:
    struct EnemyWidget
    {
        int id = 0;
        cocos2d::Node* root = nullptr;
        cocos2d::Label* name = nullptr;
        HealthBar* hp = nullptr;
        IntentBadge* intent = nullptr;
        StatusRow* statuses = nullptr;
        cocos2d::Vec2 center;
        float radius = 56.0f;
        bool alive = true;
        bool feigning = false;
        bool targetable = true;
    };

    struct PartyRow
    {
        cocos2d::Node* root = nullptr;
        HealthBar* hp = nullptr;
        StatusRow* statuses = nullptr;
        cocos2d::Label* name = nullptr;
        cocos2d::Label* state = nullptr;
    };

    void BuildTopBar();
    std::string OnlineBattleTitle();
    cocos2d::Color3B OnlineCharacterColor(int seat);
    std::string OnlineCharacterName(int seat);
    std::vector<std::string> OnlineRelicNames();
    void BuildPlayerArea();
    void BuildAllyArea();
    void BuildEnemies();
    void BuildHand();
    void BuildBottomBar();
    void BuildPauseOverlay();

    void RefreshAll();
    void RefreshBars();
    void RefreshHand();
    void RefreshCombatInput();
    void RefreshTutorial();
    void RefreshChoicePanel();
    void RebuildChoicePanel();
    void ChangeChoicePage(int delta);
    void ToggleChoice(int index);
    void ConfirmChoice();
    void ShowBattleMap();
    void ShowRunRecap();
    void ShowPermanentDeck();
    void ShowPile(PileKind kind);
    bool CanInspectBattle() const;
    void BeginInspection(const std::string& title, float height);
    void ShowCardInspection(const std::string& title, std::vector<CardViewData> cards);
    void RefreshPilePage();
    void CloseInspection();
    void CloseInspectionIfInterrupted();

    void RefreshPotionPanel();
    void ShowPotions();
    void ShowPotionTargets(std::size_t slot, int potion_id, const battle::PotionDefinition& definition);
    void OnPotionClicked(std::size_t slot, int potion_id);
    void UsePotionAtSlot(std::size_t slot, int potion_id, std::optional<int> target_id);
    bool CanUseBattlePotion() const;
    cocos2d::Node* BeginPotionPanel(float width, float height, const std::string& title);
    void ClosePotionPanel();

    struct QueuedPlay
    {
        std::uint64_t battle_id = 0;
        int round = 0;
        int instance_id = 0;
        std::uint32_t definition_id = 0;
        bool upgraded = false;
        TargetType targeting = TargetType::kNone;
        int target_id = -1;
    };

    bool CanAimCards(const BattleViewState& state) const;
    void RefreshPlayNotice();
    std::optional<int> ValidateQueuedPlay(const BattleViewState& state, const QueuedPlay& play) const;
    void CancelQueuedPlay();
    void FinishQueuedAction(const std::optional<PlayResult>& failure);
    void TrySubmitQueuedPlay(const BattleViewState& state);
    void OnPlayRequested(const CardViewData& released, int target_id, bool dragged);
    void ShowAllyTargetPicker(const CardViewData& card, int hand_index, int instance_id, bool dragged);
    bool ValidAllyTarget(const BattleViewState& state, int target_id) const;
    cocos2d::Node* AllyVisual(int index) const;
    void SubmitPlay(int hand_index, int instance_id, int target_id);
    void OnEndTurn();
    void OnlineTick();
    void LeaveOnlineToMainMenu();
    void LeaveOnlineToMap();
    bool SaveOnlineAndQuit();
    void LeaveBossTest(BossTestResult result);
    void ResolveEvents(bool refresh_if_idle = true);
    void PlayNextEvent(float dt);
    void FinishResolution();
    float ApplyEvent(const BattleEvent& event);
    float ShowCardChanges(const BattleEvent& first);
    void AddLog(const BattleEvent& event);

    void ShowFloating(const cocos2d::Vec2& position, const std::string& text,
                      const cocos2d::Color3B& color);
    void ShowBanner(const std::string& text, const cocos2d::Color3B& color);
    void ShakeAt(const cocos2d::Vec2& position);
    void CheckBattleEnd();

    cocos2d::Vec2 PositionOf(int entity_id) const;
    int HitTestEnemy(const cocos2d::Vec2& point) const;
    void TogglePause();
    void ShowAbandonConfirmation();
    void CloseAbandonConfirmation();
    void RefreshPauseStatus();

    std::shared_ptr<TutorialRunContext> tutorial_;
    TutorialOverlay* tutorial_overlay_ = nullptr;
    cocos2d::DrawNode* tutorial_focus_ = nullptr;
    BossTestConfig boss_test_config_;
    std::unique_ptr<GameSession> boss_test_session_;
    GameSession* local_session_ = nullptr;
    std::unique_ptr<IBattleFacade> facade_;

    HandLayout* hand_ = nullptr;
    HealthBar* player_hp_ = nullptr;
    EnergyOrb* energy_ = nullptr;
    StatusRow* player_status_ = nullptr;
    cocos2d::Node* player_body_ = nullptr;
    cocos2d::Node* ally_body_ = nullptr;
    HealthBar* ally_hp_ = nullptr;
    StatusRow* ally_status_ = nullptr;
    std::vector<PartyRow> party_rows_;
    bool compact_party_ = false;

    std::vector<EnemyWidget> enemies_;
    cocos2d::Node* enemy_layer_ = nullptr;

    cocos2d::Label* draw_label_ = nullptr;
    cocos2d::Label* discard_label_ = nullptr;
    cocos2d::Label* exhaust_label_ = nullptr;
    cocos2d::Label* turn_label_ = nullptr;
    cocos2d::Label* gold_label_ = nullptr;
    cocos2d::Label* pause_status_label_ = nullptr;
    cocos2d::Label* player_state_label_ = nullptr;
    cocos2d::Label* ally_state_label_ = nullptr;
    cocos2d::Label* play_notice_ = nullptr;
    FlatButton* end_turn_button_ = nullptr;
    PotionBar* potion_bar_ = nullptr;
    cocos2d::Node* potion_panel_ = nullptr;
    std::vector<int> displayed_potions_;
    bool potion_actions_enabled_ = false;
    RelicBar* relic_bar_ = nullptr;
    BattleLogView* log_view_ = nullptr;
    cocos2d::Node* pause_overlay_ = nullptr;
    cocos2d::Node* abandon_confirmation_ = nullptr;
    cocos2d::Node* choice_overlay_ = nullptr;
    int choice_request_ = -1;
    int choice_page_ = 0;
    std::vector<int> choice_selection_;

    cocos2d::Node* inspection_panel_ = nullptr;
    RunRecap* recap_panel_ = nullptr;
    cocos2d::Node* pile_cards_ = nullptr;
    cocos2d::Label* pile_page_label_ = nullptr;
    FlatButton* pile_prev_ = nullptr;
    FlatButton* pile_next_ = nullptr;
    std::vector<CardViewData> inspection_cards_;
    std::optional<PileKind> inspection_pile_;
    std::uint64_t inspection_pile_version_ = 0;
    int pile_page_ = 0;
    int pile_page_count_ = 1;

    std::vector<BattleEvent> pending_events_;
    size_t pending_index_ = 0;
    bool resolving_ = false;
    bool battle_finished_ = false;
    std::optional<bool> local_terminal_settled_;
    bool paused_ = false;
    bool leaving_boss_test_ = false;
    bool online_ = false;
    bool online_host_ = false;
    std::uint64_t last_revision_ = 0;
    std::uint64_t online_battle_id_ = 0;
    std::uint64_t hand_battle_id_ = 0;
    int hand_round_ = 0;
    std::deque<QueuedPlay> queued_plays_;
    std::optional<QueuedPlay> play_in_flight_;
    std::optional<std::uint64_t> wait_for_choice_after_;
    bool queued_end_turn_ = false;
    bool end_turn_in_flight_ = false;
    std::uint64_t end_turn_battle_ = 0;
    int end_turn_round_ = 0;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_SCENES_BATTLE_SCENE_H_
