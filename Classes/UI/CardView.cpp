/***************************************************************************
  文件名称：CardView.cpp
  功    能：实现绘制单张卡牌并播放交互反馈。
  调用关系：调用 Cocos2d-x 节点、精灵、富文本和动作接口实现牌面展示。
  说    明：卡牌移动时同时调整位置、缩放及旋转，弃牌动画结束后移除节点。
 ***************************************************************************/
#include "UI/CardView.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#include "UI/Theme.h"
#include "UI/ArtCatalog.h"
#include "ui/UIRichText.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

/***************************************************************************
  函数名称：RarityName
  功    能：取得稀有度名称。
  输入参数：rarity：稀有度。
  返 回 值：稀有度名称对应的文本指针。
  说    明：用于界面控件中的绘制单张卡牌并播放交互反馈。
 ***************************************************************************/
const char* RarityName(CardRarity rarity) {
  switch (rarity) {
    case CardRarity::kBasic:
      return "基础";
    case CardRarity::kCommon:
      return "普通";
    case CardRarity::kUncommon:
      return "罕见";
    case CardRarity::kRare:
      return "稀有";
    case CardRarity::kAncient:
      return "先古";
    case CardRarity::kSpecial:
      return "特殊";
  }
  return "普通";
}

/***************************************************************************
  函数名称：TypeAndRarity
  功    能：取得类型与稀有度。
  输入参数：data：卡牌的显示数据。
  返 回 值：类型与稀有度对应的文本。
  说    明：处理过程中调用 ToDisplayName、RarityName。
 ***************************************************************************/
std::string TypeAndRarity(const CardViewData& data) {
  return std::string(ToDisplayName(data.type)) + " · " +
         RarityName(data.rarity);
}

/***************************************************************************
  函数名称：FitLabel
  功    能：适配标签。
  输入参数：label：待更新的标签；width：宽度；height：高度。
  返 回 值：无。
  说    明：处理过程中调用 label->getContentSize、label->setScale。
 ***************************************************************************/
void FitLabel(Label* label, float width, float height) {
  const auto size = label->getContentSize();
  float scale = 1.0f;
  if (size.width > width) scale = width / size.width;
  if (size.height * scale > height) scale = height / size.height;
  label->setScale(scale);
}

/***************************************************************************
  类型名称：NumberReplacement
  功    能：保存编号替代项相关的开始、长度、文本。
  说    明：包含 start、length、text、color 字段。
 ***************************************************************************/
struct NumberReplacement {
  std::size_t start = 0;
  std::size_t length = 0;
  std::string text;
  Color3B color;
};

/***************************************************************************
  函数名称：NumberColor
  功    能：取得编号颜色。
  输入参数：higher：是否标志参数。
  返 回 值：颜色3B。
  说    明：处理过程中调用 Color3B。
 ***************************************************************************/
Color3B NumberColor(bool higher) {
  return higher ? Color3B(118, 220, 140) : Color3B(240, 110, 110);
}

/***************************************************************************
  函数名称：CollectNumberReplacement
  功    能：收集编号替代项。
  输入参数：description：描述；base：修正前的基础值；current：当前记录；suffix：文本参数；
            out：接收编号替代项列表的输出位置，通过引用传入。
  返 回 值：无。
  说    明：处理过程中调用 NumberColor。
 ***************************************************************************/
void CollectNumberReplacement(const std::string& description, int base,
                              int current, const char* suffix,
                              std::vector<NumberReplacement>& out) {
  if (base <= 0 || current == base) {
    return;
  }
  const std::string base_text = std::to_string(base);
  const std::string pattern = base_text + suffix;
  const Color3B color = NumberColor(current > base);
  std::size_t pos = 0;
  while ((pos = description.find(pattern, pos)) != std::string::npos) {
    const bool preceded_by_digit =
        pos > 0 &&
        std::isdigit(static_cast<unsigned char>(description[pos - 1]));
    if (!preceded_by_digit) {
      out.push_back(NumberReplacement{pos, base_text.size(),
                                      std::to_string(current), color});
    }
    pos += pattern.size();
  }
}

}  // namespace

