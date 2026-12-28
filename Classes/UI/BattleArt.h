/***************************************************************************
  文件名称：BattleArt.h
  功    能：声明用于组织战斗角色、敌人及卡牌的显示效果的接口和数据类型。
  调用关系：BattleScene、EnergyOrb、HandLayout 引用本文件的声明，
            主要使用 Theme、ArtCatalog 中的声明。
  说    明：使用 Theme、ArtCatalog 定义的类型表达界面控件数据。
 ***************************************************************************/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "UI/Theme.h"
#include "UI/ArtCatalog.h"

namespace cocosthespire::battle_art {

// 只负责展示，不注册监听、分发输入或维护战斗状态。
inline constexpr float kPlayerX = 238.0f;
inline constexpr float kOnlineSelfX = 346.0f;
inline constexpr float kAllyX = 110.0f;
inline constexpr float kPlayerY = 402.0f;
inline constexpr float kEnemyCenterY = 428.0f;
inline constexpr float kEnemySpacing = 235.0f;
inline constexpr float kEnemyFieldCenterX = 845.0f;
inline constexpr float kHandCenterX = 640.0f;
inline constexpr float kHandBaseY = 118.0f;

/***************************************************************************
  函数名称：EnemySlotSpacing
  功    能：取得敌人槽位间距。
  输入参数：count：本次处理的数量。
  返 回 值：敌人槽位间距。
  说    明：用于界面控件中的组织战斗角色、敌人及卡牌的显示效果。
 ***************************************************************************/
inline float EnemySlotSpacing(std::size_t count) {
  return count > 1
             ? std::min(kEnemySpacing, 590.0f / static_cast<float>(count - 1))
             : kEnemySpacing;
}

/***************************************************************************
  函数名称：EnemyCenter
  功    能：取得敌人中心。
  输入参数：index：目标索引；count：本次处理的数量；first_is_boss：首个是否为首领。
  返 回 值：cocos2d列表2。
  说    明：处理过程中调用 EnemySlotSpacing。
 ***************************************************************************/
inline cocos2d::Vec2 EnemyCenter(std::size_t index, std::size_t count,
                                 bool first_is_boss) {
  const auto slot =
      count == 3 && first_is_boss && index < 2 ? 1 - index : index;
  return {kEnemyFieldCenterX + (static_cast<float>(slot) -
                                (static_cast<float>(count) - 1.0f) * 0.5f) *
                                   EnemySlotSpacing(count),
          kEnemyCenterY};
}

/***************************************************************************
  函数名称：EnemyRadius
  功    能：取得敌人半径。
  输入参数：boss：是否当前首领。
  返 回 值：敌人半径。
  说    明：用于界面控件中的组织战斗角色、敌人及卡牌的显示效果。
 ***************************************************************************/
inline float EnemyRadius(bool boss) { return boss ? 78.0f : 56.0f; }

/***************************************************************************
  函数名称：HeroColor
  功    能：取得角色颜色。
  输入参数：character：角色定义编号。
  返 回 值：cocos2d颜色3B。
  说    明：处理过程中调用 Color3B。
 ***************************************************************************/
inline cocos2d::Color3B HeroColor(CharacterId character) {
  using cocos2d::Color3B;
  return character == CharacterId::kSilent  ? Color3B(62, 104, 96)
         : character == CharacterId::kRonin ? Color3B(88, 78, 132)
                                            : Color3B(122, 62, 62);
}

/***************************************************************************
  函数名称：DrawHero
  功    能：抽牌角色。
  输入参数：body：角色节点；color：显示颜色；ally：是否队友。
  返 回 值：无。
  说    明：处理过程中调用 body->setName、body->setCascadeOpacityEnabled、HeroColor。
 ***************************************************************************/
inline void DrawHero(cocos2d::DrawNode* body, const cocos2d::Color3B& color,
                     bool ally) {
  using namespace cocos2d;
  body->setName("fighter");
  body->setCascadeOpacityEnabled(true);
  const int row = color == HeroColor(CharacterId::kSilent)  ? 1
                  : color == HeroColor(CharacterId::kRonin) ? 2
                                                            : 0;
  static const Rect poses[] = {
      {20, 0, 320, 410},   {390, 0, 421, 410},   {824, 95, 399, 315},
      {22, 414, 290, 409}, {379, 420, 456, 403}, {866, 455, 325, 368},
      {12, 4, 300, 504},   {432, 72, 586, 436},  {1038, 104, 484, 404},
  };
  const float height = ally ? 143 : 171;
  const float scale = height / poses[row * 3].size.height;
  for (int pose = 0; pose < 3; ++pose) {
    auto* image =
        Sprite::create(row == 2 ? "Art/ronin-poses.png" : "Art/actors.png",
                       poses[row * 3 + pose]);
    if (!image) continue;
    image->setAnchorPoint(Vec2(row == 2 && pose != 0 ? 0.41f : 0.5f, 0));
    image->setPosition(0, -height * 0.5f);
    image->setScale(scale);
    image->setVisible(pose == 0);
    body->addChild(image, 0, 100 + pose);
  }
}

/***************************************************************************
  函数名称：DrawEnemy
  功    能：抽牌敌人。
  输入参数：body：角色节点；boss：是否当前首领；index：目标索引；name：标识对象的名称，默认为 {}。
  返 回 值：无。
  说    明：处理过程中调用 body->setName、body->setCascadeOpacityEnabled、art::EnemySlot。
 ***************************************************************************/
inline void DrawEnemy(cocos2d::DrawNode* body, bool boss, std::size_t index,
                      std::string_view name = {}) {
  using namespace cocos2d;
  body->setName("fighter");
  body->setCascadeOpacityEnabled(true);
  const int slot = name.empty() ? (boss ? 51 : static_cast<int>(index % 45))
                                : art::EnemySlot(name, boss);
  const float size = EnemyRadius(boss) * 2 + 22;
  const auto sheet = std::to_string(slot / 16);
  if (auto* idle = art::Tile(body, "foe" + sheet, slot % 16, 4, 4, size, size))
    idle->setTag(100);
  if (auto* strike =
          art::Tile(body, "strike" + sheet, slot % 16, 4, 4, size, size)) {
    strike->setTag(101);
    strike->setVisible(false);
  }
}

/***************************************************************************
  函数名称：Pose
  功    能：姿态。
  输入参数：body：角色节点；pose：姿态。
  返 回 值：无。
  说    明：处理过程中调用 body->getChildByTag、image->setVisible。
 ***************************************************************************/
inline void Pose(cocos2d::Node* body, int pose) {
  if (!body->getChildByTag(100 + pose)) pose = 0;
  for (int index = 0; index < 3; ++index)
    if (auto* image = body->getChildByTag(100 + index))
      image->setVisible(index == pose);
}

/***************************************************************************
  函数名称：Recoil
  功    能：后退。
  输入参数：root：本轮执行的根行为。
  返 回 值：无。
  说    明：处理过程中调用 root->getChildByName、body->stopAllActions、Pose。
 ***************************************************************************/
inline void Recoil(cocos2d::Node* root) {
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

/***************************************************************************
  函数名称：Act
  功    能：行动。
  输入参数：root：本轮执行的根行为；pose：姿态；reach：数值参数。
  返 回 值：无。
  说    明：处理过程中调用 root->getChildByName、body->stopAllActions、body->setPosition。
 ***************************************************************************/
inline void Act(cocos2d::Node* root, int pose, float reach) {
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

/***************************************************************************
  类型名称：CardPose
  功    能：保存牌姿态相关的位置、轮换。
  说    明：包含 position、rotation 字段。
 ***************************************************************************/
struct CardPose {
  cocos2d::Vec2 position;
  float rotation;
};

/***************************************************************************
  函数名称：HandPose
  功    能：取得手牌姿态。
  输入参数：index：目标索引；count：本次处理的数量；base_y：基础值y，默认为 kHandBaseY。
  返 回 值：牌姿态。
  说    明：用于界面控件中的组织战斗角色、敌人及卡牌的显示效果。
 ***************************************************************************/
inline CardPose HandPose(std::size_t index, std::size_t count,
                         float base_y = kHandBaseY) {
  constexpr float kMaxSpacing = 158.0f;
  constexpr float kHandSpan = 660.0f;
  constexpr float kHandArcHeight = 22.0f;
  constexpr float kHandFanDegrees = 6.0f;
  const float center = count > 0 ? static_cast<float>(count - 1) * 0.5f : 0.0f;
  const float offset = static_cast<float>(index) - center;
  const float spacing =
      count > 1
          ? std::min(kMaxSpacing, kHandSpan / static_cast<float>(count - 1))
          : 0.0f;
  const float normalized = center > 0.0f ? offset / center : 0.0f;
  // Cocos2d-x 正角度为顺时针，以手牌下方为轴向外倾斜。
  return {{kHandCenterX + offset * spacing,
           base_y + (1.0f - std::abs(normalized)) * kHandArcHeight},
          normalized * kHandFanDegrees};
}

/***************************************************************************
  函数名称：DrawEnergyOrb
  功    能：抽牌能量球形控件。
  输入参数：orb：球形控件。
  返 回 值：无。
  说    明：处理过程中调用 orb->removeAllChildren、art::Icon。
 ***************************************************************************/
inline void DrawEnergyOrb(cocos2d::DrawNode* orb) {
  using namespace cocos2d;
  orb->removeAllChildren();
  art::Icon(orb, 11, 80);
}

}  // namespace cocosthespire::battle_art
