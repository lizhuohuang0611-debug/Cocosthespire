#ifndef COCOSTHESPIRE_UI_RUN_RECAP_H_
#define COCOSTHESPIRE_UI_RUN_RECAP_H_

#include <functional>
#include <memory>

#include "cocos2d.h"
#include "Content/RunStatistics.h"

namespace cocosthespire {

// Read-only local snapshot. The owning scene keeps control of polling and gameplay.
class RunRecap : public cocos2d::Node
{
public:
    using OnClose = std::function<void()>;

    static RunRecap* Open(cocos2d::Node* parent, cts::content::RunStatistics statistics,
                          OnClose on_close = {});
    static RunRecap* OpenHistory(cocos2d::Node* parent, OnClose on_close = {});
    ~RunRecap() override;
    void Close();

private:
    struct Model;
    RunRecap();
    static RunRecap* OpenPanel(cocos2d::Node* parent, std::unique_ptr<Model> model,
                               OnClose on_close);
    bool Init(std::unique_ptr<Model> model, OnClose on_close);
    void Render();
    void RequestRender();
    void OpenFightReplay();

    std::unique_ptr<Model> model_;
    OnClose on_close_;
    cocos2d::Node* chrome_ = nullptr;
    cocos2d::Node* body_ = nullptr;
    bool replay_open_ = false;
    bool closed_ = false;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_RUN_RECAP_H_
