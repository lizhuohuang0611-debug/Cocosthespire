/***************************************************************************
  文件名称：StatusRow.cpp
  功    能：实现排列状态图标和层数提示。
  调用关系：BattleScene、ReplayPlayer 引用本文件的实现，
            主要使用 Art、Constants、CardDescriptions 中的声明。
  说    明：对应 StatusRow.h 的接口，文件内辅助逻辑服务于排列状态图标和层数提示。
 ***************************************************************************/
#include "UI/Art.h"
#include "UI/StatusRow.h"

#include <algorithm>
#include <string>

#include "Common/Constants.h"
#include "Content/CardDescriptions.h"
#include "Core/Contracts/StatusIds.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kBadgeHeight = 24.0f;
constexpr float kBadgeGap = 6.0f;
constexpr float kRowGap = 4.0f;
constexpr int kAbilityRowsPerPage =
    2;  // 玩家栏的下方是手牌，长列表用滚轮翻页。

/***************************************************************************
  函数名称：ColorOf
  功    能：取得颜色的。
  输入参数：type：要处理的类别。
  返 回 值：颜色3B。
  说    明：处理过程中调用 Color3B。
 ***************************************************************************/
Color3B ColorOf(StatusType type) {
  switch (type) {
    case StatusType::kStrength:
      return Color3B(198, 96, 80);
    case StatusType::kDexterity:
      return Color3B(96, 180, 120);
    case StatusType::kVulnerable:
      return Color3B(206, 140, 70);
    case StatusType::kWeak:
      return Color3B(150, 120, 200);
    case StatusType::kPoison:
      return Color3B(96, 176, 88);
    case StatusType::kThorns:
      return Color3B(140, 148, 168);
    case StatusType::kFrail:
      return Color3B(164, 132, 110);
    case StatusType::kArtifact:
      return Color3B(210, 190, 110);
    case StatusType::kTemporaryStrength:
      return Color3B(220, 128, 100);
    case StatusType::kFocus:
      return Color3B(100, 170, 200);
    case StatusType::kRend:
      return Color3B(190, 80, 100);
    case StatusType::kTemporaryDexterity:
      return Color3B(110, 190, 140);
    case StatusType::kFan:
    case StatusType::kRandomAim:
    case StatusType::kPlating:
      return Color3B(83, 138, 186);
    case StatusType::kPetrify:
      return Color3B(130, 125, 147);
    case StatusType::kCardIntangible:
    case StatusType::kIntangible:
      return Color3B(150, 200, 220);
    case StatusType::kReplay:
    case StatusType::kHearing:
    case StatusType::kRitual:
      return Color3B(210, 170, 90);
    case StatusType::kRegeneration:
      return Color3B(48, 111, 77);
    case StatusType::kBarricade:
      return Color3B(50, 92, 133);
    case StatusType::kCrown:
      return Color3B(129, 94, 33);
    case StatusType::kRage:
      return Color3B(147, 59, 49);
    case StatusType::kStaggered:
    case StatusType::kSleeping:
    case StatusType::kDormant:
      return Color3B(97, 74, 138);
    case StatusType::kMetallicize:
      return Color3B(70, 108, 133);
    case StatusType::kShatter:
      return Color3B(143, 100, 52);
    case StatusType::kUndying:
      return Color3B(96, 76, 156);
    case StatusType::kFeigning:
    case StatusType::kEscaped:
    case StatusType::kMinion:
      return Color3B(87, 87, 103);
    case StatusType::kAttackDexterity:
      return Color3B(56, 125, 111);
    case StatusType::kEnemyAbility:
      return Color3B(110, 80, 132);
    case StatusType::kPlayerAbility:
      return Color3B(56, 116, 137);
    case StatusType::kUnknown:
      break;
  }
  return Color3B(140, 148, 168);
}

/***************************************************************************
  函数名称：CoreStatusId
  功    能：取得核心状态编号。
  输入参数：type：要处理的类别。
  返 回 值：状态类型编号。
  说    明：用于界面控件中的排列状态图标和层数提示。
 ***************************************************************************/
