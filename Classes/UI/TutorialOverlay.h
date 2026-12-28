/***************************************************************************
  文件名称：TutorialOverlay.h
  功    能：声明用于在场景上叠加教程提示和操作引导的接口和数据类型。
  调用关系：SceneRouter、BattleScene、MapScene 引用本文件的声明。
  说    明：具体实现位于 TutorialOverlay.cpp，调用方通过本文件使用界面控件接口。
 ***************************************************************************/
#pragma once

#include <memory>
#include <string>

#include "cocos2d.h"

namespace cocosthespire {

struct TutorialRunContext;
struct BattleViewState;
class FlatButton;

/***************************************************************************
  类型名称：TutorialOverlay
  功    能：在场景上叠加教程提示和操作引导。
  说    明：继承 cocos2d::Node，实现 Create、CreateEndScene、Refresh。
 ***************************************************************************/
class TutorialOverlay final : public cocos2d::Node {
 public:
  /***************************************************************************
    函数名称：Create
    功    能：创建教程覆盖层。
    输入参数：tutorial：教程上下文。
    返 回 值：创建的教程覆盖层节点指针。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static TutorialOverlay* Create(std::shared_ptr<TutorialRunContext> tutorial);
  /***************************************************************************
    函数名称：CreateEndScene
    功    能：创建教程覆盖层。
    输入参数：success：是否成功。
    返 回 值：创建的教程覆盖层节点指针。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static cocos2d::Scene* CreateEndScene(bool success);
  /***************************************************************************
    函数名称：Refresh
    功    能：更新的显示状态。
    输入参数：battle：战斗界面状态，默认为 nullptr。
    返 回 值：无。
    说    明：由 TutorialOverlay 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void Refresh(const BattleViewState* battle = nullptr);
  /***************************************************************************
    函数名称：HelpVisible
    功    能：帮助可见。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 !hidden_ 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool HelpVisible() const { return !hidden_; }

 private:
  /***************************************************************************
    函数名称：Init
    功    能：初始化教程覆盖层的界面节点和交互状态。
    输入参数：tutorial：教程上下文。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：由 TutorialOverlay 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool Init(std::shared_ptr<TutorialRunContext> tutorial);
  /***************************************************************************
    函数名称：Confirm
    功    能：确认当前教程提示。
    输入参数：无。
    返 回 值：无。
    说    明：由 TutorialOverlay 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void Confirm();
  /***************************************************************************
    函数名称：ToggleHelp
    功    能：切换帮助。
    输入参数：无。
    返 回 值：无。
    说    明：由 TutorialOverlay 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void ToggleHelp();

  std::shared_ptr<TutorialRunContext> tutorial_;
  cocos2d::Node* content_ = nullptr;
  cocos2d::DrawNode* compact_panel_ = nullptr;
  cocos2d::Label* title_ = nullptr;
  cocos2d::Label* hint_ = nullptr;
  FlatButton* confirm_ = nullptr;
  FlatButton* skip_ = nullptr;
  FlatButton* hide_ = nullptr;
  bool hidden_ = false;
};

}  // namespace cocosthespire
