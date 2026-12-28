/***************************************************************************
  文件名称：MainMenuScene.cpp
  功    能：实现组织主菜单入口和场景导航。
  调用关系：由游戏场景模块编译，主要使用 Art、MusicManager、AdventureSave 中的声明。
  说    明：本文件属于游戏场景模块，负责组织主菜单入口和场景导航。
 ***************************************************************************/
#include <array>
#include <string>

#include "UI/Art.h"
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

/***************************************************************************
  类型名称：TutorialPage
  功    能：定义教程中的一个演示页面。
  说    明：标题和说明配合回调播放相应的操作示例。
 ***************************************************************************/
struct TutorialPage {
  const char* title;
  const char* description;
  void (*play)(Node*, Label*);
};

constexpr std::array<TutorialPage, 4> kTutorialPages{{
    {"走地图", "沿地图连线选择下一间房。击败沿路的敌人和首领，继续攀登。",
     tutorial::PlayMap},
    {"用手牌战斗",
     "每回合抽牌并恢复能量，牌左上角是费用。单体攻击拖向敌人再松手，"
     "无需选目标的牌可直接点击。",
     tutorial::PlayAttack},
    {"格挡与回合",
     "看敌人头顶的意图，先用格挡保护自己。点击结束回合或按空格，轮到敌人行动。",
     tutorial::PlayBlock},
    {"调整牌组",
     "战后可以选一张奖励牌，也可以跳过。火堆可选择休息、升级一张牌，或从牌组删除一张牌；"
     "商店可购物或删牌。",
     tutorial::PlayReward},
}};

/***************************************************************************
  类型名称：MainMenuLayer
  功    能：组织组织主菜单入口和场景导航所需的界面和事件处理。
  说    明：继承 Cocos2d-x 的 Layer，通过场景树管理子节点。
 ***************************************************************************/
class MainMenuLayer : public Layer {
 public:
  /***************************************************************************
    函数名称：Create
    功    能：创建主菜单图层。
    输入参数：无。
    返 回 值：创建的主菜单图层节点指针，失败时返回 nullptr。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static MainMenuLayer* Create() {
    auto* layer = new (std::nothrow) MainMenuLayer();
    if (layer != nullptr && layer->init()) {
      layer->autorelease();
      return layer;
    }
    CC_SAFE_DELETE(layer);
    return nullptr;
  }

  /***************************************************************************
    函数名称：init
    功    能：初始化主菜单图层的界面节点和交互状态。
    输入参数：无。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：处理过程中调用 Layer::init、Node::create、camera->setPosition。
   ***************************************************************************/
  bool init() override {
    if (!Layer::init()) {
      return false;
    }
    constexpr float center = kDesignWidth * 0.5f;
    constexpr float menu_x = 292.0f;
    constexpr float shortcut_step = 126.0f;
    const Size shortcut_size(114, 46);
    auto* camera = Node::create();
    camera->setPosition(center, kDesignHeight * 0.5f);
    addChild(camera, -100);
    if (auto* cover = art::Tile(camera, "overture", 0, 1, 1, kDesignWidth,
                                kDesignHeight)) {
      cover->setColor(Color3B(224, 218, 212));
      camera->runAction(RepeatForever::create(Sequence::create(
          EaseSineInOut::create(ScaleTo::create(19, 1.055f)),
          EaseSineInOut::create(ScaleTo::create(19, 1.0f)), nullptr)));
    }
    auto* vignette = DrawNode::create();
    vignette->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                            Color4F(0.018f, 0.014f, 0.014f, 0.25f));
    addChild(vignette, -98);
    if (auto* mist = art::Tile(this, "mist", 0, 1, 1, 860, 178, -95)) {
      mist->setPosition(836, 127);
      mist->setOpacity(0);
      mist->runAction(RepeatForever::create(Sequence::create(
          EaseSineInOut::create(MoveBy::create(12, Vec2(66, 9))),
          EaseSineInOut::create(MoveBy::create(12, Vec2(-66, -9))), nullptr)));
      mist->runAction(RepeatForever::create(Sequence::create(
          DelayTime::create(1.5f), FadeTo::create(5, 82), DelayTime::create(4),
          FadeTo::create(6, 16), DelayTime::create(3), nullptr)));
    }
    if (auto* haze = art::Tile(this, "mist", 0, 1, 1, 790, 154, -94)) {
      haze->setPosition(610, 206);
      haze->setOpacity(42);
      haze->runAction(RepeatForever::create(Sequence::create(
          EaseSineInOut::create(MoveBy::create(17, Vec2(-94, 24))),
          EaseSineInOut::create(MoveBy::create(17, Vec2(94, -24))), nullptr)));
    }

