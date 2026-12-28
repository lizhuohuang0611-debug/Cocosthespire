/***************************************************************************
  文件名称：Display.cpp
  功    能：实现处理窗口和全屏显示方式。
  调用关系：AppDelegate 引用本文件的实现，主要使用 Constants 中的声明。
  说    明：对应 Display.h 的接口，文件内辅助逻辑服务于处理窗口和全屏显示方式。
 ***************************************************************************/
#include "Common/Display.h"

#include "Common/Constants.h"
#include "cocos2d.h"

namespace cocosthespire {
#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
// 安卓窗口由 Activity 管理，游戏始终以全屏模式显示。
/***************************************************************************
  函数名称：IsFullscreen
  功    能：判断是否全屏。
  输入参数：无。
  返 回 值：true。
  说    明：以 true 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool IsFullscreen() { return true; }

/***************************************************************************
  函数名称：ToggleFullscreen
  功    能：切换全屏。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 IsFullscreen() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool ToggleFullscreen() { return IsFullscreen(); }
#else
namespace {

/***************************************************************************
  函数名称：GetDesktopView
  功    能：读取桌面视图。
  输入参数：无。
  返 回 值：cocos2dOpenGL视图Impl指针。
  说    明：处理过程中调用 cocos2d::Director::getInstance。
 ***************************************************************************/
cocos2d::GLViewImpl* GetDesktopView() {
  auto* view = cocos2d::Director::getInstance()->getOpenGLView();
  return dynamic_cast<cocos2d::GLViewImpl*>(view);
}

}  // namespace

/***************************************************************************
  函数名称：IsFullscreen
  功    能：判断是否全屏。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：以 view != nullptr && view->isFullscreen() 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool IsFullscreen() {
  auto* view = GetDesktopView();
  return view != nullptr && view->isFullscreen();
}

/***************************************************************************
  函数名称：ToggleFullscreen
  功    能：切换全屏。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 GetDesktopView、view->isFullscreen、view->setWindowed。
 ***************************************************************************/
bool ToggleFullscreen() {
  auto* view = GetDesktopView();
  if (view == nullptr) {
    return false;
  }
  if (view->isFullscreen()) {
    view->setWindowed(static_cast<int>(kDesignWidth),
                      static_cast<int>(kDesignHeight));
  } else {
    view->setFullscreen();
  }
  return view->isFullscreen();
}

#endif
}  // namespace cocosthespire
