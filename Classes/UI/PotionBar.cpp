#include "UI/ArtCatalog.h"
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
    if (!centers_.empty() && potions_ == potions && capacity_ == next_capacity && in_battle_ == in_battle)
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
    pressed_ = -1;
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
        addChild(slot);
        if (info)
        {
            if (auto* bottle = art::Flask(slot, info->name, 39))
                bottle->runAction(RepeatForever::create(Sequence::create(
                    MoveBy::create(1.2f, Vec2(0, 1.5f)), MoveBy::create(1.2f, Vec2(0, -1.5f)), nullptr)));
        }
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
    const std::string text = std::string(info->name) + "\n" + std::string(info->effect);
    auto* label = theme::MakeWrappedLabel(text, 16.0f, 248.0f, theme::kText);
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
    const float origin = convertToWorldSpace(Vec2::ZERO).x;
    x = std::clamp(x, 12.0f - origin, kDesignWidth - width - 12.0f - origin);
    tooltip_->setPosition(x, in_battle_ ? height + 32 : -28);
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
    touch_listener_->setSwallowTouches(true);
    touch_listener_->onTouchBegan = [this](Touch* touch, Event*) {
        int index = -1;
        for (auto* node = static_cast<Node*>(this); node; node = node->getParent())
            if (!node->isVisible()) return false;
        pressed_ = -1;
        if (!HitTest(convertToNodeSpace(touch->getLocation()), &index) || index < 0 || index >= static_cast<int>(potions_.size())) return false;
        pressed_ = index;
        return true;
    };
    touch_listener_->onTouchEnded = [this](Touch* touch, Event*) {
        int index = -1;
        if (HitTest(convertToNodeSpace(touch->getLocation()), &index) &&
            index == pressed_ && index >= 0 && use_handler_)
        {
            HideTooltip();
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
