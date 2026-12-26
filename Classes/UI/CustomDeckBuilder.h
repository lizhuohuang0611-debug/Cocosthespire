// 全怪物测试的自定义卡组编辑器：从全卡池增删卡牌，直接修改传入的卡组。
#ifndef COCOSTHESPIRE_UI_CUSTOM_DECK_BUILDER_H_
#define COCOSTHESPIRE_UI_CUSTOM_DECK_BUILDER_H_

#include <functional>
#include <vector>

#include "Core/Contracts/ContentTypes.h"

namespace cocos2d {
class Node;
}

namespace cocosthespire {

cocos2d::Node* CreateCustomDeckBuilder(std::vector<cts::battle::DeckEntry>& deck,
                                       std::vector<cts::battle::DeckEntry> initial_deck,
                                       std::function<void()> on_close);

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_CUSTOM_DECK_BUILDER_H_
