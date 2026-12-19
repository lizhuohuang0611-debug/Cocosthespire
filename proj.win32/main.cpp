// 防止 Windows 头文件自动引入旧版 Winsock 网络接口，
// 避免与 Cocos2d-x 使用的 Winsock 2 发生声明冲突。
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#include "App/AppDelegate.h"
#include "cocos2d.h"

// Windows 平台的游戏程序入口。
// 创建应用对象，并启动 Cocos2d-x 的主循环。
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    cocosthespire::AppDelegate app;
    return cocos2d::Application::getInstance()->run();
}