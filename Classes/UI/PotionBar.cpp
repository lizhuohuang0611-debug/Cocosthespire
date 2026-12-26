#include "UI/PotionBar.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "Common/Constants.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kSlotSize = 42.0f;
constexpr float kSlotGap = 50.0f;

Color3B PotionColor(const cts::content::PotionInfo* info)
{
    if (info == nullptr)
    {
        return Color3B(100, 108, 126);
    }
    switch (info->rarity.value_or(cts::content::Rarity::Special))
    {
        case cts::content::Rarity::Common:
            return Color3B(156, 168, 190);
        case cts::content::Rarity::Uncommon:
            return Color3B(86, 166, 220);
        case cts::content::Rarity::Rare:
            return Color3B(226, 172, 72);
        default:
            return Color3B(178, 112, 210);
    }
}

std::string FirstGlyph(const std::string& text)
{
    if (text.empty())
    {
        return "?";
    }
    const unsigned char first = static_cast<unsigned char>(text[0]);
    const std::size_t size = first < 0x80 ? 1 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : 4;
    return text.substr(0, std::min(size, text.size()));
}

}  // namespace

PotionBar* PotionBar::Create()
{
    auto* bar = new (std::nothrow) PotionBar();
    if (bar != nullptr && bar->Init())
    {
        bar->autorelease();
        return bar;
    }
    CC_SAFE_DELETE(bar);
    return nullptr;
}

bool PotionBar::Init()
{
    if (!Node::init())
    {
        return false;
    }
    setAnchorPoint(Vec2(0.0f, 0.5f));
    setContentSize(Size(kSlotGap * capacity_, 56.0f));
    return true;
}

void PotionBar::SetPotions(const std::vector<cts::content::PotionId>& potions,
                           std::size_t capacity, bool in_battle)
{
    const std::size_t next_capacity = std::max<std::size_t>(1, capacity);
    if (potions_ == potions && capacity_ == next_capacity && in_battle_ == in_battle)
    {
        return;
    }
    potions_ = potions;
    capacity_ = next_capacity;
    in_battle_ = in_battle;
    Rebuild();
}

void PotionBar::Rebuild()
{
    removeAllChildren();
    centers_.clear();
    tooltip_ = nullptr;
    hovered_ = -1;
    setContentSize(Size(kSlotGap * static_cast<float>(capacity_), 56.0f));

    for (std::size_t i = 0; i < capacity_; ++i)
    {
        const float x = kSlotGap * 0.5f + static_cast<float>(i) * kSlotGap;
        centers_.emplace_back(x, 0.0f);

        auto* slot = DrawNode::create();
        slot->setPosition(x, 0.0f);
        const Rect rect(-kSlotSize * 0.5f, -kSlotSize * 0.5f, kSlotSize, kSlotSize);
        const bool filled = i < potions_.size();
        const auto* info = filled ? cts::content::FindPotionInfo(potions_[i]) : nullptr;
        const Color3B color = PotionColor(info);
        theme::FillRoundRect(slot, rect, 10.0f,
                             theme::ToColor4F(filled ? Color3B(25, 29, 41) : Color3B(17, 20, 29),
                                              0.96f));
        theme::StrokeRoundRect(slot, rect, 10.0f,
                               theme::ToColor4F(filled ? color : Color3B(70, 78, 98),
                                                filled ? 0.95f : 0.7f),
                               filled ? 2.0f : 1.0f);
        if (filled)
        {
            slot->drawSolidRect(Vec2(-4.0f, 9.0f), Vec2(4.0f, 16.0f),
                                theme::ToColor4F(color, 0.95f));
            slot->drawSolidCircle(Vec2(0.0f, 2.0f), 11.0f, 0.0f, 20,
                                  theme::ToColor4F(color, 0.76f));
            slot->drawSolidCircle(Vec2(-4.0f, 7.0f), 3.0f, 0.0f, 12,
                                  Color4F(1.0f, 1.0f, 1.0f, 0.34f));
        }
        else
        {
            slot->drawSegment(Vec2(-9.0f, 0.0f), Vec2(9.0f, 0.0f), 1.0f,
                              theme::ToColor4F(Color3B(90, 98, 118), 0.55f));
        }
        addChild(slot);

        auto* index_label = theme::MakeLabel(std::to_string(i + 1), 10.0f,
                                             filled ? theme::kTextDim : Color3B(90, 98, 118));
        index_label->setPosition(x + 13.0f, -13.0f);
        addChild(index_label, 2);

        if (filled)
        {
            auto* glyph = theme::MakeLabel(FirstGlyph(std::string(info->name)), 12.0f,
                                           Color3B(248, 244, 230));
            glyph->setPosition(x, 1.0f);
            addChild(glyph, 3);
        }
    }

    auto* title = theme::MakeLabel("药水", 12.0f, theme::kTextDim);
    title->setAnchorPoint(Vec2(0.0f, 0.5f));
    title->setPosition(0.0f, 30.0f);
    addChild(title, 3);

    if (in_battle_)
    {
        auto* tag = theme::MakeLabel("战斗中", 10.0f, Color3B(190, 154, 110));
        tag->setAnchorPoint(Vec2(1.0f, 0.5f));
        tag->setPosition(kSlotGap * static_cast<float>(capacity_), 30.0f);
        addChild(tag, 3);
    }
}

