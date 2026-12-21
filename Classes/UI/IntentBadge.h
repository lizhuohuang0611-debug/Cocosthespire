// 敌人意图徽章
#ifndef COCOSTHESPIRE_UI_INTENT_BADGE_H_
#define COCOSTHESPIRE_UI_INTENT_BADGE_H_

#include "cocos2d.h"
#include "Common/BattleViewState.h"

namespace cocosthespire {

class IntentBadge : public cocos2d::Node
{
public:
    static IntentBadge* Create();
    void SetIntent(const IntentView& intent);

private:
    bool Init();

    cocos2d::DrawNode* background_ = nullptr;
    cocos2d::Label* title_ = nullptr;
    cocos2d::Label* label_ = nullptr;
    cocos2d::Label* follow_up_ = nullptr;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_INTENT_BADGE_H_
