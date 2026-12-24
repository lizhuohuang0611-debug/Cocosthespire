#include "UI/HandLayout.h"

#include <algorithm>
#include <cmath>

#include "Common/Constants.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kHandCenterX = 640.0f;
constexpr float kHandBaseY = 118.0f;
constexpr float kMaxSpacing = 158.0f;
constexpr float kHandSpan = 660.0f;
constexpr float kPlayZoneY = 300.0f;
constexpr float kDragThreshold = 8.0f;

}  // namespace

HandLayout* HandLayout::Create()
{
    auto* layout = new (std::nothrow) HandLayout();
    if (layout != nullptr && layout->Init())
    {
        layout->autorelease();
        return layout;
    }
    CC_SAFE_DELETE(layout);
    return nullptr;
}

bool HandLayout::Init()
{
    if (!Node::init())
    {
        return false;
    }
    setContentSize(Size(kDesignWidth, 320.0f));
    aim_layer_ = DrawNode::create();
    aim_layer_->setLocalZOrder(2000);
    addChild(aim_layer_);
    return true;
}

void HandLayout::SetCards(const std::vector<CardViewData>& cards)
{
    ResetDragState();
    for (auto* card : cards_)
    {
        card->removeFromParent();
    }
    cards_.clear();
    hovered_index_ = -1;

    for (const auto& data : cards)
    {
        auto* card = CardView::Create(data);
        if (card == nullptr)
        {
            continue;
        }
        card->setLocalZOrder(static_cast<int>(cards_.size()));
        addChild(card);
        cards_.push_back(card);
    }
    if (!player_turn_)
    {
        for (auto* card : cards_)
        {
            card->SetDimmed(true);
        }
    }
    Layout(false);
}

void HandLayout::Layout(bool animated)
{
    const int count = static_cast<int>(cards_.size());
    if (count == 0)
    {
        return;
    }
    const float spacing =
        count <= 1 ? 0.0f : std::min(kMaxSpacing, kHandSpan / static_cast<float>(count - 1));
    const float total = spacing * static_cast<float>(count - 1);
    const float start_x = kHandCenterX - total * 0.5f;
    const float center = (static_cast<float>(count) - 1.0f) * 0.5f;

    for (int i = 0; i < count; ++i)
    {
        CardView* card = cards_[i];
        const float normalized = center <= 0.0f ? 0.0f : (static_cast<float>(i) - center) / center;
        const float y = kHandBaseY + (1.0f - std::abs(normalized)) * 22.0f;
        card->SetBasePosition(Vec2(start_x + spacing * i, y), -normalized * 6.0f, animated);
        if (i != dragging_index_)
        {
            card->setLocalZOrder(i);
        }
    }
}

bool HandLayout::IsPointOverCard(const CardView* card, const Vec2& point) const
{
    if (card == nullptr)
    {
        return false;
    }
    const Vec2 center = card->getPosition();
    const float scale = card->getScale();
    const Rect rect(center.x - kCardWidth * 0.5f * scale, center.y - kCardHeight * 0.5f * scale,
                    kCardWidth * scale, kCardHeight * scale);
    return rect.containsPoint(point);
}

int HandLayout::HitTestCard(const Vec2& point) const
{
    for (int i = static_cast<int>(cards_.size()) - 1; i >= 0; --i)
    {
        if (IsPointOverCard(cards_[i], point))
        {
            return i;
        }
    }
    return -1;
}

void HandLayout::UpdateHover(const Vec2& point)
{
    if (dragging_ || !interaction_enabled_)
    {
        return;
    }
    const int index = HitTestCard(point);
    if (index == hovered_index_)
    {
        return;
    }
    if (hovered_index_ >= 0 && hovered_index_ < static_cast<int>(cards_.size()))
    {
        cards_[hovered_index_]->SetHovered(false);
    }
    hovered_index_ = index;
    if (hovered_index_ >= 0)
    {
        cards_[hovered_index_]->SetHovered(true);
    }
}

void HandLayout::ClearHover()
{
    if (hovered_index_ >= 0 && hovered_index_ < static_cast<int>(cards_.size()))
    {
        cards_[hovered_index_]->SetHovered(false);
    }
    hovered_index_ = -1;
}

void HandLayout::SetInteractionEnabled(bool enabled)
{
    interaction_enabled_ = enabled;
    if (!enabled)
    {
        ResetDragState();
        ClearHover();
    }
}

