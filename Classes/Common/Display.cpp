#include "Common/Display.h"

#include "Common/Constants.h"
#include "cocos2d.h"

namespace cocosthespire {
namespace {

cocos2d::GLViewImpl* GetDesktopView()
{
    auto* view = cocos2d::Director::getInstance()->getOpenGLView();
    return dynamic_cast<cocos2d::GLViewImpl*>(view);
}

} // namespace

bool IsFullscreen()
{
    auto* view = GetDesktopView();
    return view != nullptr && view->isFullscreen();
}

bool ToggleFullscreen()
{
    auto* view = GetDesktopView();
    if (view == nullptr)
    {
        return false;
    }
    if (view->isFullscreen())
    {
        view->setWindowed(static_cast<int>(kDesignWidth), static_cast<int>(kDesignHeight));
    }
    else
    {
        view->setFullscreen();
    }
    return view->isFullscreen();
}

} // namespace cocosthespire
