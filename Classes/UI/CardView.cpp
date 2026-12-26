#include "UI/CardView.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#include "UI/Theme.h"
#include "ui/UIRichText.h"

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
        case CardRarity::kAncient:
            return Color3B(235, 150, 70);
        case CardRarity::kSpecial:
            return Color3B(170, 120, 220);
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
        case CardRarity::kAncient:
            return "先古";
        case CardRarity::kSpecial:
            return "特殊";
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

struct NumberReplacement
{
    std::size_t start = 0;
    std::size_t length = 0;
    std::string text;
    Color3B color;
};

Color3B NumberColor(bool higher)
{
    return higher ? Color3B(118, 220, 140) : Color3B(240, 110, 110);
}

void CollectNumberReplacement(const std::string& description, int base, int current,
                              const char* suffix, std::vector<NumberReplacement>& out)
{
    if (base <= 0 || current == base)
    {
        return;
    }
    const std::string base_text = std::to_string(base);
    const std::string pattern = base_text + suffix;
    const Color3B color = NumberColor(current > base);
    std::size_t pos = 0;
    while ((pos = description.find(pattern, pos)) != std::string::npos)
    {
        const bool preceded_by_digit =
            pos > 0 && std::isdigit(static_cast<unsigned char>(description[pos - 1]));
        if (!preceded_by_digit)
        {
            out.push_back(NumberReplacement{pos, base_text.size(), std::to_string(current), color});
        }
        pos += pattern.size();
    }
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

    infection_badge_ = DrawNode::create();
    addChild(infection_badge_, 3);
    infection_label_ = theme::MakeLabel("", 10.0f, theme::kText);
    infection_label_->setPosition(-55, 54);
    addChild(infection_label_, 4);

    type_label_ = theme::MakeLabel(TypeAndRarity(data), 12.0f, theme::kTextDim);
    type_label_->setPosition(0, -90);
    addChild(type_label_, 2);

    instance_label_ = theme::MakeLabel("", 12.0f, Color3B(226, 255, 162));
    instance_label_->setPosition(0, 54);
    addChild(instance_label_, 3);
    instance_extra_label_ = theme::MakeLabel("", 12.0f, Color3B(226, 255, 162));
    instance_extra_label_->setPosition(0, 41);
    addChild(instance_extra_label_, 3);

    // 力量、虚弱、敏捷、脆弱等修正后的伤害/格挡数字显示在卡面说明中。
    damage_label_ = theme::MakeLabel("", 14.0f, theme::kPoison);
    damage_label_->setPosition(0, -72);
    damage_label_->setVisible(false);
    addChild(damage_label_, 3);

    BuildDescriptionText();
    Redraw();
    return true;
}

void CardView::SetData(const CardViewData& data)
{
    data_ = data;
    attack_preview_.reset();
    cost_label_->setString(data.CostLabel());
    type_label_->setString(TypeAndRarity(data));
    BuildDescriptionText();
    Redraw();
}

void CardView::SetAttackPreview(std::optional<int> damage)
{
    const int previous = attack_preview_.value_or(data_.damage);
    attack_preview_ = damage;
    if (previous != attack_preview_.value_or(data_.damage))
    {
        BuildDescriptionText();
    }
}