/***************************************************************************
  函数名称：CardView::Create
  功    能：创建单张卡牌节点。
  输入参数：data：卡牌的显示数据。
  返 回 值：自动释放的卡牌节点，分配或初始化失败时返回 nullptr。
  说    明：成功时调用 autorelease，父节点负责后续持有。
 ***************************************************************************/
CardView* CardView::Create(const CardViewData& data) {
  auto* view = new (std::nothrow) CardView();
  if (view != nullptr && view->Init(data)) {
    view->autorelease();
    return view;
  }
  CC_SAFE_DELETE(view);
  return nullptr;
}

/***************************************************************************
  函数名称：CardView::Init
  功    能：初始化卡面与子节点。
  输入参数：data：卡牌的显示数据。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：先初始化 Node，再建立卡面及文本控件。
 ***************************************************************************/
bool CardView::Init(const CardViewData& data) {
  if (!Node::init()) {
    return false;
  }
  data_ = data;
  setContentSize(Size(kCardWidth, kCardHeight));
  // 卡面以本地原点为中心绘制，锚点用 (0,0) 才能让 setPosition 落在卡牌中心，
  // 与 HandLayout 以 position 为中心的命中检测保持一致。
  setAnchorPoint(Vec2::ZERO);
  setCascadeOpacityEnabled(true);

  frame_ = art::Tile(this, "frame", 0, 1, 1, kCardWidth, kCardHeight, 1);
  nameplate_ = art::Plaque(this, 146, 34);
  if (auto* orb = art::Icon(this, 11, 38, 3)) orb->setPosition(-55, 81);
  auto* listener = EventListenerMouse::create();
  listener->onMouseMove = [this](Event* event) {
    if (hand_hover_) return;
    const auto point = static_cast<EventMouse*>(event)->getLocationInView();
    const bool inside =
        isVisible() &&
        Rect(-75, -104, 150, 208).containsPoint(convertToNodeSpace(point));
    if (inspecting_ == inside) return;
    inspecting_ = inside;
    RefreshDetails();
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, this);

  name_label_ = theme::MakeCardLabel(data.name, 16.0f);
  name_label_->setPosition(10, 72);
  addChild(name_label_, 2);

  cost_label_ = theme::MakeCardLabel(data.CostLabel(), 20.0f, theme::kText);
  cost_label_->setPosition(-55, 81);
  cost_label_->enableOutline(Color4B::BLACK, 2);
  addChild(cost_label_, 4);

  infection_badge_ = DrawNode::create();
  addChild(infection_badge_, 3);
  infection_label_ = theme::MakeCardLabel("", 10.0f, theme::kText);
  infection_label_->setPosition(-55, 54);
  addChild(infection_label_, 4);

  type_label_ =
      theme::MakeCardLabel(TypeAndRarity(data), 12.0f, theme::kTextDim);
  type_label_->setPosition(0, -90);
  addChild(type_label_, 2);

  instance_label_ = theme::MakeCardLabel("", 12.0f, Color3B(226, 255, 162));
  instance_label_->setPosition(0, 54);
  addChild(instance_label_, 3);
  instance_extra_label_ =
      theme::MakeCardLabel("", 12.0f, Color3B(226, 255, 162));
  instance_extra_label_->setPosition(0, 41);
  addChild(instance_extra_label_, 3);

  // 力量、虚弱、敏捷、脆弱等修正后的伤害/格挡数字显示在卡面说明中。
  damage_label_ = theme::MakeCardLabel("", 14.0f, theme::kPoison);
  damage_label_->setPosition(0, -72);
  damage_label_->setVisible(false);
  addChild(damage_label_, 3);

  BuildDescriptionText();
  Redraw();
  return true;
}

/***************************************************************************
  函数名称：CardView::SetData
  功    能：更新当前卡面的显示数据。
  输入参数：data：卡牌的显示数据。
  返 回 值：无。
  说    明：重置查看状态和伤害预览，再更新牌面。
 ***************************************************************************/
