// 状态图标行：力量/易伤/中毒等
#ifndef COCOSTHESPIRE_UI_STATUS_ROW_H_
#define COCOSTHESPIRE_UI_STATUS_ROW_H_

#include <vector>

#include "cocos2d.h"
#include "Common/GameTypes.h"

namespace cocosthespire {

class StatusRow : public cocos2d::Node
{
public:
    static StatusRow* Create();
    void SetStatuses(const std::vector<StatusStack>& statuses);

private:
    bool Init();
    void Rebuild();

    std::vector<StatusStack> statuses_;
    cocos2d::Node* container_ = nullptr;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_STATUS_ROW_H_
