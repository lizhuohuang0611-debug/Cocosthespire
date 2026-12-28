/****************************************************************************
Copyright (c) 2015-2016 Chukong Technologies Inc.
Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.

http://www.cocos2d-x.org

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
****************************************************************************/
/***************************************************************************
  文件名称：AppActivity.java
  功    能：接入 Android 应用启动和系统导航配置。
  调用关系：由 Android 创建活动，Cocos2dxActivity 管理渲染视图及生命周期。
  说    明：在父类创建视图前设置虚拟按键选项，启动后记录版本和设备信息。
 ***************************************************************************/
package org.cocosthespire.game;

import android.os.Build;
import android.os.Bundle;
import android.util.Log;

import org.cocos2dx.lib.Cocos2dxActivity;

/***************************************************************************
  类型名称：AppActivity
  功    能：提供 Android 横屏游戏活动入口。
  说    明：继承 Cocos2dxActivity，通过覆写 onCreate 配置启动行为。
 ***************************************************************************/
public class AppActivity extends Cocos2dxActivity {
  /***************************************************************************
    函数名称：onCreate
    功    能：配置系统导航栏并初始化游戏活动。
    输入参数：savedInstanceState：系统保存的活动状态，首次创建时可为空。
    返 回 值：无。
    说    明：先禁用虚拟按键，再调用父类初始化，最后记录应用版本、SDK 和首选 ABI。
   ***************************************************************************/
  @Override
  protected void onCreate(Bundle savedInstanceState) {
    super.setEnableVirtualButton(false);
    super.onCreate(savedInstanceState);
    Log.i("CTS_NET",
        "version=" + BuildConfig.VERSION_NAME + " sdk=" + Build.VERSION.SDK_INT
            + " abi=" + Build.SUPPORTED_ABIS[0]);
  }
}
