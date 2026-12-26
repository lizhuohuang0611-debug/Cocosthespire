#include "UI/Theme.h"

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

const char* const kFontName = "Microsoft YaHei";

const Color3B kText(232, 234, 242);
const Color3B kTextDim(140, 147, 168);
const Color3B kGold(242, 193, 78);
const Color3B kHp(217, 83, 79);
const Color3B kBlock(78, 155, 242);
const Color3B kPoison(111, 207, 87);
const Color3B kDisabled(110, 115, 130);
const Color3B kAttackColor(214, 120, 110);
const Color3B kSkillColor(110, 180, 220);
const Color3B kPowerColor(170, 140, 220);
const Color3B kSurface(24, 28, 40);
const Color3B kOutline(79, 88, 116);

const Color4F kPanelFill(0.117f, 0.133f, 0.188f, 1.0f);
const Color4F kPanelBorder(0.227f, 0.259f, 0.337f, 1.0f);
const Color4F kPanelFillLight(0.164f, 0.188f, 0.259f, 1.0f);

void SetLabelColor(Label* label, const Color3B& color)
{
    if (label != nullptr)
    {
        label->setTextColor(Color4B(color.r, color.g, color.b, 255));
    }
}

Label* MakeLabel(const std::string& text, float size, const Color3B& color)
{
    auto* label = Label::createWithSystemFont(text, kFontName, size);
    SetLabelColor(label, color);
    label->setAnchorPoint(Vec2(0.5f, 0.5f));
    return label;
}

Label* MakeWrappedLabel(const std::string& text, float size, float width, const Color3B& color)
{
    auto* label = Label::createWithSystemFont(text, kFontName, size, Size(width, 0),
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
            return Color3B(120, 52, 52);
        case CardType::kSkill:
            return Color3B(40, 84, 108);
        case CardType::kPower:
            return Color3B(84, 62, 124);
        case CardType::kStatus:
            return Color3B(70, 74, 86);
        case CardType::kCurse:
            return Color3B(58, 44, 60);
    }
    return Color3B(60, 64, 76);
}

Color3B CardRarityColor(CardRarity rarity)
{
    switch (rarity)
    {
        case CardRarity::kBasic:
            return Color3B(144, 151, 168);
        case CardRarity::kCommon:
            return Color3B(178, 185, 201);
        case CardRarity::kUncommon:
            return Color3B(92, 164, 220);
        case CardRarity::kRare:
            return kGold;
    }
    return kOutline;
}

void DrawCharacterPortrait(DrawNode* node, CharacterId character, float scale)
{
    if (node == nullptr)
    {
        return;
    }
    const auto point = [scale](float x, float y) { return Vec2(x * scale, y * scale); };
    const float unit = scale;
    Color3B cloak(122, 62, 62);
    if (character == CharacterId::kSilent)
    {
        cloak = Color3B(54, 112, 94);
    }
    else if (character == CharacterId::kRonin)
    {
        cloak = Color3B(92, 76, 142);
    }
    node->drawSolidCircle(point(0, -52), 46.0f * unit, 0, 32,
                          ToColor4F(Color3B(7, 9, 15), 0.34f));
    node->drawSolidCircle(point(0, -8), 48.0f * unit, 0, 36, ToColor4F(cloak));
    node->drawCircle(point(0, -8), 48.0f * unit, 0, 36, false,
                     ToColor4F(LerpColor(cloak, Color3B(255, 255, 255), 0.35f), 0.9f));

    if (character == CharacterId::kIronclad)
    {
        node->drawSolidCircle(point(0, 28), 28.0f * unit, 0, 28,
                              ToColor4F(Color3B(172, 176, 190)));
        node->drawSolidRect(point(-30, 30), point(30, 44), ToColor4F(Color3B(94, 98, 114)));
        node->drawSolidCircle(point(-21, 42), 11.0f * unit, 0, 18,
                              ToColor4F(Color3B(94, 98, 114)));
        node->drawSolidCircle(point(21, 42), 11.0f * unit, 0, 18,
                              ToColor4F(Color3B(94, 98, 114)));
        node->drawSolidCircle(point(-10, 30), 3.0f * unit, 0, 12,
                              ToColor4F(Color3B(24, 28, 36)));
        node->drawSolidCircle(point(10, 30), 3.0f * unit, 0, 12,
                              ToColor4F(Color3B(24, 28, 36)));
        node->drawSolidRect(point(-68, -10), point(-48, 34), ToColor4F(Color3B(206, 166, 74)));
        node->drawSolidCircle(point(-58, 12), 16.0f * unit, 0, 24,
                              ToColor4F(Color3B(222, 187, 90)));
    }
    else if (character == CharacterId::kSilent)
    {
        node->drawSolidCircle(point(0, 28), 27.0f * unit, 0, 28,
                              ToColor4F(Color3B(44, 55, 66)));
        Vec2 hood[3] = {point(-28, 40), point(0, 72), point(28, 40)};
        node->drawPolygon(hood, 3, ToColor4F(Color3B(36, 45, 57)), 0.0f,
                          ToColor4F(Color3B(36, 45, 57)));
        node->drawSolidCircle(point(-10, 29), 3.0f * unit, 0, 12,
                              ToColor4F(Color3B(208, 232, 190)));
        node->drawSolidCircle(point(10, 29), 3.0f * unit, 0, 12,
                              ToColor4F(Color3B(208, 232, 190)));
        node->drawSegment(point(-52, -15), point(-80, 26), 3.0f * unit,
                          ToColor4F(Color3B(170, 220, 176)));
        node->drawSegment(point(52, -15), point(80, 26), 3.0f * unit,
                          ToColor4F(Color3B(170, 220, 176)));
    }
    else
    {
        node->drawSolidCircle(point(0, 28), 26.0f * unit, 0, 28,
                              ToColor4F(Color3B(210, 183, 148)));
        node->drawSolidRect(point(-28, 42), point(28, 50), ToColor4F(Color3B(52, 42, 70)));
        node->drawSolidRect(point(-18, 50), point(18, 56), ToColor4F(Color3B(52, 42, 70)));
        node->drawSolidCircle(point(-10, 29), 3.0f * unit, 0, 12,
                              ToColor4F(Color3B(36, 28, 50)));
        node->drawSolidCircle(point(10, 29), 3.0f * unit, 0, 12,
                              ToColor4F(Color3B(36, 28, 50)));
        node->drawSegment(point(50, -10), point(76, 50), 3.0f * unit,
                          ToColor4F(Color3B(226, 213, 182)));
        node->drawSegment(point(76, 50), point(87, 72), 1.5f * unit,
                          ToColor4F(Color3B(226, 213, 182)));
    }
}

