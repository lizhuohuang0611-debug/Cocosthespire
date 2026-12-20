#include "UI/RelicBar.h"

#include <algorithm>

#include "Common/Constants.h"
#include "Common/RelicInfo.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kBadgeSize = 34.0f;
constexpr float kBadgeGap = 40.0f;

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
        theme::FillRoundRect(badge, rect, 7.0f, theme::ToColor4F(Color3B(46, 52, 70)));
        theme::StrokeRoundRect(badge, rect, 7.0f, theme::ToColor4F(theme::kGold, 0.8f), 1.5f);
        addChild(badge);

        // 取名字的第一个 UTF-8 字符作为图标。
        std::string glyph = relics_[i].substr(0, 3);
        auto* label = theme::MakeLabel(glyph, 16.0f, theme::kGold);
        label->setPosition(x, 0);
        addChild(label, 2);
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
