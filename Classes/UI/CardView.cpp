#include "UI/CardView.h"

#include <cmath>
#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {

CardView* CardView::Create(const CardViewData& data)
{
    auto* view = new (std::nothrow) CardView();
    if (view != nullptr && view->Init(data))
    {
        view->autorelease();
        return view;
    }
    CC_SAFE_DELETE(view);
    return nullptr;
}

bool CardView::Init(const CardViewData& data)
{
    if (!Node::init())
    {
        return false;
    }
    data_ = data;
    setContentSize(Size(kCardWidth, kCardHeight));
    // 卡面以本地原点为中心绘制，锚点用 (0,0) 才能让 setPosition 落在卡牌中心，
    // 与 HandLayout 以 position 为中心的命中检测保持一致。
    setAnchorPoint(Vec2::ZERO);
    setCascadeOpacityEnabled(true);

    body_ = DrawNode::create();
    addChild(body_, 0);
    cost_badge_ = DrawNode::create();
    addChild(cost_badge_, 3);

    name_label_ = theme::MakeLabel(data.name, 16.0f);
    name_label_->setPosition(0, 72);
    addChild(name_label_, 2);

    cost_label_ = theme::MakeLabel(std::to_string(data.cost), 18.0f, Color3B(24, 26, 34));
    cost_label_->setPosition(-58, 78);
    addChild(cost_label_, 4);

    type_label_ = theme::MakeLabel(ToDisplayName(data.type), 12.0f, theme::kTextDim);
    type_label_->setPosition(0, -90);
    addChild(type_label_, 2);

    description_label_ = theme::MakeWrappedLabel(data.description, 13.0f, 122.0f);
    description_label_->setPosition(0, 31);
    addChild(description_label_, 2);

    // 力量加成后的伤害（绿字），仅在受影响时显示。
    damage_label_ = theme::MakeLabel("", 14.0f, theme::kPoison);
    damage_label_->setPosition(0, -72);
    damage_label_->setVisible(false);
    addChild(damage_label_, 3);

    Redraw();
    return true;
}

void CardView::SetData(const CardViewData& data)
{
    data_ = data;
    name_label_->setString(data.name);
    cost_label_->setString(std::to_string(data.cost));
    type_label_->setString(ToDisplayName(data.type));
    description_label_->setString(data.description);
    Redraw();
}

