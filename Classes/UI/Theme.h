// 统一视觉规范：配色、字体、圆角绘制、按钮、背景
#ifndef COCOSTHESPIRE_UI_THEME_H_
#define COCOSTHESPIRE_UI_THEME_H_

#include <functional>
#include <string>

#include "cocos2d.h"
#include "Common/GameTypes.h"

namespace cocosthespire {
namespace theme {

extern const char* const kFontName;
extern const char* const kCardFont;

extern const cocos2d::Color3B kText;
extern const cocos2d::Color3B kTextDim;
extern const cocos2d::Color3B kGold;
extern const cocos2d::Color3B kHp;
extern const cocos2d::Color3B kBlock;
extern const cocos2d::Color3B kPoison;
extern const cocos2d::Color3B kDisabled;
extern const cocos2d::Color3B kAttackColor;
extern const cocos2d::Color3B kSkillColor;
extern const cocos2d::Color3B kPowerColor;
extern const cocos2d::Color3B kSurface;
extern const cocos2d::Color3B kOutline;

extern const cocos2d::Color4F kPanelFill;
extern const cocos2d::Color4F kPanelBorder;
extern const cocos2d::Color4F kPanelFillLight;

void FitLabelToBox(cocos2d::Label* label, float width, float height);
cocos2d::Label* MakeCardLabel(const std::string& text, float size,
                              const cocos2d::Color3B& color = kText);
cocos2d::Label* MakeLabel(const std::string& text, float size,
                          const cocos2d::Color3B& color = kText);
cocos2d::Label* MakeWrappedLabel(const std::string& text, float size, float width,
                                 const cocos2d::Color3B& color = kText);
void SetLabelColor(cocos2d::Label* label, const cocos2d::Color3B& color);

cocos2d::Color4F ToColor4F(const cocos2d::Color3B& color, float alpha = 1.0f);
cocos2d::Color3B LerpColor(const cocos2d::Color3B& a, const cocos2d::Color3B& b, float t);

void FillRoundRect(cocos2d::DrawNode* node, const cocos2d::Rect& rect, float radius,
                   const cocos2d::Color4F& color);
void StrokeRoundRect(cocos2d::DrawNode* node, const cocos2d::Rect& rect, float radius,
                     const cocos2d::Color4F& color, float width);
void DrawPanel(cocos2d::DrawNode* node, const cocos2d::Rect& rect, float radius,
               const cocos2d::Color4F& fill, const cocos2d::Color4F& border);

cocos2d::Color3B CardColor(CardType type);
cocos2d::Color3B CardRarityColor(CardRarity rarity);

void AddBackground(cocos2d::Node* parent);

}  // namespace theme

class FlatButton : public cocos2d::Node
{
public:
    static FlatButton* Create(const std::string& text, const cocos2d::Size& size,
                              const std::function<void()>& on_click);

    void SetText(const std::string& text);
    void SetOnClick(const std::function<void()>& callback)
    {
        on_click_ = callback;
    }
    void SetEnabled(bool enabled);
    bool IsEnabled() const
    {
        return enabled_;
    }
    void SetAccent(bool accent);
    void SetFontSize(float size);
    void SetGothicMenuStyle(const std::string& caption = "");
    void SetOnDisabledClick(const std::function<void()>& callback)
    {
        on_disabled_click_ = callback;
    }

    void onEnter() override;
    void onExit() override;

private:
    bool Init(const std::string& text, const cocos2d::Size& size,
              const std::function<void()>& on_click);
    void Redraw();
    bool HitTest(const cocos2d::Vec2& world_point) const;

    cocos2d::Sprite* background_ = nullptr;
    cocos2d::Label* label_ = nullptr;
    cocos2d::Rect local_rect_;
    std::function<void()> on_click_;
    std::function<void()> on_disabled_click_;
    cocos2d::EventListenerTouchOneByOne* touch_listener_ = nullptr;
    cocos2d::EventListenerMouse* mouse_listener_ = nullptr;
    bool enabled_ = true;
    bool hovered_ = false;
    bool pressed_ = false;
    bool accent_ = false;
    bool gothic_menu_ = false;
    cocos2d::Sprite* highlight_ = nullptr;
    cocos2d::Label* caption_ = nullptr;
    float font_size_ = 22.0f;
};

/// 创建统一的背景音乐开关按钮，并挂到指定父节点。
FlatButton* CreateMusicToggleButton(cocos2d::Node* parent, const cocos2d::Vec2& position,
                                    const cocos2d::Size& size = cocos2d::Size(150.0f, 44.0f));

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_THEME_H_