cts::battle::StatusTypeId CoreStatusId(StatusType type) {
  switch (type) {
    case StatusType::kPoison:
      return cts::battle::kPoisonStatus;
    case StatusType::kStrength:
      return cts::battle::kStrengthStatus;
    case StatusType::kWeak:
      return cts::battle::kWeakStatus;
    case StatusType::kVulnerable:
      return cts::battle::kVulnerableStatus;
    case StatusType::kDexterity:
      return cts::battle::kDexterityStatus;
    case StatusType::kFrail:
      return cts::battle::kFrailStatus;
    case StatusType::kArtifact:
      return cts::battle::kArtifactStatus;
    case StatusType::kTemporaryStrength:
      return cts::battle::kTemporaryStrengthStatus;
    case StatusType::kFocus:
      return cts::battle::kFocusStatus;
    case StatusType::kRend:
      return cts::battle::kRendStatus;
    case StatusType::kTemporaryDexterity:
      return cts::battle::kTemporaryDexterityStatus;
    case StatusType::kPlating:
      return cts::battle::kPlatingStatus;
    case StatusType::kPetrify:
      return cts::battle::kPetrifyStatus;
    case StatusType::kFan:
      return cts::battle::kFanStatus;
    case StatusType::kRandomAim:
      return cts::battle::kRandomAimStatus;
    case StatusType::kIntangible:
      return cts::battle::kIntangibleStatus;
    case StatusType::kCardIntangible:
      return cts::battle::kCardIntangibleStatus;
    case StatusType::kReplay:
      return cts::battle::kReplayStrikeStatus;
    case StatusType::kRegeneration:
      return cts::battle::kRegenerationStatus;
    case StatusType::kRitual:
      return cts::battle::kRitualStatus;
    case StatusType::kBarricade:
      return cts::battle::kBarricadeStatus;
    case StatusType::kCrown:
      return cts::battle::kCrownStatus;
    case StatusType::kRage:
      return cts::battle::kRageStatus;
    case StatusType::kStaggered:
      return cts::battle::kStaggeredStatus;
    case StatusType::kSleeping:
      return cts::battle::kSleepingStatus;
    case StatusType::kDormant:
      return cts::battle::kDormantStatus;
    case StatusType::kMetallicize:
      return cts::battle::kMetallicizeStatus;
    case StatusType::kShatter:
      return cts::battle::kShatterStatus;
    case StatusType::kFeigning:
      return cts::battle::kFeigningViewStatus;
    case StatusType::kEscaped:
      return cts::battle::kEscapedViewStatus;
    case StatusType::kMinion:
      return cts::battle::kMinionViewStatus;
    case StatusType::kHearing:
      return cts::battle::kHearingStatus;
    case StatusType::kUndying:
      return cts::battle::kUndyingViewStatus;
    case StatusType::kAttackDexterity:
      return cts::battle::kAttackDexterityViewStatus;
    case StatusType::kEnemyAbility:
    case StatusType::kPlayerAbility:
    case StatusType::kUnknown:
    case StatusType::kThorns:
      break;
  }
  return cts::battle::StatusTypeId{0};
}

/***************************************************************************
  函数名称：StatusTitle
  功    能：取得状态标题。
  输入参数：status：状态效果。
  返 回 值：状态标题对应的文本。
  说    明：处理过程中调用 cts::content::StatusName、ToDisplayName。
 ***************************************************************************/
std::string StatusTitle(const StatusStack& status) {
  if (status.type == StatusType::kEnemyAbility ||
      status.type == StatusType::kPlayerAbility)
    return cts::content::StatusName(
        cts::battle::StatusTypeId{status.ability_id});
  return ToDisplayName(status.type);
}

/***************************************************************************
  函数名称：StatusDescription
  功    能：取得状态描述。
  输入参数：status：状态效果。
  返 回 值：状态描述对应的文本。
  说    明：处理过程中调用 CoreStatusId、cts::content::DescribeStatus。
 ***************************************************************************/
std::string StatusDescription(const StatusStack& status) {
  // 荆棘目前由受击反击实现，没有独立的 Core 状态号，单独补说明。
  if (status.type == StatusType::kThorns) {
    return "每次受到攻击时，对攻击者造成等同于荆棘层数的伤害。";
  }
  const auto id = status.ability_id
                      ? cts::battle::StatusTypeId{status.ability_id}
                      : CoreStatusId(status.type);
  const std::string text =
      cts::content::DescribeStatus(id, status.amount, status.remaining_turns);
  return text.empty() || text == "未知状态" ? "暂无说明" : text;
}

/***************************************************************************
  函数名称：SameStatuses
  功    能：比较两个状态是否一致。
  输入参数：a：第一个比较对象；b：第二个比较对象。
  返 回 值：匹配时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool SameStatuses(const std::vector<StatusStack>& a,
                  const std::vector<StatusStack>& b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (a[i].type != b[i].type || a[i].amount != b[i].amount ||
        a[i].ability_id != b[i].ability_id ||
        a[i].suppressed != b[i].suppressed ||
        a[i].remaining_turns != b[i].remaining_turns) {
      return false;
    }
  }
  return true;
}

}  // namespace

/***************************************************************************
  函数名称：StatusRow::Create
  功    能：创建状态行。
  输入参数：无。
  返 回 值：创建的状态行节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
StatusRow* StatusRow::Create() {
  auto* row = new (std::nothrow) StatusRow();
  if (row != nullptr && row->Init()) {
    row->autorelease();
    return row;
  }
  CC_SAFE_DELETE(row);
  return nullptr;
}

/***************************************************************************
  函数名称：StatusRow::Init
  功    能：初始化状态行的界面节点和交互状态。
  输入参数：无。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：处理过程中调用 Node::init、Node::create、addChild。
 ***************************************************************************/
