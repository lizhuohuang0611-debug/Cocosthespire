#include <array>
#include <string>

#include "App/ProjectVersion.h"
#include "Audio/MusicManager.h"
#include "Common/AdventureSave.h"
#include "Common/Constants.h"
#include "Common/GameSession.h"
#include "Common/SceneRouter.h"
#include "Scenes/Scenes.h"
#include "Scenes/TutorialDemos.h"
#include "UI/RunRecap.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

struct TutorialPage
{
    const char* title;
    const char* description;
    void (*play)(Node*, Label*);
};

constexpr std::array<TutorialPage, 4> kTutorialPages{{
    {"走地图", "沿地图连线选择下一间房。击败沿路的敌人和首领，继续攀登。", tutorial::PlayMap},
    {"用手牌战斗", "每回合抽牌并恢复能量，牌左上角是费用。单体攻击拖向敌人再松手，"
                    "无需选目标的牌可直接点击。", tutorial::PlayAttack},
    {"格挡与回合", "看敌人头顶的意图，先用格挡保护自己。点击结束回合或按空格，轮到敌人行动。", tutorial::PlayBlock},
    {"调整牌组", "战后可以选一张奖励牌，也可以跳过。火堆可选择休息、升级一张牌，或从牌组删除一张牌；"
                 "商店可购物或删牌。", tutorial::PlayReward},
}};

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
        MusicManager::Get().PlayMainMenu();
        menu_ = Node::create();
        addChild(menu_);

        auto* title = theme::MakeLabel("COCOS THE SPIRE", 62.0f, theme::kGold);
        title->enableShadow(Color4B(0, 0, 0, 160), Size(3, -3));
        title->setPosition(kDesignWidth * 0.5f, 580.0f);
        menu_->addChild(title);

        auto* subtitle = theme::MakeLabel("尖塔回响 · 卡组构筑冒险", 22.0f, theme::kTextDim);
        subtitle->setPosition(kDesignWidth * 0.5f, 534.0f);
        menu_->addChild(subtitle);

        auto* divider = DrawNode::create();
        divider->drawSegment(Vec2(500, 506), Vec2(780, 506), 1.0f,
                             theme::ToColor4F(theme::kGold, 0.35f));
        menu_->addChild(divider);

        CreateMusicToggleButton(menu_, Vec2(kDesignWidth - 132.0f, 660.0f));
        auto* tutorial = FlatButton::Create("新手教程", Size(150, 44),
                                            [this]() { ShowTutorialIntro(); });
        tutorial->setPosition(kDesignWidth - 304.0f, 660.0f);
        menu_->addChild(tutorial);
        auto* history = FlatButton::Create("冒险历史", Size(150, 44), [this]() {
            if (history_ == nullptr)
            {
                history_ = RunRecap::OpenHistory(this, [this]() { history_ = nullptr; });
            }
        });
        history->setPosition(kDesignWidth - 476.0f, 660.0f);
        menu_->addChild(history);
        auto* library = FlatButton::Create("卡牌图鉴", Size(160, 44),
                                           []() { SceneRouter::GoToCardLibrary(); });
        library->SetAccent(true);
        library->setPosition(632.0f, 660.0f);
        menu_->addChild(library);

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
            menu_->addChild(cont);
            button_y -= 76.0f;
        }

        auto* start = FlatButton::Create("开始冒险", Size(320, 62),
                                         []() { SceneRouter::GoToCharacterSelect(); });
        if (!has_save)
        {
            start->SetAccent(true);
        }
        start->setPosition(kDesignWidth * 0.5f, button_y);
        menu_->addChild(start);
        button_y -= 76.0f;

        auto* online = FlatButton::Create("联机合作", Size(320, 62),
                                          []() { SceneRouter::GoToOnline(); });
        online->setPosition(kDesignWidth * 0.5f, button_y);
        menu_->addChild(online);
        button_y -= 76.0f;

        auto* monster_test = FlatButton::Create("全怪物测试", Size(320, 62),
                                                []() { SceneRouter::GoToBossTest(); });
        monster_test->setPosition(kDesignWidth * 0.5f, button_y);
        menu_->addChild(monster_test);
        button_y -= 76.0f;

        auto* quit =
            FlatButton::Create("退出游戏", Size(320, 62), []() { Director::getInstance()->end(); });
        quit->setPosition(kDesignWidth * 0.5f, button_y);
        menu_->addChild(quit);

        auto* hint = theme::MakeLabel("鼠标拖拽手牌出牌 · 空格结束回合 · Tab 查看战斗历史 · F11 全屏",
                                      15.0f, theme::kTextDim);
        hint->setPosition(kDesignWidth * 0.5f, 88.0f);
        menu_->addChild(hint);

        auto* footer = theme::MakeLabel(
            std::string("程序设计范式 2026 · 选题三 · 卡组构筑冒险 · ") + kProjectVersionLabel,
            14.0f, theme::kTextDim);
        footer->setPosition(kDesignWidth * 0.5f, 36.0f);
        menu_->addChild(footer);

        auto* keyboard = EventListenerKeyboard::create();
        keyboard->onKeyReleased = [this](EventKeyboard::KeyCode key, Event*) {
            if (key != EventKeyboard::KeyCode::KEY_ESCAPE) return;
            if (tutorial_intro_ && tutorial_intro_->isVisible())
            {
                tutorial_intro_->setVisible(false);
                menu_->setVisible(true);
            }
            else if (tutorial_ && tutorial_->isVisible())
            {
                HideTutorial();
            }
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboard, this);
        return true;
    }

