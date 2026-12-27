// 状态图标行：力量/易伤/中毒等
#ifndef COCOSTHESPIRE_UI_STATUS_ROW_H_
#define COCOSTHESPIRE_UI_STATUS_ROW_H_

#include <functional>
#include <optional>
#include <vector>

#include "cocos2d.h"
#include "Common/GameTypes.h"

namespace cocosthespire {

class StatusRow : public cocos2d::Node
{
public:
    static StatusRow* Create();
    void SetStatuses(const std::vector<StatusStack>& statuses);
    /// 状态徽章超过该宽度时换行；0 表示不限制。
    void SetMaxWidth(float width);
    void SetOnInspect(std::function<void(StatusType)> callback) { on_inspect_ = std::move(callback); }
    std::optional<cocos2d::Rect> BadgeBounds(StatusType type) const;

    void onEnter() override;
    void onExit() override;

private:
    bool Init();
    void Rebuild();
    int HitBadge(const cocos2d::Vec2& world_point) const;
    void UpdateHover(const cocos2d::Vec2& world_point);
    void Inspect(const cocos2d::Vec2& world_point);
    void ShowTooltip(int index);
    void HideTooltip();

    std::vector<StatusStack> statuses_;
    std::vector<StatusStack> visible_statuses_;
    std::vector<cocos2d::Rect> badge_rects_;
    cocos2d::Node* container_ = nullptr;
    cocos2d::Node* tooltip_ = nullptr;
    cocos2d::EventListenerMouse* mouse_listener_ = nullptr;
    cocos2d::EventListenerTouchOneByOne* touch_listener_ = nullptr;
    std::function<void(StatusType)> on_inspect_;
    cocos2d::Vec2 last_mouse_;
    bool has_mouse_ = false;
    float max_width_ = 0.0f;
    int page_ = 0;
    int page_count_ = 1;
    int hovered_ = -1;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_STATUS_ROW_H_
