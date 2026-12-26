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
constexpr float kHandFanDegrees = 6.0f;
constexpr float kHandArcHeight = 22.0f;
constexpr float kDrawPileX = 54.0f;
constexpr float kDrawPileY = 52.0f;
constexpr float kDiscardPileX = 1226.0f;
constexpr float kDiscardPileY = 52.0f;
constexpr float kDrawStartScale = 0.45f;
constexpr float kDrawStagger = 0.05f;
constexpr float kDiscardStagger = 0.03f;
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
    Reconcile(cards, true);
}

void HandLayout::DiscardToHand(const std::vector<CardViewData>& cards)
{
    Reconcile(cards, false);
}

void HandLayout::Reconcile(const std::vector<CardViewData>& cards, bool add_missing)
{
    // Reconcile by instance rather than slot: a snapshot can insert/remove cards before
    // the held one, or change its displayed damage/cost without changing its gesture.
    auto* pressed = pressed_index_ >= 0 ? cards_[pressed_index_] : nullptr;
    auto* hovered = hovered_index_ >= 0 ? cards_[hovered_index_] : nullptr;
    const std::vector<CardView*> old_cards = cards_;

    std::vector<CardView*> next;
    next.reserve(cards.size());
    std::vector<CardView*> appearing;
    for (const auto& data : cards)
    {
        const auto existing = std::find_if(cards_.begin(), cards_.end(), [&](const CardView* card) {
            const auto& old = card->data();
            return old.instance_id == data.instance_id && old.name == data.name &&
                   old.upgraded == data.upgraded && old.target == data.target &&
                   std::find(next.begin(), next.end(), card) == next.end();
        });
        CardView* card = nullptr;
        if (existing != cards_.end())
        {
            card = *existing;
            card->SetData(data);
        }
        else if (add_missing)
        {
            card = CardView::Create(data);
            if (card != nullptr)
            {
                addChild(card);
                // 新牌从抽牌堆飞出；多张牌按顺序错开。
                card->setPosition(Vec2(kDrawPileX, kDrawPileY));
                card->setScale(kDrawStartScale);
                card->setRotation(0.0f);
                appearing.push_back(card);
            }
        }
        if (card != nullptr)
        {
            card->SetDimmed(!player_turn_);
            next.push_back(card);
        }
    }

    std::vector<CardView*> removed;
    for (auto* card : cards_)
    {
        if (std::find(next.begin(), next.end(), card) == next.end())
        {
            removed.push_back(card);
        }
    }

    const auto next_index = [&next](const CardView* card) {
        const auto found = std::find(next.begin(), next.end(), card);
        return found == next.end() ? -1 : static_cast<int>(found - next.begin());
    };
    const int pressed_next = next_index(pressed);
    if (pressed_next < 0 && pressed != nullptr)
    {
        CancelGesture();
    }
    const int hovered_next = next_index(hovered);

    int discard_index = 0;
    for (auto* card : removed)
    {
        if (card == hovered)
        {
            card->SetHovered(false);
        }
        card->PlayToDiscard(Vec2(kDiscardPileX, kDiscardPileY), nullptr,
                            static_cast<float>(discard_index) * kDiscardStagger);
        ++discard_index;
    }

    std::vector<CardView*> old_survivors;
    std::vector<CardView*> next_survivors;
    for (auto* card : old_cards)
    {
        if (std::find(next.begin(), next.end(), card) != next.end())
        {
            old_survivors.push_back(card);
        }
    }
    for (auto* card : next)
    {
        if (std::find(old_cards.begin(), old_cards.end(), card) != old_cards.end())
        {
            next_survivors.push_back(card);
        }
    }
    const bool reordered = old_survivors != next_survivors;

    cards_.swap(next);
    pressed_index_ = pressed_next;
    dragging_index_ = dragging_ ? pressed_next : -1;
    hovered_index_ = hovered_next;

    if (!appearing.empty() || !removed.empty() || reordered)
    {
        Layout(true, appearing);
    }
    if (dragging_)
    {
        UpdateDrag(drag_position_, true);
    }
}

void HandLayout::Layout(bool animated, const std::vector<CardView*>& appearing)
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
    int appearing_index = 0;

    for (int i = 0; i < count; ++i)
    {
        CardView* card = cards_[i];
        const float normalized = center <= 0.0f ? 0.0f : (static_cast<float>(i) - center) / center;
        const float y = kHandBaseY + (1.0f - std::abs(normalized)) * kHandArcHeight;
        const Vec2 target(start_x + spacing * i, y);
        // 手牌以屏幕下方为扇心：左侧向左倾、右侧向右倾，中间略高。
        const float rotation = normalized * kHandFanDegrees;
        if (std::find(appearing.begin(), appearing.end(), card) != appearing.end())
        {
            card->PlayDrawAnimation(target, rotation,
                                    static_cast<float>(appearing_index) * kDrawStagger);
            ++appearing_index;
        }
        else
        {
            card->SetBasePosition(target, rotation, animated);
        }
        if (i != dragging_index_ && i != hovered_index_)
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
        cards_[hovered_index_]->setLocalZOrder(hovered_index_);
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
        cards_[hovered_index_]->setLocalZOrder(hovered_index_);
    }
    hovered_index_ = -1;
}

