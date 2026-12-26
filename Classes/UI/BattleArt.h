#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "UI/Theme.h"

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
    const float radius = ally ? 52.0f : 62.0f;
    const float eye_x = ally ? 17.0f : 20.0f;
    const float eye_y = ally ? 13.0f : 16.0f;
    const float eye_radius = ally ? 4.5f : 5.0f;
    const Color4F eye(0.95f, 0.95f, 0.98f, 0.9f);
    body->drawSolidCircle(Vec2(0, ally ? -58.0f : -70.0f), ally ? 44.0f : 52.0f,
                          0, 32, Color4F(0, 0, 0, 0.22f));
    body->drawSolidCircle(Vec2::ZERO, radius, 0, 40, theme::ToColor4F(color));
    body->drawCircle(Vec2::ZERO, radius, 0, 40, false,
                     theme::ToColor4F(theme::LerpColor(color, Color3B::WHITE, 0.35f)));
    body->drawSolidCircle(Vec2(-eye_x, eye_y), eye_radius, 0, 12, eye);
    body->drawSolidCircle(Vec2(eye_x, eye_y), eye_radius, 0, 12, eye);
}

inline void DrawEnemy(cocos2d::DrawNode* body, bool boss, std::size_t index)
{
    using namespace cocos2d;
    const float radius = EnemyRadius(boss);
    const auto color = boss ? Color3B(140, 62, 74)
         : index % 2 == 0 ? Color3B(72, 96, 108) : Color3B(96, 84, 110);
    const Color4F eye(0.96f, 0.94f, 0.9f, 0.92f);
    body->drawSolidCircle(Vec2(0, -radius), radius * 0.8f, 0, 32, Color4F(0, 0, 0, 0.22f));
    body->drawSolidCircle(Vec2::ZERO, radius, 0, 40, theme::ToColor4F(color));
    body->drawCircle(Vec2::ZERO, radius, 0, 40, false,
                     theme::ToColor4F(theme::LerpColor(color, Color3B::WHITE, 0.3f)));
    body->drawSolidCircle(Vec2(-radius * 0.3f, radius * 0.22f), 6.0f, 0, 14, eye);
    body->drawSolidCircle(Vec2(radius * 0.3f, radius * 0.22f), 6.0f, 0, 14, eye);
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
    orb->drawSolidCircle(Vec2::ZERO, 36.0f, 0, 32, theme::ToColor4F(Color3B(30, 33, 44)));
    orb->drawCircle(Vec2::ZERO, 36.0f, 0, 32, false, theme::ToColor4F(theme::kGold));
    orb->drawCircle(Vec2::ZERO, 33.0f, 0, 32, false, theme::ToColor4F(Color3B(120, 100, 55)));
    orb->drawSolidCircle(Vec2(0, 18.0f), 22.0f, 0, 24, Color4F(1.0f, 1.0f, 1.0f, 0.05f));
}

} // namespace cocosthespire::battle_art
