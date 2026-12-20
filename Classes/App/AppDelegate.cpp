#include "AppDelegate.h"

#include "Common/Constants.h"
#include "Common/Display.h"
#include "Common/SceneRouter.h"
#include "cocos2d.h"

namespace cocosthespire {

void AppDelegate::initGLContextAttrs()
{
    GLContextAttrs attributes = {8, 8, 8, 8, 24, 8, 0};
    cocos2d::GLView::setGLContextAttrs(attributes);
}

bool AppDelegate::applicationDidFinishLaunching()
{
    auto* director = cocos2d::Director::getInstance();
    auto* view = cocos2d::GLViewImpl::createWithRect(
        "CocosTheSpire", cocos2d::Rect(0, 0, kDesignWidth, kDesignHeight), 1.0f, true);
    if (!view)
    {
        return false;
    }

    director->setOpenGLView(view);
    view->setDesignResolutionSize(kDesignWidth, kDesignHeight, ResolutionPolicy::SHOW_ALL);
    director->setDisplayStats(false);
    director->setAnimationInterval(1.0f / 60.0f);

    // F11 在任意场景切换全屏 / 窗口化。
    auto* hotkeys = cocos2d::EventListenerKeyboard::create();
    hotkeys->onKeyPressed = [](cocos2d::EventKeyboard::KeyCode code, cocos2d::Event*) {
        if (code == cocos2d::EventKeyboard::KeyCode::KEY_F11)
        {
            ToggleFullscreen();
        }
    };
    director->getEventDispatcher()->addEventListenerWithFixedPriority(hotkeys, 1);

    SceneRouter::GoToMainMenu();
    return true;
}

void AppDelegate::applicationDidEnterBackground()
{
    cocos2d::Director::getInstance()->stopAnimation();
}

void AppDelegate::applicationWillEnterForeground()
{
    cocos2d::Director::getInstance()->startAnimation();
}

} // namespace cocosthespire
