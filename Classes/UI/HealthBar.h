// 血条 + 护盾徽章
#ifndef COCOSTHESPIRE_UI_HEALTH_BAR_H_
#define COCOSTHESPIRE_UI_HEALTH_BAR_H_

#include "cocos2d.h"

namespace cocosthespire {

class HealthBar : public cocos2d::Node
{
public:
    static HealthBar* Create(float width, bool show_text);

    void SetValue(int hp, int max_hp, bool animate);
    void SetBlock(int block);
    void SetPoisonPreview(int damage);

    void update(float delta) override;

private:
    bool Init(float width, bool show_text);
    void Redraw();

    cocos2d::DrawNode* bar_ = nullptr;
    cocos2d::DrawNode* block_badge_ = nullptr;
    cocos2d::Label* text_ = nullptr;
    cocos2d::Label* block_text_ = nullptr;

    float width_ = 180.0f;
    bool show_text_ = true;
    int hp_ = 1;
    int max_hp_ = 1;
    int block_ = 0;
    int poison_preview_ = 0;
    float displayed_hp_ = 1.0f;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_HEALTH_BAR_H_
