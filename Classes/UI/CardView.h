// 一张手牌：只负责画自己和播放自身反馈
#ifndef COCOSTHESPIRE_UI_CARD_VIEW_H_
#define COCOSTHESPIRE_UI_CARD_VIEW_H_

#include <functional>
#include <optional>

#include "cocos2d.h"
#include "Common/GameTypes.h"

namespace cocos2d {
namespace ui {
class RichText;
}
}

namespace cocosthespire {

constexpr float kCardWidth = 150.0f;
constexpr float kCardHeight = 208.0f;

class CardView : public cocos2d::Node
{
public:
    static CardView* Create(const CardViewData& data);

    void SetData(const CardViewData& data);
    void SetAttackPreview(std::optional<int> damage);
    const CardViewData& data() const
    {
        return data_;
    }

    void SetBasePosition(const cocos2d::Vec2& position, float rotation, bool animated);
    /// 从当前所在位置飞入手牌；delay 用于多张牌依次出现。
    void PlayDrawAnimation(const cocos2d::Vec2& target, float rotation, float delay);
    cocos2d::Vec2 base_position() const
    {
        return base_position_;
    }

    void UseHandHover() { hand_hover_ = true; inspecting_ = false; Redraw(); }
    void SetHovered(bool hovered);
    void SetDragging(bool dragging);
    void SetTargeting(bool targeting);
    bool IsTargeting() const
    {
        return targeting_;
    }
    void SetDimmed(bool dimmed);
    bool IsPlayable() const
    {
        return data_.playable;
    }

    void ShakeReject();
    void PlayToDiscard(const cocos2d::Vec2& target, const std::function<void()>& done,
                       float delay = 0.0f);

private:
    bool Init(const CardViewData& data);
    void BuildDescriptionText();
    void Redraw();
    void ApplyTransform(bool animated);

    CardViewData data_;
    std::optional<int> attack_preview_;
    void RefreshDetails();
    cocos2d::Sprite* illustration_ = nullptr;
    cocos2d::Sprite* frame_ = nullptr;
    cocos2d::Sprite* nameplate_ = nullptr;
    bool hand_hover_ = false;
    bool inspecting_ = false;
    cocos2d::DrawNode* infection_badge_ = nullptr;
    cocos2d::Label* name_label_ = nullptr;
    cocos2d::Label* cost_label_ = nullptr;
    cocos2d::Label* infection_label_ = nullptr;
    cocos2d::Label* type_label_ = nullptr;
    cocos2d::Label* instance_label_ = nullptr;
    cocos2d::Label* instance_extra_label_ = nullptr;
    cocos2d::ui::RichText* description_text_ = nullptr;
    cocos2d::Label* damage_label_ = nullptr;

    cocos2d::Vec2 base_position_;
    float base_rotation_ = 0.0f;
    bool hovered_ = false;
    bool dragging_ = false;
    bool targeting_ = false;
    bool dimmed_ = false;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_CARD_VIEW_H_
