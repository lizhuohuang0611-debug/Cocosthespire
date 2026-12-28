/***************************************************************************
  文件名称：BattleLogView.cpp
  功    能：实现展示战斗事件日志。
  调用关系：BattleScene 引用本文件的实现，主要使用 Theme 中的声明。
  说    明：对应 BattleLogView.h 的接口，文件内辅助逻辑服务于展示战斗事件日志。
 ***************************************************************************/
#include "UI/BattleLogView.h"

#include <algorithm>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kPanelWidth = 330.0f;
constexpr float kPanelHeight = 392.0f;
constexpr int kMaxLines = 400;
constexpr float kLineGap = 6.0f;
constexpr float kTopPadding = 52.0f;
constexpr float kBottomPadding = 28.0f;

}  // namespace

/***************************************************************************
  函数名称：BattleLogView::Create
  功    能：创建战斗日志视图。
  输入参数：无。
  返 回 值：创建的战斗日志视图节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
BattleLogView* BattleLogView::Create() {
  auto* view = new (std::nothrow) BattleLogView();
  if (view != nullptr && view->Init()) {
    view->autorelease();
    return view;
  }
  CC_SAFE_DELETE(view);
  return nullptr;
}

/***************************************************************************
  函数名称：BattleLogView::Init
  功    能：初始化战斗日志视图的界面节点和交互状态。
  输入参数：无。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：处理过程中调用 Node::init、setContentSize、Size。
 ***************************************************************************/
bool BattleLogView::Init() {
  if (!Node::init()) {
    return false;
  }
  setContentSize(Size(kPanelWidth, kPanelHeight));
  setAnchorPoint(Vec2(0.0f, 0.0f));

  panel_ = DrawNode::create();
  addChild(panel_);
  const Rect rect(0, 0, kPanelWidth, kPanelHeight);
  theme::DrawPanel(panel_, rect, 10.0f,
                   theme::ToColor4F(Color3B(24, 27, 37), 0.96f),
                   theme::ToColor4F(Color3B(64, 70, 92)));

  title_ = theme::MakeLabel("战斗历史", 15.0f, theme::kTextDim);
  title_->setAnchorPoint(Vec2(0, 0.5f));
  title_->setPosition(16.0f, kPanelHeight - 22.0f);
  addChild(title_, 2);

  line_container_ = Node::create();
  addChild(line_container_, 2);

  auto* hint = theme::MakeLabel("滚轮翻看更早记录", 11.0f, theme::kTextDim);
  hint->setAnchorPoint(Vec2(0.5f, 0.0f));
  hint->setPosition(kPanelWidth * 0.5f, 9.0f);
  addChild(hint, 2);

  auto* wheel = EventListenerMouse::create();
  wheel->onMouseScroll = [this](Event* event) {
    if (!open_) {
      return;
    }
    auto* mouse = dynamic_cast<EventMouse*>(event);
    if (mouse == nullptr) {
      return;
    }
    const Vec2 point = convertToNodeSpace(mouse->getLocation());
    if (point.x < 0.0f || point.x > kPanelWidth || point.y < 0.0f ||
        point.y > kPanelHeight) {
      return;
    }
    const float delta = mouse->getScrollY();
    if (delta > 0.0f) {
      scroll_lines_ += 3;
    } else if (delta < 0.0f) {
      scroll_lines_ = std::max(0, scroll_lines_ - 3);
    }
    scroll_lines_ = std::min(scroll_lines_,
                             std::max(0, static_cast<int>(lines_.size()) - 1));
    Rebuild();
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(wheel, this);
  return true;
}

/***************************************************************************
  函数名称：BattleLogView::AddLine
  功    能：添加行。
  输入参数：text：待处理的文本；color：显示颜色。
  返 回 值：无。
  说    明：处理过程中调用 Rebuild。
 ***************************************************************************/
void BattleLogView::AddLine(const std::string& text, const Color3B& color) {
  lines_.emplace_back(text, color);
  if (static_cast<int>(lines_.size()) > kMaxLines) {
    lines_.erase(lines_.begin());
  }
  if (scroll_lines_ > 0) {
    // 玩家正在翻看旧记录时，新记录不应把当前视野顶走。
    ++scroll_lines_;
  }
  scroll_lines_ =
      std::min(scroll_lines_, std::max(0, static_cast<int>(lines_.size()) - 1));
  Rebuild();
}

/***************************************************************************
  函数名称：BattleLogView::Clear
  功    能：清空战斗日志视图。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Rebuild。
 ***************************************************************************/
void BattleLogView::Clear() {
  lines_.clear();
  scroll_lines_ = 0;
  Rebuild();
}

/***************************************************************************
  函数名称：BattleLogView::Rebuild
  功    能：重建战斗日志视图。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 line_container_->removeAllChildren、title_->setString、theme::MakeWrappedLabel。
 ***************************************************************************/
void BattleLogView::Rebuild() {
  line_container_->removeAllChildren();
  title_->setString("战斗历史  " + std::to_string(lines_.size()) + " 条");
  float y = kPanelHeight - kTopPadding;
  int skipped = 0;
  for (int i = static_cast<int>(lines_.size()) - 1; i >= 0; --i) {
    if (skipped < scroll_lines_) {
      ++skipped;
      continue;
    }
    auto* label = theme::MakeWrappedLabel(
        lines_[static_cast<std::size_t>(i)].first, 12.0f, kPanelWidth - 32.0f,
        lines_[static_cast<std::size_t>(i)].second);
    label->setAnchorPoint(Vec2(0, 1));
    const float height = label->getContentSize().height;
    if (y - height < kBottomPadding) {
      label->removeFromParent();
      break;
    }
    label->setPosition(16.0f, y);
    line_container_->addChild(label);
    y -= height + kLineGap;
  }
}

/***************************************************************************
  函数名称：BattleLogView::Toggle
  功    能：切换战斗日志视图。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 stopAllActions、runAction、MoveBy::create。
 ***************************************************************************/
void BattleLogView::Toggle() {
  open_ = !open_;
  stopAllActions();
  runAction(
      MoveBy::create(0.18f, Vec2(open_ ? -kPanelWidth : kPanelWidth, 0.0f)));
}

}  // namespace cocosthespire
