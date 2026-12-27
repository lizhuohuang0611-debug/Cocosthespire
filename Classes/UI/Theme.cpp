#include "UI/Theme.h"
#include "UI/Art.h"

#include <algorithm>

#include "Audio/MusicManager.h"
#include "Common/Constants.h"

USING_NS_CC;

namespace cocosthespire {
namespace theme {
namespace {

bool IsVisibleInTree(const Node* node)
{
    for (const Node* current = node; current != nullptr; current = current->getParent())
    {
        if (!current->isVisible())
        {
            return false;
        }
    }
    return true;
}

} // namespace

const char* const kFontName = "Art/SpireVesper.ttf";
const char* const kCardFont = "Art/WenKai.ttf";

const Color3B kText(226, 221, 207);
const Color3B kTextDim(202, 193, 178);
const Color3B kGold(237, 201, 140);
const Color3B kHp(182, 76, 68);
const Color3B kBlock(126, 145, 157);
const Color3B kPoison(112, 137, 91);
const Color3B kDisabled(161, 155, 144);
const Color3B kAttackColor(148, 77, 67);
const Color3B kSkillColor(83, 110, 119);
const Color3B kPowerColor(112, 86, 110);
const Color3B kSurface(24, 22, 24);
const Color3B kOutline(86, 78, 70);

const Color4F kPanelFill(0.068f, 0.054f, 0.065f, 0.98f);
const Color4F kPanelBorder(0.46f, 0.35f, 0.23f, 0.86f);
const Color4F kPanelFillLight(0.124f, 0.096f, 0.098f, 0.98f);

void SetLabelColor(Label* label, const Color3B& color)
{
    if (label != nullptr)
    {
        label->setTextColor(Color4B(color.r, color.g, color.b, 255));
    }
}

void FitLabelToBox(Label* label, float width, float height)
{
    const auto size = label->getContentSize();
    label->setScale(std::min({1.f, width / std::max(1.f, size.width),
                              height / std::max(1.f, size.height)}));
}

Label* MakeCardLabel(const std::string& text, float size, const Color3B& color)
{
    auto* label = Label::createWithTTF(text, kCardFont, size);
    if (!label) label = Label::createWithSystemFont(text, "Microsoft YaHei", size);
    SetLabelColor(label, color);
    label->setAnchorPoint(Vec2(0.5f, 0.5f));
    return label;
}

Label* MakeLabel(const std::string& text, float size, const Color3B& color)
{
    auto* label = Label::createWithTTF(text, kFontName, size);
    if (!label) return MakeCardLabel(text, size, color);
    SetLabelColor(label, color);
    label->setAnchorPoint(Vec2(0.5f, 0.5f));
    return label;
}

Label* MakeWrappedLabel(const std::string& text, float size, float width, const Color3B& color)
{
    auto* label = Label::createWithTTF(text, kFontName, size, Size(width, 0),
                                       TextHAlignment::LEFT, TextVAlignment::TOP);
    if (!label) label = Label::createWithTTF(text, kCardFont, size, Size(width, 0),
                                            TextHAlignment::LEFT, TextVAlignment::TOP);
    if (!label) label = Label::createWithSystemFont(text, "Microsoft YaHei", size, Size(width, 0),
                                                    TextHAlignment::LEFT, TextVAlignment::TOP);
    SetLabelColor(label, color);
    label->setAnchorPoint(Vec2(0.5f, 1.0f));
    return label;
}

Color4F ToColor4F(const Color3B& color, float alpha)
{
    return Color4F(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, alpha);
}

Color3B LerpColor(const Color3B& a, const Color3B& b, float t)
{
    t = std::max(0.0f, std::min(1.0f, t));
    return Color3B(static_cast<GLubyte>(a.r + (b.r - a.r) * t),
                   static_cast<GLubyte>(a.g + (b.g - a.g) * t),
                   static_cast<GLubyte>(a.b + (b.b - a.b) * t));
}

void FillRoundRect(DrawNode* node, const Rect& rect, float radius, const Color4F& color)
{
    const float max_radius = std::min(rect.size.width, rect.size.height) * 0.5f;
    radius = std::min(radius, max_radius);
    if (radius <= 0.5f)
    {
        node->drawSolidRect(rect.origin, Vec2(rect.getMaxX(), rect.getMaxY()), color);
        return;
    }
    node->drawSolidRect(Vec2(rect.origin.x + radius, rect.origin.y),
                        Vec2(rect.getMaxX() - radius, rect.getMaxY()), color);
    node->drawSolidRect(Vec2(rect.origin.x, rect.origin.y + radius),
                        Vec2(rect.getMaxX(), rect.getMaxY() - radius), color);
    node->drawSolidCircle(Vec2(rect.origin.x + radius, rect.origin.y + radius), radius, 0, 18,
                          color);
    node->drawSolidCircle(Vec2(rect.getMaxX() - radius, rect.origin.y + radius), radius, 0, 18,
                          color);
    node->drawSolidCircle(Vec2(rect.origin.x + radius, rect.getMaxY() - radius), radius, 0, 18,
                          color);
    node->drawSolidCircle(Vec2(rect.getMaxX() - radius, rect.getMaxY() - radius), radius, 0, 18,
                          color);
}

void StrokeRoundRect(DrawNode* node, const Rect& rect, float radius, const Color4F& color,
                     float width)
{
    const float max_radius = std::min(rect.size.width, rect.size.height) * 0.5f;
    radius = std::min(radius, max_radius);
    if (radius <= 0.5f)
    {
        node->drawRect(rect.origin, Vec2(rect.getMaxX(), rect.getMaxY()), color);
        return;
    }
    const Vec2 p0(rect.origin.x + radius, rect.origin.y);
    const Vec2 p1(rect.getMaxX() - radius, rect.origin.y);
    const Vec2 p2(rect.getMaxX(), rect.origin.y + radius);
    const Vec2 p3(rect.getMaxX(), rect.getMaxY() - radius);
    const Vec2 p4(rect.getMaxX() - radius, rect.getMaxY());
    const Vec2 p5(rect.origin.x + radius, rect.getMaxY());
    const Vec2 p6(rect.origin.x, rect.getMaxY() - radius);
    const Vec2 p7(rect.origin.x, rect.origin.y + radius);
    node->drawSegment(p0, p1, width, color);
    node->drawSegment(p1, p2, width, color);
    node->drawSegment(p2, p3, width, color);
    node->drawSegment(p3, p4, width, color);
    node->drawSegment(p4, p5, width, color);
    node->drawSegment(p5, p6, width, color);
    node->drawSegment(p6, p7, width, color);
    node->drawSegment(p7, p0, width, color);
}

void DrawPanel(DrawNode* node, const Rect& rect, float radius, const Color4F& fill,
               const Color4F& border)
{
    FillRoundRect(node, rect, radius, border);
    Rect inner(rect.origin.x + 1.5f, rect.origin.y + 1.5f, rect.size.width - 3.0f,
               rect.size.height - 3.0f);
    FillRoundRect(node, inner, radius - 1.5f, fill);
}

Color3B CardColor(CardType type)
{
    switch (type)
    {
        case CardType::kAttack:
            return Color3B(106, 51, 45);
        case CardType::kSkill:
            return Color3B(46, 67, 73);
        case CardType::kPower:
            return Color3B(75, 53, 76);
        case CardType::kStatus:
            return Color3B(65, 62, 58);
        case CardType::kCurse:
            return Color3B(58, 43, 48);
    }
    return Color3B(60, 64, 76);
}

Color3B CardRarityColor(CardRarity rarity)
{
    switch (rarity)
    {
        case CardRarity::kBasic:
            return Color3B(128, 120, 104);
        case CardRarity::kCommon:
            return Color3B(157, 146, 124);
        case CardRarity::kUncommon:
            return Color3B(103, 125, 132);
        case CardRarity::kRare:
            return kGold;
        case CardRarity::kAncient:
            return Color3B(157, 103, 61);
        case CardRarity::kSpecial:
            return Color3B(122, 91, 119);
    }
    return kOutline;
}

void AddBackground(Node* parent)
{
    art::Background(parent, "arena", 127);
}

}  // namespace theme

FlatButton* FlatButton::Create(const std::string& text, const Size& size,
                               const std::function<void()>& on_click)
{
    auto* button = new (std::nothrow) FlatButton();
    if (button != nullptr && button->Init(text, size, on_click))
    {
        button->autorelease();
        return button;
    }
    CC_SAFE_DELETE(button);
    return nullptr;
}

bool FlatButton::Init(const std::string& text, const Size& size,
                      const std::function<void()>& on_click)
{
    if (!Node::init())
    {
        return false;
    }
    setContentSize(size);
    // 背景与文字都以本地原点为中心绘制，锚点必须为 (0,0)：
    // 若用 (0.5,0.5)，cocos2d-x 会把原点移到 position - 半尺寸，整个按钮会向左下偏移。
    setAnchorPoint(Vec2::ZERO);
    local_rect_ = Rect(-size.width * 0.5f, -size.height * 0.5f, size.width, size.height);
    on_click_ = on_click;

    background_ = art::Plaque(this, size.width, size.height);
    label_ = theme::MakeLabel(text, font_size_);
    addChild(label_);
    Redraw();
    return true;
}

void FlatButton::SetText(const std::string& text)
{
    if (label_ != nullptr)
    {
        label_->setString(text);
        Redraw();
    }
}

void FlatButton::SetEnabled(bool enabled)
{
    enabled_ = enabled;
    if (!enabled)
    {
        pressed_ = false;
        hovered_ = false;
    }
    Redraw();
}

void FlatButton::SetAccent(bool accent)
{
    accent_ = accent;
    Redraw();
}

void FlatButton::SetGothicMenuStyle(const std::string& caption)
{
    if (gothic_menu_) return;
    gothic_menu_ = true;
    if (!caption.empty())
    {
        const auto size = getContentSize();
        if (auto* frame = art::Tile(this, "tracery", 0, 1, 1, size.width, size.height, -1))
        {
            if (background_) background_->removeFromParent();
            background_ = frame;
            highlight_ = art::Tile(this, "tracery", 0, 1, 1, size.width, size.height, -1);
            if (highlight_)
            {
                highlight_->setBlendFunc(BlendFunc::ADDITIVE);
                highlight_->setColor(Color3B(255, 181, 114));
                highlight_->setOpacity(0);
            }
        }
        caption_ = theme::MakeLabel(caption, 32);
        caption_->enableShadow(Color4B::BLACK, Size(1, -2));
        addChild(caption_);
        SetFontSize(28);
    }
    else
    {
        SetFontSize(22);
    }
    label_->enableShadow(Color4B::BLACK, Size(1, -2));
    Redraw();
}

void FlatButton::SetFontSize(float size)
{
    font_size_ = size;
    if (label_ != nullptr)
    {
        if (!label_->setTTFConfig(TTFConfig(theme::kFontName, size)))
            label_->setTTFConfig(TTFConfig(theme::kCardFont, size));
        Redraw();
    }
}

void FlatButton::Redraw()
{
    if (background_ == nullptr)
    {
        return;
    }
    if (gothic_menu_)
    {
        const auto box = getContentSize();
        const bool hot = enabled_ && (hovered_ || accent_ || pressed_);
        const float y = pressed_ ? -2.f : 0.f;
        background_->stopAllActions();
        const Color3B tint = !enabled_ ? Color3B(85, 80, 78) :
            pressed_ ? Color3B(210, 115, 92) : hot ? Color3B::WHITE : Color3B(219, 202, 188);
        background_->runAction(TintTo::create(0.16f, tint.r, tint.g, tint.b));
        if (caption_)
        {
            if (highlight_)
            {
                highlight_->stopAllActions();
                if (hot && !pressed_)
                {
                    const int peak = hovered_ ? 225 : 128;
                    highlight_->runAction(RepeatForever::create(Sequence::create(
                        EaseSineInOut::create(FadeTo::create(0.32f, peak)),
                        EaseSineInOut::create(FadeTo::create(2.8f, peak / 2)),
                        EaseSineInOut::create(FadeTo::create(2.5f, peak)), nullptr)));
                }
                else
                {
                    highlight_->runAction(FadeOut::create(0.18f));
                }
            }
            theme::SetLabelColor(caption_, hot ? Color3B(255, 203, 109) : Color3B(250, 221, 179));
            theme::FitLabelToBox(caption_, box.width * 0.32f, box.height * 0.77f);
            caption_->setPosition(-box.width * 0.142f, y + 2);
        }
        theme::FitLabelToBox(label_, box.width * (caption_ ? 0.28f : 0.86f), box.height * 0.72f);
        theme::SetLabelColor(label_, !enabled_ ? theme::kDisabled :
            hovered_ || pressed_ ? Color3B(255, 211, 126) : Color3B(255, 251, 241));
        label_->setPosition(caption_ ? box.width * 0.165f : 0, y);
        return;
    }
    background_->setColor(!enabled_ ? Color3B(82, 78, 73) :
                          pressed_ ? Color3B(150, 127, 92) :
                          hovered_ || accent_ ? Color3B(255, 217, 165) : Color3B(167, 140, 132));
    const auto box = getContentSize();
    theme::FitLabelToBox(label_, box.width * 0.88f, box.height * 0.78f);
    theme::SetLabelColor(label_, !enabled_ ? theme::kDisabled :
        hovered_ || accent_ ? Color3B(255, 224, 167) : Color3B(252, 246, 229));
    label_->setPosition(0, pressed_ ? -2.0f : 0.0f);
}

bool FlatButton::HitTest(const Vec2& world_point) const
{
    return theme::IsVisibleInTree(this) &&
           local_rect_.containsPoint(convertToNodeSpace(world_point));
}

void FlatButton::onEnter()
{
    Node::onEnter();
    auto* dispatcher = Director::getInstance()->getEventDispatcher();

    touch_listener_ = EventListenerTouchOneByOne::create();
    touch_listener_->setSwallowTouches(true);
    touch_listener_->onTouchBegan = [this](Touch* touch, Event*) {
        if (!enabled_ || !HitTest(touch->getLocation()))
        {
            return false;
        }
        pressed_ = true;
        Redraw();
        return true;
    };
    touch_listener_->onTouchMoved = [this](Touch* touch, Event*) {
        if (!pressed_)
        {
            return;
        }
        const bool inside = HitTest(touch->getLocation());
        if (inside != hovered_)
        {
            hovered_ = inside;
            Redraw();
        }
    };
    touch_listener_->onTouchEnded = [this](Touch* touch, Event*) {
        if (!pressed_)
        {
            return;
        }
        pressed_ = false;
        const bool inside = HitTest(touch->getLocation());
        Redraw();
        if (inside && enabled_ && on_click_)
        {
            on_click_();
        }
    };
    touch_listener_->onTouchCancelled = [this](Touch*, Event*) {
        pressed_ = false;
        Redraw();
    };
    dispatcher->addEventListenerWithSceneGraphPriority(touch_listener_, this);

    mouse_listener_ = EventListenerMouse::create();
    mouse_listener_->onMouseMove = [this](Event* event) {
        auto* mouse = dynamic_cast<EventMouse*>(event);
        if (mouse == nullptr || !enabled_)
        {
            return;
        }
        // GLViewImpl 已经把鼠标位置换算成设计坐标写入 _point；
        // getLocation() 会再调用一次 convertToGL，Y 被翻转，导致悬停高亮上下颠倒。
        const bool inside = HitTest(mouse->getLocationInView());
        if (inside != hovered_)
        {
            hovered_ = inside;
            Redraw();
        }
    };
    dispatcher->addEventListenerWithSceneGraphPriority(mouse_listener_, this);
}

void FlatButton::onExit()
{
    auto* dispatcher = Director::getInstance()->getEventDispatcher();
    if (touch_listener_ != nullptr)
    {
        dispatcher->removeEventListener(touch_listener_);
        touch_listener_ = nullptr;
    }
    if (mouse_listener_ != nullptr)
    {
        dispatcher->removeEventListener(mouse_listener_);
        mouse_listener_ = nullptr;
    }
    Node::onExit();
}

FlatButton* CreateMusicToggleButton(Node* parent, const Vec2& position, const Size& size)
{
    auto* button = FlatButton::Create("", size, nullptr);
    if (button == nullptr)
    {
        return nullptr;
    }
    auto refresh = [button]() {
        const bool enabled = MusicManager::Get().IsEnabled();
        button->SetText(enabled ? "音乐：开" : "音乐：关");
        button->SetAccent(enabled);
    };
    button->SetOnClick([button, refresh]() {
        MusicManager::Get().SetEnabled(!MusicManager::Get().IsEnabled());
        refresh();
    });
    button->SetFontSize(18.0f);
    refresh();
    button->setPosition(position);
    if (parent != nullptr)
    {
        parent->addChild(button);
    }
    return button;
}

}  // namespace cocosthespire