    MusicManager::Get().PlayMainMenu();
    menu_ = Node::create();
    addChild(menu_);

    auto* wordmark = Node::create();
    wordmark->setPosition(center, 586);
    menu_->addChild(wordmark);
    const auto lettering = [wordmark](const Color3B& ink, float offset) {
      constexpr auto name = "Cocos the Spire";
      auto* text =
          Label::createWithTTF(name, "Art/UnifrakturCook-Bold.ttf", 174);
      if (!text) text = theme::MakeLabel(name, 156);
      theme::SetLabelColor(text, ink);
      text->enableOutline(Color4B(13, 7, 9, 255), 3);
      theme::FitLabelToBox(text, 1056, 222);
      text->setPosition(0, offset);
      wordmark->addChild(text);
      return text;
    };
    auto* relief = lettering(Color3B(146, 59, 39), -6);
    relief->enableShadow(Color4B::BLACK, Size(3, -6));
    auto* title = lettering(Color3B(255, 250, 239), 0);
    title->runAction(RepeatForever::create(Sequence::create(
        EaseSineInOut::create(TintTo::create(4.6f, 255, 225, 193)),
        EaseSineInOut::create(TintTo::create(4.6f, 255, 255, 255)), nullptr)));
    wordmark->setScale(0.95f);
    wordmark->runAction(EaseSineOut::create(ScaleTo::create(1.6f, 1)));
    wordmark->runAction(RepeatForever::create(Sequence::create(
        EaseSineInOut::create(MoveBy::create(5.6f, Vec2(0, 5))),
        EaseSineInOut::create(MoveBy::create(5.6f, Vec2(0, -5))), nullptr)));

    auto music_button = CreateMusicToggleButton(
        menu_, Vec2(menu_x + 1.5f * shortcut_step, 48), shortcut_size);
    if (music_button) music_button->SetGothicMenuStyle();
    if (auto* embers = art::Tile(this, "menu-embers", 0, 4, 2, 340, 278, -90)) {
      embers->setPosition(1000, 237);
      embers->setOpacity(0);
      embers->runAction(Sequence::create(DelayTime::create(0.8f),
                                         FadeTo::create(2.1f, 138), nullptr));
      auto* texture = embers->getTexture();
      const auto size = texture->getContentSize();
      Vector<SpriteFrame*> frames;
      for (int i = 0; i < 8; ++i) {
        const float w = size.width / 4.0f;
        const float h = size.height / 2.0f;
        frames.pushBack(SpriteFrame::createWithTexture(
            texture, Rect(w * (i % 4) + 4, h * (i / 4) + 4, w - 8, h - 8)));
      }
      embers->runAction(RepeatForever::create(
          Animate::create(Animation::createWithSpriteFrames(frames, 0.19f))));
      if (auto* sparks =
              art::Tile(this, "menu-embers", 0, 4, 2, 210, 192, -91)) {
        sparks->setPosition(735, 126);
        sparks->setOpacity(0);
        sparks->runAction(RepeatForever::create(
            Animate::create(Animation::createWithSpriteFrames(frames, 0.23f))));
        sparks->runAction(RepeatForever::create(Sequence::create(
            Place::create(Vec2(735, 126)),
            Spawn::create(MoveBy::create(8, Vec2(28, 58)),
                          Sequence::create(FadeTo::create(3, 115),
                                           FadeOut::create(5), nullptr),
                          nullptr),
            nullptr)));
      }
    }
    auto* tutorial = FlatButton::Create("新手教程", shortcut_size,
                                        [this]() { ShowTutorialIntro(); });
    tutorial->setPosition(menu_x + 0.5f * shortcut_step, 48);
    tutorial->SetGothicMenuStyle();
    menu_->addChild(tutorial);
    auto* history = FlatButton::Create("冒险历史", shortcut_size, [this]() {
      if (history_ == nullptr) {
        history_ =
            RunRecap::OpenHistory(this, [this]() { history_ = nullptr; });
      }
    });
    history->setPosition(menu_x - 0.5f * shortcut_step, 48);
    history->SetGothicMenuStyle();
    menu_->addChild(history);
    auto* library = FlatButton::Create(
        "卡牌图鉴", shortcut_size, []() { SceneRouter::GoToCardLibrary(); });
    library->SetAccent(true);
    library->setPosition(menu_x - 1.5f * shortcut_step, 48);
    library->SetGothicMenuStyle();
    menu_->addChild(library);

