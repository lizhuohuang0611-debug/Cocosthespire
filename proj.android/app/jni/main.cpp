// 安卓原生入口，应用实例由引擎启动回调创建。
#include <jni.h>

#include <memory>

#include "App/AppDelegate.h"

namespace {
std::unique_ptr<cocosthespire::AppDelegate> app;
}  // namespace

/***************************************************************************
  函数名称：cocos_android_app_init
  功    能：创建游戏应用实例。
  输入参数：引擎传入的 JNI 环境。
  返 回 值：无。
  说    明：应用实例在原生库生命周期内保持有效。
 ***************************************************************************/
void cocos_android_app_init(JNIEnv*) {
    app = std::make_unique<cocosthespire::AppDelegate>();
}