void CardView::BuildDescriptionText()
{
    if (description_text_ != nullptr)
    {
        description_text_->removeFromParent();
        description_text_ = nullptr;
    }

    const Color3B base_color = data_.playable ? Color3B(222, 226, 238)
                                               : Color3B(160, 164, 178);
    std::vector<NumberReplacement> replacements;
    CollectNumberReplacement(data_.description, data_.base_damage, attack_preview_.value_or(data_.damage), "点伤害",
                             replacements);
    CollectNumberReplacement(data_.description, data_.base_block, data_.block, "点格挡",
                             replacements);
    std::sort(replacements.begin(), replacements.end(),
              [](const NumberReplacement& a, const NumberReplacement& b) {
                  return a.start < b.start;
              });
    std::vector<NumberReplacement> unique;
    for (const auto& replacement : replacements)
    {
        if (unique.empty() ||
            replacement.start >= unique.back().start + unique.back().length)
        {
            unique.push_back(replacement);
        }
    }

    description_text_ = ui::RichText::create();
    description_text_->setFontFace(theme::kFontName);
    description_text_->setFontSize(13.0f);
    description_text_->setFontColor("#DEE2EE");
    // RichText 继承 Widget，默认 ignoreContentAdaptWithSize(true)，
    // 不关闭的话 formatText 会走不换行分支，长描述会全部挤在一行。
    description_text_->ignoreContentAdaptWithSize(false);
    description_text_->setContentSize(Size(122.0f, 0.0f));
    description_text_->setWrapMode(ui::RichText::WrapMode::WRAP_PER_CHAR);
    description_text_->setHorizontalAlignment(ui::RichText::HorizontalAlignment::CENTER);
    description_text_->setAnchorPoint(Vec2(0.5f, 1.0f));
    const float badge_offset = data_.InstanceTags(false).size() > 3 ? 12.0f : 0.0f;
    description_text_->setPosition(Vec2(0.0f, 40.0f - badge_offset));

    const auto add_span = [this](const std::string& text, const Color3B& color) {
        if (text.empty())
        {
            return;
        }
        description_text_->pushBackElement(ui::RichElementText::create(
            1, color, 255, text, theme::kFontName, 13.0f));
    };

    std::size_t cursor = 0;
    for (const auto& replacement : unique)
    {
        if (replacement.start > cursor)
        {
            add_span(data_.description.substr(cursor, replacement.start - cursor), base_color);
        }
        add_span(replacement.text, replacement.color);
        cursor = replacement.start + replacement.length;
    }
    if (cursor < data_.description.size())
    {
        add_span(data_.description.substr(cursor), base_color);
    }

    description_text_->formatText();
    const bool show_reason = !data_.blocked_reason.empty() && !data_.unplayable;
    const float available = (show_reason ? 100.0f : 118.0f) - badge_offset;
    const auto size = description_text_->getContentSize();
    float scale = 1.0f;
    if (size.width > 122.0f)
    {
        scale = 122.0f / size.width;
    }
    if (size.height * scale > available)
    {
        scale = available / size.height;
    }
    description_text_->setScale(scale);
    addChild(description_text_, 2);
}

void CardView::Redraw()
{
    body_->clear();
    cost_badge_->clear();

    const Color3B base = CardBaseColor(data_);
    const Color3B dark = theme::LerpColor(base, Color3B(12, 14, 20), 0.35f);
    const Color3B light = theme::LerpColor(base, Color3B(255, 255, 255), 0.08f);
    const Color3B rarity_color = RarityColor(data_.rarity);
    const Rect rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight);

    Color4F border = theme::ToColor4F(rarity_color);
    if (data_.upgraded)
    {
        border = theme::ToColor4F(
            theme::LerpColor(rarity_color, theme::kGold, 0.45f));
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
    if (targeting_)
    {
        // 指向性卡牌拖拽瞄准时，卡牌留在手牌原位，只描金边高亮。
        theme::StrokeRoundRect(body_, rect, 10.0f, theme::ToColor4F(theme::kGold), 3.0f);
        Rect glow(rect.origin.x - 3.0f, rect.origin.y - 3.0f, rect.size.width + 6.0f,
                  rect.size.height + 6.0f);
        theme::StrokeRoundRect(body_, glow, 12.0f,
                               theme::ToColor4F(Color3B(255, 226, 150), 0.45f), 2.0f);
    }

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
    }
    else
    {
        theme::SetLabelColor(cost_label_, Color3B(24, 26, 34));
        theme::SetLabelColor(name_label_, theme::kText);
    }
    name_label_->setString(data_.upgraded ? data_.name + "+" : data_.name);

    FitLabel(name_label_, 98.0f, 30.0f);
    FitLabel(cost_label_, 26.0f, 22.0f);

    // 手牌重叠时仍能看见左沿的感染计数，不把它混在易被遮住的中间关键词里。
    const bool infected = data_.infection > 0;
    infection_badge_->clear();
    infection_label_->setVisible(infected);
    if (infected)
    {
        theme::FillRoundRect(infection_badge_, Rect(-73, 46, 36, 16), 7.0f,
                             theme::ToColor4F(Color3B(81, 43, 113), 0.97f));
        infection_label_->setString("感染" + std::to_string(data_.infection));
        FitLabel(infection_label_, 32.0f, 12.0f);
    }
    const auto tags = data_.InstanceTags(false);
    const auto split = tags.size() > 3 ? (tags.size() + 1) / 2 : tags.size();
    const auto set_tags = [&](Label* label, std::size_t start, std::size_t end) {
        std::string text;
        for (auto i = start; i < end; ++i)
        {
            if (!text.empty()) text += " · ";
            text += tags[i];
        }
        label->setVisible(!text.empty());
        if (!text.empty())
        {
            label->setString(text);
            label->setPositionX(infected ? 13.0f : 0.0f);
            FitLabel(label, infected ? 96.0f : 122.0f, 13.0f);
        }
    };
    set_tags(instance_label_, 0, split);
    set_tags(instance_extra_label_, split, tags.size());

    const bool show_reason = !data_.blocked_reason.empty() && !data_.unplayable;
    damage_label_->setVisible(show_reason);
    if (show_reason)
    {
        theme::SetLabelColor(damage_label_, Color3B(255, 160, 140));
        damage_label_->setString(data_.blocked_reason);
        FitLabel(damage_label_, 122.0f, 16.0f);
    }
}

