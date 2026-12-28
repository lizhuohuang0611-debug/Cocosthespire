/***************************************************************************
  文件名称：main.cpp
  功    能：为 Android 引擎启动回调创建应用对象。
  调用关系：由 Android 原生启动流程调用 cocos_android_app_init。
  说    明：用 unique_ptr 持有 AppDelegate，应用对象的生命周期覆盖原生库的运行期。
 ***************************************************************************/
// 安卓原生入口，应用实例由引擎启动回调创建。
#include <jni.h>

#include <memory>

#include "App/AppDelegate.h"

namespace {
std::unique_ptr<cocosthespire::AppDelegate> app;
}  // namespace

/***************************************************************************
  函数名称：cocos_android_app_init
  功    能：创建安卓原生游戏应用对象。
  输入参数：未命名参数：引擎传入的 JNI 环境，本函数未使用。
  返 回 值：无。
  说    明：由引擎启动时调用，使用独占指针保存应用实例。
 ***************************************************************************/
void cocos_android_app_init(JNIEnv*) {
  app = std::make_unique<cocosthespire::AppDelegate>();
}