    const bool has_save = HasSaveFile();
    float button_y = has_save ? 421.0f : 384.0f;
    if (has_save) {
      auto* cont = FlatButton::Create("继续游戏", Size(492, 62), [this]() {
        if (GameSession::Get().LoadGame(SaveFilePath())) {
          SceneRouter::GoToMap();
        } else {
          Toast::Show(this, "读档失败，存档可能已损坏");
        }
      });
      cont->SetAccent(true);
      cont->setPosition(menu_x, button_y);
      cont->SetGothicMenuStyle("Continue");
      menu_->addChild(cont);
      button_y -= 74.0f;
    }

    auto* start = FlatButton::Create("开始冒险", Size(492, 62), []() {
      SceneRouter::GoToCharacterSelect();
    });
    if (!has_save) {
      start->SetAccent(true);
    }
    start->setPosition(menu_x, button_y);
    start->SetGothicMenuStyle("Adventure");
    menu_->addChild(start);
    button_y -= 74.0f;

    auto* online = FlatButton::Create("联机合作", Size(492, 62),
                                      []() { SceneRouter::GoToOnline(); });
    online->setPosition(menu_x, button_y);
    online->SetGothicMenuStyle("Co-op");
    menu_->addChild(online);
    button_y -= 74.0f;

    auto* monster_test = FlatButton::Create(
        "全怪物测试", Size(492, 62), []() { SceneRouter::GoToBossTest(); });
    monster_test->setPosition(menu_x, button_y);
    monster_test->SetGothicMenuStyle("Trials");
    menu_->addChild(monster_test);
    button_y -= 74.0f;

    auto* quit = FlatButton::Create("退出游戏", Size(492, 62),
                                    []() { Director::getInstance()->end(); });
    quit->setPosition(menu_x, button_y);
    quit->SetGothicMenuStyle("Exit");
    menu_->addChild(quit);