void CardView::SetData(const CardViewData& data) {
  inspecting_ = false;
  data_ = data;
  attack_preview_.reset();
  cost_label_->setString(data.CostLabel());
  type_label_->setString(TypeAndRarity(data));
  BuildDescriptionText();
  Redraw();
}

/***************************************************************************
  函数名称：CardView::SetAttackPreview
  功    能：更新临时攻击伤害预览。
  输入参数：damage：预览伤害值，空值表示使用原伤害。
  返 回 值：无。
  说    明：预览为空时使用原始伤害值，显示值改变时重建说明。
 ***************************************************************************/
void CardView::SetAttackPreview(std::optional<int> damage) {
  const int previous = attack_preview_.value_or(data_.damage);
  attack_preview_ = damage;
  if (previous != attack_preview_.value_or(data_.damage)) {
    BuildDescriptionText();
  }
}

/***************************************************************************
  函数名称：CardView::BuildDescriptionText
  功    能：组装描述文本区域的控件。
  输入参数：无。
  返 回 值：无。
  说    明：先从节点树中移除旧的富文本控件。
 ***************************************************************************/
void CardView::BuildDescriptionText() {
  if (description_text_ != nullptr) {
    description_text_->removeFromParent();
    description_text_ = nullptr;
  }

  const Color3B base_color =
      data_.playable ? Color3B(246, 237, 216) : Color3B(205, 197, 183);
  std::vector<NumberReplacement> replacements;
  CollectNumberReplacement(data_.description, data_.base_damage,
                           attack_preview_.value_or(data_.damage), "点伤害",
                           replacements);
  CollectNumberReplacement(data_.description, data_.base_block, data_.block,
                           "点格挡", replacements);
  std::sort(replacements.begin(), replacements.end(),
            [](const NumberReplacement& a, const NumberReplacement& b) {
              return a.start < b.start;
            });
  std::vector<NumberReplacement> unique;
  for (const auto& replacement : replacements) {
    if (unique.empty() ||
        replacement.start >= unique.back().start + unique.back().length) {
      unique.push_back(replacement);
    }
  }

  description_text_ = ui::RichText::create();
  description_text_->setFontFace(theme::kCardFont);
  description_text_->setFontSize(13.0f);
  description_text_->setFontColor("#DEE2EE");
  // RichText 继承 Widget，默认 ignoreContentAdaptWithSize(true)，
  // 不关闭的话 formatText 会走不换行分支，长描述会全部挤在一行。
  description_text_->ignoreContentAdaptWithSize(false);
  description_text_->setContentSize(Size(122.0f, 0.0f));
  description_text_->setWrapMode(ui::RichText::WrapMode::WRAP_PER_CHAR);
  description_text_->setHorizontalAlignment(
      ui::RichText::HorizontalAlignment::CENTER);
  description_text_->setAnchorPoint(Vec2(0.5f, 1.0f));
  const float badge_offset =
      data_.InstanceTags(false).size() > 3 ? 12.0f : 0.0f;
  description_text_->setPosition(Vec2(0.0f, 40.0f - badge_offset));

  const auto add_span = [this](const std::string& text, const Color3B& color) {
    if (text.empty()) {
      return;
    }
    description_text_->pushBackElement(ui::RichElementText::create(
        1, color, 255, text, theme::kCardFont, 13.0f));
  };

  std::size_t cursor = 0;
  for (const auto& replacement : unique) {
    if (replacement.start > cursor) {
      add_span(data_.description.substr(cursor, replacement.start - cursor),
               base_color);
    }
    add_span(replacement.text, replacement.color);
    cursor = replacement.start + replacement.length;
  }
  if (cursor < data_.description.size()) {
    add_span(data_.description.substr(cursor), base_color);
  }

  description_text_->formatText();
  const bool show_reason = !data_.blocked_reason.empty() && !data_.unplayable;
  const float available = (show_reason ? 100.0f : 118.0f) - badge_offset;
  const auto size = description_text_->getContentSize();
  float scale = 1.0f;
  if (size.width > 122.0f) {
    scale = 122.0f / size.width;
  }
  if (size.height * scale > available) {
    scale = available / size.height;
  }
  description_text_->setScale(scale);
  addChild(description_text_, 2);
  description_text_->setVisible(hovered_ || inspecting_ || targeting_);
}

