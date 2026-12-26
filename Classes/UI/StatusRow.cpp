#include "UI/StatusRow.h"

#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kBadgeWidth = 52.0f;
constexpr float kBadgeHeight = 22.0f;
constexpr float kBadgeGap = 56.0f;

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
    }
    return Color3B(140, 148, 168);
}

const char* ShortName(StatusType type)
{
    switch (type)
    {
        case StatusType::kStrength:
            return "力";
        case StatusType::kDexterity:
            return "敏";
        case StatusType::kVulnerable:
            return "易";
        case StatusType::kWeak:
            return "弱";
        case StatusType::kPoison:
            return "毒";
        case StatusType::kThorns:
            return "荆";
        case StatusType::kFrail:
            return "脆";
        case StatusType::kArtifact:
            return "器";
        case StatusType::kTemporaryStrength:
            return "力";
        case StatusType::kFocus:
            return "专";
        case StatusType::kRend:
            return "裂";
        case StatusType::kTemporaryDexterity:
            return "敏";
    }
    return "?";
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
        auto* badge = DrawNode::create();
        badge->setPosition(index * kBadgeGap, 0);
        const Color3B color = ColorOf(status.type);
        Rect rect(-kBadgeWidth * 0.5f, -kBadgeHeight * 0.5f, kBadgeWidth, kBadgeHeight);
        theme::FillRoundRect(badge, Rect(rect.origin.x + 1.0f, rect.origin.y - 2.0f,
                                        rect.size.width, rect.size.height), 7.0f,
                             Color4F(0, 0, 0, 0.22f));
        theme::FillRoundRect(badge, rect, 7.0f, theme::ToColor4F(color, 0.92f));
        theme::StrokeRoundRect(
            badge, rect, 7.0f,
            theme::ToColor4F(theme::LerpColor(color, Color3B(255, 255, 255), 0.3f)), 1.0f);
        badge->drawSolidCircle(Vec2(-17.0f, 0.0f), 4.0f, 0, 12,
                               theme::ToColor4F(Color3B(255, 255, 255), 0.24f));
        container_->addChild(badge);

        auto* label =
            theme::MakeLabel(ShortName(status.type) + std::to_string(status.amount), 13.0f);
        label->setPosition(index * kBadgeGap, 0);
        container_->addChild(label, 2);
        ++index;
    }
}

}  // namespace cocosthespire