bool PotionBar::HitTest(const Vec2& local_point, int* index) const
{
    for (std::size_t i = 0; i < centers_.size(); ++i)
    {
        if (std::abs(local_point.x - centers_[i].x) <= kSlotSize * 0.5f &&
            std::abs(local_point.y - centers_[i].y) <= kSlotSize * 0.5f)
        {
            if (index != nullptr)
            {
                *index = static_cast<int>(i);
            }
            return true;
        }
    }
    return false;
}

void PotionBar::UpdateHover(const Vec2& world_point)
{
    int hit = -1;
    HitTest(convertToNodeSpace(world_point), &hit);
    if (hit == hovered_)
    {
        return;
    }
    hovered_ = hit;
    if (hovered_ >= 0 && hovered_ < static_cast<int>(potions_.size()))
    {
        ShowTooltip(hovered_);
    }
    else
    {
        HideTooltip();
    }
}

void PotionBar::ShowTooltip(int index)
{
    HideTooltip();
    if (index < 0 || index >= static_cast<int>(potions_.size()))
    {
        return;
    }
    const auto* info = cts::content::FindPotionInfo(potions_[static_cast<std::size_t>(index)]);
    if (info == nullptr)
    {
        return;
    }
    tooltip_ = Node::create();
    tooltip_->setLocalZOrder(5000);
    const std::string action = in_battle_ ? "战斗内使用接口尚未接入" : "点击药水瓶使用";
    const std::string text = std::string(info->name) + "\n" + std::string(info->effect) + "\n" + action;
    auto* label = theme::MakeWrappedLabel(text, 13.0f, 248.0f, theme::kText);
    label->setAnchorPoint(Vec2(0.0f, 1.0f));
    const float width = 272.0f;
    const float height = std::max(74.0f, label->getContentSize().height + 20.0f);
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, Rect(0.0f, -height, width, height), 8.0f,
                     theme::ToColor4F(Color3B(19, 22, 31), 0.98f),
                     theme::ToColor4F(PotionColor(info), 0.9f));
    tooltip_->addChild(panel);
    label->setPosition(12.0f, -10.0f);
    tooltip_->addChild(label);
    float x = centers_[static_cast<std::size_t>(index)].x - 12.0f;
    x = std::min(x, kDesignWidth - width - 12.0f);
    tooltip_->setPosition(x, 28.0f);
    addChild(tooltip_, 5000);
}

void PotionBar::HideTooltip()
{
    if (tooltip_ != nullptr)
    {
        tooltip_->removeFromParent();
        tooltip_ = nullptr;
    }
}

void PotionBar::onEnter()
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

    touch_listener_ = EventListenerTouchOneByOne::create();
    touch_listener_->setSwallowTouches(false);
    touch_listener_->onTouchBegan = [this](Touch* touch, Event*) {
        int index = -1;
        return !in_battle_ && HitTest(convertToNodeSpace(touch->getLocation()), &index) &&
               index >= 0 && index < static_cast<int>(potions_.size());
    };
    touch_listener_->onTouchEnded = [this](Touch* touch, Event*) {
        int index = -1;
        if (!in_battle_ && HitTest(convertToNodeSpace(touch->getLocation()), &index) &&
            index >= 0 && use_handler_)
        {
            use_handler_(static_cast<std::size_t>(index));
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(touch_listener_, this);
}

void PotionBar::onExit()
{
    if (mouse_listener_ != nullptr)
    {
        getEventDispatcher()->removeEventListener(mouse_listener_);
        mouse_listener_ = nullptr;
    }
    if (touch_listener_ != nullptr)
    {
        getEventDispatcher()->removeEventListener(touch_listener_);
        touch_listener_ = nullptr;
    }
    Node::onExit();
}

}  // namespace cocosthespire
