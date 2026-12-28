/***************************************************************************
  文件名称：RelicBar.cpp
  功    能：实现展示遗物图标和提示内容。
  调用关系：BattleScene、MapScene 引用本文件的实现，
            主要使用 ArtCatalog、Constants、RelicInfo 中的声明。
  说    明：对应 RelicBar.h 的接口，文件内辅助逻辑服务于展示遗物图标和提示内容。
 ***************************************************************************/
#include "UI/ArtCatalog.h"
#include "UI/RelicBar.h"

#include <algorithm>
#include <string>

#include "Common/Constants.h"
#include "Common/RelicInfo.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kBadgeSize = 30.0f;
constexpr float kBadgeGap = 34.0f;

}  // namespace

/***************************************************************************
  函数名称：RelicBar::Create
  功    能：创建遗物栏。
  输入参数：无。
  返 回 值：创建的遗物栏节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
RelicBar* RelicBar::Create() {
  auto* bar = new (std::nothrow) RelicBar();
  if (bar != nullptr && bar->Init()) {
    bar->autorelease();
    return bar;
  }
  CC_SAFE_DELETE(bar);
  return nullptr;
}

/***************************************************************************
  函数名称：RelicBar::Init
  功    能：初始化遗物栏的界面节点和交互状态。
  输入参数：无。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：处理过程中调用 Node::init、setAnchorPoint、Vec2。
 ***************************************************************************/
bool RelicBar::Init() {
  if (!Node::init()) {
    return false;
  }
  setAnchorPoint(Vec2(0, 0.5f));
  return true;
}

/***************************************************************************
  函数名称：RelicBar::SetRelics
  功    能：设置遗物。
  输入参数：names：名称。
  返 回 值：无。
  说    明：处理过程中调用 Rebuild。
 ***************************************************************************/
void RelicBar::SetRelics(const std::vector<std::string>& names) {
  if (relics_ == names) {
    return;
  }
  relics_ = names;
  Rebuild();
}

/***************************************************************************
  函数名称：RelicBar::Rebuild
  功    能：重建遗物栏。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 removeAllChildren、DrawNode::create、badge->setPosition。
 ***************************************************************************/
void RelicBar::Rebuild() {
  removeAllChildren();
  centers_.clear();
  tooltip_ = nullptr;
  hovered_ = -1;

  for (std::size_t i = 0; i < relics_.size(); ++i) {
    const float x = kBadgeSize * 0.5f + static_cast<float>(i) * kBadgeGap;
    centers_.emplace_back(x, 0.0f);

    auto* badge = DrawNode::create();
    badge->setPosition(x, 0);
    const Rect rect(-kBadgeSize * 0.5f, -kBadgeSize * 0.5f, kBadgeSize,
                    kBadgeSize);
    theme::FillRoundRect(badge,
                         Rect(rect.origin.x + 1.0f, rect.origin.y - 2.0f,
                              rect.size.width, rect.size.height),
                         7.0f, Color4F(0, 0, 0, 0.26f));
    theme::FillRoundRect(badge, rect, 7.0f,
                         theme::ToColor4F(Color3B(36, 43, 61)));
    theme::StrokeRoundRect(badge, rect, 7.0f,
                           theme::ToColor4F(theme::kGold, 0.8f), 1.5f);
    art::Relic(badge, relics_[i], kBadgeSize);
    addChild(badge);
  }
}

/***************************************************************************
  函数名称：RelicBar::UpdateHover
  功    能：更新悬停。
  输入参数：world_point：世界坐标系中的位置。
  返 回 值：无。
  说    明：处理过程中调用 convertToNodeSpace、ShowTooltip、HideTooltip。
 ***************************************************************************/
void RelicBar::UpdateHover(const Vec2& world_point) {
  const Vec2 local = convertToNodeSpace(world_point);
  int hit = -1;
  for (std::size_t i = 0; i < centers_.size(); ++i) {
    if (std::abs(local.x - centers_[i].x) <= kBadgeSize * 0.5f &&
        std::abs(local.y - centers_[i].y) <= kBadgeSize * 0.5f) {
      hit = static_cast<int>(i);
      break;
    }
  }
  if (hit == hovered_) {
    return;
  }
  hovered_ = hit;
  if (hovered_ >= 0) {
    ShowTooltip(hovered_);
  } else {
    HideTooltip();
  }
}

/***************************************************************************
  函数名称：RelicBar::ShowTooltip
  功    能：显示悬浮提示。
  输入参数：index：目标索引。
  返 回 值：无。
  说    明：处理过程中调用 HideTooltip、RelicDescription、Node::create。
 ***************************************************************************/
void RelicBar::ShowTooltip(int index) {
  HideTooltip();
  if (index < 0 || index >= static_cast<int>(relics_.size())) {
    return;
  }
  const std::string& name = relics_[static_cast<std::size_t>(index)];
  const std::string& description = RelicDescription(name);
  const std::string text =
      name + "\n" + (description.empty() ? "（暂无说明）" : description);

  tooltip_ = Node::create();
  tooltip_->setLocalZOrder(5000);
  auto* label = theme::MakeWrappedLabel(text, 14.0f, 260.0f, theme::kText);
  label->setAnchorPoint(Vec2(0, 1));
  const float width = std::max(200.0f, label->getContentSize().width + 24.0f);
  const float height = label->getContentSize().height + 20.0f;
  auto* panel = DrawNode::create();
  Rect rect(0, -height, width, height);
  theme::DrawPanel(panel, rect, 8.0f,
                   theme::ToColor4F(Color3B(20, 22, 30), 0.97f),
                   theme::ToColor4F(theme::kGold, 0.7f));
  tooltip_->addChild(panel);
  label->setPosition(12.0f, -10.0f);
  tooltip_->addChild(label);

  // 放在徽章下方，避免超出屏幕右侧。
  float x = centers_[static_cast<std::size_t>(index)].x - 12.0f;
  const float max_x = kDesignWidth - width - 10.0f;
  x = std::min(x, max_x);
  tooltip_->setPosition(x, -kBadgeSize * 0.5f - 4.0f);
  addChild(tooltip_, 5000);
}

/***************************************************************************
  函数名称：RelicBar::HideTooltip
  功    能：隐藏悬浮提示。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 tooltip_->removeFromParent。
 ***************************************************************************/
void RelicBar::HideTooltip() {
  if (tooltip_ != nullptr) {
    tooltip_->removeFromParent();
    tooltip_ = nullptr;
  }
}

/***************************************************************************
  函数名称：RelicBar::onEnter
  功    能：进入场景树时处理遗物栏的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：由 Cocos2d-x 在节点进入场景树时调用。
 ***************************************************************************/
void RelicBar::onEnter() {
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
}

/***************************************************************************
  函数名称：RelicBar::onExit
  功    能：离开场景树时处理遗物栏的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：由 Cocos2d-x 在节点退出场景树时调用。
 ***************************************************************************/
void RelicBar::onExit() {
  if (mouse_listener_ != nullptr) {
    getEventDispatcher()->removeEventListener(mouse_listener_);
    mouse_listener_ = nullptr;
  }
  Node::onExit();
}

}  // namespace cocosthespire
