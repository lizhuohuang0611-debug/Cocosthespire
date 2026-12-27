#include "UI/ArtCatalog.h"
#include "UI/HealthBar.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {
constexpr float kBarHeight = 18.0f;
const Color3B kPoisonPreview(108, 154, 106);

struct FillShape
{
    // Four arcs with seven points each, plus room for up to four straight cuts.
    std::array<Vec2, 36> points;
    unsigned count = 0;
};

FillShape RoundedFill(const Rect& fill)
{
    const float radius = std::min(4.5f, std::min(fill.size.width, fill.size.height) * 0.5f);
    const std::array<Vec2, 4> corners{{
        {fill.getMaxX() - radius, fill.getMinY() + radius},
        {fill.getMaxX() - radius, fill.getMaxY() - radius},
        {fill.getMinX() + radius, fill.getMaxY() - radius},
        {fill.getMinX() + radius, fill.getMinY() + radius}
    }};
    FillShape shape;
    for (std::size_t corner = 0; corner < corners.size(); ++corner)
    {
        for (int sample = 0; sample <= 6; ++sample)
        {
            const float angle = (static_cast<float>(corner) - 1.0f + sample / 6.0f) * 1.57079633f;
            shape.points[shape.count++] = corners[corner] + Vec2(std::cos(angle), std::sin(angle)) * radius;
        }
    }
    return shape;
}

FillShape CutFill(const FillShape& shape, float limit, bool vertical, bool keep_greater)
{
    FillShape clipped;
    if (!shape.count) return clipped;
    const auto coord = [vertical](const Vec2& p) { return vertical ? p.x : p.y; };
    const auto inside = [=](const Vec2& p) { return keep_greater ? coord(p) >= limit : coord(p) <= limit; };
    Vec2 last = shape.points[shape.count - 1];
    for (unsigned i = 0; i < shape.count; ++i)
    {
        const Vec2 next = shape.points[i];
        if (inside(next) != inside(last))
        {
            const float fraction = (limit - coord(last)) / (coord(next) - coord(last));
            clipped.points[clipped.count++] = last + (next - last) * fraction;
        }
        if (inside(next)) clipped.points[clipped.count++] = next;
        last = next;
    }
    return clipped;
}

void DrawFill(DrawNode* node, const FillShape& shape, const Color3B& color, float gloss_alpha)
{
    if (shape.count < 3) return;
    node->drawSolidPoly(shape.points.data(), shape.count, theme::ToColor4F(color));
    const auto gloss = CutFill(CutFill(shape, kBarHeight * 0.55f, false, true),
                               kBarHeight * 0.85f, false, false);
    if (gloss.count >= 3)
        node->drawSolidPoly(gloss.points.data(), gloss.count, Color4F(1, 1, 1, gloss_alpha));
}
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

    text_ = theme::MakeLabel("", 14.0f, Color3B(255, 247, 232));
    text_->enableOutline(Color4B(16, 10, 9, 240), 1);
    text_->setPosition(width * 0.5f, kBarHeight * 0.5f);
    addChild(text_, 2);

    block_badge_ = DrawNode::create();
    art::Icon(block_badge_, 14, 31);
    block_badge_->setPosition(-16.0f, kBarHeight * 0.5f);
    addChild(block_badge_, 1);

    block_text_ = theme::MakeLabel("", 13.0f, Color3B(240, 246, 255));
    block_text_->enableOutline(Color4B::BLACK, 2);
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

void HealthBar::SetPoisonPreview(int damage)
{
    damage = std::max(0, damage);
    if (poison_preview_ != damage)
    {
        poison_preview_ = damage;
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
    theme::FillRoundRect(bar_, outer, 6.0f, theme::ToColor4F(Color3B(31, 23, 23)));
    theme::StrokeRoundRect(bar_, outer, 6.0f, theme::ToColor4F(Color3B(122, 99, 74)), 1.0f);

    constexpr float inset = 1.5f;
    const float inner_width = width_ - 2.0f * inset;
    const float ratio = std::clamp(displayed_hp_ / max_hp_, 0.0f, 1.0f);
    if (inner_width > 0.0f && ratio > 0.0f)
    {
        const auto shape_at = [&](float fill_ratio) {
            return RoundedFill(Rect(inset, inset, inner_width * fill_ratio, kBarHeight - 2.0f * inset));
        };
        const float live = std::min(ratio, static_cast<float>(hp_) / max_hp_);
        const float safe = std::clamp(static_cast<float>(hp_ - poison_preview_) / max_hp_, 0.0f, live);
        if (poison_preview_ > 0 && live > safe)
        {
            // The easing tail is not part of the current HP or its forecast.
            if (ratio > live)
                DrawFill(bar_, shape_at(ratio), theme::LerpColor(theme::kHp, Color3B(31, 23, 23), 0.55f), 0.0f);
            const auto outline = shape_at(live);
            const float split = inset + inner_width * safe;
            // Both segments share the same rounded silhouette. Only the color changes at the split.
            DrawFill(bar_, CutFill(outline, split, true, true), kPoisonPreview, 0.05f);
            if (safe > 0.0f)
                DrawFill(bar_, CutFill(outline, split, true, false), theme::kHp, 0.10f);
        }
        else
        {
            DrawFill(bar_, shape_at(ratio), theme::kHp, 0.10f);
        }
    }

    if (show_text_)
    {
        text_->setString(std::to_string(hp_) + "/" + std::to_string(max_hp_));
        theme::FitLabelToBox(text_, width_ - 8, kBarHeight + 1);
    }

    block_badge_->clear();
    block_badge_->setVisible(block_ > 0);
    block_text_->setVisible(block_ > 0);
    if (block_ > 0)
    {
        block_text_->setString(std::to_string(block_));
        theme::FitLabelToBox(block_text_, 28, 20);
    }
}

}  // namespace cocosthespire
