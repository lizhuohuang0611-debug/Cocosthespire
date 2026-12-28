/***************************************************************************
  文件名称：AppDelegate.cpp
  功    能：实现接入 Cocos2d-x 启动、前后台切换及图形上下文配置。
  调用关系：由 Cocos2d-x 调用生命周期回调，SceneRouter 创建主菜单。
  说    明：Android 使用引擎已有视图，桌面端创建窗口并注册全屏快捷键。
 ***************************************************************************/
#include "AppDelegate.h"

#include "Common/Constants.h"
#include "Common/Display.h"
#include "Common/SceneRouter.h"
#include "cocos2d.h"

#if defined(__ANDROID__)
#include <android/log.h>
#include "Common/OnlineGame.h"
#include "Protocol/Codec.h"
#include "Protocol/DiscoveryTypes.h"
#endif

namespace cocosthespire {

/***************************************************************************
  函数名称：AppDelegate::initGLContextAttrs
  功    能：配置图形上下文的颜色、深度和模板缓冲。
  输入参数：无。
  返 回 值：无。
  说    明：在引擎创建渲染环境时设置 GLView 的属性。
 ***************************************************************************/
void AppDelegate::initGLContextAttrs() {
  GLContextAttrs attributes = {8, 8, 8, 8, 24, 8, 0};
  cocos2d::GLView::setGLContextAttrs(attributes);
}

/***************************************************************************
  函数名称：AppDelegate::applicationDidFinishLaunching
  功    能：初始化渲染视图并进入主菜单。
  输入参数：无。
  返 回 值：视图可用且完成初始化时为 true，视图缺失时为 false。
  说    明：Android 使用已有视图，桌面创建窗口并注册 F11，动画间隔设为六十分之一秒。
 ***************************************************************************/
bool AppDelegate::applicationDidFinishLaunching() {
  auto* director = cocos2d::Director::getInstance();
#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "protocol=%u discovery=%u",
                      cts::protocol::kProtocolVersion,
                      cts::protocol::kDiscoveryVersion);
  // 安卓渲染线程在启动应用前已创建视图并设置屏幕尺寸。
  auto* view = director->getOpenGLView();
#else
  auto* view = cocos2d::GLViewImpl::createWithRect(
      "CocosTheSpire", cocos2d::Rect(0, 0, kDesignWidth, kDesignHeight), 1.0f,
      true);
#endif
  if (!view) {
    return false;
  }

#if CC_TARGET_PLATFORM != CC_PLATFORM_ANDROID
  director->setOpenGLView(view);
#endif
  view->setDesignResolutionSize(kDesignWidth, kDesignHeight,
                                ResolutionPolicy::SHOW_ALL);
  director->setDisplayStats(false);
  director->setAnimationInterval(1.0f / 60.0f);

#if CC_TARGET_PLATFORM != CC_PLATFORM_ANDROID
  // F11 在任意场景切换全屏 / 窗口化。
  auto* hotkeys = cocos2d::EventListenerKeyboard::create();
  hotkeys->onKeyPressed = [](cocos2d::EventKeyboard::KeyCode code,
                             cocos2d::Event*) {
    if (code == cocos2d::EventKeyboard::KeyCode::KEY_F11) {
      ToggleFullscreen();
    }
  };
  director->getEventDispatcher()->addEventListenerWithFixedPriority(hotkeys, 1);
#endif

  SceneRouter::GoToMainMenu();
  return true;
}

/***************************************************************************
  函数名称：AppDelegate::applicationDidEnterBackground
  功    能：暂停后台应用的动画循环。
  输入参数：无。
  返 回 值：无。
  说    明：调用 Director::stopAnimation 暂停画面更新。
 ***************************************************************************/
void AppDelegate::applicationDidEnterBackground() {
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "background");
#endif
  cocos2d::Director::getInstance()->stopAnimation();
}

/***************************************************************************
  函数名称：AppDelegate::applicationWillEnterForeground
  功    能：恢复应用的前台更新。
  输入参数：无。
  返 回 值：无。
  说    明：Android 先轮询大厅处理断线或暂停消息。
 ***************************************************************************/
void AppDelegate::applicationWillEnterForeground() {
#if defined(__ANDROID__)
  // 渲染线程恢复时先消费断线及房间暂停消息，再由现有场景刷新。
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "foreground");
  OnlineGame::Get().lobby().Poll();
#endif
  cocos2d::Director::getInstance()->startAnimation();
}

}  // namespace cocosthespire