bool StatusRow::Init() {
  if (!Node::init()) {
    return false;
  }
  container_ = Node::create();
  addChild(container_);
  return true;
}

/***************************************************************************
  函数名称：StatusRow::SetMaxWidth
  功    能：设置最大宽度。
  输入参数：width：宽度。
  返 回 值：无。
  说    明：处理过程中调用 Rebuild。
 ***************************************************************************/
void StatusRow::SetMaxWidth(float width) {
  if (max_width_ == width) {
    return;
  }
  max_width_ = width;
  Rebuild();
}

/***************************************************************************
  函数名称：StatusRow::SetStatuses
  功    能：设置状态。
  输入参数：statuses：状态列表。
  返 回 值：无。
  说    明：处理过程中调用 SameStatuses、Rebuild。
 ***************************************************************************/
void StatusRow::SetStatuses(const std::vector<StatusStack>& statuses) {
  if (SameStatuses(statuses_, statuses)) {
    return;
  }
  statuses_ = statuses;
  Rebuild();
}

/***************************************************************************
  函数名称：StatusRow::Rebuild
  功    能：重建状态行。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 HideTooltip、container_->removeAllChildren、StatusTitle。
 ***************************************************************************/
void StatusRow::Rebuild() {
  HideTooltip();
  hovered_ = -1;
  container_->removeAllChildren();
  visible_statuses_.clear();
  badge_rects_.clear();

  /***************************************************************************
    类型名称：BadgePlacement
    功    能：保存徽章布局相关的状态、X值、宽度。
    说    明：包含 status、x、width、row 字段。
   ***************************************************************************/
  struct BadgePlacement {
    StatusStack status;
    Label* label;
    float x;
    float width;
    int row;
  };
  std::vector<BadgePlacement> layout;
  float cursor_x = 0.0f;
  int row = 0;
  for (const auto& status : statuses_) {
    if (status.amount == 0) {
      continue;
    }

    std::string text = StatusTitle(status);
    if (status.type == StatusType::kPlayerAbility)
      text += cts::content::PlayerAbilityBadgeAmount(
          cts::battle::StatusTypeId{status.ability_id}, status.amount);
    else if (status.type == StatusType::kAttackDexterity)
      text += "（" + std::to_string(status.amount) + "）";
    else if (status.type != StatusType::kMinion &&
             status.type != StatusType::kHearing &&
             status.type != StatusType::kEnemyAbility)
      text += " " + std::to_string(status.amount);
    auto* label = theme::MakeLabel(text, 13.0f);
    const float width = std::max(52.0f, label->getContentSize().width + 34.0f);
    if (max_width_ > 0.0f && cursor_x > 0.0f && cursor_x + width > max_width_) {
      cursor_x = 0.0f;
      ++row;
    }
    layout.push_back({status, label, cursor_x, width, row});
    cursor_x += width + kBadgeGap;
  }
  const bool has_abilities =
      std::any_of(statuses_.begin(), statuses_.end(), [](const auto& status) {
        return status.type == StatusType::kPlayerAbility;
      });
  page_count_ = has_abilities ? row / kAbilityRowsPerPage + 1 : 1;
  page_ = std::min(page_, page_count_ - 1);
  const int first_row = page_ * kAbilityRowsPerPage;
  for (const auto& [status, label, x, width, badge_row] : layout) {
    if (page_count_ > 1 &&
        (badge_row < first_row || badge_row >= first_row + kAbilityRowsPerPage))
      continue;
    const float row_y = -(badge_row - first_row) * (kBadgeHeight + kRowGap);
    const float center_x = x + width * 0.5f;
    badge_rects_.emplace_back(x, row_y - kBadgeHeight * 0.5f, width,
                              kBadgeHeight);
    visible_statuses_.push_back(status);

    auto* badge = DrawNode::create();
    badge->setPosition(center_x, row_y);
    const Color3B color =
        status.suppressed ? Color3B(87, 87, 103) : ColorOf(status.type);
    Rect rect(-width * 0.5f, -kBadgeHeight * 0.5f, width, kBadgeHeight);
    theme::FillRoundRect(badge, rect, 7.0f, theme::ToColor4F(color, 0.9f));
    theme::StrokeRoundRect(
        badge, rect, 7.0f,
        theme::ToColor4F(theme::LerpColor(color, Color3B(255, 255, 255), 0.3f)),
        1.0f);
    container_->addChild(badge);

    if (auto* image = art::Badge(badge, static_cast<int>(status.type), 22))
      image->setPosition(13 - width * 0.5f, 0);
    label->setPosition(center_x + 10, row_y);
    container_->addChild(label, 2);
  }
  if (page_count_ > 1) {
    auto* pager = theme::MakeLabel(
        std::to_string(page_ + 1) + "/" + std::to_string(page_count_), 12.0f);
    pager->setAnchorPoint(Vec2(0.0f, 0.5f));
    pager->setPosition(0.0f, -48.0f);
    container_->addChild(pager, 2);
  }

  if (has_mouse_) {
    UpdateHover(last_mouse_);
  }
}

