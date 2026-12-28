/***************************************************************************
  文件名称：RewardScene.cpp
  功    能：实现处理战斗奖励界面及卡牌、药水和遗物选择。
  调用关系：由游戏场景模块编译，主要使用 ArtCatalog、MusicManager、Constants 中的声明。
  说    明：本文件属于游戏场景模块，负责处理战斗奖励界面及卡牌、药水和遗物选择。
 ***************************************************************************/
#include "UI/ArtCatalog.h"
#include "Audio/MusicManager.h"
#include "Common/Constants.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Common/AdventureSave.h"
#include "Common/GameSession.h"
#include "Common/RelicInfo.h"
#include "Common/SceneRouter.h"
#include "Common/TutorialRunContext.h"
#include "Common/TutorialScenario.h"
#include "Content/CardCatalog.h"
#include "Content/Events/EventCatalog.h"
#include "Content/Potions/PotionCatalog.h"
#include "Content/Relics/BossRewards.h"
#include "Content/StageBoss.h"
#include "Network/AdventureRunHost.h"
#include "Scenes/Scenes.h"
#include "UI/BattleMapPreview.h"
#include "UI/CardReceipt.h"
#include "UI/CardView.h"
#include "UI/HealthBar.h"
#include "UI/PotionBar.h"
#include "UI/Theme.h"
#include "UI/Toast.h"
#include "UI/TutorialOverlay.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr auto kCallingBell = cts::content::GeneralBossRelicId(11);
constexpr auto kAstrolabe = cts::content::GeneralBossRelicId(12);
constexpr auto kPandorasBox = cts::content::GeneralBossRelicId(15);

/***************************************************************************
  函数名称：DeckEntryName
  功    能：取得牌组条目名称。
  输入参数：entry：当前记录。
  返 回 值：牌组条目名称对应的文本。
  说    明：处理过程中调用 cts::content::FindCardInfo。
 ***************************************************************************/
std::string DeckEntryName(const cts::battle::DeckEntry& entry) {
  const auto* info = cts::content::FindCardInfo(entry.definition);
  std::string name = info == nullptr ? "未知卡牌" : std::string(info->name);
  if (entry.upgraded) {
    name += "+";
  }
  return name;
}

/***************************************************************************
  函数名称：BossEditable
  功    能：首领可编辑。
  输入参数：entry：当前记录。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 cts::content::FindCardInfo、cts::content::CanRemoveEventCard。
 ***************************************************************************/
bool BossEditable(const cts::battle::DeckEntry& entry) {
  const auto* info = cts::content::FindCardInfo(entry.definition);
  if (info == nullptr || info->pool == cts::content::CardPool::Event ||
      info->pool == cts::content::CardPool::Special ||
      info->rarity == cts::content::Rarity::Special) {
    return false;
  }
  return cts::content::CanRemoveEventCard(entry);
}

/***************************************************************************
  类型名称：RewardLayer
  功    能：组织处理战斗奖励界面及卡牌、药水和遗物选择所需的界面和事件处理。
  说    明：继承 Cocos2d-x 的 Layer，通过场景树管理子节点。
 ***************************************************************************/
