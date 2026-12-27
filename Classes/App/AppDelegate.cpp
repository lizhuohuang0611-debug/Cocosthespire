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

void AppDelegate::initGLContextAttrs() {
  GLContextAttrs attributes = {8, 8, 8, 8, 24, 8, 0};
  cocos2d::GLView::setGLContextAttrs(attributes);
}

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

void AppDelegate::applicationDidEnterBackground() {
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "background");
#endif
  cocos2d::Director::getInstance()->stopAnimation();
}

void AppDelegate::applicationWillEnterForeground() {
#if defined(__ANDROID__)
  // 渲染线程恢复时先消费断线及房间暂停消息，再由现有场景刷新。
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "foreground");
  OnlineGame::Get().lobby().Poll();
#endif
  cocos2d::Director::getInstance()->startAnimation();
}

}  // namespace cocosthespire
