#include "UI/EnergyOrb.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {

EnergyOrb* EnergyOrb::Create()
{
    auto* orb = new (std::nothrow) EnergyOrb();
    if (orb != nullptr && orb->Init())
    {
        orb->autorelease();
        return orb;
    }
    CC_SAFE_DELETE(orb);
    return nullptr;
}

bool EnergyOrb::Init()
{
    if (!Node::init())
    {
        return false;
    }
    orb_ = DrawNode::create();
    addChild(orb_);
    label_ = theme::MakeLabel("3/3", 20.0f, theme::kGold);
    addChild(label_, 2);
    Redraw();
    return true;
}

void EnergyOrb::SetValue(int energy, int max_energy, bool pulse)
{
    const bool changed = energy_ != energy || max_energy_ != max_energy;
    energy_ = energy;
    max_energy_ = max_energy;
    if (changed)
    {
        Redraw();
    }
    if (pulse)
    {
        stopAllActions();
        setScale(1.0f);
        runAction(
            Sequence::create(ScaleTo::create(0.08f, 1.14f), ScaleTo::create(0.12f, 1.0f), nullptr));
    }
}

void EnergyOrb::Redraw()
{
    orb_->clear();
    orb_->drawSolidCircle(Vec2::ZERO, 36.0f, 0, 32, theme::ToColor4F(Color3B(30, 33, 44)));
    orb_->drawCircle(Vec2::ZERO, 36.0f, 0, 32, false, theme::ToColor4F(theme::kGold));
    orb_->drawCircle(Vec2::ZERO, 33.0f, 0, 32, false, theme::ToColor4F(Color3B(120, 100, 55)));
    const float ratio = max_energy_ <= 0
                            ? 0.0f
                            : std::max(0.0f, std::min(1.0f,
                                                        static_cast<float>(energy_) / max_energy_));
    const int segments = static_cast<int>(24.0f * ratio);
    for (int i = 0; i < segments; ++i)
    {
        const float a0 = -1.5708f + static_cast<float>(i) * 6.28318f / 24.0f;
        const float a1 = -1.5708f + static_cast<float>(i + 1) * 6.28318f / 24.0f;
        orb_->drawSegment(Vec2(std::cos(a0) * 29.0f, std::sin(a0) * 29.0f),
                          Vec2(std::cos(a1) * 29.0f, std::sin(a1) * 29.0f), 4.0f,
                          theme::ToColor4F(theme::kGold, 0.86f));
    }
    orb_->drawSolidCircle(Vec2(0, 18.0f), 22.0f, 0, 24, Color4F(1.0f, 1.0f, 1.0f, 0.05f));

    label_->setString(std::to_string(energy_) + "/" + std::to_string(max_energy_));
    theme::SetLabelColor(label_, energy_ > 0 ? theme::kGold : Color3B(200, 96, 90));
}

}  // namespace cocosthespire