void AddBackground(Node* parent)
{
    auto* gradient = DrawNode::create();
    constexpr int kBandCount = 40;
    const float band_height = kDesignHeight / kBandCount;
    for (int i = 0; i < kBandCount; ++i)
    {
        const float t = static_cast<float>(i) / (kBandCount - 1);
        const Color3B color = LerpColor(Color3B(10, 12, 18), Color3B(30, 36, 54), t);
        gradient->drawSolidRect(Vec2(0, i * band_height),
                                Vec2(kDesignWidth, (i + 1) * band_height + 1), ToColor4F(color));
    }
    gradient->setLocalZOrder(-100);
    parent->addChild(gradient);

    for (int i = 0; i < 12; ++i)
    {
        auto* diamond = DrawNode::create();
        const float size = 10.0f + static_cast<float>((i * 37) % 22);
        Vec2 points[4] = {Vec2(0, size), Vec2(size * 0.55f, 0), Vec2(0, -size),
                          Vec2(-size * 0.55f, 0)};
        diamond->drawPolygon(points, 4, Color4F(0.95f, 0.83f, 0.45f, 0.05f), 0,
                             Color4F(0, 0, 0, 0));
        diamond->setPosition(60.0f + static_cast<float>((i * 173) % 1160),
                             40.0f + static_cast<float>((i * 97) % 620));
        diamond->setLocalZOrder(-90);
        parent->addChild(diamond);
        const float duration = 5.0f + (i % 5) * 1.3f;
        diamond->runAction(RepeatForever::create(Sequence::create(
            MoveBy::create(duration, Vec2(0, 60)), MoveBy::create(0, Vec2(0, -60)), nullptr)));
    }

    auto* horizon = DrawNode::create();
    horizon->drawSegment(Vec2(90, 142), Vec2(kDesignWidth - 90, 142), 1.0f,
                         ToColor4F(kGold, 0.12f));
    horizon->drawSegment(Vec2(190, 146), Vec2(kDesignWidth - 190, 146), 1.0f,
                         ToColor4F(Color3B(122, 156, 206), 0.08f));
    horizon->setLocalZOrder(-80);
    parent->addChild(horizon);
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

    background_ = DrawNode::create();
    addChild(background_);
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

void FlatButton::SetFontSize(float size)
{
    font_size_ = size;
    if (label_ != nullptr)
    {
        label_->setSystemFontSize(size);
    }
}

void FlatButton::Redraw()
{
    if (background_ == nullptr)
    {
        return;
    }
    background_->clear();

    background_->drawSolidRect(Vec2(local_rect_.origin.x + 2.0f, local_rect_.origin.y - 4.0f),
                               Vec2(local_rect_.getMaxX() + 2.0f, local_rect_.getMaxY() - 1.0f),
                               Color4F(0.0f, 0.0f, 0.0f, enabled_ ? 0.24f : 0.16f));

    Color4F fill = theme::kPanelFillLight;
    Color4F border = theme::kPanelBorder;
    Color3B text_color = theme::kText;

    if (!enabled_)
    {
        fill = theme::ToColor4F(Color3B(34, 38, 50));
        border = theme::ToColor4F(Color3B(58, 63, 78));
        text_color = theme::kDisabled;
    }
    else if (accent_)
    {
        fill = theme::ToColor4F(
            theme::LerpColor(theme::kGold, Color3B(255, 225, 140), hovered_ ? 1.0f : 0.0f));
        border = theme::ToColor4F(Color3B(255, 226, 150));
        text_color = Color3B(20, 22, 30);
        if (pressed_)
        {
            fill = theme::ToColor4F(Color3B(205, 160, 55));
        }
    }
    else if (pressed_)
    {
        fill = theme::ToColor4F(Color3B(30, 35, 48));
        border = theme::ToColor4F(theme::kGold);
        text_color = theme::kGold;
    }
    else if (hovered_)
    {
        fill = theme::ToColor4F(Color3B(50, 57, 80));
        border = theme::ToColor4F(theme::kGold);
        text_color = theme::kGold;
    }

    theme::DrawPanel(background_, local_rect_, 8.0f, fill, border);
    background_->drawSegment(Vec2(local_rect_.origin.x + 12.0f, local_rect_.getMaxY() - 2.0f),
                             Vec2(local_rect_.getMaxX() - 12.0f, local_rect_.getMaxY() - 2.0f),
                             1.0f, theme::ToColor4F(Color3B(255, 255, 255), 0.12f));
    if (label_ != nullptr)
    {
        theme::SetLabelColor(label_, text_color);
        label_->setPosition(0, 0);
    }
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
