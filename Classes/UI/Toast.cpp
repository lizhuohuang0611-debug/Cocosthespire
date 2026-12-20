#include "UI/Toast.h"

#include <algorithm>

#include "Common/Constants.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {
Node* g_current_toast = nullptr;
}

void Toast::Show(Node* parent, const std::string& text)
{
    if (parent == nullptr)
    {
        return;
    }
    if (g_current_toast != nullptr)
    {
        g_current_toast->removeFromParent();
        g_current_toast->release();
        g_current_toast = nullptr;
    }

    auto* node = Node::create();
    auto* label = theme::MakeLabel(text, 17.0f);
    const float width = std::max(180.0f, label->getContentSize().width + 44.0f);
    auto* panel = DrawNode::create();
    Rect rect(-width * 0.5f, -22.0f, width, 44.0f);
    theme::FillRoundRect(panel, rect, 10.0f, theme::ToColor4F(Color3B(12, 14, 20), 0.92f));
    theme::StrokeRoundRect(panel, rect, 10.0f, theme::ToColor4F(theme::kGold, 0.65f), 1.5f);
    node->addChild(panel);
    node->addChild(label);
    node->setPosition(kDesignWidth * 0.5f, 606.0f);
    node->setLocalZOrder(9000);
    parent->addChild(node);

    node->retain();
    g_current_toast = node;

    node->setOpacity(0);
    node->runAction(Sequence::create(FadeIn::create(0.12f), DelayTime::create(1.1f),
                                     FadeOut::create(0.28f), CallFunc::create([node]() {
                                         if (g_current_toast == node)
                                         {
                                             g_current_toast = nullptr;
                                         }
                                         node->removeFromParent();
                                         node->release();
                                     }),
                                     nullptr));
}

}  // namespace cocosthespire
