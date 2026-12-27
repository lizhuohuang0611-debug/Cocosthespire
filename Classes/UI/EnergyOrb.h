// 能量球
#ifndef COCOSTHESPIRE_UI_ENERGY_ORB_H_
#define COCOSTHESPIRE_UI_ENERGY_ORB_H_

#include "cocos2d.h"

namespace cocosthespire {

class EnergyOrb : public cocos2d::Node
{
public:
    static EnergyOrb* Create();
    void SetValue(int energy, int max_energy, bool pulse);

private:
    bool Init();
    void Redraw();

    cocos2d::DrawNode* orb_ = nullptr;
    cocos2d::Label* label_ = nullptr;
    int energy_ = 3;
    int max_energy_ = 3;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_ENERGY_ORB_H_
