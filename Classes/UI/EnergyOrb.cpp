/***************************************************************************
  文件名称：EnergyOrb.cpp
  功    能：实现显示玩家当前能量和上限。
  调用关系：BattleScene、TutorialCombatDemo 引用本文件的实现，
            主要使用 BattleArt、Theme 中的声明。
  说    明：对应 EnergyOrb.h 的接口，文件内辅助逻辑服务于显示玩家当前能量和上限。
 ***************************************************************************/
#include "UI/EnergyOrb.h"

#include <string>

#include "UI/BattleArt.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {

/***************************************************************************
  函数名称：EnergyOrb::Create
  功    能：创建能量球形控件。
  输入参数：无。
  返 回 值：创建的能量球形控件节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
EnergyOrb* EnergyOrb::Create() {
  auto* orb = new (std::nothrow) EnergyOrb();
  if (orb != nullptr && orb->Init()) {
    orb->autorelease();
    return orb;
  }
  CC_SAFE_DELETE(orb);
  return nullptr;
}

/***************************************************************************
  函数名称：EnergyOrb::Init
  功    能：初始化能量球形控件的界面节点和交互状态。
  输入参数：无。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：处理过程中调用 Node::init、DrawNode::create、addChild。
 ***************************************************************************/
bool EnergyOrb::Init() {
  if (!Node::init()) {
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

/***************************************************************************
  函数名称：EnergyOrb::SetValue
  功    能：设置数值。
  输入参数：energy：能量；max_energy：最大能量；pulse：是否标志参数。
  返 回 值：无。
  说    明：处理过程中调用 Redraw、stopAllActions、setScale。
 ***************************************************************************/
void EnergyOrb::SetValue(int energy, int max_energy, bool pulse) {
  const bool changed = energy_ != energy || max_energy_ != max_energy;
  energy_ = energy;
  max_energy_ = max_energy;
  if (changed) {
    Redraw();
  }
  if (pulse) {
    stopAllActions();
    setScale(1.0f);
    runAction(Sequence::create(ScaleTo::create(0.08f, 1.14f),
                               ScaleTo::create(0.12f, 1.0f), nullptr));
  }
}

/***************************************************************************
  函数名称：EnergyOrb::Redraw
  功    能：重新绘制能量球形控件。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 orb_->clear、battle_art::DrawEnergyOrb、label_->setString。
 ***************************************************************************/
void EnergyOrb::Redraw() {
  orb_->clear();
  battle_art::DrawEnergyOrb(orb_);

  label_->setString(std::to_string(energy_) + "/" +
                    std::to_string(max_energy_));
  theme::SetLabelColor(
      label_, energy_ > 0 ? Color3B(253, 238, 204) : Color3B(245, 164, 141));
}

}  // namespace cocosthespire