private:
    void ShowTutorialIntro()
    {
        if (!tutorial_intro_)
        {
            tutorial_intro_ = Node::create();
            addChild(tutorial_intro_);
            auto* panel = DrawNode::create();
            theme::DrawPanel(panel, Rect(250, 170, 780, 386), 12.0f, theme::kPanelFill, theme::kPanelBorder);
            tutorial_intro_->addChild(panel);
            auto* heading = theme::MakeLabel("新手教程 · 实战练习", 34.0f, theme::kGold);
            heading->setPosition(640, 490);
            tutorial_intro_->addChild(heading);
            auto* text = theme::MakeWrappedLabel(
                "扮演铁甲战士，亲手走地图、打赢一场战斗并处理奖励。"
                "\n\n使用固定种子，每次都可从相同开局重试。练习不占用正式存档。",
                20.0f, 602.0f, theme::kText);
            text->setPosition(640, 429);
            tutorial_intro_->addChild(text);
            const auto add = [this](const char* label, float x, const std::function<void()>& action, bool accent) {
                auto* button = FlatButton::Create(label, Size(195, 51), action);
                button->SetAccent(accent);
                button->setPosition(x, 248);
                tutorial_intro_->addChild(button);
            };
            add("开始实战教程", 424, [this]() {
                if (!SceneRouter::StartTutorial()) Toast::Show(this, "无法启动教程，请稍后重试");
            }, true);
            add("查看操作说明", 640, [this]() {
                tutorial_intro_->setVisible(false);
                ShowTutorial();
            }, false);
            add("返回", 856, [this]() {
                tutorial_intro_->setVisible(false);
                menu_->setVisible(true);
            }, false);
        }
        menu_->setVisible(false);
        tutorial_intro_->setVisible(true);
    }

    void ShowTutorial()
    {
        if (tutorial_ == nullptr)
        {
            tutorial_ = Node::create();
            addChild(tutorial_);
            const float center_x = kDesignWidth * 0.5f;
            auto* panel = DrawNode::create();
            theme::DrawPanel(panel, Rect(center_x - 400.0f, 62.0f, 800.0f, 596.0f), 12.0f,
                             theme::kPanelFill, theme::kPanelBorder);
            theme::DrawPanel(panel, Rect(center_x - 330.0f, 188.0f, 660.0f, 304.0f), 10.0f,
                             theme::kPanelFillLight, theme::ToColor4F(theme::kGold, 0.24f));
            tutorial_->addChild(panel);

            auto* title = theme::MakeLabel("新手教程", 34.0f, theme::kGold);
            title->setPosition(center_x, 614.0f);
            tutorial_->addChild(title);

            constexpr float controls_y = 110.0f;
            const auto button = [this, controls_y](const char* text, float x, const std::function<void()>& click) {
                auto* control = FlatButton::Create(text, Size(152, 46), click);
                control->setPosition(x, controls_y);
                tutorial_->addChild(control, 2);
                return control;
            };
            previous_page_ = button("上一页", center_x - 264.0f,
                                    [this]() { ShowTutorialPage(tutorial_page_ - 1); });
            button("重播", center_x - 88.0f, [this]() { ShowTutorialPage(tutorial_page_); });
            next_page_ = button("下一页", center_x + 88.0f,
                                [this]() { ShowTutorialPage(tutorial_page_ + 1); });
            next_page_->SetAccent(true);
            button("返回主菜单", center_x + 264.0f, [this]() { HideTutorial(); });
        }
        menu_->setVisible(false);
        tutorial_->setVisible(true);
        ShowTutorialPage(0);
    }

    void ShowTutorialPage(int page)
    {
        const int count = static_cast<int>(kTutorialPages.size());
        if (page < 0 || page >= count)
        {
            return;
        }
        ClearTutorialDemo();
        tutorial_page_ = page;
        previous_page_->SetEnabled(page > 0);
        next_page_->SetEnabled(page + 1 < count);
        tutorial_demo_ = Node::create();
        tutorial_demo_->setPosition(kDesignWidth * 0.5f - 320.0f, 195.0f);
        tutorial_->addChild(tutorial_demo_, 1);

        const auto& lesson = kTutorialPages[static_cast<std::size_t>(page)];
        auto* heading = theme::MakeLabel(std::to_string(page + 1) + " / " + std::to_string(count) +
                                         "  ·  " + lesson.title, 24.0f);
        heading->setPosition(320.0f, 372.0f);
        tutorial_demo_->addChild(heading);
        auto* description = theme::MakeWrappedLabel(lesson.description, 18.0f, 640.0f);
        description->setPosition(320.0f, 347.0f);
        tutorial_demo_->addChild(description);
        auto* status = theme::MakeLabel("", 20.0f, theme::kGold);
        status->setPosition(320.0f, -35.0f);
        tutorial_demo_->addChild(status);
        lesson.play(tutorial_demo_, status);
    }

    void ClearTutorialDemo()
    {
        if (tutorial_demo_ != nullptr)
        {
            // 清理子树同时停止旧页动作；按钮本身保留，不在点击回调里销毁。
            tutorial_demo_->removeFromParentAndCleanup(true);
            tutorial_demo_ = nullptr;
        }
    }

    void HideTutorial()
    {
        ClearTutorialDemo();
        tutorial_->setVisible(false);
        menu_->setVisible(true);
    }

    Node* menu_ = nullptr;
    RunRecap* history_ = nullptr;
    Node* tutorial_intro_ = nullptr;
    Node* tutorial_ = nullptr;
    Node* tutorial_demo_ = nullptr;
    FlatButton* previous_page_ = nullptr;
    FlatButton* next_page_ = nullptr;
    int tutorial_page_ = 0;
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
