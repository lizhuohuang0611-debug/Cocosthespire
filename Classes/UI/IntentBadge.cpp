/***************************************************************************
  文件名称：IntentBadge.cpp
  功    能：实现绘制敌人的行动意图。
  调用关系：BattleScene、ReplayPlayer 引用本文件的实现，主要使用 Art、Theme 中的声明。
  说    明：对应 IntentBadge.h 的接口，文件内辅助逻辑服务于绘制敌人的行动意图。
 ***************************************************************************/
#include "UI/Art.h"
#include "UI/IntentBadge.h"

#include <algorithm>
#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

/***************************************************************************
  类型名称：IntentStyle
  功    能：配置意图标识的显示样式。
  说    明：按意图类别匹配文字前缀和颜色。
 ***************************************************************************/
struct IntentStyle {
  const char* prefix;
  Color3B color;
};

/***************************************************************************
  函数名称：StyleOf
  功    能：取得样式的。
  输入参数：kind：本次操作的类别。
  返 回 值：意图样式。
  说    明：处理过程中调用 Color3B。
 ***************************************************************************/
IntentStyle StyleOf(IntentKind kind) {
  switch (kind) {
    case IntentKind::kAttack:
      return {"攻", Color3B(200, 90, 84)};
    case IntentKind::kDefend:
      return {"防", Color3B(70, 130, 200)};
    case IntentKind::kBuff:
      return {"强化", Color3B(150, 120, 210)};
    case IntentKind::kDebuff:
      return {"状态", Color3B(66, 113, 81)};
    case IntentKind::kSpecial:
      return {"特殊行动", Color3B(101, 82, 131)};
    case IntentKind::kUnknown:
      return {"?", Color3B(120, 126, 142)};
  }
  return {"?", Color3B(120, 126, 142)};
}

}  // namespace

/***************************************************************************
  函数名称：IntentBadge::Create
  功    能：创建意图徽章。
  输入参数：无。
  返 回 值：创建的意图徽章节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
IntentBadge* IntentBadge::Create() {
  auto* badge = new (std::nothrow) IntentBadge();
  if (badge != nullptr && badge->Init()) {
    badge->autorelease();
    return badge;
  }
  CC_SAFE_DELETE(badge);
  return nullptr;
}

/***************************************************************************
  函数名称：IntentBadge::Init
  功    能：初始化意图徽章的界面节点和交互状态。
  输入参数：无。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：处理过程中调用 Node::init、DrawNode::create、addChild。
 ***************************************************************************/
bool IntentBadge::Init() {
  if (!Node::init()) {
    return false;
  }
  background_ = DrawNode::create();
  addChild(background_);
  title_ = theme::MakeLabel("", 15.0f);
  label_ = theme::MakeLabel("", 15.0f);
  follow_up_ = theme::MakeLabel("", 14.0f, theme::kGold);
  addChild(title_, 2);
  addChild(label_, 2);
  addChild(follow_up_, 2);
  return true;
}

/***************************************************************************
  函数名称：IntentBadge::SetIntent
  功    能：设置意图。
  输入参数：intent：敌方行动意图。
  返 回 值：无。
  说    明：处理过程中调用 StyleOf、title_->setString、label_->setString。
 ***************************************************************************/
void IntentBadge::SetIntent(const IntentView& intent) {
  const IntentStyle style = StyleOf(intent.kind);
  std::string text = intent.text;
  if (text.empty() && intent.title.empty()) {
    text = style.prefix;
    if (intent.kind == IntentKind::kAttack ||
        intent.kind == IntentKind::kDefend) {
      text += " " + std::to_string(intent.value);
      if (intent.hits > 1) text += "×" + std::to_string(intent.hits);
    }
  }
  title_->setString(intent.title);
  label_->setString(text);
  label_->setAlignment(TextHAlignment::CENTER);
  follow_up_->setString(intent.follow_up);

  constexpr float max_text_width = 174.0f;
  float width = 54.0f;
  float y = 5.0f;
  // 徽章从底边向上排版，不与下方敌名重叠。预告单独着色，区别于当前效果。
  for (auto* row : {follow_up_, label_, title_}) {
    const bool visible = !row->getString().empty();
    row->setVisible(visible);
    if (!visible) continue;
    const auto size = row->getContentSize();
    const float scale =
        size.width > max_text_width ? max_text_width / size.width : 1.0f;
    row->setScale(scale);
    const float height = scale * size.height;
    row->setPosition(13, y + height * 0.5f);
    y += height;
    width = std::max(width, scale * size.width + 44.0f);
  }
  background_->clear();
  background_->removeAllChildren();
  if (auto* image =
          art::Badge(background_, 38 + static_cast<int>(intent.kind), 26))
    image->setPosition(-width * 0.5f + 16, (y + 5) * 0.5f);
  const Rect rect(-width * 0.5f, 0, width, y + 5.0f);
  theme::FillRoundRect(background_, rect, 8.0f,
                       theme::ToColor4F(style.color, 0.92f));
  theme::StrokeRoundRect(background_, rect, 8.0f,
                         theme::ToColor4F(theme::LerpColor(
                             style.color, Color3B(255, 255, 255), 0.25f)),
                         1.0f);
}

}  // namespace cocosthespire