void CardView::Redraw()
{
    body_->clear();
    cost_badge_->clear();

    const Color3B base = theme::CardColor(data_.type);
    const Color3B dark = theme::LerpColor(base, Color3B(12, 14, 20), 0.35f);
    const Color3B light = theme::LerpColor(base, Color3B(255, 255, 255), 0.08f);
    const Rect rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight);

    const Color3B rarity_color = theme::CardRarityColor(data_.rarity);
    Color4F border = theme::ToColor4F(
        theme::LerpColor(rarity_color, Color3B(74, 82, 104), 0.42f));
    if (data_.upgraded)
    {
        border = theme::ToColor4F(theme::kGold);
    }
    if (dimmed_ || !data_.playable)
    {
        border = theme::ToColor4F(Color3B(60, 64, 76), 0.9f);
    }

    theme::FillRoundRect(body_, rect, 10.0f, border);
    Rect inner(rect.origin.x + 2, rect.origin.y + 2, rect.size.width - 4, rect.size.height - 4);
    theme::FillRoundRect(body_, inner, 8.0f, theme::ToColor4F(dark));

    const Rect art(-56.0f, -40.0f, 112.0f, 62.0f);
    theme::FillRoundRect(body_, art, 7.0f,
                         theme::ToColor4F(theme::LerpColor(base, Color3B(15, 18, 27), 0.55f),
                                          0.95f));
    theme::StrokeRoundRect(body_, art, 7.0f, theme::ToColor4F(rarity_color, 0.45f), 1.0f);
    const Color4F icon_color = theme::ToColor4F(
        theme::LerpColor(rarity_color, Color3B(255, 255, 255), 0.22f), 0.78f);
    if (data_.type == CardType::kAttack)
    {
        body_->drawSolidCircle(Vec2(0, -9), 18.0f, 0, 24, icon_color);
        body_->drawSegment(Vec2(-25, -28), Vec2(25, 10), 3.0f, icon_color);
        body_->drawSegment(Vec2(-25, 10), Vec2(25, -28), 1.5f,
                           theme::ToColor4F(theme::kGold, 0.7f));
    }
    else if (data_.type == CardType::kSkill)
    {
        body_->drawCircle(Vec2(0, -9), 19.0f, 0, 6, false, icon_color);
        body_->drawCircle(Vec2(0, -9), 9.0f, 0, 6, false, icon_color);
        for (int i = 0; i < 6; ++i)
        {
            const float angle = static_cast<float>(i) * 3.1415926f / 3.0f;
            body_->drawSegment(Vec2(std::cos(angle) * 8.0f, -9.0f + std::sin(angle) * 8.0f),
                               Vec2(std::cos(angle) * 20.0f, -9.0f + std::sin(angle) * 20.0f),
                               1.5f, icon_color);
        }
    }
    else if (data_.type == CardType::kPower)
    {
        Vec2 diamond[4] = {Vec2(0, 14), Vec2(18, -9), Vec2(0, -32), Vec2(-18, -9)};
        body_->drawPolygon(diamond, 4, Color4F(icon_color.r, icon_color.g, icon_color.b, 0.22f),
                           2.0f, icon_color);
        body_->drawSolidCircle(Vec2(0, -9), 5.0f, 0, 18,
                               theme::ToColor4F(theme::kGold, 0.8f));
    }
    else
    {
        body_->drawSolidCircle(Vec2(0, -9), 17.0f, 0, 6,
                               theme::ToColor4F(Color3B(190, 195, 210), 0.22f));
        body_->drawCircle(Vec2(0, -9), 17.0f, 0, 6, false, icon_color);
        body_->drawSegment(Vec2(-10, -9), Vec2(10, -9), 2.0f, icon_color);
    }

    Rect header(rect.origin.x + 2, 44.0f, rect.size.width - 4, 58.0f);
    theme::FillRoundRect(body_, header, 8.0f, theme::ToColor4F(light, 0.85f));
    body_->drawSolidRect(Vec2(rect.origin.x + 2, 46.0f), Vec2(rect.getMaxX() - 2, 48.0f),
                         theme::ToColor4F(base, 0.9f));

    const Color3B cost_color = data_.playable ? theme::kGold : Color3B(190, 96, 90);
    cost_badge_->drawSolidCircle(Vec2(-58, 78), 18.0f, 0, 24,
                                 theme::ToColor4F(Color3B(12, 14, 20), 0.82f));
    cost_badge_->drawSolidCircle(Vec2(-58, 78), 16.0f, 0, 24, theme::ToColor4F(cost_color));
    cost_badge_->drawCircle(Vec2(-58, 78), 16.0f, 0, 24, false,
                            theme::ToColor4F(Color3B(255, 255, 255), 0.5f));

    for (int i = 0; i < 3; ++i)
    {
        const float x = -20.0f + static_cast<float>(i) * 20.0f;
        const bool active = i <= static_cast<int>(data_.rarity) - 1;
        body_->drawSolidCircle(Vec2(x, -91.0f), 2.4f, 0, 10,
                               theme::ToColor4F(active ? rarity_color : Color3B(70, 76, 92),
                                                active ? 0.95f : 0.65f));
    }
    if (data_.upgraded)
    {
        Vec2 upgrade_mark[4] = {Vec2(50, 90), Vec2(56, 84), Vec2(50, 78), Vec2(44, 84)};
        body_->drawPolygon(upgrade_mark, 4, theme::ToColor4F(theme::kGold, 0.95f), 1.0f,
                           theme::ToColor4F(Color3B(255, 235, 150)));
    }

    if (!data_.playable)
    {
        theme::SetLabelColor(cost_label_, Color3B(250, 235, 235));
        theme::SetLabelColor(name_label_, theme::kTextDim);
        theme::SetLabelColor(description_label_, Color3B(160, 164, 178));
    }
    else
    {
        theme::SetLabelColor(cost_label_, Color3B(24, 26, 34));
        theme::SetLabelColor(name_label_, theme::kText);
        theme::SetLabelColor(description_label_, Color3B(222, 226, 238));
    }
    theme::SetLabelColor(type_label_, dimmed_ ? theme::kTextDim : rarity_color);
    name_label_->setString(data_.upgraded ? data_.name + "+" : data_.name);

    if (damage_label_ != nullptr)
    {
        if (data_.damage_modified && data_.damage > 0)
        {
            damage_label_->setString("伤害 " + std::to_string(data_.damage));
            damage_label_->setVisible(true);
        }
        else
        {
            damage_label_->setVisible(false);
        }
    }
}