void CardView::SetBasePosition(const Vec2& position, float rotation, bool animated)
{
    base_position_ = position;
    base_rotation_ = rotation;
    if (!dragging_ && !targeting_)
    {
        ApplyTransform(animated);
    }
}

void CardView::PlayDrawAnimation(const Vec2& target, float rotation, float delay)
{
    base_position_ = target;
    base_rotation_ = rotation;
    if (dragging_ || targeting_)
    {
        ApplyTransform(false);
        return;
    }
    stopAllActions();
    constexpr float kDuration = 0.22f;
    auto* motion = Spawn::create(
        EaseOut::create(MoveTo::create(kDuration, target), 2.0f),
        EaseOut::create(ScaleTo::create(kDuration, 1.0f), 2.0f),
        RotateTo::create(kDuration, rotation), nullptr);
    if (delay > 0.0f)
    {
        runAction(Sequence::create(DelayTime::create(delay), motion, nullptr));
    }
    else
    {
        runAction(motion);
    }
}

void CardView::SetHovered(bool hovered)
{
    if (hovered_ == hovered)
    {
        return;
    }
    hovered_ = hovered;
    if (!dragging_ && !targeting_)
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
    if (dragging_ == dragging)
    {
        return;
    }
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

void CardView::SetTargeting(bool targeting)
{
    if (targeting_ == targeting)
    {
        return;
    }
    targeting_ = targeting;
    if (targeting)
    {
        hovered_ = false;
        dragging_ = false;
        stopAllActions();
        setPosition(base_position_);
        setScale(1.0f);
        setRotation(base_rotation_);
        setLocalZOrder(900);
    }
    else
    {
        setLocalZOrder(0);
        ApplyTransform(true);
    }
    Redraw();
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
    if (targeting_)
    {
        return;
    }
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

void CardView::PlayToDiscard(const Vec2& target, const std::function<void()>& done, float delay)
{
    stopAllActions();
    setLocalZOrder(1000);
    auto* finish = Sequence::create(
        Spawn::create(MoveTo::create(0.22f, target), ScaleTo::create(0.22f, 0.45f),
                      FadeOut::create(0.22f), nullptr),
        CallFunc::create([this, done]() {
            if (done)
            {
                done();
            }
        }),
        RemoveSelf::create(), nullptr);
    if (delay > 0.0f)
    {
        runAction(Sequence::create(DelayTime::create(delay), finish, nullptr));
    }
    else
    {
        runAction(finish);
    }
}

}  // namespace cocosthespire
