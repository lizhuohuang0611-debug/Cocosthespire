#include "UI/EnergyOrb.h"

#include <string>

#include "UI/BattleArt.h"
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
    label_ = theme::MakeLabel("3/3", 22.0f, theme::kText);
    label_->enableOutline(Color4B::BLACK, 2);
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
    battle_art::DrawEnergyOrb(orb_);

    label_->setString(std::to_string(energy_) + "/" + std::to_string(max_energy_));
    theme::SetLabelColor(label_, energy_ > 0 ? Color3B(253, 238, 204) : Color3B(245, 164, 141));
}

}  // namespace cocosthespire
