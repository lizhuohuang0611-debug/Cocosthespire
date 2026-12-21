// 战斗日志抽屉
#ifndef COCOSTHESPIRE_UI_BATTLE_LOG_VIEW_H_
#define COCOSTHESPIRE_UI_BATTLE_LOG_VIEW_H_

#include <string>
#include <utility>
#include <vector>

#include "cocos2d.h"

namespace cocosthespire {

class BattleLogView : public cocos2d::Node
{
public:
    static BattleLogView* Create();

    void AddLine(const std::string& text, const cocos2d::Color3B& color);
    void Clear();
    void Toggle();
    bool IsOpen() const
    {
        return open_;
    }

private:
    bool Init();
    void Rebuild();

    cocos2d::DrawNode* panel_ = nullptr;
    cocos2d::Label* title_ = nullptr;
    cocos2d::Node* line_container_ = nullptr;
    std::vector<std::pair<std::string, cocos2d::Color3B>> lines_;
    int scroll_lines_ = 0;
    bool open_ = false;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_BATTLE_LOG_VIEW_H_