/***************************************************************************
  函数名称：CardView::Redraw
  功    能：重新绘制卡牌控件。
  输入参数：无。
  返 回 值：无。
  说    明：插画槽位变化时移除旧素材，避免复用错误的图像。
 ***************************************************************************/
void CardView::Redraw() {
  const int slot = art::CardSlot(data_);
  if (illustration_ && illustration_->getTag() != slot) {
    illustration_->removeFromParent();
    illustration_ = nullptr;
  }
  if (!illustration_) {
    if (slot < 0)
      illustration_ = art::Icon(this, 8, kCardWidth, -1);
    else if (slot >= 325)
      illustration_ =
          art::Tile(this, "cooperative", slot - 325, 3, 2, 146, 204, -1);
    else if (slot >= 300)
      illustration_ =
          art::Tile(this, "cards12", slot - 300, 4, 3, 146, 204, -1);
    else
      illustration_ = art::Tile(this, "cards" + std::to_string(slot / 25),
                                slot % 25, 5, 5, 146, 204, -1);
    if (illustration_) illustration_->setTag(slot);
  }
  theme::SetLabelColor(cost_label_, (data_.playable || !hand_hover_)
                                        ? theme::kText
                                        : Color3B(255, 162, 146));
  theme::SetLabelColor(name_label_,
                       data_.upgraded ? theme::kGold : theme::kText);
  name_label_->setString(data_.upgraded ? data_.name + "+" : data_.name);

  FitLabel(name_label_, 98.0f, 30.0f);
  FitLabel(cost_label_, 26.0f, 22.0f);

  // 展开详情时单独显示感染计数。
  const bool infected = data_.infection > 0;
  infection_badge_->clear();
  infection_label_->setVisible(infected);
  if (infected) {
    theme::FillRoundRect(infection_badge_, Rect(-73, 46, 36, 16), 7.0f,
                         theme::ToColor4F(Color3B(81, 43, 113), 0.97f));
    infection_label_->setString("感染" + std::to_string(data_.infection));
    FitLabel(infection_label_, 32.0f, 12.0f);
  }
  const auto tags = data_.InstanceTags(false);
  const auto split = tags.size() > 3 ? (tags.size() + 1) / 2 : tags.size();
  const auto set_tags = [&](Label* label, std::size_t start, std::size_t end) {
    std::string text;
    for (auto i = start; i < end; ++i) {
      if (!text.empty()) text += " · ";
      text += tags[i];
    }
    label->setString(text);
    if (!text.empty()) {
      label->setPositionX(infected ? 13.0f : 0.0f);
      FitLabel(label, infected ? 96.0f : 122.0f, 13.0f);
    }
  };
  set_tags(instance_label_, 0, split);
  set_tags(instance_extra_label_, split, tags.size());

  const bool show_reason = !data_.blocked_reason.empty() && !data_.unplayable;
  damage_label_->setVisible(show_reason);
  if (show_reason) {
    theme::SetLabelColor(damage_label_, Color3B(255, 160, 140));
    damage_label_->setString(data_.blocked_reason);
    FitLabel(damage_label_, 122.0f, 16.0f);
  }
  RefreshDetails();
}

/***************************************************************************
  函数名称：CardView::RefreshDetails
  功    能：根据交互状态切换牌面详情。
  输入参数：无。
  返 回 值：无。
  说    明：悬停、查看或瞄准时使用展开布局。
 ***************************************************************************/