void HandLayout::SetPlayerTurn(bool player_turn)
{
    player_turn_ = player_turn;
    if (!player_turn) ResetDragState();
    for (auto* card : cards_)
    {
        card->SetDimmed(!player_turn);
    }
}

void HandLayout::RemoveCardAnimated(int index, const Vec2& discard_position)
{
    if (index < 0 || index >= static_cast<int>(cards_.size()))
    {
        return;
    }
    CardView* card = cards_[index];
    ResetDragState();
    cards_.erase(cards_.begin() + index);
    card->PlayToDiscard(discard_position, nullptr);
    Layout(true);
}

void HandLayout::RejectCard(int index)
{
    if (index >= 0 && index < static_cast<int>(cards_.size()))
    {
        cards_[index]->ShakeReject();
    }
}

void HandLayout::ResetDragState()
{
    if (dragging_index_ >= 0 && dragging_index_ < static_cast<int>(cards_.size()))
    {
        CardView* card = cards_[dragging_index_];
        card->SetDragging(false);
        card->SetTargeting(false);
        card->SetAttackPreview(std::nullopt);
        // 拖拽时卡牌被抬到最上层，结束后恢复手牌中的原始层级。
        card->setLocalZOrder(dragging_index_);
    }
    pressed_index_ = -1;
    dragging_index_ = -1;
    dragging_ = false;
    preview_enemy_id_ = -1;
    ClearAim();
}

void HandLayout::UpdateAttackPreview(CardView* card, int enemy_id)
{
    if (preview_enemy_id_ == enemy_id)
        return;
    preview_enemy_id_ = enemy_id;
    card->SetAttackPreview(enemy_id >= 0 && attack_preview_ && card->data().type == CardType::kAttack
        ? attack_preview_(card->data().instance_id, enemy_id) : std::nullopt);
}

void HandLayout::DrawAim(const Vec2& from, const Vec2& to, bool valid)
{
    if (aim_layer_ == nullptr)
    {
        return;
    }
    aim_layer_->clear();
    const Color4F color =
        valid ? theme::ToColor4F(theme::kGold) : theme::ToColor4F(Color3B(210, 210, 220), 0.55f);
    const Vec2 control((from.x + to.x) * 0.5f, std::max(from.y, to.y) + 90.0f);

    constexpr int kSegments = 18;
    Vec2 previous = from;
    for (int i = 1; i <= kSegments; ++i)
    {
        const float t = static_cast<float>(i) / kSegments;
        const float inv = 1.0f - t;
        const Vec2 point(inv * inv * from.x + 2 * inv * t * control.x + t * t * to.x,
                         inv * inv * from.y + 2 * inv * t * control.y + t * t * to.y);
        aim_layer_->drawSegment(previous, point, 3.0f, color);
        previous = point;
    }

    // 曲线是二次贝塞尔，终点处切线方向为 to - control。
    // 之前用 to - previous，而 previous 在循环结束时已经等于 to，
    // 方向退化成零向量，只能回退到 (0, 1)，所以箭头永远朝上。
    Vec2 direction = to - control;
    if (direction.length() < 0.001f)
    {
        direction = Vec2(0, 1);
    }
    direction.normalize();
    const Vec2 normal(-direction.y, direction.x);
    Vec2 head[3] = {to, to + normal * 10.0f - direction * 22.0f,
                    to - normal * 10.0f - direction * 22.0f};
    aim_layer_->drawPolygon(head, 3, color, 0.0f, color);
}

void HandLayout::ClearAim()
{
    if (aim_layer_ != nullptr)
    {
        aim_layer_->clear();
    }
}

