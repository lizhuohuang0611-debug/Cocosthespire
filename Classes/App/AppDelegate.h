#pragma once

#include "platform/CCApplication.h"

namespace cocosthespire {

class AppDelegate final : private cocos2d::Application
{
public:
    AppDelegate() = default;
    ~AppDelegate() override = default;

private:
    void initGLContextAttrs() override;
    bool applicationDidFinishLaunching() override;
    void applicationDidEnterBackground() override;
    void applicationWillEnterForeground() override;
};

} // namespace cocosthespire
