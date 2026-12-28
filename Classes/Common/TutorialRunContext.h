/***************************************************************************
  文件名称：TutorialRunContext.h
  功    能：保存教程场景共享的会话及进度。
  调用关系：SceneRouter、BattleScene、MapScene 引用本文件的声明，
            主要使用 GameSession、TutorialController 中的声明。
  说    明：使用 GameSession、TutorialController 定义的类型表达应用公共层数据。
 ***************************************************************************/
#pragma once

#include <memory>

#include "Common/GameSession.h"
#include "Common/TutorialController.h"

namespace cocosthespire {

// 活动场景共享此对象，常规单例保持不变。
/***************************************************************************
  类型名称：TutorialRunContext
  功    能：保存教程场景共享的会话及进度。
  说    明：场景切换时沿用同一教学控制器，退出标记用于协调离开流程。
 ***************************************************************************/
struct TutorialRunContext {
  std::unique_ptr<GameSession> session;
  TutorialController controller;
  bool exiting = false;
};

}  // namespace cocosthespire
