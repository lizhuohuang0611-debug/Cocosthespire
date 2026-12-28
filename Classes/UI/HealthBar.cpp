/***************************************************************************
  文件名称：HealthBar.cpp
  功    能：实现绘制生命及格挡数值。
  调用关系：BattleScene、MapScene、RewardScene 引用本文件的实现，
            主要使用 ArtCatalog、Theme 中的声明。
  说    明：对应 HealthBar.h 的接口，文件内辅助逻辑服务于绘制生命及格挡数值。
 ***************************************************************************/
#include "UI/ArtCatalog.h"
#include "UI/HealthBar.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {
constexpr float kBarHeight = 18.0f;
const Color3B kPoisonPreview(108, 154, 106);

/***************************************************************************
  类型名称：FillShape
  功    能：保存填充形状相关的points、数量。
  说    明：包含 points、count 字段。
 ***************************************************************************/
struct FillShape {
  // 四段圆弧各取七个点，额外预留最多四处直线切口。
  std::array<Vec2, 36> points;
  unsigned count = 0;
};

/***************************************************************************
  函数名称：RoundedFill
  功    能：取得圆角填充。
  输入参数：fill：填充颜色。
  返 回 值：填充形状。
  说    明：处理过程中调用 fill.getMaxX、fill.getMinY、fill.getMaxY。
 ***************************************************************************/
FillShape RoundedFill(const Rect& fill) {
  const float radius =
      std::min(4.5f, std::min(fill.size.width, fill.size.height) * 0.5f);
  const std::array<Vec2, 4> corners{
      {{fill.getMaxX() - radius, fill.getMinY() + radius},
       {fill.getMaxX() - radius, fill.getMaxY() - radius},
       {fill.getMinX() + radius, fill.getMaxY() - radius},
       {fill.getMinX() + radius, fill.getMinY() + radius}}};
  FillShape shape;
  for (std::size_t corner = 0; corner < corners.size(); ++corner) {
    for (int sample = 0; sample <= 6; ++sample) {
      const float angle =
          (static_cast<float>(corner) - 1.0f + sample / 6.0f) * 1.57079633f;
      shape.points[shape.count++] =
          corners[corner] + Vec2(std::cos(angle), std::sin(angle)) * radius;
    }
  }
  return shape;
}

/***************************************************************************
  函数名称：CutFill
  功    能：取得裁切填充。
  输入参数：shape：形状；limit：上限；vertical：是否标志参数；
            keep_greater：是否保留greater。
  返 回 值：填充形状。
  说    明：处理过程中调用 inside、coord。
 ***************************************************************************/
FillShape CutFill(const FillShape& shape, float limit, bool vertical,
                  bool keep_greater) {
  FillShape clipped;
  if (!shape.count) return clipped;
  const auto coord = [vertical](const Vec2& p) { return vertical ? p.x : p.y; };
  const auto inside = [=](const Vec2& p) {
    return keep_greater ? coord(p) >= limit : coord(p) <= limit;
  };
  Vec2 last = shape.points[shape.count - 1];
  for (unsigned i = 0; i < shape.count; ++i) {
    const Vec2 next = shape.points[i];
    if (inside(next) != inside(last)) {
      const float fraction =
          (limit - coord(last)) / (coord(next) - coord(last));
      clipped.points[clipped.count++] = last + (next - last) * fraction;
    }
    if (inside(next)) clipped.points[clipped.count++] = next;
    last = next;
  }
  return clipped;
}

/***************************************************************************
  函数名称：DrawFill
  功    能：抽牌填充。
  输入参数：node：当前章节的房间编号；shape：形状；color：显示颜色；gloss_alpha：数值参数。
  返 回 值：无。
  说    明：处理过程中调用 node->drawSolidPoly、theme::ToColor4F、CutFill。
 ***************************************************************************/
void DrawFill(DrawNode* node, const FillShape& shape, const Color3B& color,
              float gloss_alpha) {
  if (shape.count < 3) return;
  node->drawSolidPoly(shape.points.data(), shape.count,
                      theme::ToColor4F(color));
  const auto gloss = CutFill(CutFill(shape, kBarHeight * 0.55f, false, true),
                             kBarHeight * 0.85f, false, false);
  if (gloss.count >= 3)
    node->drawSolidPoly(gloss.points.data(), gloss.count,
                        Color4F(1, 1, 1, gloss_alpha));
}
}  // namespace

/***************************************************************************
  函数名称：HealthBar::Create
  功    能：创建生命栏。
  输入参数：width：宽度；show_text：是否显示文本。
  返 回 值：创建的生命栏节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
HealthBar* HealthBar::Create(float width, bool show_text) {
  auto* bar = new (std::nothrow) HealthBar();
  if (bar != nullptr && bar->Init(width, show_text)) {
    bar->autorelease();
    return bar;
  }
  CC_SAFE_DELETE(bar);
  return nullptr;
}

/***************************************************************************
  函数名称：HealthBar::Init
  功    能：初始化生命栏的界面节点和交互状态。
  输入参数：width：宽度；show_text：是否显示文本。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：处理过程中调用 Node::init、setContentSize、Size。
 ***************************************************************************/
