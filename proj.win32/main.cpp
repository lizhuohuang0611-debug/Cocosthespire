/***************************************************************************
  文件名称：main.cpp
  功    能：创建 Windows 应用对象并启动游戏主循环。
  调用关系：Windows 入口创建 AppDelegate，调用 cocos2d::Application::run。
  说    明：使用 WIN32_LEAN_AND_MEAN 避免旧 Winsock 声明冲突。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：wWinMain
  功    能：创建游戏应用并运行 Cocos2d-x 主循环。
  输入参数：应用实例句柄：由 Windows 传入，本入口未使用；前一实例句柄：由 Windows 传入，本入口未使用；
            命令行文本：由 Windows 传入，本入口未使用；窗口显示方式：由 Windows 传入，本入口未使用。
  返 回 值：引擎 run 返回的进程退出码。
  说    明：应用对象在主循环返回前保持有效。
 ***************************************************************************/
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  cocosthespire::AppDelegate app;
  return cocos2d::Application::getInstance()->run();
}