// 轻提示：非法操作 / 状态变化
#ifndef COCOSTHESPIRE_UI_TOAST_H_
#define COCOSTHESPIRE_UI_TOAST_H_

#include <string>

#include "cocos2d.h"

namespace cocosthespire {

class Toast
{
public:
    static void Show(cocos2d::Node* parent, const std::string& text);
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_TOAST_H_
