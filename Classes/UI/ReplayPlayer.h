#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

#include "cocos2d.h"
#include "UI/ReplayController.h"

namespace cocosthespire {

class CardView;
class FlatButton;

// Modal, read-only playback of local replay frames with a fixed recording scope.
class ReplayPlayer : public cocos2d::Node {
public:
    static ReplayPlayer* Open(cocos2d::Node* parent, cts::records::ReplayRecord record,
                              std::function<void()> on_close);
    void update(float delta) override;

private:
    explicit ReplayPlayer(cts::records::ReplayRecord record);
    bool Init(std::function<void()> on_close);
    void Close();
    void RequestRender();
    enum class SidePanel { None, Events, Potions };
    void Render();
    void RenderBattle(const cts::records::ReplayStep& step, const ReplayController::NextAction* next);
    void RenderSidePanel(const cts::records::ReplayStep& step, const ReplayController::NextAction* next);
    void BuildTransport();
    void RefreshTransport();
    void ToggleSidePanel(SidePanel panel);
    void HoverHand(const cocos2d::Vec2& world);
    void SetTimelinePosition(const cocos2d::Vec2& world);
    void Navigate(const std::function<void()>& change);

    ReplayController controller_;
    std::function<void()> on_close_;
    cocos2d::Node* body_ = nullptr;
    cocos2d::DrawNode* progress_ = nullptr;
    cocos2d::Label* frame_label_ = nullptr;
    FlatButton* first_ = nullptr;
    FlatButton* previous_round_ = nullptr;
    FlatButton* previous_step_ = nullptr;
    FlatButton* play_ = nullptr;
    FlatButton* next_step_ = nullptr;
    FlatButton* next_round_ = nullptr;
    FlatButton* last_ = nullptr;
    std::array<FlatButton*, 3> speed_buttons_{};
    std::vector<CardView*> hand_;
    std::optional<std::size_t> hovered_card_;
    SidePanel side_panel_ = SidePanel::None;
    std::size_t hand_page_ = 0;
    std::size_t enemy_page_ = 0;
    std::size_t event_page_ = 0;
    std::size_t status_page_ = 0;
    std::optional<int> timeline_touch_;
    bool closed_ = false;
    bool esc_held_ = false;
};

} // namespace cocosthespire
