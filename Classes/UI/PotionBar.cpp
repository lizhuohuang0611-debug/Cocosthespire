/***************************************************************************
  文件名称：PotionBar.cpp
  功    能：实现展示药水库存及槽位信息。
  调用关系：BattleScene、MapScene、RewardScene 引用本文件的实现，
            主要使用 ArtCatalog、Constants、Theme 中的声明。
  说    明：对应 PotionBar.h 的接口，文件内辅助逻辑服务于展示药水库存及槽位信息。
 ***************************************************************************/
#include "UI/ArtCatalog.h"
#include "UI/PotionBar.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "Common/Constants.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kSlotSize = 42.0f;
constexpr float kSlotGap = 50.0f;

/***************************************************************************
  函数名称：PotionColor
  功    能：取得药水颜色。
  输入参数：info：目录条目。
  返 回 值：颜色3B。
  说    明：处理过程中调用 Color3B、info->rarity.value_or。
 ***************************************************************************/
Color3B PotionColor(const cts::content::PotionInfo* info) {
  if (info == nullptr) {
    return Color3B(100, 108, 126);
  }
  switch (info->rarity.value_or(cts::content::Rarity::Special)) {
    case cts::content::Rarity::Common:
      return Color3B(156, 168, 190);
    case cts::content::Rarity::Uncommon:
      return Color3B(86, 166, 220);
    case cts::content::Rarity::Rare:
      return Color3B(226, 172, 72);
    default:
      return Color3B(178, 112, 210);
  }
}

}  // namespace

/***************************************************************************
  函数名称：PotionBar::Create
  功    能：创建药水栏。
  输入参数：无。
  返 回 值：创建的药水栏节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
PotionBar* PotionBar::Create() {
  auto* bar = new (std::nothrow) PotionBar();
  if (bar != nullptr && bar->Init()) {
    bar->autorelease();
    return bar;
  }
  CC_SAFE_DELETE(bar);
  return nullptr;
}

/***************************************************************************
  函数名称：PotionBar::Init
  功    能：初始化药水栏的界面节点和交互状态。
  输入参数：无。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：处理过程中调用 Node::init、setAnchorPoint、setContentSize。
 ***************************************************************************/
bool PotionBar::Init() {
  if (!Node::init()) {
    return false;
  }
  setAnchorPoint(Vec2::ZERO);
  setContentSize(Size(kSlotGap * capacity_, 56.0f));
  return true;
}

/***************************************************************************
  函数名称：PotionBar::SetPotions
  功    能：设置药水。
  输入参数：potions：药水；capacity：缓冲区容量。
  返 回 值：无。
  说    明：处理过程中调用 Rebuild。
 ***************************************************************************/
void PotionBar::SetPotions(const std::vector<cts::content::PotionId>& potions,
                           std::size_t capacity) {
  const std::size_t next_capacity = std::max<std::size_t>(1, capacity);
  if (!centers_.empty() && potions_ == potions && capacity_ == next_capacity) {
    return;
  }
  potions_ = potions;
  capacity_ = next_capacity;
  Rebuild();
}

/***************************************************************************
  函数名称：PotionBar::Rebuild
  功    能：重建药水栏。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 removeAllChildren、setContentSize、Size。
 ***************************************************************************/
void PotionBar::Rebuild() {
  removeAllChildren();
  centers_.clear();
  pressed_ = -1;
  tooltip_ = nullptr;
  hovered_ = -1;
  setContentSize(Size(kSlotGap * static_cast<float>(capacity_), 56.0f));

  for (std::size_t i = 0; i < capacity_; ++i) {
    const float x = kSlotGap * 0.5f + static_cast<float>(i) * kSlotGap;
    centers_.emplace_back(x, 0.0f);

    auto* slot = DrawNode::create();
    slot->setPosition(x, 0.0f);
    const Rect rect(-kSlotSize * 0.5f, -kSlotSize * 0.5f, kSlotSize, kSlotSize);
    const bool filled = i < potions_.size();
    const auto* info =
        filled ? cts::content::FindPotionInfo(potions_[i]) : nullptr;
    const Color3B color = PotionColor(info);
    theme::FillRoundRect(
        slot, rect, 10.0f,
        theme::ToColor4F(filled ? theme::kSurface : Color3B(17, 15, 14),
                         0.96f));
    theme::StrokeRoundRect(slot, rect, 10.0f,
                           theme::ToColor4F(filled ? color : theme::kOutline,
                                            filled ? 0.95f : 0.7f),
                           filled ? 2.0f : 1.0f);
    addChild(slot);
    if (info) {
      if (auto* bottle = art::Flask(slot, info->name, 39))
        bottle->runAction(RepeatForever::create(
            Sequence::create(MoveBy::create(1.2f, Vec2(0, 1.5f)),
                             MoveBy::create(1.2f, Vec2(0, -1.5f)), nullptr)));
    }
  }
}

