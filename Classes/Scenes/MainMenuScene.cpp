#include "Common/AdventureSave.h"
#include "Common/Constants.h"
#include "Common/Display.h"
#include "Common/GameSession.h"
#include "Common/SceneRouter.h"
#include "Scenes/Scenes.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

class MainMenuLayer : public Layer
{
public:
    static MainMenuLayer* Create()
    {
        auto* layer = new (std::nothrow) MainMenuLayer();
        if (layer != nullptr && layer->init())
        {
            layer->autorelease();
            return layer;
        }
        CC_SAFE_DELETE(layer);
        return nullptr;
    }

    bool init() override
    {
        if (!Layer::init())
        {
            return false;
        }
        theme::AddBackground(this);

        auto* title = theme::MakeLabel("COCOS THE SPIRE", 62.0f, theme::kGold);
        title->enableShadow(Color4B(0, 0, 0, 160), Size(3, -3));
        title->setPosition(kDesignWidth * 0.5f, 580.0f);
        addChild(title);

        auto* subtitle = theme::MakeLabel("尖塔回响 · 卡组构筑冒险", 22.0f, theme::kTextDim);
        subtitle->setPosition(kDesignWidth * 0.5f, 534.0f);
        addChild(subtitle);

        auto* divider = DrawNode::create();
        divider->drawSegment(Vec2(500, 506), Vec2(780, 506), 1.0f,
                             theme::ToColor4F(theme::kGold, 0.35f));
        addChild(divider);

        const bool has_save = HasSaveFile();
        float button_y = 438.0f;
        if (has_save)
        {
            auto* cont = FlatButton::Create("继续游戏", Size(320, 62), [this]() {
                if (GameSession::Get().LoadGame(SaveFilePath()))
                {
                    SceneRouter::GoToMap();
                }
                else
                {
                    Toast::Show(this, "读档失败，存档可能已损坏");
                }
            });
            cont->SetAccent(true);
            cont->setPosition(kDesignWidth * 0.5f, button_y);
            addChild(cont);
            button_y -= 76.0f;
        }

        auto* start = FlatButton::Create("开始冒险", Size(320, 62),
                                         []() { SceneRouter::GoToCharacterSelect(); });
        if (!has_save)
        {
            start->SetAccent(true);
        }
        start->setPosition(kDesignWidth * 0.5f, button_y);
        addChild(start);
        button_y -= 76.0f;

        auto* online = FlatButton::Create("联机合作", Size(320, 62),
                                          []() { SceneRouter::GoToOnline(); });
        online->setPosition(kDesignWidth * 0.5f, button_y);
        addChild(online);
        button_y -= 76.0f;

        auto* boss_test = FlatButton::Create("Boss 测试", Size(320, 62),
                                             []() { SceneRouter::GoToBossTest(); });
        boss_test->setPosition(kDesignWidth * 0.5f, button_y);
        addChild(boss_test);
        button_y -= 76.0f;

        auto* quit =
            FlatButton::Create("退出游戏", Size(320, 62), []() { Director::getInstance()->end(); });
        quit->setPosition(kDesignWidth * 0.5f, button_y);
        addChild(quit);

        auto* hint = theme::MakeLabel("鼠标拖拽手牌出牌 · 空格结束回合 · Tab 查看战斗历史 · F11 全屏",
                                      15.0f, theme::kTextDim);
        hint->setPosition(kDesignWidth * 0.5f, 88.0f);
        addChild(hint);

        FlatButton* fullscreen = nullptr;
        fullscreen = FlatButton::Create("全屏", Size(130, 40), [fullscreen]() {
            const bool now_fullscreen = ToggleFullscreen();
            if (fullscreen != nullptr)
            {
                fullscreen->SetText(now_fullscreen ? "窗口化" : "全屏");
            }
        });
        fullscreen->SetFontSize(16.0f);
        fullscreen->setPosition(kDesignWidth - 105.0f, 48.0f);
        addChild(fullscreen);

        auto* footer =
            theme::MakeLabel("程序设计范式 2026 · 选题三 · 卡组构筑冒险", 14.0f, theme::kTextDim);
        footer->setPosition(kDesignWidth * 0.5f, 36.0f);
        addChild(footer);
        return true;
    }
};

}  // namespace

Scene* CreateMainMenuScene()
{
    auto* scene = Scene::create();
    if (auto* layer = MainMenuLayer::Create())
    {
        scene->addChild(layer);
    }
    return scene;
}

}  // namespace cocosthespire