/***************************************************************************
  函数名称：StatusRow::HitBadge
  功    能：取得命中徽章。
  输入参数：world_point：世界坐标系中的位置。
  返 回 值：命中徽章。
  说    明：处理过程中调用 node->getParent、node->isVisible、convertToNodeSpace。
 ***************************************************************************/
int StatusRow::HitBadge(const Vec2& world_point) const {
  for (const Node* node = this; node != nullptr; node = node->getParent())
    if (!node->isVisible()) return -1;
  const Vec2 local = convertToNodeSpace(world_point);
  for (std::size_t i = 0; i < badge_rects_.size(); ++i)
    if (badge_rects_[i].containsPoint(local)) return static_cast<int>(i);
  return -1;
}

/***************************************************************************
  函数名称：StatusRow::BadgeBounds
  功    能：取得徽章边界。
  输入参数：type：要处理的类别。
  返 回 值：矩形，未取得结果时为空。
  说    明：处理过程中调用 convertToWorldSpace、Vec2、bounds.getMaxX。
 ***************************************************************************/
std::optional<Rect> StatusRow::BadgeBounds(StatusType type) const {
  for (std::size_t i = 0; i < visible_statuses_.size(); ++i) {
    if (visible_statuses_[i].type != type) continue;
    const auto& bounds = badge_rects_[i];
    const auto min = convertToWorldSpace(bounds.origin);
    const auto max =
        convertToWorldSpace(Vec2(bounds.getMaxX(), bounds.getMaxY()));
    return Rect(min.x, min.y, max.x - min.x, max.y - min.y);
  }
  return std::nullopt;
}

/***************************************************************************
  函数名称：StatusRow::Inspect
  功    能：查看状态行。
  输入参数：point：当前处理位置。
  返 回 值：无。
  说    明：处理过程中调用 HitBadge、UpdateHover、on_inspect_。
 ***************************************************************************/
void StatusRow::Inspect(const Vec2& point) {
  const int hit = HitBadge(point);
  UpdateHover(point);
  // 在静止指针下重建标记不算玩家主动查看。
  if (hit >= 0 && tooltip_ && on_inspect_)
    on_inspect_(visible_statuses_[hit].type);
}

/***************************************************************************
  函数名称：StatusRow::UpdateHover
  功    能：更新悬停。
  输入参数：world_point：世界坐标系中的位置。
  返 回 值：无。
  说    明：处理过程中调用 HitBadge、ShowTooltip、HideTooltip。
 ***************************************************************************/
