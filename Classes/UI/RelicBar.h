#pragma once

// 顶部遗物栏：显示已拥有遗物，鼠标悬停显示说明。

#include <string>
#include <vector>

#include "cocos2d.h"

namespace cocosthespire {

class RelicBar : public cocos2d::Node
{
public:
    static RelicBar* Create();

    void SetRelics(const std::vector<std::string>& names);

    void onEnter() override;
    void onExit() override;

private:
    bool Init();
    void Rebuild();
    void UpdateHover(const cocos2d::Vec2& world_point);
    void ShowTooltip(int index);
    void HideTooltip();

    std::vector<std::string> relics_;
    std::vector<cocos2d::Vec2> centers_;
    cocos2d::Node* tooltip_ = nullptr;
    int hovered_ = -1;
    cocos2d::EventListenerMouse* mouse_listener_ = nullptr;
};

} // namespace cocosthespire
