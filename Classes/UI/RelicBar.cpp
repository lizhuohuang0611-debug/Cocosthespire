#include "UI/RelicBar.h"

#include <algorithm>
#include <string>

#include "Common/Constants.h"
#include "Common/RelicInfo.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kBadgeSize = 34.0f;
constexpr float kBadgeGap = 40.0f;

void DrawRelicGlyph(DrawNode* badge, const std::string& name, const Color4F& color)
{
    if (name.find("血") != std::string::npos)
    {
        badge->drawSolidCircle(Vec2(-4, 2), 7.0f, 0, 18, color);
        badge->drawSolidCircle(Vec2(4, 2), 7.0f, 0, 18, color);
        Vec2 heart[3] = {Vec2(-10, 2), Vec2(10, 2), Vec2(0, -12)};
        badge->drawPolygon(heart, 3, color, 0.0f, color);
        return;
    }
    if (name.find("戒") != std::string::npos || name.find("环") != std::string::npos)
    {
        badge->drawCircle(Vec2::ZERO, 10.0f, 0, 24, false, color);
        badge->drawCircle(Vec2::ZERO, 5.0f, 0, 24, false,
                          theme::ToColor4F(Color3B(18, 22, 31), 0.9f));
        return;
    }
    if (name.find("书") != std::string::npos || name.find("典") != std::string::npos)
    {
        badge->drawSolidRect(Vec2(-9, -10), Vec2(0, 10), color);
        badge->drawSolidRect(Vec2(1, -10), Vec2(9, 10),
                             theme::ToColor4F(theme::LerpColor(Color3B(255, 255, 255),
                                                               Color3B(20, 24, 34), 0.25f)));
        badge->drawSegment(Vec2(0, -10), Vec2(0, 10), 1.0f,
                           theme::ToColor4F(Color3B(20, 24, 34), 0.8f));
        return;
    }
    if (name.find("眼") != std::string::npos || name.find("瞳") != std::string::npos)
    {
        badge->drawCircle(Vec2::ZERO, 10.0f, 0, 24, false, color);
        badge->drawSolidCircle(Vec2::ZERO, 4.0f, 0, 16, color);
        return;
    }
    Vec2 diamond[4] = {Vec2(0, 12), Vec2(10, 0), Vec2(0, -12), Vec2(-10, 0)};
    badge->drawPolygon(diamond, 4, Color4F(color.r, color.g, color.b, 0.32f), 1.5f, color);
    badge->drawSolidCircle(Vec2::ZERO, 3.0f, 0, 14, color);
}

} // namespace

RelicBar* RelicBar::Create()
{
    auto* bar = new (std::nothrow) RelicBar();
    if (bar != nullptr && bar->Init())
    {
        bar->autorelease();
        return bar;
    }
    CC_SAFE_DELETE(bar);
    return nullptr;
}

bool RelicBar::Init()
{
    if (!Node::init())
    {
        return false;
    }
    setAnchorPoint(Vec2(0, 0.5f));
    return true;
}

void RelicBar::SetRelics(const std::vector<std::string>& names)
{
    if (relics_ == names)
    {
        return;
    }
    relics_ = names;
    Rebuild();
}

void RelicBar::Rebuild()
{
    removeAllChildren();
    centers_.clear();
    tooltip_ = nullptr;
    hovered_ = -1;

    for (std::size_t i = 0; i < relics_.size(); ++i)
    {
        const float x = kBadgeSize * 0.5f + static_cast<float>(i) * kBadgeGap;
        centers_.emplace_back(x, 0.0f);

        auto* badge = DrawNode::create();
        badge->setPosition(x, 0);
        const Rect rect(-kBadgeSize * 0.5f, -kBadgeSize * 0.5f, kBadgeSize, kBadgeSize);
        theme::FillRoundRect(badge, Rect(rect.origin.x + 1.0f, rect.origin.y - 2.0f,
                                        rect.size.width, rect.size.height), 7.0f,
                             Color4F(0, 0, 0, 0.26f));
        theme::FillRoundRect(badge, rect, 7.0f, theme::ToColor4F(Color3B(36, 43, 61)));
        theme::StrokeRoundRect(badge, rect, 7.0f, theme::ToColor4F(theme::kGold, 0.8f), 1.5f);
        DrawRelicGlyph(badge, relics_[i], theme::ToColor4F(theme::kGold, 0.95f));
        addChild(badge);
    }
}

void RelicBar::UpdateHover(const Vec2& world_point)
{
    const Vec2 local = convertToNodeSpace(world_point);
    int hit = -1;
    for (std::size_t i = 0; i < centers_.size(); ++i)
    {
        if (std::abs(local.x - centers_[i].x) <= kBadgeSize * 0.5f &&
            std::abs(local.y - centers_[i].y) <= kBadgeSize * 0.5f)
        {
            hit = static_cast<int>(i);
            break;
        }
    }
    if (hit == hovered_)
    {
        return;
    }
    hovered_ = hit;
    if (hovered_ >= 0)
    {
        ShowTooltip(hovered_);
    }
    else
    {
        HideTooltip();
    }
}

void RelicBar::ShowTooltip(int index)
{
    HideTooltip();
    if (index < 0 || index >= static_cast<int>(relics_.size()))
    {
        return;
    }
    const std::string& name = relics_[static_cast<std::size_t>(index)];
    const std::string& description = RelicDescription(name);
    const std::string text = name + "\n" + (description.empty() ? "（暂无说明）" : description);

    tooltip_ = Node::create();
    tooltip_->setLocalZOrder(5000);
    auto* label = theme::MakeWrappedLabel(text, 14.0f, 260.0f, theme::kText);
    label->setAnchorPoint(Vec2(0, 1));
    const float width = std::max(200.0f, label->getContentSize().width + 24.0f);
    const float height = label->getContentSize().height + 20.0f;
    auto* panel = DrawNode::create();
    Rect rect(0, -height, width, height);
    theme::DrawPanel(panel, rect, 8.0f, theme::ToColor4F(Color3B(20, 22, 30), 0.97f),
                     theme::ToColor4F(theme::kGold, 0.7f));
    tooltip_->addChild(panel);
    label->setPosition(12.0f, -10.0f);
    tooltip_->addChild(label);

    // 放在徽章下方，避免超出屏幕右侧。
    float x = centers_[static_cast<std::size_t>(index)].x - 12.0f;
    const float max_x = kDesignWidth - width - 10.0f;
    x = std::min(x, max_x);
    tooltip_->setPosition(x, -kBadgeSize * 0.5f - 4.0f);
    addChild(tooltip_, 5000);
}

void RelicBar::HideTooltip()
{
    if (tooltip_ != nullptr)
    {
        tooltip_->removeFromParent();
        tooltip_ = nullptr;
    }
}

void RelicBar::onEnter()
{
    Node::onEnter();
    mouse_listener_ = EventListenerMouse::create();
    mouse_listener_->onMouseMove = [this](Event* event) {
        auto* mouse = dynamic_cast<EventMouse*>(event);
        if (mouse != nullptr)
        {
            UpdateHover(mouse->getLocationInView());
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse_listener_, this);
}

void RelicBar::onExit()
{
    if (mouse_listener_ != nullptr)
    {
        getEventDispatcher()->removeEventListener(mouse_listener_);
        mouse_listener_ = nullptr;
    }
    Node::onExit();
}

} // namespace cocosthespire