void StatusRow::UpdateHover(const Vec2& world_point) {
  const int hit = HitBadge(world_point);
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
  函数名称：StatusRow::ShowTooltip
  功    能：显示悬浮提示。
  输入参数：index：目标索引。
  返 回 值：无。
  说    明：处理过程中调用 HideTooltip、getScene、StatusTitle。
 ***************************************************************************/
void StatusRow::ShowTooltip(int index) {
  HideTooltip();
  if (index < 0 || index >= static_cast<int>(visible_statuses_.size())) {
    return;
  }

  Scene* scene = getScene();
  if (scene == nullptr) {
    return;
  }

  const auto& status = visible_statuses_[static_cast<std::size_t>(index)];
  std::string text = StatusTitle(status);
  if (status.type != StatusType::kEnemyAbility &&
      status.type != StatusType::kPlayerAbility &&
      status.type != StatusType::kMinion && status.type != StatusType::kHearing)
    text += "（" + std::to_string(status.amount) +
            (status.type == StatusType::kAttackDexterity ? "）" : " 层）");
  text.push_back('\n');
  if (status.suppressed)
    text += std::string("沉睡期间不生效，层数照常衰减。") + '\n';
  text += StatusDescription(status);

  tooltip_ = Node::create();
  tooltip_->setLocalZOrder(5000);
  auto* label = theme::MakeWrappedLabel(text, 14.0f, 300.0f, theme::kText);
  label->setAnchorPoint(Vec2(0, 1));
  const float width = std::max(220.0f, label->getContentSize().width + 24.0f);
  const float height = label->getContentSize().height + 20.0f;
  auto* panel = DrawNode::create();
  Rect rect(0, -height, width, height);
  theme::DrawPanel(panel, rect, 8.0f,
                   theme::ToColor4F(Color3B(20, 22, 30), 0.97f),
                   theme::ToColor4F(theme::kGold, 0.7f));
  tooltip_->addChild(panel);
  label->setPosition(12.0f, -10.0f);
  tooltip_->addChild(label);

  const Rect& badge = badge_rects_[static_cast<std::size_t>(index)];
  const Vec2 world = convertToWorldSpace(
      Vec2(badge.getMinX() - 12.0f, badge.getMinY() - 4.0f));
  const float world_x =
      std::max(10.0f, std::min(world.x, kDesignWidth - width - 10.0f));
  float world_y = world.y;
  if (world_y - height < 10.0f) {
    world_y = height + 10.0f;
  }
  if (world_y > kDesignHeight - 10.0f) {
    world_y = kDesignHeight - 10.0f;
  }

  // 状态栏挂在战斗场景中，层高低于手牌；提示框必须直接挂到场景顶层才不会被手牌盖住。
  tooltip_->setPosition(world_x, world_y);
  scene->addChild(tooltip_, 10000);
}

/***************************************************************************
  函数名称：StatusRow::HideTooltip
  功    能：隐藏悬浮提示。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 tooltip_->removeFromParent。
 ***************************************************************************/
void StatusRow::HideTooltip() {
  if (tooltip_ != nullptr) {
    tooltip_->removeFromParent();
    tooltip_ = nullptr;
  }
}

/***************************************************************************
  函数名称：StatusRow::onEnter
  功    能：进入场景树时处理状态行的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：由 Cocos2d-x 在节点进入场景树时调用。
 ***************************************************************************/
void StatusRow::onEnter() {
  Node::onEnter();
  mouse_listener_ = EventListenerMouse::create();
  mouse_listener_->onMouseMove = [this](Event* event) {
    auto* mouse = dynamic_cast<EventMouse*>(event);
    if (mouse == nullptr) {
      return;
    }
    last_mouse_ = mouse->getLocationInView();
    has_mouse_ = true;
    Inspect(last_mouse_);
  };
  mouse_listener_->onMouseScroll = [this](Event* event) {
    auto* mouse = dynamic_cast<EventMouse*>(event);
    if (!mouse || page_count_ <= 1 || mouse->getScrollY() == 0.0f) return;
    for (const Node* node = this; node != nullptr; node = node->getParent())
      if (!node->isVisible()) return;
    const Vec2 local = convertToNodeSpace(mouse->getLocationInView());
    if (!Rect(0.0f, -56.0f, max_width_, 68.0f).containsPoint(local)) return;
    event->stopPropagation();
    const int next = std::clamp(page_ + (mouse->getScrollY() > 0 ? 1 : -1), 0,
                                page_count_ - 1);
    if (next != page_) {
      page_ = next;
      Rebuild();
    }
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse_listener_,
                                                               this);
  touch_listener_ = EventListenerTouchOneByOne::create();
  touch_listener_->setSwallowTouches(true);
  touch_listener_->onTouchBegan = [this](Touch* touch, Event*) {
    return HitBadge(touch->getLocation()) >= 0;
  };
  touch_listener_->onTouchEnded = [this](Touch* touch, Event*) {
    Inspect(touch->getLocation());
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(touch_listener_,
                                                               this);
}

/***************************************************************************
  函数名称：StatusRow::onExit
  功    能：离开场景树时处理状态行的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：由 Cocos2d-x 在节点退出场景树时调用。
 ***************************************************************************/
void StatusRow::onExit() {
  if (mouse_listener_ != nullptr) {
    getEventDispatcher()->removeEventListener(mouse_listener_);
    mouse_listener_ = nullptr;
  }
  if (touch_listener_ != nullptr) {
    getEventDispatcher()->removeEventListener(touch_listener_);
    touch_listener_ = nullptr;
  }
  has_mouse_ = false;
  hovered_ = -1;
  HideTooltip();
  Node::onExit();
}

}  // namespace cocosthespire
