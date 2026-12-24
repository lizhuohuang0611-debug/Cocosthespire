#ifndef COCOSTHESPIRE_UI_CARD_RECEIPT_H_
#define COCOSTHESPIRE_UI_CARD_RECEIPT_H_

#include <functional>

#include "Common/Constants.h"
#include "UI/CardView.h"
#include "UI/Theme.h"

namespace cocosthespire {

// Render the form written to the permanent deck, not the original offer.
inline cocos2d::Node* ShowCardReceipt(cocos2d::Node* parent, const CardData& committed,
                                      const char* title, const std::function<void()>& on_closed,
                                      const CardData* previous = nullptr)
{
    using namespace cocos2d;
    auto* card = CardView::Create(ToCardViewData(committed));
    if (card == nullptr)
    {
        return nullptr;
    }

    auto* receipt = Node::create();
    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2::ZERO, Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.66f));
    receipt->addChild(veil);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [receipt](Touch*, Event*) { return receipt->isVisible(); };
    veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

    const float center_x = kDesignWidth * 0.5f;
    auto* before = previous != nullptr ? CardView::Create(ToCardViewData(*previous)) : nullptr;
    const float half_width = before != nullptr ? 330.0f : 224.0f;
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, Rect(center_x - half_width, 92.0f, 2.0f * half_width, 536.0f),
                     12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                     theme::ToColor4F(theme::kGold, 0.72f));
    receipt->addChild(panel, 1);
    auto* heading = theme::MakeLabel(title, 26.0f, theme::kGold);
    heading->setPosition(center_x, 582.0f);
    receipt->addChild(heading, 1);
    card->setPosition(center_x + (before != nullptr ? 152.0f : 0.0f), 369.0f);
    card->setScale(1.65f);
    receipt->addChild(card, 1);
    if (before != nullptr)
    {
        before->setPosition(center_x - 152.0f, 369.0f);
        before->setScale(1.65f);
        receipt->addChild(before, 1);
        auto* arrow = theme::MakeLabel("→", 28.0f, theme::kGold);
        arrow->setPosition(center_x, 369.0f);
        receipt->addChild(arrow, 1);
    }

    auto* next = FlatButton::Create("继续", Size(184.0f, 48.0f), [receipt, on_closed]() {
        // The button's touch handler still owns this callback until it returns.
        receipt->setVisible(false);
        receipt->runAction(RemoveSelf::create());
        on_closed();
    });
    next->SetAccent(true);
    next->setPosition(center_x, 142.0f);
    receipt->addChild(next, 2);
    parent->addChild(receipt, 100);
    return receipt;
}

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_CARD_RECEIPT_H_