void HandLayout::SetInteractionEnabled(bool enabled)
{
    interaction_enabled_ = enabled;
    if (!enabled)
    {
        CancelGesture();
        ClearHover();
    }
}

void HandLayout::SetPlayerTurn(bool player_turn)
{
    player_turn_ = player_turn;
    if (!player_turn) CancelGesture();
    for (auto* card : cards_)
    {
        card->SetDimmed(!player_turn);
    }
}

void HandLayout::RemoveCardAnimated(int instance_id, const Vec2& discard_position)
{
    const auto found = std::find_if(cards_.begin(), cards_.end(), [instance_id](const CardView* card) {
        return card->data().instance_id == instance_id;
    });
    if (found == cards_.end()) return;
    const int index = static_cast<int>(found - cards_.begin());
    if (index == pressed_index_) CancelGesture();
    if (index == hovered_index_) ClearHover();
    if (pressed_index_ > index) --pressed_index_;
    if (dragging_index_ > index) --dragging_index_;
    if (hovered_index_ > index) --hovered_index_;
    CardView* card = *found;
    cards_.erase(found);
    card->PlayToDiscard(discard_position, nullptr);
    Layout(true);
}

void HandLayout::RejectCard(int instance_id)
{
    for (int i = 0; i < static_cast<int>(cards_.size()); ++i)
    {
        if (i != pressed_index_ && cards_[i]->data().instance_id == instance_id)
        {
            cards_[i]->ShakeReject();
            break;
        }
    }
}

void HandLayout::CancelGesture()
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
    active_touch_id_.reset();
    pressed_index_ = -1;
    dragging_index_ = -1;
    dragging_ = false;
    preview_enemy_id_ = -1;
    ClearAim();
}

void HandLayout::UpdateDrag(const Vec2& point, bool refresh_preview)
{
    drag_position_ = point;
    CardView* card = cards_[dragging_index_];
    if (card->data().target == TargetType::kSingleEnemy)
    {
        // Single-target cards stay in the hand; only the aim follows the pointer.
        if (IsPointOverCard(card, point))
        {
            card->SetTargeting(false);
            UpdateAttackPreview(card, -1, refresh_preview);
            ClearAim();
            return;
        }
        card->SetTargeting(true);
        const int target = target_hit_test_ ? target_hit_test_(point) : -1;
        UpdateAttackPreview(card, target, refresh_preview);
        const Vec2 from = card->getPosition() + Vec2(0.0f, kCardHeight * 0.5f * card->getScale());
        DrawAim(from, point, target >= 0);
    }
    else
    {
        card->SetDragging(true);
        card->setPosition(point);
        ClearAim();
        aim_layer_->drawSegment(
            Vec2(0, kPlayZoneY), Vec2(kDesignWidth, kPlayZoneY), 2.0f,
            theme::ToColor4F(theme::kGold, point.y > kPlayZoneY ? 0.6f : 0.2f));
    }
}

void HandLayout::UpdateAttackPreview(CardView* card, int enemy_id, bool force)
{
    if (!force && preview_enemy_id_ == enemy_id)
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
        if (!interaction_enabled_ || !player_turn_ || active_touch_id_)
        {
            return false;
        }
        const Vec2 point = touch->getLocation();
        const int index = HitTestCard(point);
        if (index < 0)
        {
            return false;
        }
        active_touch_id_ = touch->getID();
        pressed_index_ = index;
        press_position_ = point;
        return true;
    };
    touch_listener_->onTouchMoved = [this](Touch* touch, Event*) {
        if (active_touch_id_ != touch->getID()) return;
        const Vec2 point = touch->getLocation();
        if (!dragging_)
        {
            if (press_position_.distance(point) < kDragThreshold) return;
            dragging_ = true;
            dragging_index_ = pressed_index_;
            ClearHover();
        }
        UpdateDrag(point);
    };
    touch_listener_->onTouchEnded = [this](Touch* touch, Event*) {
        if (active_touch_id_ != touch->getID()) return;
        CardView* card = cards_[pressed_index_];
        const auto released = card->data();
        const bool dragged = dragging_;
        const Vec2 point = touch->getLocation();
        const TargetType target_type = released.target;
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

        CancelGesture();
        if (should_play && play_handler_)
        {
            play_handler_(released, target_id, dragged);
        }
        else if (!cancelled && target_type == TargetType::kSingleEnemy && play_handler_)
        {
            play_handler_(released, -2, dragged);
        }
    };
    touch_listener_->onTouchCancelled = [this](Touch* touch, Event*) {
        if (active_touch_id_ == touch->getID()) CancelGesture();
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
    CancelGesture();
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
