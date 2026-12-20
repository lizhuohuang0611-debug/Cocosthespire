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
            return {"削弱", Color3B(110, 180, 100)};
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
    label_ = theme::MakeLabel("?", 15.0f);
    addChild(label_, 2);
    return true;
}

void IntentBadge::SetIntent(const IntentView& intent)
{
    const IntentStyle style = StyleOf(intent.kind);
    std::string text = style.prefix;
    if (intent.kind == IntentKind::kAttack || intent.kind == IntentKind::kDefend)
    {
        text += " " + std::to_string(intent.value);
        if (intent.hits > 1)
        {
            text += "x" + std::to_string(intent.hits);
        }
    }
    else if (!intent.text.empty())
    {
        text += " " + intent.text;
        if (intent.value > 1)
        {
            text += " " + std::to_string(intent.value);
        }
    }
    label_->setString(text);
    theme::SetLabelColor(label_, theme::kText);

    const float width = std::max(54.0f, label_->getContentSize().width + 20.0f);
    background_->clear();
    Rect rect(-width * 0.5f, -14.0f, width, 28.0f);
    theme::FillRoundRect(background_, rect, 8.0f, theme::ToColor4F(style.color, 0.92f));
    theme::StrokeRoundRect(
        background_, rect, 8.0f,
        theme::ToColor4F(theme::LerpColor(style.color, Color3B(255, 255, 255), 0.25f)), 1.0f);
}

}  // namespace cocosthespire
