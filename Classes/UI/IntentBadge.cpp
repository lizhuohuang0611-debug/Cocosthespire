#include "UI/Art.h"
#include "UI/IntentBadge.h"

#include <algorithm>
#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

struct IntentStyle
{
    const char* prefix;
    Color3B color;
};

IntentStyle StyleOf(IntentKind kind)
{
    switch (kind)
    {
        case IntentKind::kAttack:
            return {"攻", Color3B(200, 90, 84)};
        case IntentKind::kDefend:
            return {"防", Color3B(70, 130, 200)};
        case IntentKind::kBuff:
            return {"强化", Color3B(150, 120, 210)};
        case IntentKind::kDebuff:
            return {"状态", Color3B(66, 113, 81)};
        case IntentKind::kSpecial:
            return {"特殊行动", Color3B(101, 82, 131)};
        case IntentKind::kUnknown:
            return {"?", Color3B(120, 126, 142)};
    }
    return {"?", Color3B(120, 126, 142)};
}

}  // namespace

IntentBadge* IntentBadge::Create()
{
    auto* badge = new (std::nothrow) IntentBadge();
    if (badge != nullptr && badge->Init())
    {
        badge->autorelease();
        return badge;
    }
    CC_SAFE_DELETE(badge);
    return nullptr;
}

bool IntentBadge::Init()
{
    if (!Node::init())
    {
        return false;
    }
    background_ = DrawNode::create();
    addChild(background_);
    title_ = theme::MakeLabel("", 15.0f);
    label_ = theme::MakeLabel("", 15.0f);
    follow_up_ = theme::MakeLabel("", 14.0f, theme::kGold);
    addChild(title_, 2);
    addChild(label_, 2);
    addChild(follow_up_, 2);
    return true;
}

void IntentBadge::SetIntent(const IntentView& intent)
{
    const IntentStyle style = StyleOf(intent.kind);
    std::string text = intent.text;
    if (text.empty() && intent.title.empty())
    {
        text = style.prefix;
        if (intent.kind == IntentKind::kAttack || intent.kind == IntentKind::kDefend)
        {
            text += " " + std::to_string(intent.value);
            if (intent.hits > 1) text += "×" + std::to_string(intent.hits);
        }
    }
    title_->setString(intent.title);
    label_->setString(text);
    label_->setAlignment(TextHAlignment::CENTER);
    follow_up_->setString(intent.follow_up);

    constexpr float max_text_width = 174.0f;
    float width = 54.0f;
    float y = 5.0f;
    // 徽章从底边向上排版，不与下方敌名重叠。预告单独着色，区别于当前效果。
    for (auto* row : {follow_up_, label_, title_})
    {
        const bool visible = !row->getString().empty();
        row->setVisible(visible);
        if (!visible) continue;
        const auto size = row->getContentSize();
        const float scale = size.width > max_text_width ? max_text_width / size.width : 1.0f;
        row->setScale(scale);
        const float height = scale * size.height;
        row->setPosition(13, y + height * 0.5f);
        y += height;
        width = std::max(width, scale * size.width + 44.0f);
    }
    background_->clear();
    background_->removeAllChildren();
    if (auto* image = art::Badge(background_, 38 + static_cast<int>(intent.kind), 26))
        image->setPosition(-width * 0.5f + 16, (y + 5) * 0.5f);
    const Rect rect(-width * 0.5f, 0, width, y + 5.0f);
    theme::FillRoundRect(background_, rect, 8.0f, theme::ToColor4F(style.color, 0.92f));
    theme::StrokeRoundRect(
        background_, rect, 8.0f,
        theme::ToColor4F(theme::LerpColor(style.color, Color3B(255, 255, 255), 0.25f)), 1.0f);
}

}  // namespace cocosthespire
