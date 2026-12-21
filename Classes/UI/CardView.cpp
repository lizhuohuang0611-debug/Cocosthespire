#include "UI/CardView.h"

#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

Color3B FactionColor(CardFaction faction)
{
    switch (faction)
    {
        case CardFaction::kIronclad:
            return Color3B(130, 54, 54);
        case CardFaction::kSilent:
            return Color3B(44, 108, 78);
        case CardFaction::kRonin:
            return Color3B(40, 108, 126);
        case CardFaction::kColorless:
            return Color3B(98, 104, 118);
    }
    return Color3B(98, 104, 118);
}

Color3B CardBaseColor(const CardViewData& data)
{
    // 状态与诅咒保留自身颜色；其余卡牌按角色/无色区分主色。
    if (data.type == CardType::kStatus || data.type == CardType::kCurse)
    {
        return theme::CardColor(data.type);
    }
    return FactionColor(data.faction);
}

Color3B RarityColor(CardRarity rarity)
{
    switch (rarity)
    {
        case CardRarity::kBasic:
            return Color3B(170, 176, 190);
        case CardRarity::kCommon:
            return Color3B(235, 238, 245);
        case CardRarity::kUncommon:
            return Color3B(86, 160, 242);
        case CardRarity::kRare:
            return Color3B(242, 193, 78);
    }
    return Color3B(170, 176, 190);
}

const char* RarityName(CardRarity rarity)
{
    switch (rarity)
    {
        case CardRarity::kBasic:
            return "基础";
        case CardRarity::kCommon:
            return "普通";
        case CardRarity::kUncommon:
            return "罕见";
        case CardRarity::kRare:
            return "稀有";
    }
    return "普通";
}

std::string TypeAndRarity(const CardViewData& data)
{
    return std::string(ToDisplayName(data.type)) + " · " + RarityName(data.rarity);
}

void FitLabel(Label* label, float width, float height)
{
    const auto size = label->getContentSize();
    float scale = 1.0f;
    if (size.width > width) scale = width / size.width;
    if (size.height * scale > height) scale = height / size.height;
    label->setScale(scale);
}

} // namespace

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
    name_label_->setPosition(10, 72);
    addChild(name_label_, 2);

    cost_label_ = theme::MakeLabel(data.CostLabel(), 18.0f, Color3B(24, 26, 34));
    cost_label_->setPosition(-58, 78);
    addChild(cost_label_, 4);

    type_label_ = theme::MakeLabel(TypeAndRarity(data), 12.0f, theme::kTextDim);
    type_label_->setPosition(0, -90);
    addChild(type_label_, 2);

    description_label_ = theme::MakeWrappedLabel(data.description, 13.0f, 122.0f);
    description_label_->setPosition(0, 40);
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
    cost_label_->setString(data.CostLabel());
    type_label_->setString(TypeAndRarity(data));
    description_label_->setString(data.description);
    Redraw();
}

void CardView::Redraw()
{
    body_->clear();
    cost_badge_->clear();

    const Color3B base = CardBaseColor(data_);
    const Color3B dark = theme::LerpColor(base, Color3B(12, 14, 20), 0.35f);
    const Color3B light = theme::LerpColor(base, Color3B(255, 255, 255), 0.08f);
    const Rect rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight);

    Color4F border = theme::ToColor4F(RarityColor(data_.rarity));
    if (data_.upgraded)
    {
        border = theme::ToColor4F(
            theme::LerpColor(RarityColor(data_.rarity), theme::kGold, 0.45f));
    }
    if (dimmed_ || !data_.playable)
    {
        border = theme::ToColor4F(Color3B(60, 64, 76), 0.9f);
    }

    theme::FillRoundRect(body_, rect, 10.0f, border);
    Rect inner(rect.origin.x + 2, rect.origin.y + 2, rect.size.width - 4, rect.size.height - 4);
    theme::FillRoundRect(body_, inner, 8.0f, theme::ToColor4F(dark));
    if (data_.upgraded && !dimmed_ && data_.playable)
    {
        Rect upgraded(rect.origin.x + 5, rect.origin.y + 5, rect.size.width - 10,
                      rect.size.height - 10);
        theme::StrokeRoundRect(body_, upgraded, 7.0f, theme::ToColor4F(theme::kGold, 0.85f),
                               1.5f);
    }

    Rect header(rect.origin.x + 2, 44.0f, rect.size.width - 4, 58.0f);
    theme::FillRoundRect(body_, header, 8.0f, theme::ToColor4F(light, 0.85f));
    body_->drawSolidRect(Vec2(rect.origin.x + 2, 46.0f), Vec2(rect.getMaxX() - 2, 48.0f),
                         theme::ToColor4F(base, 0.9f));

    const Color3B cost_color = data_.playable ? theme::kGold : Color3B(190, 96, 90);
    cost_badge_->drawSolidCircle(Vec2(-58, 78), 16.0f, 0, 24, theme::ToColor4F(cost_color));
    cost_badge_->drawCircle(Vec2(-58, 78), 16.0f, 0, 24, false,
                            theme::ToColor4F(Color3B(255, 255, 255), 0.5f));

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
    name_label_->setString(data_.upgraded ? data_.name + "+" : data_.name);

    FitLabel(name_label_, 98.0f, 30.0f);
    FitLabel(cost_label_, 26.0f, 22.0f);

    const bool show_reason = !data_.blocked_reason.empty() && !data_.unplayable;
    const bool show_damage = data_.damage_modified && data_.damage > 0;
    damage_label_->setVisible(show_reason || show_damage);
    if (show_reason || show_damage)
    {
        theme::SetLabelColor(damage_label_, show_reason ? Color3B(255, 160, 140) : theme::kPoison);
        damage_label_->setString(show_reason ? data_.blocked_reason : "伤害 " + std::to_string(data_.damage));
        FitLabel(damage_label_, 122.0f, 16.0f);
    }
    // 长说明不遮住条件提示或类型栏；换回短说明时恢复原比例。
    FitLabel(description_label_, 122.0f, damage_label_->isVisible() ? 100.0f : 118.0f);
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
