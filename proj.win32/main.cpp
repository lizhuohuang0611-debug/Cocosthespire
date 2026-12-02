#include "App/AppDelegate.h"

#include <windows.h>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    cocosthespire::AppDelegate app;
    return cocos2d::Application::getInstance()->run();
}