void CardView::SetBasePosition(const Vec2& position, float rotation, bool animated)
{
    base_position_ = position;
    base_rotation_ = rotation;
    if (!dragging_)
    {
        ApplyTransform(animated);
    }
}

void CardView::SetHovered(bool hovered)
{
    if (hovered_ == hovered)
    {
        return;
    }
    hovered_ = hovered;
    if (!dragging_)
    {
        ApplyTransform(true);
    }
    if (hovered)
    {
        setLocalZOrder(500);
    }
}

void CardView::SetDragging(bool dragging)
{
    dragging_ = dragging;
    if (dragging)
    {
        stopAllActions();
        setScale(1.0f);
        setRotation(0);
        setLocalZOrder(900);
    }
    else
    {
        setLocalZOrder(0);
        ApplyTransform(true);
    }
}

void CardView::SetDimmed(bool dimmed)
{
    if (dimmed_ == dimmed)
    {
        return;
    }
    dimmed_ = dimmed;
    setOpacity(dimmed ? 150 : 255);
    Redraw();
}

void CardView::ApplyTransform(bool animated)
{
    Vec2 target = base_position_;
    float target_scale = 1.0f;
    float target_rotation = base_rotation_;
    if (hovered_)
    {
        target.y += 30.0f;
        target_scale = 1.08f;
        target_rotation = 0.0f;
    }

    stopAllActions();
    if (animated)
    {
        runAction(Spawn::create(EaseBackOut::create(MoveTo::create(0.12f, target)),
                                EaseBackOut::create(ScaleTo::create(0.12f, target_scale)),
                                RotateTo::create(0.12f, target_rotation), nullptr));
    }
    else
    {
        setPosition(target);
        setScale(target_scale);
        setRotation(target_rotation);
    }
}

void CardView::ShakeReject()
{
    stopAllActions();
    const Vec2 origin = getPosition();
    runAction(Sequence::create(
        MoveTo::create(0.04f, origin + Vec2(-7, 0)), MoveTo::create(0.04f, origin + Vec2(7, 0)),
        MoveTo::create(0.04f, origin + Vec2(-5, 0)), MoveTo::create(0.04f, origin + Vec2(5, 0)),
        MoveTo::create(0.06f, origin), nullptr));
}

void CardView::PlayToDiscard(const Vec2& target, const std::function<void()>& done)
{
    stopAllActions();
    setLocalZOrder(1000);
    runAction(
        Sequence::create(Spawn::create(MoveTo::create(0.22f, target), ScaleTo::create(0.22f, 0.45f),
                                       FadeOut::create(0.22f), nullptr),
                         CallFunc::create([this, done]() {
                             if (done)
                             {
                                 done();
                             }
                         }),
                         RemoveSelf::create(), nullptr));
}

}  // namespace cocosthespire