/***************************************************************************
  函数名称：PotionBar::HitTest
  功    能：命中测试。
  输入参数：local_point：本地位置；index：目标索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool PotionBar::HitTest(const Vec2& local_point, int* index) const {
  for (std::size_t i = 0; i < centers_.size(); ++i) {
    if (std::abs(local_point.x - centers_[i].x) <= kSlotSize * 0.5f &&
        std::abs(local_point.y - centers_[i].y) <= kSlotSize * 0.5f) {
      if (index != nullptr) {
        *index = static_cast<int>(i);
      }
      return true;
    }
  }
  return false;
}

/***************************************************************************
  函数名称：PotionBar::UpdateHover
  功    能：更新悬停。
  输入参数：world_point：世界坐标系中的位置。
  返 回 值：无。
  说    明：处理过程中调用 HitTest、convertToNodeSpace、ShowTooltip。
 ***************************************************************************/
void PotionBar::UpdateHover(const Vec2& world_point) {
  int hit = -1;
  HitTest(convertToNodeSpace(world_point), &hit);
  if (hit == hovered_) {
    return;
  }
  hovered_ = hit;
  if (hovered_ >= 0 && hovered_ < static_cast<int>(potions_.size())) {
    ShowTooltip(hovered_);
  } else {
    HideTooltip();
  }
}

/***************************************************************************
  函数名称：PotionBar::ShowTooltip
  功    能：显示悬浮提示。
  输入参数：index：目标索引。
  返 回 值：无。
  说    明：处理过程中调用 HideTooltip、cts::content::FindPotionInfo、Node::create。
 ***************************************************************************/
void PotionBar::ShowTooltip(int index) {
  HideTooltip();
  if (index < 0 || index >= static_cast<int>(potions_.size())) {
    return;
  }
  const auto* info =
      cts::content::FindPotionInfo(potions_[static_cast<std::size_t>(index)]);
  if (info == nullptr) {
    return;
  }
  tooltip_ = Node::create();
  tooltip_->setLocalZOrder(5000);
  const std::string text =
      std::string(info->name) + "\n" + std::string(info->effect);
  auto* label = theme::MakeWrappedLabel(text, 16.0f, 248.0f, theme::kText);
  label->setAnchorPoint(Vec2(0.0f, 1.0f));
  const float width = 272.0f;
  const float height = std::max(74.0f, label->getContentSize().height + 20.0f);
  auto* panel = DrawNode::create();
  theme::DrawPanel(panel, Rect(0.0f, -height, width, height), 8.0f,
                   theme::ToColor4F(Color3B(19, 22, 31), 0.98f),
                   theme::ToColor4F(PotionColor(info), 0.9f));
  tooltip_->addChild(panel);
  label->setPosition(12.0f, -10.0f);
  tooltip_->addChild(label);
  float x = centers_[static_cast<std::size_t>(index)].x - 12.0f;
  const float origin = convertToWorldSpace(Vec2::ZERO).x;
  x = std::clamp(x, 12.0f - origin, kDesignWidth - width - 12.0f - origin);
  const float world_y = convertToWorldSpace(Vec2::ZERO).y;
  tooltip_->setPosition(x, world_y < height + 40 ? height + 30 : -30);
  addChild(tooltip_, 5000);
}

/***************************************************************************
  函数名称：PotionBar::HideTooltip
  功    能：隐藏悬浮提示。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 tooltip_->removeFromParent。
 ***************************************************************************/
void PotionBar::HideTooltip() {
  if (tooltip_ != nullptr) {
    tooltip_->removeFromParent();
    tooltip_ = nullptr;
  }
}

/***************************************************************************
  函数名称：PotionBar::onEnter
  功    能：进入场景树时处理药水栏的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：由 Cocos2d-x 在节点进入场景树时调用。
 ***************************************************************************/
void PotionBar::onEnter() {
  Node::onEnter();
  mouse_listener_ = EventListenerMouse::create();
  mouse_listener_->onMouseMove = [this](Event* event) {
    auto* mouse = dynamic_cast<EventMouse*>(event);
    if (mouse != nullptr) {
      UpdateHover(mouse->getLocationInView());
    }
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse_listener_,
                                                               this);

  touch_listener_ = EventListenerTouchOneByOne::create();
  touch_listener_->setSwallowTouches(true);
  touch_listener_->onTouchBegan = [this](Touch* touch, Event*) {
    int index = -1;
    for (auto* node = static_cast<Node*>(this); node; node = node->getParent())
      if (!node->isVisible()) return false;
    pressed_ = -1;
    if (!HitTest(convertToNodeSpace(touch->getLocation()), &index) ||
        index < 0 || index >= static_cast<int>(potions_.size()))
      return false;
    pressed_ = index;
    return true;
  };
  touch_listener_->onTouchEnded = [this](Touch* touch, Event*) {
    int index = -1;
    if (HitTest(convertToNodeSpace(touch->getLocation()), &index) &&
        index == pressed_ && index >= 0 && use_handler_) {
      HideTooltip();
      use_handler_(static_cast<std::size_t>(index));
    }
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(touch_listener_,
                                                               this);
}

/***************************************************************************
  函数名称：PotionBar::onExit
  功    能：离开场景树时处理药水栏的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：由 Cocos2d-x 在节点退出场景树时调用。
 ***************************************************************************/
void PotionBar::onExit() {
  if (mouse_listener_ != nullptr) {
    getEventDispatcher()->removeEventListener(mouse_listener_);
    mouse_listener_ = nullptr;
  }
  if (touch_listener_ != nullptr) {
    getEventDispatcher()->removeEventListener(touch_listener_);
    touch_listener_ = nullptr;
  }
  Node::onExit();
}

}  // namespace cocosthespire
