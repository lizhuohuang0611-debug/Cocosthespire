#include "UI/EnergyOrb.h"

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
    orb_->drawSolidCircle(Vec2(0, 18.0f), 22.0f, 0, 24, Color4F(1.0f, 1.0f, 1.0f, 0.05f));

    label_->setString(std::to_string(energy_) + "/" + std::to_string(max_energy_));
    theme::SetLabelColor(label_, energy_ > 0 ? theme::kGold : Color3B(200, 96, 90));
}

}  // namespace cocosthespire