bool HealthBar::Init(float width, bool show_text) {
  if (!Node::init()) {
    return false;
  }
  width_ = width;
  show_text_ = show_text;
  setContentSize(Size(width, kBarHeight));

  bar_ = DrawNode::create();
  addChild(bar_);

  text_ = theme::MakeLabel("", 14.0f, Color3B(255, 247, 232));
  text_->enableOutline(Color4B(16, 10, 9, 240), 1);
  text_->setPosition(width * 0.5f, kBarHeight * 0.5f);
  addChild(text_, 2);

  block_badge_ = DrawNode::create();
  art::Icon(block_badge_, 14, 31);
  block_badge_->setPosition(-16.0f, kBarHeight * 0.5f);
  addChild(block_badge_, 1);

  block_text_ = theme::MakeLabel("", 13.0f, Color3B(240, 246, 255));
  block_text_->enableOutline(Color4B::BLACK, 2);
  block_text_->setPosition(-16.0f, kBarHeight * 0.5f);
  addChild(block_text_, 3);

  Redraw();
  scheduleUpdate();
  return true;
}

/***************************************************************************
  函数名称：HealthBar::SetValue
  功    能：设置数值。
  输入参数：hp：当前生命值；max_hp：生命上限；animate：是否标志参数。
  返 回 值：无。
  说    明：处理过程中调用 Redraw。
 ***************************************************************************/
void HealthBar::SetValue(int hp, int max_hp, bool animate) {
  hp_ = std::max(0, hp);
  max_hp_ = std::max(1, max_hp);
  if (!animate) {
    displayed_hp_ = static_cast<float>(hp_);
  }
  Redraw();
}

/***************************************************************************
  函数名称：HealthBar::SetBlock
  功    能：设置格挡。
  输入参数：block：格挡值。
  返 回 值：无。
  说    明：处理过程中调用 Redraw。
 ***************************************************************************/
void HealthBar::SetBlock(int block) {
  if (block_ != block) {
    block_ = block;
    Redraw();
  }
}

/***************************************************************************
  函数名称：HealthBar::SetPoisonPreview
  功    能：设置中毒预览。
  输入参数：damage：本次伤害。
  返 回 值：无。
  说    明：处理过程中调用 Redraw。
 ***************************************************************************/
void HealthBar::SetPoisonPreview(int damage) {
  damage = std::max(0, damage);
  if (poison_preview_ != damage) {
    poison_preview_ = damage;
    Redraw();
  }
}

/***************************************************************************
  函数名称：HealthBar::update
  功    能：按帧更新生命栏。
  输入参数：delta：变化量。
  返 回 值：无。
  说    明：处理过程中调用 Redraw。
 ***************************************************************************/
void HealthBar::update(float delta) {
  const float target = static_cast<float>(hp_);
  if (std::abs(displayed_hp_ - target) < 0.5f) {
    if (displayed_hp_ != target) {
      displayed_hp_ = target;
      Redraw();
    }
    return;
  }
  const float speed = std::max(20.0f, std::abs(displayed_hp_ - target) * 6.0f);
  if (displayed_hp_ < target) {
    displayed_hp_ = std::min(target, displayed_hp_ + speed * delta);
  } else {
    displayed_hp_ = std::max(target, displayed_hp_ - speed * delta);
  }
  Redraw();
}

/***************************************************************************
  函数名称：HealthBar::Redraw
  功    能：重新绘制生命栏。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 bar_->clear、theme::FillRoundRect、theme::ToColor4F。
 ***************************************************************************/
void HealthBar::Redraw() {
  bar_->clear();

  const Rect outer(0, 0, width_, kBarHeight);
  theme::FillRoundRect(bar_, outer, 6.0f,
                       theme::ToColor4F(Color3B(31, 23, 23)));
  theme::StrokeRoundRect(bar_, outer, 6.0f,
                         theme::ToColor4F(Color3B(122, 99, 74)), 1.0f);

  constexpr float inset = 1.5f;
  const float inner_width = width_ - 2.0f * inset;
  const float ratio = std::clamp(displayed_hp_ / max_hp_, 0.0f, 1.0f);
  if (inner_width > 0.0f && ratio > 0.0f) {
    const auto shape_at = [&](float fill_ratio) {
      return RoundedFill(Rect(inset, inset, inner_width * fill_ratio,
                              kBarHeight - 2.0f * inset));
    };
    const float live = std::min(ratio, static_cast<float>(hp_) / max_hp_);
    const float safe = std::clamp(
        static_cast<float>(hp_ - poison_preview_) / max_hp_, 0.0f, live);
    if (poison_preview_ > 0 && live > safe) {
      // 缓动尾部不计入当前生命或预测值。
      if (ratio > live)
        DrawFill(bar_, shape_at(ratio),
                 theme::LerpColor(theme::kHp, Color3B(31, 23, 23), 0.55f),
                 0.0f);
      const auto outline = shape_at(live);
      const float split = inset + inner_width * safe;
      // 两段共用圆角轮廓，只在分界处改变颜色。
      DrawFill(bar_, CutFill(outline, split, true, true), kPoisonPreview,
               0.05f);
      if (safe > 0.0f)
        DrawFill(bar_, CutFill(outline, split, true, false), theme::kHp, 0.10f);
    } else {
      DrawFill(bar_, shape_at(ratio), theme::kHp, 0.10f);
    }
  }

  if (show_text_) {
    text_->setString(std::to_string(hp_) + "/" + std::to_string(max_hp_));
    theme::FitLabelToBox(text_, width_ - 8, kBarHeight + 1);
  }

  block_badge_->clear();
  block_badge_->setVisible(block_ > 0);
  block_text_->setVisible(block_ > 0);
  if (block_ > 0) {
    block_text_->setString(std::to_string(block_));
    theme::FitLabelToBox(block_text_, 28, 20);
  }
}

}  // namespace cocosthespire
