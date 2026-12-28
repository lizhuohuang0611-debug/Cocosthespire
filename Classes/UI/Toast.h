/***************************************************************************
  文件名称：Toast.h
  功    能：提供短时提示信息。
  调用关系：BattleScene、BossTestScene、CharacterSelectScene 引用本文件的声明。
  说    明：具体实现位于 Toast.cpp，调用方通过本文件使用界面控件接口。
 ***************************************************************************/
// 轻提示：非法操作 / 状态变化
#ifndef COCOSTHESPIRE_UI_TOAST_H_
#define COCOSTHESPIRE_UI_TOAST_H_

#include <string>

#include "cocos2d.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：Toast
  功    能：提供短时提示信息。
  说    明：通过 Show 提供相关操作。
 ***************************************************************************/
class Toast {
 public:
  /***************************************************************************
    函数名称：Show
    功    能：显示提示的操作。
    输入参数：parent：容纳控件的父节点；text：待处理的文本。
    返 回 值：无。
    说    明：由界面调用，提示节点随场景管理。
   ***************************************************************************/
  static void Show(cocos2d::Node* parent, const std::string& text);
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_TOAST_H_
