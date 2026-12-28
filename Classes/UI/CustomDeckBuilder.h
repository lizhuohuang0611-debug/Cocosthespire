/***************************************************************************
  文件名称：CustomDeckBuilder.h
  功    能：声明用于组织自定义牌组的编辑与选择的接口和数据类型。
  调用关系：BossTestScene 引用本文件的声明，主要使用 ContentTypes 中的声明。
  说    明：具体实现位于 CustomDeckBuilder.cpp，调用方通过本文件使用界面控件接口。
 ***************************************************************************/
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
