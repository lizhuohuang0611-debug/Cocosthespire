/***************************************************************************
  文件名称：IntentBadge.h
  功    能：声明用于绘制敌人的行动意图的接口和数据类型。
  调用关系：BattleScene、ReplayPlayer 引用本文件的声明，
            主要使用 BattleViewState 中的声明。
  说    明：具体实现位于 IntentBadge.cpp，调用方通过本文件使用界面控件接口。
 ***************************************************************************/
// 敌人意图徽章
#ifndef COCOSTHESPIRE_UI_INTENT_BADGE_H_
#define COCOSTHESPIRE_UI_INTENT_BADGE_H_

#include "cocos2d.h"
#include "Common/BattleViewState.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：IntentBadge
  功    能：绘制敌人的行动意图。
  说    明：继承 cocos2d::Node，实现 Create、SetIntent、Init。
 ***************************************************************************/
class IntentBadge : public cocos2d::Node {
 public:
  /***************************************************************************
    函数名称：Create
    功    能：创建意图徽章。
    输入参数：无。
    返 回 值：创建的意图徽章节点指针。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static IntentBadge* Create();
  /***************************************************************************
    函数名称：SetIntent
    功    能：设置意图。
    输入参数：intent：敌方行动意图。
    返 回 值：无。
    说    明：由 IntentBadge 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetIntent(const IntentView& intent);

 private:
  /***************************************************************************
    函数名称：Init
    功    能：初始化意图徽章的界面节点和交互状态。
    输入参数：无。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：由 IntentBadge 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool Init();

  cocos2d::DrawNode* background_ = nullptr;
  cocos2d::Label* title_ = nullptr;
  cocos2d::Label* label_ = nullptr;
  cocos2d::Label* follow_up_ = nullptr;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_INTENT_BADGE_H_
