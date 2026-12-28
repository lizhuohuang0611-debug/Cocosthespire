/***************************************************************************
  文件名称：CustomDeckBuilder.h
  功    能：声明首领测试使用的自定义牌组编辑入口。
  调用关系：测试场景传入待编辑牌组，编辑器从卡牌目录选择条目。
  说    明：增删操作直接作用于传入的牌组。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_UI_CUSTOM_DECK_BUILDER_H_
#define COCOSTHESPIRE_UI_CUSTOM_DECK_BUILDER_H_

#include <functional>
#include <vector>

#include "Core/Contracts/ContentTypes.h"

namespace cocos2d {
class Node;
}

namespace cocosthespire {

/***************************************************************************
  函数名称：CreateCustomDeckBuilder
  功    能：创建自定义牌组构建器。
  输入参数：deck：玩家永久牌组；initial_deck：初始牌组；on_close：关闭时调用的回调。
  返 回 值：创建的自定义牌组构建器节点指针。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
cocos2d::Node* CreateCustomDeckBuilder(
    std::vector<cts::battle::DeckEntry>& deck,
    std::vector<cts::battle::DeckEntry> initial_deck,
    std::function<void()> on_close);

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_CUSTOM_DECK_BUILDER_H_
