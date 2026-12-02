#include "AppDelegate.h"

#include "Scenes/HelloWorldScene.h"
#include "cocos2d.h"

namespace cocosthespire {

void AppDelegate::initGLContextAttrs()
{
    GLContextAttrs attributes = {8, 8, 8, 8, 24, 8, 0};
    cocos2d::GLView::setGLContextAttrs(attributes);
}

bool AppDelegate::applicationDidFinishLaunching()
{
    constexpr float windowWidth = 960.0f;
    constexpr float windowHeight = 540.0f;

    auto* director = cocos2d::Director::getInstance();
    auto* view = cocos2d::GLViewImpl::createWithRect(
        "CocosTheSpire", cocos2d::Rect(0, 0, windowWidth, windowHeight));
    if (!view)
    {
        return false;
    }

    director->setOpenGLView(view);
    view->setDesignResolutionSize(windowWidth, windowHeight, ResolutionPolicy::SHOW_ALL);

    auto* scene = HelloWorldScene::create();
    if (!scene)
    {
        return false;
    }

    director->runWithScene(scene);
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
