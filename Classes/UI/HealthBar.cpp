#include "UI/HealthBar.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {
constexpr float kBarHeight = 18.0f;
}

HealthBar* HealthBar::Create(float width, bool show_text)
{
    auto* bar = new (std::nothrow) HealthBar();
    if (bar != nullptr && bar->Init(width, show_text))
    {
        bar->autorelease();
        return bar;
    }
    CC_SAFE_DELETE(bar);
    return nullptr;
}

bool HealthBar::Init(float width, bool show_text)
{
    if (!Node::init())
    {
        return false;
    }
    width_ = width;
    show_text_ = show_text;
    setContentSize(Size(width, kBarHeight));

    bar_ = DrawNode::create();
    addChild(bar_);

    text_ = theme::MakeLabel("", 13.0f);
    text_->setPosition(width * 0.5f, kBarHeight * 0.5f);
    addChild(text_, 2);

    block_badge_ = DrawNode::create();
    block_badge_->setPosition(-16.0f, kBarHeight * 0.5f);
    addChild(block_badge_, 1);

    block_text_ = theme::MakeLabel("", 13.0f, Color3B(240, 246, 255));
    block_text_->setPosition(-16.0f, kBarHeight * 0.5f);
    addChild(block_text_, 3);

    Redraw();
    scheduleUpdate();
    return true;
}

void HealthBar::SetValue(int hp, int max_hp, bool animate)
{
    hp_ = std::max(0, hp);
    max_hp_ = std::max(1, max_hp);
    if (!animate)
    {
        displayed_hp_ = static_cast<float>(hp_);
    }
    Redraw();
}

void HealthBar::SetBlock(int block)
{
    if (block_ != block)
    {
        block_ = block;
        Redraw();
    }
}

void HealthBar::update(float delta)
{
    const float target = static_cast<float>(hp_);
    if (std::abs(displayed_hp_ - target) < 0.5f)
    {
        if (displayed_hp_ != target)
        {
            displayed_hp_ = target;
            Redraw();
        }
        return;
    }
    const float speed = std::max(20.0f, std::abs(displayed_hp_ - target) * 6.0f);
    if (displayed_hp_ < target)
    {
        displayed_hp_ = std::min(target, displayed_hp_ + speed * delta);
    }
    else
    {
        displayed_hp_ = std::max(target, displayed_hp_ - speed * delta);
    }
    Redraw();
}

void HealthBar::Redraw()
{
    bar_->clear();

    const Rect outer(0, 0, width_, kBarHeight);
    theme::FillRoundRect(bar_, outer, 6.0f, theme::ToColor4F(Color3B(22, 25, 35)));
    theme::StrokeRoundRect(bar_, outer, 6.0f, theme::ToColor4F(theme::kOutline), 1.0f);
    for (int i = 1; i < 4; ++i)
    {
        const float x = width_ * static_cast<float>(i) / 4.0f;
        bar_->drawSegment(Vec2(x, 3.0f), Vec2(x, kBarHeight - 3.0f), 1.0f,
                          theme::ToColor4F(Color3B(255, 255, 255), 0.08f));
    }

    const float ratio = std::max(0.0f, std::min(1.0f, displayed_hp_ / max_hp_));
    if (ratio > 0.0f)
    {
        Rect fill(1.5f, 1.5f, (width_ - 3.0f) * ratio, kBarHeight - 3.0f);
        theme::FillRoundRect(bar_, fill, 4.5f, theme::ToColor4F(theme::kHp));
        Rect gloss(1.5f, kBarHeight * 0.58f, (width_ - 3.0f) * ratio, kBarHeight * 0.24f);
        theme::FillRoundRect(bar_, gloss, 3.0f, Color4F(1.0f, 1.0f, 1.0f, 0.10f));
        bar_->drawSegment(Vec2(2.0f, 2.0f), Vec2((width_ - 3.0f) * ratio, 2.0f), 1.0f,
                          theme::ToColor4F(Color3B(255, 245, 230), 0.24f));
    }

    if (show_text_)
    {
        text_->setString(std::to_string(hp_) + "/" + std::to_string(max_hp_));
    }

    block_badge_->clear();
    block_badge_->setVisible(block_ > 0);
    block_text_->setVisible(block_ > 0);
    if (block_ > 0)
    {
        Vec2 shield[6] = {Vec2(0, 14), Vec2(11, 7), Vec2(9, -7), Vec2(0, -14),
                          Vec2(-9, -7), Vec2(-11, 7)};
        block_badge_->drawPolygon(shield, 6, theme::ToColor4F(theme::kBlock), 1.0f,
                                  theme::ToColor4F(Color3B(220, 236, 255), 0.7f));
        block_text_->setString(std::to_string(block_));
    }
}

}  // namespace cocosthespire
