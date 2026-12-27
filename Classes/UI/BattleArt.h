#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "UI/Theme.h"
#include "UI/ArtCatalog.h"

namespace cocosthespire::battle_art {

// Presentation only: no listeners, input routing, or battle state.
inline constexpr float kPlayerX = 238.0f;
inline constexpr float kOnlineSelfX = 346.0f;
inline constexpr float kAllyX = 110.0f;
inline constexpr float kPlayerY = 402.0f;
inline constexpr float kEnemyCenterY = 428.0f;
inline constexpr float kEnemySpacing = 235.0f;
inline constexpr float kEnemyFieldCenterX = 845.0f;
inline constexpr float kHandCenterX = 640.0f;
inline constexpr float kHandBaseY = 118.0f;

inline float EnemySlotSpacing(std::size_t count)
{
    return count > 1 ? std::min(kEnemySpacing, 590.0f / static_cast<float>(count - 1)) : kEnemySpacing;
}

inline cocos2d::Vec2 EnemyCenter(std::size_t index, std::size_t count, bool first_is_boss)
{
    const auto slot = count == 3 && first_is_boss && index < 2 ? 1 - index : index;
    return {kEnemyFieldCenterX + (static_cast<float>(slot) - (static_cast<float>(count) - 1.0f) * 0.5f) *
                EnemySlotSpacing(count), kEnemyCenterY};
}

inline float EnemyRadius(bool boss) { return boss ? 78.0f : 56.0f; }

inline cocos2d::Color3B HeroColor(CharacterId character)
{
    using cocos2d::Color3B;
    return character == CharacterId::kSilent ? Color3B(62, 104, 96)
         : character == CharacterId::kRonin ? Color3B(88, 78, 132) : Color3B(122, 62, 62);
}

inline void DrawHero(cocos2d::DrawNode* body, const cocos2d::Color3B& color, bool ally)
{
    using namespace cocos2d;
    body->setName("fighter");
    body->setCascadeOpacityEnabled(true);
    const int row = color == HeroColor(CharacterId::kSilent) ? 1 :
                    color == HeroColor(CharacterId::kRonin) ? 2 : 0;
    static const Rect poses[] = {
        {20, 0, 320, 410}, {390, 0, 421, 410}, {824, 95, 399, 315},
        {22, 414, 290, 409}, {379, 420, 456, 403}, {866, 455, 325, 368},
        {0, 950, 348, 304}, {348, 830, 512, 334}, {888, 870, 366, 384},
    };
    const float height = ally ? 143 : 171;
    const float scale = height / (row == 2 ? 375.f : poses[row * 3].size.height);
    for (int pose = 0; pose < 3; ++pose)
    {
        auto* image = Sprite::create("Art/actors.png", poses[row * 3 + pose]);
        if (!image) continue;
        // The airborne boot and the guarding cloak share a column at different heights.
        if (row == 2 && pose != 0)
        {
            const Rect strip = pose == 1 ? Rect(860, 982, 28, 94) : Rect(860, 1080, 28, 174);
            if (auto* edge = Sprite::create("Art/actors.png", strip))
            {
                const auto& cell = poses[row * 3 + pose];
                edge->setAnchorPoint(Vec2::ZERO);
                edge->setPosition(strip.getMinX() - cell.getMinX(), cell.getMaxY() - strip.getMaxY());
                image->setCascadeOpacityEnabled(true);
                image->addChild(edge);
            }
        }
        image->setAnchorPoint(Vec2(0.5f, 0));
        image->setPosition(0, -height * 0.5f + (row == 2 && pose == 1 ? 26.f : 0.f));
        image->setScale(scale);
        image->setVisible(pose == 0);
        body->addChild(image, 0, 100 + pose);
    }
}

inline void DrawEnemy(cocos2d::DrawNode* body, bool boss, std::size_t index,
                      std::string_view name = {})
{
    using namespace cocos2d;
    body->setName("fighter");
    body->setCascadeOpacityEnabled(true);
    const int slot = name.empty() ? (boss ? 51 : static_cast<int>(index % 45)) : art::EnemySlot(name, boss);
    const float size = EnemyRadius(boss) * 2 + 22;
    const auto sheet = std::to_string(slot / 16);
    if (auto* idle = art::Tile(body, "foe" + sheet, slot % 16, 4, 4, size, size))
        idle->setTag(100);
    if (auto* strike = art::Tile(body, "strike" + sheet, slot % 16, 4, 4, size, size))
    {
        strike->setTag(101);
        strike->setVisible(false);
    }
}

inline void Pose(cocos2d::Node* body, int pose)
{
    if (!body->getChildByTag(100 + pose)) pose = 0;
    for (int index = 0; index < 3; ++index)
        if (auto* image = body->getChildByTag(100 + index)) image->setVisible(index == pose);
}

inline void Recoil(cocos2d::Node* root)
{
    using namespace cocos2d;
    auto* body = root ? root->getChildByName("fighter") : nullptr;
    if (!body) return;
    body->stopAllActions();
    Pose(body, body->getChildByTag(102) ? 2 : 0);
    body->runAction(Sequence::create(
        MoveTo::create(0.04f, Vec2(-7, 0)), MoveTo::create(0.04f, Vec2(7, 0)),
        MoveTo::create(0.04f, Vec2(-4, 0)), MoveTo::create(0.05f, Vec2::ZERO),
        CallFunc::create([body]() { Pose(body, 0); }), nullptr));
}

inline void Act(cocos2d::Node* root, int pose, float reach)
{
    using namespace cocos2d;
    auto* body = root ? root->getChildByName("fighter") : nullptr;
    if (!body) return;
    body->stopAllActions();
    body->setPosition(Vec2::ZERO);
    Pose(body, 0);
    body->runAction(Sequence::create(
        MoveTo::create(0.06f, Vec2(-reach * 0.15f, -4)),
        CallFunc::create([body, pose]() { Pose(body, pose); }),
        EaseSineOut::create(MoveTo::create(0.09f, Vec2(reach, 3))),
        DelayTime::create(0.08f),
        EaseSineInOut::create(MoveTo::create(0.15f, Vec2::ZERO)),
        CallFunc::create([body]() { Pose(body, 0); }), nullptr));
}

struct CardPose {
    cocos2d::Vec2 position;
    float rotation;
};

inline CardPose HandPose(std::size_t index, std::size_t count, float base_y = kHandBaseY)
{
    constexpr float kMaxSpacing = 158.0f;
    constexpr float kHandSpan = 660.0f;
    constexpr float kHandArcHeight = 22.0f;
    constexpr float kHandFanDegrees = 6.0f;
    const float center = count > 0 ? static_cast<float>(count - 1) * 0.5f : 0.0f;
    const float offset = static_cast<float>(index) - center;
    const float spacing = count > 1 ? std::min(kMaxSpacing, kHandSpan / static_cast<float>(count - 1)) : 0.0f;
    const float normalized = center > 0.0f ? offset / center : 0.0f;
    // Cocos2d-x rotates clockwise for positive angles: lean outward from a pivot below the hand.
    return {{kHandCenterX + offset * spacing, base_y + (1.0f - std::abs(normalized)) * kHandArcHeight},
            normalized * kHandFanDegrees};
}

inline void DrawEnergyOrb(cocos2d::DrawNode* orb)
{
    using namespace cocos2d;
    orb->removeAllChildren();
    art::Icon(orb, 11, 80);
}

} // namespace cocosthespire::battle_art
