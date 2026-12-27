#pragma once

#include <memory>
#include <string>

#include "cocos2d.h"

namespace cocosthespire {

struct TutorialRunContext;
struct BattleViewState;
class FlatButton;

class TutorialOverlay final : public cocos2d::Node
{
public:
    static TutorialOverlay* Create(std::shared_ptr<TutorialRunContext> tutorial);
    static cocos2d::Scene* CreateEndScene(bool success);
    void Refresh(const BattleViewState* battle = nullptr);
    bool HelpVisible() const { return !hidden_; }

private:
    bool Init(std::shared_ptr<TutorialRunContext> tutorial);
    void Confirm();
    void ToggleHelp();

    std::shared_ptr<TutorialRunContext> tutorial_;
    cocos2d::Node* content_ = nullptr;
    cocos2d::DrawNode* compact_panel_ = nullptr;
    cocos2d::Label* title_ = nullptr;
    cocos2d::Label* hint_ = nullptr;
    FlatButton* confirm_ = nullptr;
    FlatButton* skip_ = nullptr;
    FlatButton* hide_ = nullptr;
    bool hidden_ = false;
};

} // namespace cocosthespire
