#ifndef COCOSTHESPIRE_UI_POTION_BAR_H_
#define COCOSTHESPIRE_UI_POTION_BAR_H_

#include <functional>
#include <vector>

#include "cocos2d.h"
#include "Content/Potions/PotionCatalog.h"

namespace cocosthespire {

class PotionBar : public cocos2d::Node
{
public:
    static PotionBar* Create();

    void SetPotions(const std::vector<cts::content::PotionId>& potions, std::size_t capacity,
                    bool in_battle);
    void SetUseHandler(const std::function<void(std::size_t)>& handler)
    {
        use_handler_ = handler;
    }

    void onEnter() override;
    void onExit() override;

private:
    bool Init();
    void Rebuild();
    void UpdateHover(const cocos2d::Vec2& world_point);
    void ShowTooltip(int index);
    void HideTooltip();
    bool HitTest(const cocos2d::Vec2& local_point, int* index) const;

    std::vector<cts::content::PotionId> potions_;
    std::size_t capacity_ = 3;
    bool in_battle_ = false;
    std::vector<cocos2d::Vec2> centers_;
    cocos2d::Node* tooltip_ = nullptr;
    int hovered_ = -1;
    int pressed_ = -1;
    cocos2d::EventListenerMouse* mouse_listener_ = nullptr;
    cocos2d::EventListenerTouchOneByOne* touch_listener_ = nullptr;
    std::function<void(std::size_t)> use_handler_;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_POTION_BAR_H_