void HandLayout::onEnter()
{
    Node::onEnter();
    auto* dispatcher = Director::getInstance()->getEventDispatcher();

    touch_listener_ = EventListenerTouchOneByOne::create();
    touch_listener_->setSwallowTouches(true);
    touch_listener_->onTouchBegan = [this](Touch* touch, Event*) {
        if (!interaction_enabled_ || !player_turn_)
        {
            return false;
        }
        const Vec2 point = touch->getLocation();
        const int index = HitTestCard(point);
        if (index < 0)
        {
            return false;
        }
        pressed_index_ = index;
        press_position_ = point;
        dragging_ = false;
        dragging_index_ = -1;
        return true;
    };
    touch_listener_->onTouchMoved = [this](Touch* touch, Event*) {
        if (pressed_index_ < 0 || pressed_index_ >= static_cast<int>(cards_.size()))
        {
            return;
        }
        const Vec2 point = touch->getLocation();
        if (!dragging_)
        {
            if (press_position_.distance(point) < kDragThreshold)
            {
                return;
            }
            dragging_ = true;
            dragging_index_ = pressed_index_;
            ClearHover();
            CardView* dragged = cards_[dragging_index_];
            if (dragged->data().target == TargetType::kSingleEnemy)
            {
                // 指向性卡牌不跟着光标走：本体留在手牌原位高亮，只有箭头跟随光标。
                if (!IsPointOverCard(dragged, point))
                {
                    dragged->SetTargeting(true);
                }
            }
            else
            {
                dragged->SetDragging(true);
            }
        }
        CardView* card = cards_[dragging_index_];
        if (card->data().target == TargetType::kSingleEnemy)
        {
            if (IsPointOverCard(card, point))
            {
                // 光标拖回卡牌本体：立即取消瞄准，松手也不会打出。
                if (card->IsTargeting())
                {
                    card->SetTargeting(false);
                }
                UpdateAttackPreview(card, -1);
                ClearAim();
                return;
            }
            if (!card->IsTargeting())
            {
                card->SetTargeting(true);
            }
            const int target = target_hit_test_ ? target_hit_test_(point) : -1;
            UpdateAttackPreview(card, target);
            const Vec2 from =
                card->getPosition() + Vec2(0.0f, kCardHeight * 0.5f * card->getScale());
            DrawAim(from, point, target >= 0);
        }
        else
        {
            card->setPosition(point);
            ClearAim();
            aim_layer_->drawSegment(
                Vec2(0, kPlayZoneY), Vec2(kDesignWidth, kPlayZoneY), 2.0f,
                theme::ToColor4F(theme::kGold, point.y > kPlayZoneY ? 0.6f : 0.2f));
        }
    };
    touch_listener_->onTouchEnded = [this](Touch* touch, Event*) {
        if (pressed_index_ < 0 || pressed_index_ >= static_cast<int>(cards_.size()))
        {
            ResetDragState();
            return;
        }
        const int index = pressed_index_;
        CardView* card = cards_[index];
        const Vec2 point = touch->getLocation();
        const TargetType target_type = card->data().target;
        int target_id = -1;
        bool should_play = false;
        bool cancelled = false;

        if (dragging_)
        {
            if (target_type == TargetType::kSingleEnemy)
            {
                if (IsPointOverCard(card, point))
                {
                    cancelled = true;
                }
                else
                {
                    target_id = target_hit_test_ ? target_hit_test_(point) : -1;
                    should_play = target_id >= 0;
                }
            }
            else
            {
                should_play = point.y > kPlayZoneY;
            }
        }
        else
        {
            should_play = target_type != TargetType::kSingleEnemy;
        }

        ResetDragState();
        if (should_play)
        {
            if (play_handler_)
            {
                play_handler_(index, target_id);
            }
        }
        else if (!cancelled && target_type == TargetType::kSingleEnemy && play_handler_)
        {
            play_handler_(index, -2);
        }
    };
    touch_listener_->onTouchCancelled = [this](Touch*, Event*) {
        ResetDragState();
    };
    dispatcher->addEventListenerWithSceneGraphPriority(touch_listener_, this);

    mouse_listener_ = EventListenerMouse::create();
    mouse_listener_->onMouseMove = [this](Event* event) {
        auto* mouse = dynamic_cast<EventMouse*>(event);
        if (mouse != nullptr)
        {
            // 鼠标坐标已在 GLViewImpl 中换算为设计坐标，getLocation() 会二次翻转 Y。
            UpdateHover(mouse->getLocationInView());
        }
    };
    dispatcher->addEventListenerWithSceneGraphPriority(mouse_listener_, this);
}

void HandLayout::onExit()
{
    ResetDragState();
    auto* dispatcher = Director::getInstance()->getEventDispatcher();
    if (touch_listener_ != nullptr)
    {
        dispatcher->removeEventListener(touch_listener_);
        touch_listener_ = nullptr;
    }
    if (mouse_listener_ != nullptr)
    {
        dispatcher->removeEventListener(mouse_listener_);
        mouse_listener_ = nullptr;
    }
    Node::onExit();
}

}  // namespace cocosthespire
