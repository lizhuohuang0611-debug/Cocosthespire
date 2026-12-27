// 手牌区：扇形排布、悬停、拖拽出牌、指向箭头
#ifndef COCOSTHESPIRE_UI_HAND_LAYOUT_H_
#define COCOSTHESPIRE_UI_HAND_LAYOUT_H_

#include <functional>
#include <optional>
#include <vector>

#include "cocos2d.h"
#include "Common/GameTypes.h"
#include "UI/CardView.h"

namespace cocosthespire {

class HandLayout : public cocos2d::Node
{
public:
    /// (手中的牌, 目标敌人 id；-1 表示无目标，-2 表示需要目标但未选中, 是否拖拽)
    using PlayHandler = std::function<void(const CardViewData&, int, bool)>;
    using TargetHitTest = std::function<int(const cocos2d::Vec2&)>;
    using AttackPreview = std::function<std::optional<int>(int, int)>;

    static HandLayout* Create();

    void SetCards(const std::vector<CardViewData>& cards);
    /// 只移除当前手牌中已不在 cards 里的牌并播放弃牌动画；不添加新牌。
    void DiscardToHand(const std::vector<CardViewData>& cards);
    void SetPlayHandler(const PlayHandler& handler)
    {
        play_handler_ = handler;
    }
    void SetTargetHitTest(const TargetHitTest& test)
    {
        target_hit_test_ = test;
    }
    void SetAttackPreview(const AttackPreview& preview)
    {
        attack_preview_ = preview;
    }
    void SetInteractionEnabled(bool enabled);
    void SetPlayerTurn(bool player_turn);

    void RemoveCardAnimated(int instance_id, const cocos2d::Vec2& discard_position);
    void RejectCard(int instance_id);
    void ClearHover();
    void CancelGesture();

    int hovered_index() const
    {
        return hovered_index_;
    }

    void onEnter() override;
    void onExit() override;

private:
    bool Init();
    void Reconcile(const std::vector<CardViewData>& cards, bool add_missing);
    void Layout(bool animated, const std::vector<CardView*>& appearing = {});
    int HitTestCard(const cocos2d::Vec2& point) const;
    bool IsPointOverCard(const CardView* card, const cocos2d::Vec2& point) const;
    void UpdateHover(const cocos2d::Vec2& point);
    void UpdateDrag(const cocos2d::Vec2& point, bool refresh_preview = false);
    void DrawAim(const cocos2d::Vec2& from, const cocos2d::Vec2& to, bool valid);
    void ClearAim();
    void UpdateAttackPreview(CardView* card, int enemy_id, bool force);

    std::vector<CardView*> cards_;
    cocos2d::DrawNode* aim_layer_ = nullptr;
    cocos2d::EventListenerTouchOneByOne* touch_listener_ = nullptr;
    cocos2d::EventListenerMouse* mouse_listener_ = nullptr;

    PlayHandler play_handler_;
    TargetHitTest target_hit_test_;
    AttackPreview attack_preview_;
    int preview_enemy_id_ = -1;
    std::optional<int> active_touch_id_;

    int pressed_index_ = -1;
    int hovered_index_ = -1;
    int dragging_index_ = -1;
    bool dragging_ = false;
    bool interaction_enabled_ = true;
    bool player_turn_ = true;
    cocos2d::Vec2 press_position_;
    cocos2d::Vec2 drag_position_;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_HAND_LAYOUT_H_