void CardView::RefreshDetails() {
  const bool details = hovered_ || inspecting_ || targeting_;
  if (nameplate_) {
    nameplate_->setPosition(details ? 16 : 0, details ? 81 : -77);
    nameplate_->setScaleX((details ? 110.f : 146.f) /
                          nameplate_->getContentSize().width);
  }
  name_label_->setPosition(details ? 16 : 0, details ? 81 : -77);
  if (illustration_) {
    const int value =
        details ? 39 : (data_.playable || !hand_hover_ ? 255 : 156);
    illustration_->setColor(Color3B(value, value, value));
  }
  if (frame_)
    frame_->setColor(details ? Color3B(205, 196, 180) : Color3B(174, 164, 148));
  type_label_->setVisible(details);
  description_text_->setVisible(details);
  infection_badge_->setVisible(details && data_.infection > 0);
  infection_label_->setVisible(details && data_.infection > 0);
  instance_label_->setVisible(details && !instance_label_->getString().empty());
  instance_extra_label_->setVisible(
      details && !instance_extra_label_->getString().empty());
  damage_label_->setVisible(details && !data_.blocked_reason.empty() &&
                            !data_.unplayable);
}

/***************************************************************************
  函数名称：CardView::SetBasePosition
  功    能：保存手牌布局提供的基础位置和朝向。
  输入参数：position：目标位置；rotation：旋转角度，单位为度；animated：是否使用动画过渡。
  返 回 值：无。
  说    明：拖动或瞄准期间保留交互位置。
 ***************************************************************************/
void CardView::SetBasePosition(const Vec2& position, float rotation,
                               bool animated) {
  base_position_ = position;
  base_rotation_ = rotation;
  if (!dragging_ && !targeting_) {
    ApplyTransform(animated);
  }
}

/***************************************************************************
  函数名称：CardView::PlayDrawAnimation
  功    能：播放卡牌飞入手牌的动画。
  输入参数：target：动画移动的目标坐标；rotation：旋转角度，单位为度；delay：启动前的延迟时间，单位为秒。
  返 回 值：无。
  说    明：位置、缩放和旋转并行变化，拖动或瞄准状态下跳过飞入动画。
 ***************************************************************************/
void CardView::PlayDrawAnimation(const Vec2& target, float rotation,
                                 float delay) {
  base_position_ = target;
  base_rotation_ = rotation;
  if (dragging_ || targeting_) {
    ApplyTransform(false);
    return;
  }
  stopAllActions();
  constexpr float kDuration = 0.22f;
  auto* motion =
      Spawn::create(EaseOut::create(MoveTo::create(kDuration, target), 2.0f),
                    EaseOut::create(ScaleTo::create(kDuration, 1.0f), 2.0f),
                    RotateTo::create(kDuration, rotation), nullptr);
  if (delay > 0.0f) {
    runAction(Sequence::create(DelayTime::create(delay), motion, nullptr));
  } else {
    runAction(motion);
  }
}

/***************************************************************************
  函数名称：CardView::SetHovered
  功    能：设置卡牌悬停状态。
  输入参数：hovered：是否悬停中。
  返 回 值：无。
  说    明：状态相同时直接返回。
 ***************************************************************************/
void CardView::SetHovered(bool hovered) {
  if (hovered_ == hovered) {
    return;
  }
  hovered_ = hovered;
  RefreshDetails();
  if (!dragging_ && !targeting_) {
    ApplyTransform(true);
  }
  if (hovered) {
    setLocalZOrder(500);
  }
}

/***************************************************************************
  函数名称：CardView::SetDragging
  功    能：设置卡牌拖动状态。
  输入参数：dragging：是否拖动中。
  返 回 值：无。
  说    明：状态相同时直接返回。
 ***************************************************************************/
void CardView::SetDragging(bool dragging) {
  if (dragging_ == dragging) {
    return;
  }
  dragging_ = dragging;
  if (dragging) {
    stopAllActions();
    setScale(1.0f);
    setRotation(0);
    setLocalZOrder(900);
  } else {
    setLocalZOrder(0);
    ApplyTransform(true);
  }
}