    auto* keyboard = EventListenerKeyboard::create();
    keyboard->onKeyReleased = [this](EventKeyboard::KeyCode key, Event*) {
      if (key != EventKeyboard::KeyCode::KEY_ESCAPE) return;
      if (tutorial_intro_ && tutorial_intro_->isVisible()) {
        tutorial_intro_->setVisible(false);
        menu_->setVisible(true);
      } else if (tutorial_ && tutorial_->isVisible()) {
        HideTutorial();
      }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboard, this);
    return true;
  }

 private:
  /***************************************************************************
    函数名称：ShowTutorialIntro
    功    能：显示教程开场。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Node::create、addChild、DrawNode::create。
   ***************************************************************************/
  void ShowTutorialIntro() {
    if (!tutorial_intro_) {
      tutorial_intro_ = Node::create();
      addChild(tutorial_intro_);
      auto* panel = DrawNode::create();
      theme::DrawPanel(panel, Rect(250, 170, 780, 386), 12.0f,
                       theme::kPanelFill, theme::kPanelBorder);
      tutorial_intro_->addChild(panel);
      auto* heading =
          theme::MakeLabel("新手教程 · 实战练习", 34.0f, theme::kGold);
      heading->setPosition(640, 490);
      tutorial_intro_->addChild(heading);
      auto* text = theme::MakeWrappedLabel(
          "扮演铁甲战士，亲手走地图、打赢一场战斗并处理奖励。"
          "\n\n使用固定种子，每次都可从相同开局重试。练习不占用正式存档。",
          20.0f, 602.0f, theme::kText);
      text->setPosition(640, 429);
      tutorial_intro_->addChild(text);
      const auto add = [this](const char* label, float x,
                              const std::function<void()>& action,
                              bool accent) {
        auto* button = FlatButton::Create(label, Size(195, 51), action);
        button->SetAccent(accent);
        button->setPosition(x, 248);
        tutorial_intro_->addChild(button);
      };
      add(
          "开始实战教程", 424,
          [this]() {
            if (!SceneRouter::StartTutorial())
              Toast::Show(this, "无法启动教程，请稍后重试");
          },
          true);
      add(
          "查看操作说明", 640,
          [this]() {
            tutorial_intro_->setVisible(false);
            ShowTutorial();
          },
          false);
      add(
          "返回", 856,
          [this]() {
            tutorial_intro_->setVisible(false);
            menu_->setVisible(true);
          },
          false);
    }
    menu_->setVisible(false);
    tutorial_intro_->setVisible(true);
  }

  /***************************************************************************
    函数名称：ShowTutorial
    功    能：显示教程。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Node::create、addChild、DrawNode::create。
   ***************************************************************************/
  void ShowTutorial() {
    if (tutorial_ == nullptr) {
      tutorial_ = Node::create();
      addChild(tutorial_);
      const float center_x = kDesignWidth * 0.5f;
      auto* panel = DrawNode::create();
      theme::DrawPanel(panel, Rect(center_x - 400.0f, 62.0f, 800.0f, 596.0f),
                       12.0f, theme::kPanelFill, theme::kPanelBorder);
      theme::DrawPanel(panel, Rect(center_x - 330.0f, 188.0f, 660.0f, 304.0f),
                       10.0f, theme::kPanelFillLight,
                       theme::ToColor4F(theme::kGold, 0.24f));
      tutorial_->addChild(panel);

      auto* title = theme::MakeLabel("新手教程", 34.0f, theme::kGold);
      title->setPosition(center_x, 614.0f);
      tutorial_->addChild(title);

      constexpr float controls_y = 110.0f;
      const auto button = [this, controls_y](
                              const char* text, float x,
                              const std::function<void()>& click) {
        auto* control = FlatButton::Create(text, Size(152, 46), click);
        control->setPosition(x, controls_y);
        tutorial_->addChild(control, 2);
        return control;
      };
      previous_page_ = button("上一页", center_x - 264.0f, [this]() {
        ShowTutorialPage(tutorial_page_ - 1);
      });
      button("重播", center_x - 88.0f,
             [this]() { ShowTutorialPage(tutorial_page_); });
      next_page_ = button("下一页", center_x + 88.0f,
                          [this]() { ShowTutorialPage(tutorial_page_ + 1); });
      next_page_->SetAccent(true);
      button("返回主菜单", center_x + 264.0f, [this]() { HideTutorial(); });
    }
    menu_->setVisible(false);
    tutorial_->setVisible(true);
    ShowTutorialPage(0);
  }

  /***************************************************************************
    函数名称：ShowTutorialPage
    功    能：显示教程页面。
    输入参数：page：当前页号。
    返 回 值：无。
    说    明：处理过程中调用 ClearTutorialDemo、previous_page_->SetEnabled、next_page_->SetEnabled。
   ***************************************************************************/
  void ShowTutorialPage(int page) {
    const int count = static_cast<int>(kTutorialPages.size());
    if (page < 0 || page >= count) {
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
    auto* heading =
        theme::MakeLabel(std::to_string(page + 1) + " / " +
                             std::to_string(count) + "  ·  " + lesson.title,
                         24.0f);
    heading->setPosition(320.0f, 372.0f);
    tutorial_demo_->addChild(heading);
    auto* description =
        theme::MakeWrappedLabel(lesson.description, 18.0f, 640.0f);
    description->setPosition(320.0f, 347.0f);
    tutorial_demo_->addChild(description);
    auto* status = theme::MakeLabel("", 20.0f, theme::kGold);
    status->setPosition(320.0f, -35.0f);
    tutorial_demo_->addChild(status);
    lesson.play(tutorial_demo_, status);
  }

  /***************************************************************************
    函数名称：ClearTutorialDemo
    功    能：清空教程演示。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 tutorial_demo_->removeFromParentAndCleanup。
   ***************************************************************************/
  void ClearTutorialDemo() {
    if (tutorial_demo_ != nullptr) {
      // 清理子树同时停止旧页动作；按钮本身保留，不在点击回调里销毁。
      tutorial_demo_->removeFromParentAndCleanup(true);
      tutorial_demo_ = nullptr;
    }
  }

  /***************************************************************************
    函数名称：HideTutorial
    功    能：隐藏教程。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ClearTutorialDemo、tutorial_->setVisible、menu_->setVisible。
   ***************************************************************************/
  void HideTutorial() {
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

/***************************************************************************
  函数名称：CreateMainMenuScene
  功    能：创建主菜单场景。
  输入参数：无。
  返 回 值：创建的主菜单场景节点指针。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* CreateMainMenuScene() {
  auto* scene = Scene::create();
  if (auto* layer = MainMenuLayer::Create()) {
    scene->addChild(layer);
  }
  return scene;
}

}  // namespace cocosthespire