class RewardLayer : public Layer {
 public:
  /***************************************************************************
    函数名称：Create
    功    能：创建奖励图层。
    输入参数：tutorial：教程上下文。
    返 回 值：创建的奖励图层节点指针，失败时返回 nullptr。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static RewardLayer* Create(std::shared_ptr<TutorialRunContext> tutorial) {
    auto* layer = new (std::nothrow) RewardLayer(std::move(tutorial));
    if (layer != nullptr && layer->init()) {
      layer->autorelease();
      return layer;
    }
    CC_SAFE_DELETE(layer);
    return nullptr;
  }

  /***************************************************************************
    函数名称：init
    功    能：初始化奖励图层的界面节点和交互状态。
    输入参数：无。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：处理过程中调用 Layer::init、theme::AddBackground、MusicManager::Get。
   ***************************************************************************/
  bool init() override {
    if (!Layer::init()) {
      return false;
    }
    theme::AddBackground(this);
    MusicManager::Get().PlayMap();
    auto* title = theme::MakeLabel("战斗胜利", 46.0f, theme::kGold);
    title->enableShadow(Color4B(0, 0, 0, 170), Size(3, -3));
    title->setPosition(kDesignWidth * 0.5f, tutorial_ ? 565.0f : 596.0f);
    addChild(title);

    if (tutorial_) {
      gold_label_ = theme::MakeLabel("", 20.0f, theme::kTextDim);
      gold_label_->setPosition(kDesignWidth * 0.5f, 525.0f);
      addChild(gold_label_);

      tutorial_overlay_ = TutorialOverlay::Create(tutorial_);
      if (tutorial_overlay_) {
        // 共享控件置于卡牌回执标题上方，避免重叠。
        tutorial_overlay_->setPositionY(54.0f);
        addChild(tutorial_overlay_, 110);
      }
      auto* keys = EventListenerKeyboard::create();
      keys->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
        if (code == EventKeyboard::KeyCode::KEY_ESCAPE && !tutorial_leaving_) {
          ShowTutorialExit();
        }
      };
      getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);
      if (!tutorial_->session ||
          tutorial_->controller.Step() != TutorialStep::Reward ||
          !IsTutorialRoom()) {
        ShowTutorialFailure("无法加载本场战斗的奖励。");
        return true;
      }
      RefreshHud();
    } else {
      BuildTopBar();
      RefreshHud();
    }

    // 教程保留固定引导顺序，事件战回地图继续原有事件阶段。
    unified_rewards_ =
        !tutorial_ && Session().current_node_type() != NodeType::kEvent;
    if (unified_rewards_) {
      // 没有待领战利品时会离开本场景，不能在场景创建中途切换。
      OpenLootHubSoon();
    } else {
      ShowNextCardGroup();
    }
    return true;
  }

 private:
  /***************************************************************************
    类型名称：InspectionMode
    功    能：区分查看模式的取值。
    说    明：取值包括 None、Deck、Map。
   ***************************************************************************/
  enum class InspectionMode {
    None,
    Deck,
    Map,
  };

  /***************************************************************************
    函数名称：BuildTopBar
    功    能：组装堆顶栏区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Node::create、top_bar_->setLocalZOrder、addChild。
   ***************************************************************************/
  void BuildTopBar() {
    top_bar_ = Node::create();
    top_bar_->setLocalZOrder(9000);
    addChild(top_bar_);

    auto* bar = DrawNode::create();
    bar->drawSolidRect(Vec2(0, 660), Vec2(kDesignWidth, kDesignHeight),
                       theme::ToColor4F(Color3B(16, 18, 26), 0.96f));
    bar->drawSegment(Vec2(0, 660), Vec2(kDesignWidth, 660), 1.0f,
                     theme::ToColor4F(Color3B(64, 70, 92)));
    top_bar_->addChild(bar);

    floor_label_ = theme::MakeLabel("", 20.0f);
    floor_label_->setAnchorPoint(Vec2(0, 0.5f));
    floor_label_->setPosition(40.0f, 690.0f);
    top_bar_->addChild(floor_label_);

    hp_bar_ = HealthBar::Create(180.0f, true);
    hp_bar_->setPosition(320.0f, 682.0f);
    top_bar_->addChild(hp_bar_);

    gold_label_ = theme::MakeLabel("", 18.0f, theme::kGold);
    gold_label_->setAnchorPoint(Vec2(0, 0.5f));
    gold_label_->setPosition(520.0f, 690.0f);
    top_bar_->addChild(gold_label_);

    deck_label_ = theme::MakeLabel("", 18.0f, theme::kTextDim);
    deck_label_->setAnchorPoint(Vec2(0, 0.5f));
    deck_label_->setPosition(650.0f, 690.0f);
    top_bar_->addChild(deck_label_);

    auto* deck_button = FlatButton::Create(
        "查看牌组", Size(110, 44), [this]() { ToggleDeckInspection(); });
    deck_button->setPosition(920.0f, 690.0f);
    top_bar_->addChild(deck_button);

    auto* map_button = FlatButton::Create("地图", Size(100, 44),
                                          [this]() { ToggleMapInspection(); });
    map_button->setPosition(1040.0f, 690.0f);
    top_bar_->addChild(map_button);

    auto* menu_button = FlatButton::Create(tutorial_ ? "退出教程" : "主菜单",
                                           Size(110, 44), [this]() {
                                             if (tutorial_) {
                                               ShowTutorialExit();
                                               return;
                                             }
                                             ShowMenuConfirm();
                                           });
    menu_button->setPosition(1170.0f, 690.0f);
    top_bar_->addChild(menu_button);
  }

  /***************************************************************************
    函数名称：RefreshHud
    功    能：更新状态栏的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、gold_label_->setString、session.hp。
   ***************************************************************************/
  void RefreshHud() {
    auto& session = Session();
    if (tutorial_ && gold_label_ != nullptr) {
      gold_label_->setString("HP " + std::to_string(session.hp()) + "/" +
                             std::to_string(session.max_hp()) + " · 金币 " +
                             std::to_string(session.gold()) + " · 第 " +
                             std::to_string(session.floor_number()) +
                             " 层 · 牌组 " +
                             std::to_string(session.deck().size()) + " 张");
      return;
    }
    if (floor_label_ != nullptr) {
      if (session.IsFinalMap()) {
        floor_label_->setString("最终地图 · 第 " +
                                std::to_string(session.floor_number()) +
                                " 层 / 共 2 层");
      } else {
        floor_label_->setString(
            "第 " + std::to_string(session.act() + 1) + " 阶段 · 第 " +
            std::to_string(session.floor_number()) + " 层 / 共 11 层");
      }
    }
    if (hp_bar_ != nullptr) {
      hp_bar_->SetValue(session.hp(), session.max_hp(), false);
      hp_bar_->SetBlock(0);
    }
    if (gold_label_ != nullptr) {
      gold_label_->setString("金币 " + std::to_string(session.gold()));
    }
    if (deck_label_ != nullptr) {
      deck_label_->setString("牌组 " + std::to_string(session.deck().size()) +
                             " 张");
    }
  }

  /***************************************************************************
    函数名称：CloseInspection
    功    能：关闭查看。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 old->setVisible、old->runAction、Sequence::create。
   ***************************************************************************/
  void CloseInspection() {
    if (inspection_panel_ != nullptr) {
      Node* old = inspection_panel_;
      inspection_panel_ = nullptr;
      inspection_cards_ = nullptr;
      inspection_page_label_ = nullptr;
      inspection_prev_ = nullptr;
      inspection_next_ = nullptr;
      inspection_mode_ = InspectionMode::None;
      old->setVisible(false);
      old->runAction(Sequence::create(DelayTime::create(0.0f),
                                      RemoveSelf::create(), nullptr));
    } else {
      inspection_mode_ = InspectionMode::None;
    }
  }

  /***************************************************************************
    函数名称：BeginInspection
    功    能：计算节点中的开始查看。
    输入参数：title：标题文本。
    返 回 值：节点指针。
    说    明：处理过程中调用 CloseInspection、Node::create、inspection_panel_->setLocalZOrder。
   ***************************************************************************/
  Node* BeginInspection(const std::string& title) {
    CloseInspection();
    inspection_panel_ = Node::create();
    inspection_panel_->setLocalZOrder(8000);
    addChild(inspection_panel_);

    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                        Color4F(0, 0, 0, 0.6f));
    inspection_panel_->addChild(veil);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [panel = inspection_panel_](Touch*, Event*) {
      return panel->isVisible();
    };
    veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                       veil);

    const Rect rect(kDesignWidth * 0.5f - 470.0f, 20.0f, 940.0f, 620.0f);
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, rect, 12.0f,
                     theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                     theme::ToColor4F(theme::kGold, 0.6f));
    inspection_panel_->addChild(panel);
    auto* label = theme::MakeLabel(title, 24.0f);
    label->setPosition(rect.getMidX(), rect.getMaxY() - 32.0f);
    inspection_panel_->addChild(label);
    return inspection_panel_;
  }

  /***************************************************************************
    函数名称：ToggleDeckInspection
    功    能：切换牌组查看。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CloseInspection、ShowDeckInspection。
   ***************************************************************************/
  void ToggleDeckInspection() {
    if (inspection_mode_ == InspectionMode::Deck) {
      CloseInspection();
      return;
    }
    ShowDeckInspection();
  }

  /***************************************************************************
    函数名称：ShowDeckInspection
    功    能：显示牌组查看。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、BeginInspection、session.deck。
   ***************************************************************************/
  void ShowDeckInspection() {
    auto& session = Session();
    BeginInspection("当前牌组（" + std::to_string(session.deck().size()) +
                    " 张）");
    inspection_mode_ = InspectionMode::Deck;
    deck_page_ = 0;
    const Rect rect(kDesignWidth * 0.5f - 470.0f, 20.0f, 940.0f, 620.0f);
    inspection_page_label_ = theme::MakeLabel("", 14.0f, theme::kTextDim);
    inspection_page_label_->setPosition(rect.getMidX(), rect.getMaxY() - 62.0f);
    inspection_panel_->addChild(inspection_page_label_);
    inspection_cards_ = Node::create();
    inspection_panel_->addChild(inspection_cards_, 2);

    inspection_prev_ = FlatButton::Create("上一页", Size(140, 44), [this]() {
      if (deck_page_ > 0) {
        --deck_page_;
        RefreshDeckInspectionPage();
      }
    });
    inspection_prev_->setPosition(rect.getMidX() - 260.0f,
                                  rect.origin.y + 40.0f);
    inspection_panel_->addChild(inspection_prev_);

    inspection_next_ = FlatButton::Create("下一页", Size(140, 44), [this]() {
      if (deck_page_ + 1 < deck_page_count_) {
        ++deck_page_;
        RefreshDeckInspectionPage();
      }
    });
    inspection_next_->setPosition(rect.getMidX() + 260.0f,
                                  rect.origin.y + 40.0f);
    inspection_panel_->addChild(inspection_next_);

    auto* close = FlatButton::Create("关闭", Size(140, 46),
                                     [this]() { CloseInspection(); });
    close->setPosition(rect.getMidX(), rect.origin.y + 40.0f);
    inspection_panel_->addChild(close);
    RefreshDeckInspectionPage();
  }

  /***************************************************************************
    函数名称：RefreshDeckInspectionPage
    功    能：更新牌组查看页面的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 inspection_cards_->removeAllChildren、Session、inspection_page_label_->setString。
   ***************************************************************************/
  void RefreshDeckInspectionPage() {
    if (inspection_cards_ == nullptr) {
      return;
    }
    inspection_cards_->removeAllChildren();
    const auto& deck = Session().deck();
    constexpr int per_page = 8;
    deck_page_count_ =
        std::max(1, (static_cast<int>(deck.size()) + per_page - 1) / per_page);
    deck_page_ = std::max(0, std::min(deck_page_, deck_page_count_ - 1));
    if (inspection_page_label_ != nullptr) {
      inspection_page_label_->setString(
          "第 " + std::to_string(deck_page_ + 1) + " / " +
          std::to_string(deck_page_count_) + " 页 · 共 " +
          std::to_string(deck.size()) + " 张");
    }
    if (inspection_prev_ != nullptr) {
      inspection_prev_->SetEnabled(deck_page_ > 0);
    }
    if (inspection_next_ != nullptr) {
      inspection_next_->SetEnabled(deck_page_ + 1 < deck_page_count_);
    }
    if (deck.empty()) {
      auto* empty = theme::MakeLabel("牌组为空", 20.0f, theme::kTextDim);
      empty->setPosition(kDesignWidth * 0.5f, 360.0f);
      inspection_cards_->addChild(empty);
      return;
    }

    const int start = deck_page_ * per_page;
    const int count = std::min(per_page, static_cast<int>(deck.size()) - start);
    const float scale = 1.0f;
    const float card_width = kCardWidth * scale;
    const float card_height = kCardHeight * scale;
    const float gap_x = 16.0f;
    const float gap_y = 12.0f;
    const float top = 550.0f;
    for (int i = 0; i < count; ++i) {
      const int row = i / 4;
      const int column = i % 4;
      const int row_start = row * 4;
      const int row_count = std::min(4, count - row_start);
      const float row_width = row_count * card_width + (row_count - 1) * gap_x;
      const float start_x =
          kDesignWidth * 0.5f - row_width * 0.5f + card_width * 0.5f;
      const float x = start_x + column * (card_width + gap_x);
      const float y = top - row * (card_height + gap_y) - card_height * 0.5f;
      auto* card_view = CardView::Create(
          ToCardViewData(deck[static_cast<std::size_t>(start + i)]));
      card_view->setScale(scale);
      card_view->setPosition(x, y);
      inspection_cards_->addChild(card_view);
    }
  }

  /***************************************************************************
    函数名称：ToggleMapInspection
    功    能：切换地图查看。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CloseInspection、ShowMapInspection。
   ***************************************************************************/
  void ToggleMapInspection() {
    if (inspection_mode_ == InspectionMode::Map) {
      CloseInspection();
      return;
    }
    ShowMapInspection();
  }

  /***************************************************************************
    函数名称：ShowMapInspection
    功    能：显示地图查看。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 BeginInspection、Session、cts::network::ProjectBattleMap。
   ***************************************************************************/
  void ShowMapInspection() {
    BeginInspection("地图 · 仅查看");
    inspection_mode_ = InspectionMode::Map;
    std::optional<cts::protocol::BattleMapView> map;
    if (const auto* run = Session().run()) {
      map = cts::network::ProjectBattleMap(*run);
    }
    if (map) {
      auto* preview = CreateBattleMapPreview(*map);
      preview->setPosition(kDesignWidth * 0.5f, 330.0f);
      inspection_panel_->addChild(preview);
    } else {
      auto* label =
          theme::MakeLabel("当前没有可查看的地图", 22.0f, theme::kTextDim);
      label->setPosition(kDesignWidth * 0.5f, 330.0f);
      inspection_panel_->addChild(label);
    }
    auto* close = FlatButton::Create("关闭", Size(140, 46),
                                     [this]() { CloseInspection(); });
    close->setPosition(kDesignWidth * 0.5f, 60.0f);
    inspection_panel_->addChild(close);
  }

  /***************************************************************************
    函数名称：ShowMenuConfirm
    功    能：显示菜单确认。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Node::create、menu_modal_->setLocalZOrder、addChild。
   ***************************************************************************/
  void ShowMenuConfirm() {
    if (menu_modal_ != nullptr) {
      return;
    }
    menu_modal_ = Node::create();
    menu_modal_->setLocalZOrder(10000);
    addChild(menu_modal_);

    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                        Color4F(0, 0, 0, 0.7f));
    menu_modal_->addChild(veil);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [modal = menu_modal_](Touch*, Event*) {
      return modal->isVisible();
    };
    veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                       veil);

    const float cx = kDesignWidth * 0.5f;
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, Rect(cx - 310.0f, 235.0f, 620.0f, 250.0f), 12.0f,
                     theme::kPanelFill, theme::kPanelBorder);
    menu_modal_->addChild(panel);
    auto* title = theme::MakeLabel("返回主菜单（不保存）", 24.0f, theme::kGold);
    title->setPosition(cx, 441.0f);
    menu_modal_->addChild(title);
    auto* warning = theme::MakeWrappedLabel(
        "本场战斗的奖励和选择将丢失。继续游戏时会从上次检查点恢复。", 18.0f,
        500.0f, theme::kText);
    warning->setPosition(cx, 364.0f);
    menu_modal_->addChild(warning);

    auto* cancel = FlatButton::Create("取消", Size(182, 46),
                                      [this]() { CloseMenuConfirm(); });
    cancel->SetAccent(true);
    cancel->setPosition(cx - 126.0f, 286.0f);
    menu_modal_->addChild(cancel);

    auto* exit =
        FlatButton::Create("确认不保存并退出", Size(215, 46), [this]() {
          Session().Reset();
          SceneRouter::GoToMainMenu();
        });
    exit->setPosition(cx + 126.0f, 286.0f);
    menu_modal_->addChild(exit);
  }

  /***************************************************************************
    函数名称：CloseMenuConfirm
    功    能：关闭菜单确认。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 old->setVisible、old->runAction、Sequence::create。
   ***************************************************************************/
  void CloseMenuConfirm() {
    if (menu_modal_ == nullptr) {
      return;
    }
    Node* old = menu_modal_;
    menu_modal_ = nullptr;
    old->setVisible(false);
    old->runAction(Sequence::create(DelayTime::create(0.0f),
                                    RemoveSelf::create(), nullptr));
  }

  /***************************************************************************
    函数名称：RewardLayer
    功    能：初始化 RewardLayer 对象，接收教程。
    输入参数：tutorial：教程上下文。
    返 回 值：无。
    说    明：由 RewardLayer 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit RewardLayer(std::shared_ptr<TutorialRunContext> tutorial)
      : tutorial_(std::move(tutorial)) {}

  /***************************************************************************
    函数名称：Session
    功    能：访问当前场景使用的游戏会话。
    输入参数：无。
    返 回 值：借用的会话引用。
    说    明：处理过程中调用 GameSession::Get。
   ***************************************************************************/
  GameSession& Session() const {
    return tutorial_ ? *tutorial_->session : GameSession::Get();
  }

  /***************************************************************************
    函数名称：IsTutorialRoom
    功    能：判断是否教程房间。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：处理过程中调用 Session、session.HasRun、session.finished_battle。
   ***************************************************************************/
  bool IsTutorialRoom() const {
    const auto& session = Session();
    return session.HasRun() && session.finished_battle().has_value() &&
           !session.HasActiveBattle() && !session.IsDead() &&
           session.current_node() == (tutorial_->controller.IsFinalBattle()
                                          ? kTutorialFinalNode
                                          : kTutorialNode) &&
           session.current_node_type() == NodeType::kBattle;
  }

  /***************************************************************************
    函数名称：CanFinishTutorial
    功    能：判断能否结束教程。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：处理过程中调用 IsTutorialRoom、tutorial_->controller.Step、tutorial_->controller.RewardResolved。
   ***************************************************************************/
  bool CanFinishTutorial() const {
    if (!IsTutorialRoom() ||
        tutorial_->controller.Step() != TutorialStep::Reward ||
        !tutorial_->controller.RewardResolved())
      return false;
    const auto& session = Session();
    if (session.PendingCardRewardGroup() || session.CurrentRoomNeedsResume())
      return false;
    const auto& resources = session.run()->Resources();
    const auto* assets = resources.Assets(battle::PlayerId{1});
    return resources.Ready() && assets != nullptr && assets->drops.empty() &&
           !assets->potions.pending();
  }

  /***************************************************************************
    函数名称：OpenTutorialRetry
    功    能：打开教程重试。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 SceneRouter::GoToTutorialEnd。
   ***************************************************************************/
  void OpenTutorialRetry() {
    if (tutorial_leaving_) return;
    tutorial_leaving_ = true;
    SceneRouter::GoToTutorialEnd(tutorial_, false);
  }

  /***************************************************************************
    函数名称：ShowTutorialFailure
    功    能：显示教程失败。
    输入参数：message：错误提示或待处理的消息。
    返 回 值：无。
    说    明：处理过程中调用 tutorial_->controller.Fail、tutorial_overlay_->Refresh、BeginRelicModal。
   ***************************************************************************/
  void ShowTutorialFailure(const std::string& message) {
    tutorial_->controller.Fail();
    if (tutorial_overlay_) tutorial_overlay_->Refresh();
    BeginRelicModal("无法完成本次教程", 280.0f);
    auto* hint = theme::MakeLabel(message, 16.0f, theme::kTextDim);
    hint->setPosition(kDesignWidth * 0.5f, 386.0f);
    relic_modal_->addChild(hint);
    AddPotionButton(
        "查看重试选项", 310.0f, [this]() { OpenTutorialRetry(); }, true);
  }

  /***************************************************************************
    函数名称：ShowTutorialExit
    功    能：显示教程退出。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 dialog->setVisible、dialog->runAction、RemoveSelf::create。
   ***************************************************************************/
  void ShowTutorialExit() {
    if (tutorial_exit_) {
      auto* dialog = tutorial_exit_;
      tutorial_exit_ = nullptr;
      dialog->setVisible(false);
      dialog->runAction(RemoveSelf::create());
      return;
    }
    tutorial_exit_ = Node::create();
    auto* panel = DrawNode::create();
    panel->drawSolidRect(Vec2::ZERO, Vec2(kDesignWidth, kDesignHeight),
                         Color4F(0, 0, 0, 0.65f));
    const float cx = kDesignWidth * 0.5f;
    theme::DrawPanel(panel, Rect(cx - 310.0f, 245.0f, 620.0f, 230.0f), 12.0f,
                     theme::kPanelFill, theme::kPanelBorder);
    tutorial_exit_->addChild(panel);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [dialog = tutorial_exit_](Touch*, Event*) {
      return dialog->isVisible();
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                 panel);
    auto* title = theme::MakeLabel("退出教程？", 24.0f, theme::kGold);
    title->setPosition(cx, 428.0f);
    tutorial_exit_->addChild(title);
    auto* hint = theme::MakeLabel(
        "本次教学进度不会保留，正式冒险存档不受影响。", 16.0f, theme::kTextDim);
    hint->setPosition(cx, 370.0f);
    tutorial_exit_->addChild(hint);
    auto* cancel = FlatButton::Create("继续教程", Size(184, 46),
                                      [this]() { ShowTutorialExit(); });
    cancel->SetAccent(true);
    cancel->setPosition(cx - 108.0f, 302.0f);
    tutorial_exit_->addChild(cancel);
    auto* exit = FlatButton::Create("退出教程", Size(184, 46), [this]() {
      if (tutorial_leaving_) return;
      tutorial_leaving_ = true;
      SceneRouter::ExitTutorial(tutorial_);
    });
    exit->setPosition(cx + 108.0f, 302.0f);
    tutorial_exit_->addChild(exit);
    addChild(tutorial_exit_, 120);
  }

  /***************************************************************************
    函数名称：ShowTutorialCompletion
    功    能：显示教程完成。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CanFinishTutorial、ShowTutorialFailure、BeginRelicModal。
   ***************************************************************************/
  void ShowTutorialCompletion() {
    if (!CanFinishTutorial()) {
      ShowTutorialFailure("本场奖励尚未完整结算，可重新开始练习。");
      return;
    }
    BeginRelicModal("房间奖励已结算", 280.0f);
    auto* summary = theme::MakeWrappedLabel(tutorial_deck_summary_, 18.0f,
                                            580.0f, theme::kText);
    summary->setPosition(kDesignWidth * 0.5f, 390.0f);
    relic_modal_->addChild(summary);
    const bool final_battle = tutorial_->controller.IsFinalBattle();
    AddPotionButton(
        final_battle ? "完成教程" : "返回地图 · 继续教程", 309.0f,
        [this, final_battle]() {
          if (tutorial_leaving_) return;
          if (!CanFinishTutorial()) {
            ShowTutorialFailure("本场奖励尚未完整结算，可重新开始练习。");
            return;
          }
          tutorial_->controller.LeaveReward();
          const auto expected =
              final_battle ? TutorialStep::Complete : TutorialStep::EventMap;
          if (tutorial_->controller.Step() != expected) {
            ShowTutorialFailure("无法确认奖励步骤，可重新开始练习。");
            return;
          }
          tutorial_leaving_ = true;
          if (final_battle)
            SceneRouter::GoToTutorialEnd(tutorial_, true);
          else
            SceneRouter::GoToMap(tutorial_);
        },
        true);
  }

  /***************************************************************************
    函数名称：OpenLootHubSoon
    功    能：打开战利品中心即将。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 scheduleOnce。
   ***************************************************************************/
  void OpenLootHubSoon() {
    scheduleOnce([this](float) { ShowLootHub(); }, 0.0f, "loot_hub_refresh");
  }

  /***************************************************************************
    函数名称：OpenCardRewardSoon
    功    能：打开牌奖励即将。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 scheduleOnce。
   ***************************************************************************/
  void OpenCardRewardSoon() {
    scheduleOnce([this](float) { ShowNextCardGroup(); }, 0.0f,
                 "card_reward_refresh");
  }

  /***************************************************************************
    函数名称：FinishLoot
    功    能：结束战利品。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.current_node_type、session.AdvanceStage。
   ***************************************************************************/
  void FinishLoot() {
    auto& session = Session();
    if (session.current_node_type() == NodeType::kBoss && boss_relic_taken_) {
      session.AdvanceStage();
    }
    SceneRouter::GoToMap();
  }

  // 战斗胜利后的统一战利品页：卡牌、遗物、药水可任意顺序领取。
  /***************************************************************************
    函数名称：ShowLootHub
    功    能：显示战利品中心。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、RefreshHud、CloseRelicModal。
   ***************************************************************************/
  void ShowLootHub() {
    auto& session = Session();
    RefreshHud();
    CloseRelicModal();
    if (cards_panel_ != nullptr) {
      cards_panel_->removeFromParent();
      cards_panel_ = nullptr;
    }
    cards_.clear();
    choices_.clear();
    selected_ = -1;
    confirm_ = nullptr;
    skip_ = nullptr;
    group_.reset();

    const NodeType type = session.current_node_type();
    const auto pending = session.PendingCardRewardGroup();
    if (pending) {
      // 先锁定本组候选，避免首领遗物改变本场已经展示的选牌奖励。
      session.OpenCardRewards(*pending);
    }

    std::optional<cts::content::RelicOffer> elite_offer;
    std::optional<cts::content::BossRelicOffer> boss_offer;
    if (type == NodeType::kElite) {
      elite_offer = session.OpenRelics();
    } else if (type == NodeType::kBoss) {
      boss_offer = session.OpenBossRelics();
    }

    std::optional<cts::content::PotionId> potion;
    if (auto* run = session.run()) {
      potion = run->RevealPotion(battle::PlayerId{1});
    }

    bool has_card = pending.has_value();
    bool has_relic = false;
    if (elite_offer && !elite_offer->closed) {
      has_relic =
          std::any_of(elite_offer->slots.begin(), elite_offer->slots.end(),
                      [](const auto& slot) { return !slot.taken; });
    }
    if (boss_offer && !boss_offer->selected) {
      has_relic = true;
    }
    const bool has_potion = potion.has_value();
    if (!has_card && !has_relic && !has_potion) {
      FinishLoot();
      return;
    }

    cards_panel_ = Node::create();
    addChild(cards_panel_);
    auto* heading = theme::MakeLabel("本场战利品", 24.0f, theme::kGold);
    heading->setPosition(kDesignWidth * 0.5f, 545.0f);
    cards_panel_->addChild(heading);

    float y = 475.0f;
    if (has_relic) {
      auto* relic_header = theme::MakeLabel("遗物", 18.0f, theme::kText);
      relic_header->setPosition(kDesignWidth * 0.5f, y);
      cards_panel_->addChild(relic_header);
      y -= 28.0f;

      /***************************************************************************
        类型名称：RelicEntry
        功    能：保存遗物条目相关的槽位、编号、首领。
        说    明：包含 slot、id、boss 字段。
       ***************************************************************************/
      struct RelicEntry {
        std::size_t slot = 0;
        cts::battle::RelicDefinitionId id{};
        bool boss = false;
      };
      std::vector<RelicEntry> entries;
      if (elite_offer && !elite_offer->closed) {
        for (std::size_t i = 0; i < elite_offer->slots.size(); ++i) {
          if (!elite_offer->slots[i].taken) {
            entries.push_back({i, elite_offer->slots[i].id, false});
          }
        }
      } else if (boss_offer && !boss_offer->selected) {
        for (std::size_t i = 0; i < boss_offer->relics.size(); ++i) {
          entries.push_back({i, boss_offer->relics[i], true});
        }
      }

      const int count = static_cast<int>(entries.size());
      const float button_width = count <= 1   ? 560.0f
                                 : count == 2 ? 380.0f
                                              : 340.0f;
      const float spacing = count <= 1 ? 0.0f : count == 2 ? 400.0f : 380.0f;
      const float font_size = count <= 1 ? 19.0f : count == 2 ? 17.0f : 16.0f;
      const float desc_size = count <= 1 ? 13.0f : 12.0f;
      const float desc_width = button_width - 20.0f;
      float max_desc_height = 0.0f;
      for (int i = 0; i < count; ++i) {
        const auto& entry = entries[static_cast<std::size_t>(i)];
        const float x = kDesignWidth * 0.5f +
                        (static_cast<float>(i) - (count - 1) * 0.5f) * spacing;
        const std::string name = RelicName(entry.id);
        auto* button = FlatButton::Create(
            (entry.boss ? "首领遗物 · " : "遗物 · ") + name,
            Size(button_width, 44.0f), [this, entry, name]() {
              if (entry.boss) {
                ConfirmBossRelic(entry.id);
                return;
              }
              if (Session().ChooseRelic(entry.slot)) {
                RefreshHud();
                Toast::Show(this, "已获得：" + name);
                OpenLootHubSoon();
              } else {
                Toast::Show(this, "领取遗物失败");
              }
            });
        button->SetFontSize(font_size);
        button->setPosition(x, y);
        cards_panel_->addChild(button);

        const std::string description = RelicDescription(name);
        auto* desc = theme::MakeWrappedLabel(
            description.empty() ? "（暂无说明）" : description, desc_size,
            desc_width, theme::kTextDim);
        desc->setPosition(x, y - 24.0f);
        cards_panel_->addChild(desc);
        max_desc_height =
            std::max(max_desc_height, desc->getContentSize().height);
      }
      y -= 24.0f + max_desc_height + 14.0f;
    }

    if (has_card) {
      const bool bonus = *pending != 0;
      std::string title;
      std::string description;
      if (type == NodeType::kBoss) {
        title = "首领稀有牌奖励（点击选牌）";
        description = "选择一张稀有牌加入牌组，或跳过本次奖励";
      } else if (bonus) {
        title =
            "狩猎斩杀追加奖励（第 " + std::to_string(*pending + 1) + " 组）";
        description = "选择一张牌加入牌组，或跳过这一组";
      } else {
        title = "卡牌奖励（点击选牌）";
        description = "选择一张牌加入牌组，或跳过本次奖励";
      }
      auto* button = FlatButton::Create(title, Size(560, 52),
                                        [this]() { OpenCardRewardSoon(); });
      button->SetAccent(true);
      button->SetFontSize(19.0f);
      button->setPosition(kDesignWidth * 0.5f, y);
      cards_panel_->addChild(button);
      auto* desc = theme::MakeLabel(description, 14.0f, theme::kTextDim);
      desc->setPosition(kDesignWidth * 0.5f, y - 32.0f);
      cards_panel_->addChild(desc);
      y -= 78.0f;
    }

    if (has_potion) {
      auto* potion_header = theme::MakeLabel("药水", 18.0f, theme::kText);
      potion_header->setPosition(kDesignWidth * 0.5f, y);
      cards_panel_->addChild(potion_header);
      y -= 28.0f;
      const auto* info = cts::content::FindPotionInfo(*potion);
      const std::string name =
          info == nullptr ? "未知药水" : std::string(info->name);
      auto* button = FlatButton::Create(
          name, Size(560, 44), [this, id = *potion]() { ShowPotionDrop(id); });
      if (auto* bottle = art::Flask(button, name, 40))
        bottle->setPosition(-176, 0);
      button->SetFontSize(19.0f);
      button->setPosition(kDesignWidth * 0.5f, y);
      cards_panel_->addChild(button);
      const std::string description =
          info == nullptr ? std::string() : std::string(info->effect);
      auto* desc = theme::MakeWrappedLabel(
          description.empty() ? "（暂无说明）" : description, 13.0f, 620.0f,
          theme::kTextDim);
      desc->setPosition(kDesignWidth * 0.5f, y - 24.0f);
      cards_panel_->addChild(desc);
    }
  }

  /***************************************************************************
    函数名称：ShowNextCardGroup
    功    能：显示下一项牌分组。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、RefreshHud、cards_panel_->removeFromParent。
   ***************************************************************************/
  void ShowNextCardGroup() {
    auto& session = Session();
    RefreshHud();
    if (cards_panel_ != nullptr) {
      cards_panel_->removeFromParent();
      cards_panel_ = nullptr;
    }
    cards_.clear();
    choices_.clear();
    selected_ = -1;
    confirm_ = nullptr;
    skip_ = nullptr;
    group_ = session.PendingCardRewardGroup();
    if (!group_) {
      if (unified_rewards_) {
        OpenLootHubSoon();
      } else {
        scheduleOnce([this](float) { AfterCards(); }, 0.0f,
                     "finish_card_rewards");
      }
      return;
    }

    cards_panel_ = Node::create();
    addChild(cards_panel_);
    const bool bonus = *group_ != 0;
    auto* hint = theme::MakeLabel(
        bonus ? "狩猎斩杀追加奖励：选择一张牌加入牌组，或跳过这一组"
        : session.current_node_type() == NodeType::kBoss
            ? (unified_rewards_
                   ? "阶段首领奖励：选择一张稀有牌加入牌组，或跳过本次奖励"
                   : "阶段首领奖励：选择一张稀有牌加入牌组（可跳过），随后选择首领遗物")
            : "选择一张牌加入牌组，或跳过本次奖励",
        16.0f, theme::kTextDim);
    hint->setPosition(kDesignWidth * 0.5f, tutorial_ ? 494.0f : 512.0f);
    cards_panel_->addChild(hint);

    const auto offer = session.OpenCardRewards(*group_);
    if (!offer || offer->choices.empty()) {
      // 候选不足或本次没有可发的牌时，不替玩家做决定：明确提示后由玩家确认跳过。
      hint->setString(bonus ? "狩猎斩杀追加奖励：本组没有可选的牌"
                            : "本次奖励没有可选的牌");
      skip_ = FlatButton::Create("确认跳过", Size(240, 58),
                                 [this]() { SkipCard(); });
      skip_->SetAccent(true);
      if (unified_rewards_) {
        skip_->setPosition(kDesignWidth * 0.5f + 140.0f, 120.0f);
        auto* back = FlatButton::Create("返回战利品", Size(240, 58),
                                        [this]() { OpenLootHubSoon(); });
        back->setPosition(kDesignWidth * 0.5f - 140.0f, 120.0f);
        cards_panel_->addChild(back);
      } else {
        skip_->setPosition(kDesignWidth * 0.5f, 120.0f);
      }
      cards_panel_->addChild(skip_);
    } else {
      for (const auto& entry : offer->choices) {
        choices_.push_back(GameSession::BuildCardData(entry));
      }
      BuildCards();
      confirm_ = FlatButton::Create("加入牌组", Size(240, 58),
                                    [this]() { ConfirmCard(); });
      confirm_->SetAccent(true);
      confirm_->SetEnabled(false);
      confirm_->setPosition(
          kDesignWidth * 0.5f - (unified_rewards_ ? 260.0f : 140.0f), 120.0f);
      cards_panel_->addChild(confirm_);

      if (unified_rewards_) {
        auto* back = FlatButton::Create("返回战利品", Size(240, 58),
                                        [this]() { OpenLootHubSoon(); });
        back->setPosition(kDesignWidth * 0.5f, 120.0f);
        cards_panel_->addChild(back);
      }

      skip_ = FlatButton::Create(bonus ? "跳过此组" : "跳过奖励", Size(240, 58),
                                 [this]() { SkipCard(); });
      skip_->setPosition(
          kDesignWidth * 0.5f + (unified_rewards_ ? 260.0f : 140.0f), 120.0f);
      cards_panel_->addChild(skip_);
    }
  }

  /***************************************************************************
    函数名称：BuildCards
    功    能：组装卡牌区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CardView::Create、ToCardViewData、card->setPosition。
   ***************************************************************************/
  void BuildCards() {
    const int count = static_cast<int>(choices_.size());
    for (int i = 0; i < count; ++i) {
      auto* card = CardView::Create(
          ToCardViewData(choices_[static_cast<std::size_t>(i)]));
      const Vec2 home(kDesignWidth * 0.5f +
                          (static_cast<float>(i) - (count - 1) * 0.5f) * 210.0f,
                      330.0f);
      card->setPosition(home);
      card->SetBasePosition(home, 0.0f, false);
      cards_panel_->addChild(card, 5);
      cards_.push_back(card);

      auto* listener = EventListenerTouchOneByOne::create();
      listener->setSwallowTouches(true);
      listener->onTouchBegan = [card](Touch* touch, Event*) {
        return Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                    kCardHeight)
            .containsPoint(card->convertToNodeSpace(touch->getLocation()));
      };
      listener->onTouchEnded = [this, card, i](Touch* touch, Event*) {
        if (Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                 kCardHeight)
                .containsPoint(
                    card->convertToNodeSpace(touch->getLocation()))) {
          Select(i);
        }
      };
      card->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
          listener, card);
    }
  }

  /***************************************************************************
    函数名称：Select
    功    能：选择当前列表中的指定条目。
    输入参数：index：目标索引。
    返 回 值：无。
    说    明：处理过程中调用 card->stopAllActions、card->base_position、card->runAction。
   ***************************************************************************/
  void Select(int index) {
    if (!group_) {
      return;
    }
    selected_ = index;
    for (size_t i = 0; i < cards_.size(); ++i) {
      const bool chosen = static_cast<int>(i) == index;
      CardView* card = cards_[i];
      card->stopAllActions();
      const Vec2 home = card->base_position();
      card->runAction(Spawn::create(
          MoveTo::create(0.14f, Vec2(home.x, home.y + (chosen ? 22.0f : 0.0f))),
          ScaleTo::create(0.14f, chosen ? 1.12f : 1.0f), nullptr));
    }
    confirm_->SetEnabled(true);
    confirm_->SetText("加入牌组");
  }

  /***************************************************************************
    函数名称：ConfirmCard
    功    能：确认当前选择的奖励卡牌。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ResolveCardReward。
   ***************************************************************************/
  void ConfirmCard() {
    if (!group_ || selected_ < 0 ||
        selected_ >= static_cast<int>(choices_.size())) {
      return;
    }
    ResolveCardReward(static_cast<std::size_t>(selected_));
  }

  /***************************************************************************
    函数名称：SkipCard
    功    能：跳过当前选牌奖励。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ResolveCardReward。
   ***************************************************************************/
  void SkipCard() { ResolveCardReward(std::nullopt); }

  /***************************************************************************
    函数名称：ResolveCardReward
    功    能：结算牌奖励。
    输入参数：selected：已选中的条目。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.deck、session.ChooseCard。
   ***************************************************************************/
  void ResolveCardReward(std::optional<std::size_t> selected) {
    if (!group_ || tutorial_leaving_) return;
    auto& session = Session();
    const auto before = session.deck().size();
    if (!session.ChooseCard(selected, *group_)) {
      Toast::Show(this, selected ? "领取奖励失败" : "跳过奖励失败");
      return;
    }
    const auto after = session.deck().size();
    const auto* committed =
        selected && after == before + 1 ? &session.deck().back() : nullptr;
    if (tutorial_) {
      if ((selected && !committed) || (!selected && after != before)) {
        group_.reset();
        ShowTutorialFailure("牌组变化与本次选择不一致，可重新开始练习。");
        return;
      }
      tutorial_->controller.CardRewardResolved(before, after);
      if (tutorial_overlay_) tutorial_overlay_->Refresh();
      if (!tutorial_deck_summary_.empty()) tutorial_deck_summary_ += '\n';
      tutorial_deck_summary_ +=
          committed
              ? ("已加入「" + ToCardViewData(*committed).ListLabel() + "」")
              : "已跳过这组奖励";
      tutorial_deck_summary_ += " · 牌组 " + std::to_string(before) + " → " +
                                std::to_string(after) + " 张";
    }
    AdvanceCardGroup(committed);
  }

  /***************************************************************************
    函数名称：AdvanceCardGroup
    功    能：推进牌分组。
    输入参数：committed：已提交，默认为 nullptr。
    返 回 值：无。
    说    明：处理过程中调用 confirm_->SetEnabled、skip_->SetEnabled、Session。
   ***************************************************************************/
  void AdvanceCardGroup(const CardData* committed = nullptr) {
    // 当前按钮仍处于触摸回调；先锁定本组，再于下一帧替换节点。
    group_.reset();
    if (confirm_ != nullptr) confirm_->SetEnabled(false);
    skip_->SetEnabled(false);
    auto& session = Session();
    RefreshHud();
    if (!tutorial_ && session.HasUnsavedEventVictory() &&
        !session.PendingCardRewardGroup()) {
      // 普通事件战到最后一组战利品选牌确认后才有可序列化的胜利快照。
      if (!session.SaveWonEvent(SaveFilePath())) {
        Toast::Show(this, "战斗已获胜，但存档失败；继续后可重试保存");
      }
    }
    const auto advance = [this]() {
      if (unified_rewards_) {
        OpenLootHubSoon();
      } else {
        scheduleOnce([this](float) { ShowNextCardGroup(); }, 0.0f,
                     "next_card_reward");
      }
    };
    if (committed == nullptr ||
        ShowCardReceipt(this, *committed, "已加入牌组", advance) == nullptr) {
      advance();
    }
  }

  /***************************************************************************
    函数名称：AfterCards
    功    能：之后卡牌。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.current_node_type、IsTutorialRoom。
   ***************************************************************************/
  void AfterCards() {
    if (tutorial_leaving_) return;
    auto& session = Session();
    const NodeType type = session.current_node_type();
    if (tutorial_ && !IsTutorialRoom()) {
      ShowTutorialFailure("无法继续处理教程房间的奖励。");
      return;
    }
    if (type == NodeType::kEvent) {
      // 普通事件战先完成全部战后选牌，再由地图从正式 Reward 阶段继续处理事件。
      SceneRouter::GoToMap();
      return;
    }
    if (type == NodeType::kBattle || type == NodeType::kElite) {
      auto* run = session.run();
      const auto* assets = run == nullptr
                               ? nullptr
                               : run->Resources().Assets(battle::PlayerId{1});
      if (assets != nullptr && assets->potions.canGainPotion &&
          (!assets->drops.empty() ||
           (tutorial_ && assets->potions.pending()))) {
        if (const auto potion = run->RevealPotion(battle::PlayerId{1})) {
          ShowPotionDrop(*potion);
        } else {
          BeginRelicModal("战利品 · 药水暂时无法揭示",
                          tutorial_ ? 290.0f : 240.0f);
          AddPotionButton(
              "重试", kDesignHeight * 0.5f - 25.0f, [this]() { AfterCards(); },
              true);
          if (tutorial_) {
            AddPotionButton("查看教程重试选项", 275.0f,
                            [this]() { OpenTutorialRetry(); });
          }
        }
        return;
      }
    }
    if (tutorial_) {
      ShowTutorialCompletion();
      return;
    }
    if (type == NodeType::kElite) {
      const auto offer = session.OpenRelics();
      if (offer && !offer->slots.empty()) {
        ShowEliteRelicModal(*offer);
        return;
      }
      if (offer) {
        session.ChooseRelic(std::nullopt);
      }
      SceneRouter::GoToMap();
      return;
    }
    if (type == NodeType::kBoss) {
      const auto offer = session.OpenBossRelics();
      if (offer) {
        ShowBossRelicModal(*offer);
        return;
      }
      SceneRouter::GoToMap();
      return;
    }
    SceneRouter::GoToMap();
  }

  /***************************************************************************
    函数名称：CloseRelicModal
    功    能：关闭遗物弹窗。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 old->setVisible、old->runAction、Sequence::create。
   ***************************************************************************/
  void CloseRelicModal() {
    if (relic_modal_ == nullptr) {
      return;
    }
    Node* old = relic_modal_;
    relic_modal_ = nullptr;
    // 回调里可能正处在旧按钮的触摸事件中，推迟一帧再移除，避免释放正在使用的节点。
    old->setVisible(false);
    old->runAction(Sequence::create(DelayTime::create(0.0f),
                                    RemoveSelf::create(), nullptr));
  }

  /***************************************************************************
    函数名称：BeginRelicModal
    功    能：开始遗物弹窗。
    输入参数：title：标题文本；height：高度；width：宽度，默认为 660.0f。
    返 回 值：无。
    说    明：处理过程中调用 CloseRelicModal、Node::create、relic_modal_->setLocalZOrder。
   ***************************************************************************/
  void BeginRelicModal(const std::string& title, float height,
                       float width = 660.0f) {
    CloseRelicModal();
    relic_modal_ = Node::create();
    relic_modal_->setLocalZOrder(100);
    addChild(relic_modal_);

    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                        Color4F(0, 0, 0, 0.6f));
    relic_modal_->addChild(veil);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [modal = relic_modal_](Touch*, Event*) {
      return modal->isVisible();
    };
    veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                       veil);

    const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                    kDesignHeight * 0.5f - height * 0.5f, width, height);
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, rect, 12.0f,
                     theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                     theme::ToColor4F(theme::kGold, 0.6f));
    relic_modal_->addChild(panel);
    auto* label = theme::MakeLabel(title, 24.0f);
    label->setPosition(rect.getMidX(), rect.getMaxY() - 40.0f);
    relic_modal_->addChild(label);
  }

  /***************************************************************************
    函数名称：AddPotionButton
    功    能：添加药水按钮。
    输入参数：text：待处理的文本；y：纵坐标；action：待执行的行为；accent：是否强调，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 FlatButton::Create、Size、button->SetAccent。
   ***************************************************************************/
  void AddPotionButton(const std::string& text, float y,
                       std::function<void()> action, bool accent = false) {
    auto* button = FlatButton::Create(text, Size(480, 46), std::move(action));
    button->SetAccent(accent);
    button->setPosition(kDesignWidth * 0.5f, y);
    relic_modal_->addChild(button);
  }

  /***************************************************************************
    函数名称：ShowPotionDrop
    功    能：显示药水掉落。
    输入参数：id：药水编号；replacing：是否标志参数，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.held_potions、session.potion_capacity。
   ***************************************************************************/
  void ShowPotionDrop(cts::content::PotionId id, bool replacing = false) {
    const auto& session = Session();
    const auto held = session.held_potions();
    const int capacity = session.potion_capacity();
    const bool full = held.size() >= static_cast<std::size_t>(capacity);
    const auto* info = cts::content::FindPotionInfo(id);
    const std::string name =
        info == nullptr ? "未知药水" : std::string(info->name);
    const float height = replacing ? 180.0f + held.size() * 58.0f
                                   : (unified_rewards_ ? 390.0f : 340.0f);
    BeginRelicModal("战利品 · " + name, height);
    const float top = (kDesignHeight + height) * 0.5f;
    auto* hint = theme::MakeWrappedLabel(
        replacing
            ? "选择要替换的一瓶；没有确认前不会丢弃当前药水"
            : (info == nullptr ? std::string() : std::string(info->effect)),
        15.0f, 550.0f, theme::kTextDim);
    hint->setPosition(kDesignWidth * 0.5f, top - 82.0f);
    relic_modal_->addChild(hint);
    if (!replacing) {
      auto* preview = PotionBar::Create();
      preview->setPosition(kDesignWidth * 0.5f - 25.0f, top - 158.0f);
      preview->SetPotions(std::vector<cts::content::PotionId>{id}, 1);
      relic_modal_->addChild(preview, 2);
    }
    if (replacing) {
      float y = top - 133.0f;
      for (std::size_t slot = 0; slot < held.size(); ++slot) {
        const auto* old = cts::content::FindPotionInfo(held[slot]);
        const std::string old_name =
            old == nullptr ? "未知药水" : std::string(old->name);
        AddPotionButton(
            "替换第 " + std::to_string(slot + 1) + " 栏 · " + old_name, y,
            [this, slot]() { ResolvePotionDrop(true, slot); });
        y -= 58.0f;
      }
      AddPotionButton("返回药水奖励", y, [this, id]() { ShowPotionDrop(id); });
      return;
    }
    auto* slots = theme::MakeLabel("药水栏 " + std::to_string(held.size()) +
                                       " / " + std::to_string(capacity),
                                   14.0f, theme::kTextDim);
    slots->setPosition(kDesignWidth * 0.5f, top - 133.0f);
    relic_modal_->addChild(slots);
    if (!full || !held.empty()) {
      AddPotionButton(
          full ? "药水栏已满 · 选择替换" : "领取药水", top - 194.0f,
          [this, id, full]() {
            if (full)
              ShowPotionDrop(id, true);
            else
              ResolvePotionDrop(true);
          },
          true);
    }
    AddPotionButton("跳过这瓶", top - 254.0f,
                    [this]() { ResolvePotionDrop(false); });
    if (unified_rewards_) {
      AddPotionButton("返回战利品", top - 314.0f,
                      [this]() { OpenLootHubSoon(); });
    }
  }

  /***************************************************************************
    函数名称：ResolvePotionDrop
    功    能：结算药水掉落。
    输入参数：take：是否领取奖励；replacement：用于替换的条目，默认为 std::nullopt。
    返 回 值：无。
    说    明：处理过程中调用 Session、run->ResolvePotion、RefreshHud。
   ***************************************************************************/
  void ResolvePotionDrop(
      bool take, std::optional<std::size_t> replacement = std::nullopt) {
    auto* run = Session().run();
    if (run != nullptr &&
        run->ResolvePotion(battle::PlayerId{1}, take, replacement)) {
      RefreshHud();
      if (unified_rewards_) {
        OpenLootHubSoon();
      } else {
        AfterCards();
      }
    } else {
      Toast::Show(this, "无法处理该药水奖励");
    }
  }

  /***************************************************************************
    函数名称：ShowEliteRelicModal
    功    能：显示精英遗物弹窗。
    输入参数：offer：本次展示的奖励候选。
    返 回 值：无。
    说    明：处理过程中调用 BeginRelicModal、RelicName、RelicDescription。
   ***************************************************************************/
  void ShowEliteRelicModal(const cts::content::RelicOffer& offer) {
    const int count = static_cast<int>(offer.slots.size());
    BeginRelicModal("选择一件遗物", 200.0f + count * 94.0f);
    const float panel_top =
        kDesignHeight * 0.5f + (200.0f + count * 94.0f) * 0.5f;
    for (int i = 0; i < count; ++i) {
      const auto& slot = offer.slots[static_cast<std::size_t>(i)];
      const std::string name = RelicName(slot.id);
      const std::string description = RelicDescription(name);
      const float y = panel_top - 116.0f - i * 94.0f;
      auto* button = FlatButton::Create(name, Size(500, 48), [this, i]() {
        auto& session = Session();
        if (session.ChooseRelic(static_cast<std::size_t>(i))) {
          SceneRouter::GoToMap();
        } else {
          Toast::Show(this, "领取遗物失败");
        }
      });
      button->setPosition(kDesignWidth * 0.5f, y);
      relic_modal_->addChild(button);

      auto* desc = theme::MakeWrappedLabel(
          description.empty() ? "（暂无说明）" : description, 13.0f, 560.0f,
          theme::kTextDim);
      desc->setPosition(kDesignWidth * 0.5f, y - 28.0f);
      relic_modal_->addChild(desc);
    }
    auto* skip = FlatButton::Create("放弃这件遗物", Size(260, 46), [this]() {
      auto& session = Session();
      if (session.ChooseRelic(std::nullopt)) {
        SceneRouter::GoToMap();
      } else {
        Toast::Show(this, "放弃遗物失败");
      }
    });
    skip->setPosition(kDesignWidth * 0.5f, 150.0f);
    relic_modal_->addChild(skip);
  }

  /***************************************************************************
    函数名称：BossTargetCount
    功    能：取得首领目标数量。
    输入参数：id：遗物定义编号。
    返 回 值：首领目标数量。
    说    明：处理过程中调用 cts::content::GeneralBossRelicId、cts::content::BossRelicId。
   ***************************************************************************/
  int BossTargetCount(cts::battle::RelicDefinitionId id) const {
    if (id == kAstrolabe) {
      return 3;
    }
    if (id == cts::content::GeneralBossRelicId(14)) {
      return 2;
    }
    if (id == cts::content::BossRelicId(cts::content::StageBoss::Mirror, 3)) {
      return 1;
    }
    return 0;
  }

  /***************************************************************************
    函数名称：ConfirmBossRelic
    功    能：确认首领遗物。
    输入参数：id：遗物定义编号。
    返 回 值：无。
    说    明：处理过程中调用 BossTargetCount、ShowBossTargetModal、CommitBossRelic。
   ***************************************************************************/
  void ConfirmBossRelic(cts::battle::RelicDefinitionId id) {
    if (BossTargetCount(id) > 0) {
      ShowBossTargetModal(id, 0);
      return;
    }
    CommitBossRelic(id, {}, "选择首领遗物失败");
  }

  /***************************************************************************
    函数名称：CommitBossRelic
    功    能：提交首领遗物。
    输入参数：id：遗物定义编号；targets：按选择顺序提供的目标集合；failure_message：失败消息。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.deck、session.ChooseBossRelic。
   ***************************************************************************/
  void CommitBossRelic(cts::battle::RelicDefinitionId id,
                       const std::vector<std::size_t>& targets,
                       const char* failure_message) {
    if (boss_relic_committed_) {
      return;
    }
    auto& session = Session();
    const bool has_card_effect =
        id == kAstrolabe || id == kPandorasBox || id == kCallingBell;
    const std::vector<CardData> before =
        has_card_effect ? session.deck() : std::vector<CardData>{};
    if (!session.ChooseBossRelic(id, targets)) {
      Toast::Show(this, failure_message);
      return;
    }
    RefreshHud();
    boss_relic_committed_ = true;
    boss_relic_taken_ = true;
    pending_boss_relic_ = cts::battle::RelicDefinitionId{};
    boss_targets_.clear();
    CloseRelicModal();

    std::vector<CardReceiptEntry> entries;
    const auto& after = session.deck();
    if (id == kAstrolabe && before.size() == after.size()) {
      // 目标位置稳定，保存实际升级后的变形结果。
      for (const auto slot : targets) {
        if (slot < after.size()) entries.push_back({after[slot], before[slot]});
      }
    } else if ((id == kPandorasBox && before.size() == after.size()) ||
               (id == kCallingBell && after.size() == before.size() + 1)) {
      // 盒子原位变形，铃铛追加诅咒并可能升级其他牌。
      for (std::size_t i = 0; i < before.size(); ++i) {
        if (before[i].definition_id != after[i].definition_id ||
            before[i].upgraded != after[i].upgraded)
          entries.push_back({after[i], before[i]});
      }
      if (id == kCallingBell) entries.push_back({after.back(), std::nullopt});
    }
    ShowCardReceipts(this, std::move(entries), RelicName(id) + " · 牌组结果",
                     [this]() {
                       if (unified_rewards_) {
                         OpenLootHubSoon();
                         return;
                       }
                       Session().AdvanceStage();
                       SceneRouter::GoToMap();
                     });
  }

  /***************************************************************************
    函数名称：ShowBossTargetModal
    功    能：显示首领目标弹窗。
    输入参数：id：遗物定义编号；page：当前页号。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.run、run->Resources。
   ***************************************************************************/
  void ShowBossTargetModal(cts::battle::RelicDefinitionId id, int page) {
    auto& session = Session();
    const auto* run = session.run();
    if (run == nullptr || run->Resources().Players().empty()) {
      return;
    }
    const auto& player = run->Resources().Players().front();
    const auto& deck = player.deck;
    const bool stamp =
        id == cts::content::BossRelicId(cts::content::StageBoss::Mirror, 3);
    const int need = BossTargetCount(id);
    if (pending_boss_relic_ != id) {
      pending_boss_relic_ = id;
      boss_targets_.clear();
    }
    std::vector<std::size_t> legal;
    if (stamp) {
      const auto offer = session.OpenBossRelics();
      if (offer && player.canAddCard) legal = offer->ValidStampSlots(deck);
      if (!boss_targets_.empty() &&
          !std::binary_search(legal.begin(), legal.end(),
                              boss_targets_.front())) {
        boss_targets_.clear();
      }
    } else {
      for (std::size_t i = 0; i < deck.size(); ++i) {
        if (BossEditable(deck[i])) legal.push_back(i);
      }
    }
    if (static_cast<int>(legal.size()) < need) {
      Toast::Show(this, "可选择的牌不足");
      OpenLootHubSoon();
      return;
    }
    constexpr int kPageSize = 6;
    const int pages = std::max(
        1, (static_cast<int>(legal.size()) + kPageSize - 1) / kPageSize);
    page = std::max(0, std::min(page, pages - 1));
    const int count =
        std::min(kPageSize, static_cast<int>(legal.size()) - page * kPageSize);
    const float width = 1040.0f;
    const float height = 640.0f;
    BeginRelicModal(stamp ? "仿制印章 · 选择要升级并复制的牌"
                          : "选择 " + std::to_string(need) + " 张牌作为目标",
                    height, width);
    constexpr int kColumns = 3;
    const float card_scale = 0.95f;
    const float card_width = kCardWidth * card_scale;
    const float card_height = kCardHeight * card_scale;
    const float spacing = 200.0f;
    for (int i = 0; i < count; ++i) {
      const std::size_t index =
          legal[static_cast<std::size_t>(page * kPageSize + i)];
      const bool chosen = std::find(boss_targets_.begin(), boss_targets_.end(),
                                    index) != boss_targets_.end();
      const int column = i % kColumns;
      const int row = i / kColumns;
      const float x =
          kDesignWidth * 0.5f + (static_cast<float>(column) - 1.0f) * spacing;
      const float y = 450.0f - static_cast<float>(row) * 200.0f;
      if (chosen) {
        auto* highlight = DrawNode::create();
        theme::DrawPanel(
            highlight,
            Rect(x - card_width * 0.5f - 7.0f, y - card_height * 0.5f - 7.0f,
                 card_width + 14.0f, card_height + 14.0f),
            10.0f, theme::ToColor4F(theme::kGold, 0.22f),
            theme::ToColor4F(theme::kGold, 0.95f));
        relic_modal_->addChild(highlight, 4);
      }
      auto* card = CardView::Create(
          ToCardViewData(GameSession::BuildCardData(deck[index])));
      card->setScale(card_scale);
      card->setPosition(x, y);
      relic_modal_->addChild(card, 5);

      auto* listener = EventListenerTouchOneByOne::create();
      listener->setSwallowTouches(true);
      listener->onTouchBegan = [modal = relic_modal_, card](Touch* touch,
                                                            Event*) {
        return modal->isVisible() &&
               Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                    kCardHeight)
                   .containsPoint(
                       card->convertToNodeSpace(touch->getLocation()));
      };
      listener->onTouchEnded = [this, modal = relic_modal_, card, id, index,
                                page](Touch* touch, Event*) {
        if (!modal->isVisible() ||
            !Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                  kCardHeight)
                 .containsPoint(
                     card->convertToNodeSpace(touch->getLocation()))) {
          return;
        }
        const auto it =
            std::find(boss_targets_.begin(), boss_targets_.end(), index);
        if (it != boss_targets_.end()) {
          boss_targets_.erase(it);
        } else if (static_cast<int>(boss_targets_.size()) <
                   BossTargetCount(id)) {
          boss_targets_.push_back(index);
        } else {
          Toast::Show(this,
                      "已选满 " + std::to_string(BossTargetCount(id)) + " 张");
        }
        ShowBossTargetModal(id, page);
      };
      card->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
          listener, card);
    }
    std::string summary = "已选 " + std::to_string(boss_targets_.size()) +
                          " / " + std::to_string(need);
    if (stamp && !boss_targets_.empty() &&
        boss_targets_.front() < deck.size()) {
      const auto result =
          cts::content::BossStampForm(deck[boss_targets_.front()]);
      if (result &&
          (result->definition != deck[boss_targets_.front()].definition ||
           result->upgraded != deck[boss_targets_.front()].upgraded)) {
        summary += "　复制并升级为 " + DeckEntryName(*result);
      }
    }
    auto* count_label = theme::MakeLabel(summary, 14.0f, theme::kTextDim);
    count_label->setPosition(kDesignWidth * 0.5f, 610.0f);
    relic_modal_->addChild(count_label);

    if (pages > 1) {
      auto* prev = FlatButton::Create(
          "上一页", Size(160, 42),
          [this, id, page]() { ShowBossTargetModal(id, page - 1); });
      prev->SetEnabled(page > 0);
      prev->setPosition(kDesignWidth * 0.5f - 160.0f, 125.0f);
      relic_modal_->addChild(prev);
      auto* next = FlatButton::Create(
          "下一页", Size(160, 42),
          [this, id, page]() { ShowBossTargetModal(id, page + 1); });
      next->SetEnabled(page + 1 < pages);
      next->setPosition(kDesignWidth * 0.5f + 160.0f, 125.0f);
      relic_modal_->addChild(next);
      auto* page_label = theme::MakeLabel(
          std::to_string(page + 1) + " / " + std::to_string(pages), 14.0f,
          theme::kTextDim);
      page_label->setPosition(kDesignWidth * 0.5f, 125.0f);
      relic_modal_->addChild(page_label);
    }

    auto* confirm = FlatButton::Create("确认选择", Size(200, 48), [this, id]() {
      if (static_cast<int>(boss_targets_.size()) != BossTargetCount(id)) {
        Toast::Show(this, "请先选满目标");
        return;
      }
      std::vector<std::size_t> targets = boss_targets_;
      std::sort(targets.begin(), targets.end());
      CommitBossRelic(id, targets, "这些目标无法选择，请重新选择");
    });
    confirm->SetAccent(true);
    confirm->SetEnabled(static_cast<int>(boss_targets_.size()) == need);
    confirm->setPosition(kDesignWidth * 0.5f - 120.0f, 75.0f);
    relic_modal_->addChild(confirm);

    auto* cancel = FlatButton::Create("取消", Size(200, 48), [this]() {
      pending_boss_relic_ = cts::battle::RelicDefinitionId{};
      boss_targets_.clear();
      OpenLootHubSoon();
    });
    cancel->setPosition(kDesignWidth * 0.5f + 120.0f, 75.0f);
    relic_modal_->addChild(cancel);
  }

  /***************************************************************************
    函数名称：ShowBossRelicModalIfAvailable
    功    能：显示首领遗物弹窗在条件满足时可用。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、ShowBossRelicModal。
   ***************************************************************************/
  void ShowBossRelicModalIfAvailable() {
    const auto offer = Session().OpenBossRelics();
    if (offer) {
      ShowBossRelicModal(*offer);
    }
  }

  /***************************************************************************
    函数名称：ShowBossRelicModal
    功    能：显示首领遗物弹窗。
    输入参数：offer：本次展示的奖励候选。
    返 回 值：无。
    说    明：处理过程中调用 BeginRelicModal、RelicName、RelicDescription。
   ***************************************************************************/
  void ShowBossRelicModal(const cts::content::BossRelicOffer& offer) {
    BeginRelicModal("选择一件首领遗物", 460.0f);
    const float panel_top = kDesignHeight * 0.5f + 230.0f;
    for (int i = 0; i < 3; ++i) {
      const auto id = offer.relics[static_cast<std::size_t>(i)];
      const std::string name = RelicName(id);
      const std::string description = RelicDescription(name);
      const float y = panel_top - 116.0f - i * 104.0f;
      auto* button = FlatButton::Create(name, Size(500, 48),
                                        [this, id]() { ConfirmBossRelic(id); });
      button->setPosition(kDesignWidth * 0.5f, y);
      relic_modal_->addChild(button);

      auto* desc = theme::MakeWrappedLabel(
          description.empty() ? "（暂无说明）" : description, 13.0f, 560.0f,
          theme::kTextDim);
      desc->setPosition(kDesignWidth * 0.5f, y - 28.0f);
      relic_modal_->addChild(desc);
    }
  }

  const std::shared_ptr<TutorialRunContext> tutorial_;
  TutorialOverlay* tutorial_overlay_ = nullptr;
  Node* tutorial_exit_ = nullptr;
  bool tutorial_leaving_ = false;
  std::string tutorial_deck_summary_;
  std::vector<CardData> choices_;
  std::vector<CardView*> cards_;
  Node* top_bar_ = nullptr;
  Label* floor_label_ = nullptr;
  Label* gold_label_ = nullptr;
  Label* deck_label_ = nullptr;
  HealthBar* hp_bar_ = nullptr;
  Node* cards_panel_ = nullptr;
  FlatButton* confirm_ = nullptr;
  FlatButton* skip_ = nullptr;
  int selected_ = -1;
  std::optional<std::size_t> group_;
  Node* relic_modal_ = nullptr;
  Node* inspection_panel_ = nullptr;
  Node* inspection_cards_ = nullptr;
  Label* inspection_page_label_ = nullptr;
  FlatButton* inspection_prev_ = nullptr;
  FlatButton* inspection_next_ = nullptr;
  int deck_page_ = 0;
  int deck_page_count_ = 1;
  InspectionMode inspection_mode_ = InspectionMode::None;
  Node* menu_modal_ = nullptr;
  bool unified_rewards_ = false;
  bool boss_relic_committed_ = false;
  bool boss_relic_taken_ = false;
  cts::battle::RelicDefinitionId pending_boss_relic_{};
  std::vector<std::size_t> boss_targets_;
};

}  // namespace

/***************************************************************************
  函数名称：CreateRewardScene
  功    能：创建奖励场景。
  输入参数：tutorial：教程上下文。
  返 回 值：创建的奖励场景节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* CreateRewardScene(std::shared_ptr<TutorialRunContext> tutorial) {
  auto* scene = Scene::create();
  if (scene == nullptr) return nullptr;
  auto* layer = RewardLayer::Create(std::move(tutorial));
  if (layer == nullptr) return nullptr;
  scene->addChild(layer);
  return scene;
}

}  // namespace cocosthespire