/***************************************************************************
  函数名称：CardView::SetTargeting
  功    能：设置卡牌瞄准状态。
  输入参数：targeting：是否瞄准。
  返 回 值：无。
  说    明：状态相同时直接返回。
 ***************************************************************************/
void CardView::SetTargeting(bool targeting) {
  if (targeting_ == targeting) {
    return;
  }
  targeting_ = targeting;
  if (targeting) {
    hovered_ = false;
    dragging_ = false;
    stopAllActions();
    setPosition(base_position_);
    setScale(1.0f);
    setRotation(base_rotation_);
    setLocalZOrder(900);
  } else {
    setLocalZOrder(0);
    ApplyTransform(true);
  }
  Redraw();
}

/***************************************************************************
  函数名称：CardView::SetDimmed
  功    能：设置卡牌的变暗标记。
  输入参数：dimmed：是否变暗。
  返 回 值：无。
  说    明：状态相同时直接返回。
 ***************************************************************************/
void CardView::SetDimmed(bool dimmed) {
  if (dimmed_ == dimmed) {
    return;
  }
  dimmed_ = dimmed;
  setOpacity(dimmed ? 150 : 255);
  Redraw();
}

/***************************************************************************
  函数名称：CardView::ApplyTransform
  功    能：根据当前交互状态更新位置、缩放及角度。
  输入参数：animated：是否使用动画过渡。
  返 回 值：无。
  说    明：瞄准时保留现有变换，悬停时上移并放大。
 ***************************************************************************/
void CardView::ApplyTransform(bool animated) {
  if (targeting_) {
    return;
  }
  Vec2 target = base_position_;
  float target_scale = 1.0f;
  float target_rotation = base_rotation_;
  if (hovered_) {
    target.y += 30.0f;
    target_scale = 1.08f;
    target_rotation = 0.0f;
  }

  stopAllActions();
  if (animated) {
    runAction(
        Spawn::create(EaseBackOut::create(MoveTo::create(0.12f, target)),
                      EaseBackOut::create(ScaleTo::create(0.12f, target_scale)),
                      RotateTo::create(0.12f, target_rotation), nullptr));
  } else {
    setPosition(target);
    setScale(target_scale);
    setRotation(target_rotation);
  }
}

/***************************************************************************
  函数名称：CardView::ShakeReject
  功    能：播放出牌被拒绝时的抖动反馈。
  输入参数：无。
  返 回 值：无。
  说    明：停止之前的动作，围绕原位置短距离移动。
 ***************************************************************************/
void CardView::ShakeReject() {
  stopAllActions();
  const Vec2 origin = getPosition();
  runAction(Sequence::create(MoveTo::create(0.04f, origin + Vec2(-7, 0)),
                             MoveTo::create(0.04f, origin + Vec2(7, 0)),
                             MoveTo::create(0.04f, origin + Vec2(-5, 0)),
                             MoveTo::create(0.04f, origin + Vec2(5, 0)),
                             MoveTo::create(0.06f, origin), nullptr));
}

/***************************************************************************
  函数名称：CardView::PlayToDiscard
  功    能：播放卡牌移至弃牌堆的动画。
  输入参数：target：动画移动的目标坐标；done：动画完成后调用的回调；delay：启动前的延迟时间，单位为秒。
  返 回 值：无。
  说    明：移动、缩小和淡出并行执行，完成回调在移除节点之前调用。
 ***************************************************************************/
void CardView::PlayToDiscard(const Vec2& target,
                             const std::function<void()>& done, float delay) {
  stopAllActions();
  setLocalZOrder(1000);
  auto* finish =
      Sequence::create(Spawn::create(MoveTo::create(0.22f, target),
                                     ScaleTo::create(0.22f, 0.45f),
                                     FadeOut::create(0.22f), nullptr),
                       CallFunc::create([this, done]() {
                         if (done) {
                           done();
                         }
                       }),
                       RemoveSelf::create(), nullptr);
  if (delay > 0.0f) {
    runAction(Sequence::create(DelayTime::create(delay), finish, nullptr));
  } else {
    runAction(finish);
  }
}

}  // namespace cocosthespire
