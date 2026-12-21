#include "UI/StatusRow.h"

#include <algorithm>
#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kBadgeWidth = 66.0f;
constexpr float kBadgeHeight = 22.0f;
constexpr float kBadgeGap = 70.0f;
constexpr int kBadgesPerRow = 3;

Color3B ColorOf(StatusType type)
{
    switch (type)
    {
        case StatusType::kStrength:
            return Color3B(198, 96, 80);
        case StatusType::kDexterity:
            return Color3B(96, 180, 120);
        case StatusType::kVulnerable:
            return Color3B(206, 140, 70);
        case StatusType::kWeak:
            return Color3B(150, 120, 200);
        case StatusType::kPoison:
            return Color3B(96, 176, 88);
        case StatusType::kThorns:
            return Color3B(140, 148, 168);
        case StatusType::kFrail:
            return Color3B(164, 132, 110);
        case StatusType::kArtifact:
            return Color3B(210, 190, 110);
        case StatusType::kTemporaryStrength:
            return Color3B(220, 128, 100);
        case StatusType::kFocus:
            return Color3B(100, 170, 200);
        case StatusType::kRend:
            return Color3B(190, 80, 100);
        case StatusType::kTemporaryDexterity:
            return Color3B(110, 190, 140);
        case StatusType::kFan:
        case StatusType::kRandomAim:
        case StatusType::kPlating:
            return Color3B(83, 138, 186);
        case StatusType::kPetrify:
            return Color3B(130, 125, 147);
        case StatusType::kIntangible:
            return Color3B(150, 200, 220);
        case StatusType::kReplay:
            return Color3B(210, 170, 90);
        case StatusType::kRegeneration:
            return Color3B(48, 111, 77);
        case StatusType::kBarricade:
            return Color3B(50, 92, 133);
        case StatusType::kCrown:
            return Color3B(129, 94, 33);
        case StatusType::kRage:
            return Color3B(147, 59, 49);
        case StatusType::kStaggered:
        case StatusType::kSleeping:
            return Color3B(97, 74, 138);
        case StatusType::kUnknown:
            break;
    }
    return Color3B(140, 148, 168);
}

}  // namespace

StatusRow* StatusRow::Create()
{
    auto* row = new (std::nothrow) StatusRow();
    if (row != nullptr && row->Init())
    {
        row->autorelease();
        return row;
    }
    CC_SAFE_DELETE(row);
    return nullptr;
}

bool StatusRow::Init()
{
    if (!Node::init())
    {
        return false;
    }
    container_ = Node::create();
    addChild(container_);
    return true;
}

void StatusRow::SetStatuses(const std::vector<StatusStack>& statuses)
{
    if (std::equal(statuses.begin(), statuses.end(), statuses_.begin(), statuses_.end(),
        [](const auto& a, const auto& b) { return a.type == b.type && a.amount == b.amount; }))
    {
        return;
    }
    statuses_ = statuses;
    Rebuild();
}

void StatusRow::Rebuild()
{
    container_->removeAllChildren();

    int index = 0;
    for (const auto& status : statuses_)
    {
        if (status.amount == 0)
        {
            continue;
        }
        const Vec2 center((index % kBadgesPerRow) * kBadgeGap,
                          -(index / kBadgesPerRow) * (kBadgeHeight + 3.0f));
        auto* badge = DrawNode::create();
        badge->setPosition(center);
        const Color3B color = ColorOf(status.type);
        const Rect rect(-kBadgeWidth * 0.5f, -kBadgeHeight * 0.5f, kBadgeWidth, kBadgeHeight);
        theme::FillRoundRect(badge, rect, 7.0f, theme::ToColor4F(color, 0.9f));
        theme::StrokeRoundRect(
            badge, rect, 7.0f,
            theme::ToColor4F(theme::LerpColor(color, Color3B(255, 255, 255), 0.3f)), 1.0f);
        container_->addChild(badge);

        auto* label = theme::MakeLabel(std::string(ToDisplayName(status.type)) + " " +
                                       std::to_string(status.amount), 13.0f);
        const float text_width = label->getContentSize().width;
        if (text_width > kBadgeWidth - 6.0f) label->setScale((kBadgeWidth - 6.0f) / text_width);
        label->setPosition(center);
        container_->addChild(label, 2);
        ++index;
    }
}

}  // namespace cocosthespire
