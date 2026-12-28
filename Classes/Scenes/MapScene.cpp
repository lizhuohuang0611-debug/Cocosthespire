/***************************************************************************
  文件名称：MapScene.cpp
  功    能：实现展示单机地图并处理房间进入及交互。
  调用关系：由游戏场景模块编译，主要使用 ArtCatalog、Constants、MusicManager 中的声明。
  说    明：本文件属于游戏场景模块，负责展示单机地图并处理房间进入及交互。
 ***************************************************************************/
#include "UI/ArtCatalog.h"
#include "Common/Constants.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include "Audio/MusicManager.h"
#include "Common/AdventureSave.h"
#include "Common/GameSession.h"
#include "Common/RelicInfo.h"
#include "Common/SceneRouter.h"
#include "Common/TutorialRunContext.h"
#include "Common/TutorialScenario.h"
#include "Content/CardCatalog.h"
#include "Content/CardDescriptions.h"
#include "Content/Events/EventCatalog.h"
#include "Content/Monsters.h"
#include "Content/Potions/PotionCatalog.h"
#include "Content/Relics/RelicPool.h"
#include "Network/AdventureRunHost.h"
#include "Scenes/Scenes.h"
#include "UI/BattleMapPreview.h"
#include "UI/CardReceipt.h"
#include "UI/CardView.h"
#include "UI/HealthBar.h"
#include "UI/PotionBar.h"
#include "UI/RelicBar.h"
#include "UI/RunRecap.h"
#include "UI/Theme.h"
#include "UI/Toast.h"
#include "UI/TutorialOverlay.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kNodeRadius = 21.0f;
constexpr float kMapViewportBottom = 108.0f;
constexpr float kEventOptionWidth = 540.0f;
constexpr float kEventOptionLabelWidth = 516.0f;

/***************************************************************************
  函数名称：NodeColor
  功    能：取得节点颜色。
  输入参数：type：房间类型。
  返 回 值：颜色3B。
  说    明：处理过程中调用 Color3B。
 ***************************************************************************/
Color3B NodeColor(NodeType type) {
  switch (type) {
    case NodeType::kBattle:
      return Color3B(126, 82, 82);
    case NodeType::kElite:
      return Color3B(150, 104, 58);
    case NodeType::kRest:
      return Color3B(74, 118, 88);
    case NodeType::kTreasure:
      return Color3B(138, 116, 52);
    case NodeType::kBoss:
      return Color3B(126, 54, 70);
    case NodeType::kShop:
      return Color3B(64, 112, 138);
    case NodeType::kEvent:
      return Color3B(104, 78, 140);
    case NodeType::kDragon:
      return Color3B(150, 52, 64);
  }
  return Color3B(90, 96, 112);
}

/***************************************************************************
  函数名称：EntryName
  功    能：取得条目名称。
  输入参数：entry：当前记录。
  返 回 值：条目名称对应的文本。
  说    明：处理过程中调用 ToCardViewData、GameSession::BuildCardData。
 ***************************************************************************/
std::string EntryName(const cts::battle::DeckEntry& entry) {
  return ToCardViewData(GameSession::BuildCardData(entry)).ListLabel();
}

/***************************************************************************
  函数名称：EntryDescription
  功    能：取得条目描述。
  输入参数：entry：当前记录。
  返 回 值：条目描述对应的文本。
  说    明：以 cts::content::DescribeCard(entry) 为依据。
 ***************************************************************************/
std::string EntryDescription(const cts::battle::DeckEntry& entry) {
  return cts::content::DescribeCard(entry);
}

/***************************************************************************
  类型名称：MapLayer
  功    能：组织展示单机地图并处理房间进入及交互所需的界面和事件处理。
  说    明：继承 Cocos2d-x 的 Layer，通过场景树管理子节点。
 ***************************************************************************/
class MapLayer : public Layer {
 public:
  /***************************************************************************
    函数名称：Create
    功    能：创建地图图层。
    输入参数：tutorial：教程上下文。
    返 回 值：创建的地图图层节点指针，失败时返回 nullptr。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static MapLayer* Create(std::shared_ptr<TutorialRunContext> tutorial) {
    auto* layer = new (std::nothrow) MapLayer(std::move(tutorial));
    if (layer != nullptr && layer->init()) {
      layer->autorelease();
      return layer;
    }
    CC_SAFE_DELETE(layer);
    return nullptr;
  }

  /***************************************************************************
    函数名称：init
    功    能：初始化地图图层的界面节点和交互状态。
    输入参数：无。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：处理过程中调用 Layer::init、art::Background、MusicManager::Get。
   ***************************************************************************/
  bool init() override {
    if (!Layer::init()) {
      return false;
    }
    art::Background(this, "map", 215);
    MusicManager::Get().PlayMap();
    if (tutorial_) {
      tutorial_overlay_ = TutorialOverlay::Create(tutorial_);
      if (tutorial_overlay_) addChild(tutorial_overlay_, 45);
      if (!tutorial_->session) {
        ShowTutorialFailure("无法加载教程会话。");
        return true;
      }
    }
    BuildHeader();
    // 地图内容高于屏幕，放进裁剪容器里上下滚动（类似原版地图）。
    auto* stencil = DrawNode::create();
    stencil->drawSolidRect(Vec2(0, kMapViewportBottom),
                           Vec2(kDesignWidth, MapViewportTop()),
                           Color4F(1, 1, 1, 1));
    auto* clip = ClippingNode::create(stencil);
    clip->setAlphaThreshold(0.05f);
    addChild(clip, 5);
    map_content_ = Node::create();
    map_content_->setPosition(0, kMapViewportBottom);
    clip->addChild(map_content_);

    auto* drag = EventListenerTouchOneByOne::create();
    drag->setSwallowTouches(false);
    drag->onTouchBegan = [this](Touch* touch, Event*) {
      if (card_receipt_open_) {
        return false;
      }
      scroll_dragging_ = true;
      last_touch_y_ = touch->getLocation().y;
      return true;
    };
    drag->onTouchMoved = [this](Touch* touch, Event*) {
      if (!scroll_dragging_ || card_receipt_open_) {
        return;
      }
      const float y = touch->getLocation().y;
      SetScroll(scroll_ + (y - last_touch_y_));
      last_touch_y_ = y;
    };
    drag->onTouchEnded = [this](Touch*, Event*) { scroll_dragging_ = false; };
    drag->onTouchCancelled = [this](Touch*, Event*) {
      scroll_dragging_ = false;
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(drag, this);

    auto* wheel = EventListenerMouse::create();
    wheel->onMouseScroll = [this](Event* event) {
      auto* mouse = dynamic_cast<EventMouse*>(event);
      if (mouse == nullptr) {
        return;
      }
      if (modal_ != nullptr) {
        if (card_picker_content_ != nullptr) {
          ScrollCardPicker(mouse->getScrollY());
        }
        return;
      }
      if (recap_ == nullptr && deck_panel_ == nullptr && !card_receipt_open_) {
        SetScroll(scroll_ + mouse->getScrollY() * 40.0f);
      }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(wheel, this);

    auto* keys = EventListenerKeyboard::create();
    keys->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
      if (tutorial_) {
        if (code == EventKeyboard::KeyCode::KEY_ESCAPE && !tutorial_leaving_) {
          if (deck_panel_ != nullptr)
            ToggleDeck();
          else if (tutorial_menu_open_)
            CloseTutorialMenu();
          else
            ShowMenuModal();
        }
        return;
      }
      if (recap_ != nullptr) return;
      if (code == EventKeyboard::KeyCode::KEY_F8) {
        ShowRunRecap();
      } else if (code == EventKeyboard::KeyCode::KEY_2) {
        // 小键盘 2：调试进入下一层。GLFW 把数字小键盘映射到普通数字键。
        if (modal_ == nullptr && deck_panel_ == nullptr &&
            !card_receipt_open_) {
          DebugNextFloor();
        }
      } else if (code == EventKeyboard::KeyCode::KEY_3) {
        // 小键盘 3：调试金币。
        if (modal_ == nullptr && deck_panel_ == nullptr &&
            !card_receipt_open_ && Session().DebugAddGold(999)) {
          RefreshHeader();
          Toast::Show(this, "金币 +999");
        }
      }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);

#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
    auto* scroll_hint = theme::MakeLabel("上下滑动查看路线 · 点击房间进入",
                                         13.0f, theme::kTextDim);
#else
    auto* scroll_hint =
        theme::MakeLabel("拖动地图或滚轮上下滚动", 13.0f, theme::kTextDim);
#endif
    scroll_hint->setPosition(kDesignWidth * 0.5f, 38.0f);
    addChild(scroll_hint, 21);

    if (!tutorial_) {
      auto* recap = FlatButton::Create("冒险复盘", Size(164, 40),
                                       [this]() { ShowRunRecap(); });
      recap->setPosition(kDesignWidth - 104.0f, 38.0f);
      addChild(recap, 21);
    }

    seed_label_ = theme::MakeLabel("", 13.0f, theme::kTextDim);
    seed_label_->setAnchorPoint(Vec2(0, 0.5f));
    seed_label_->setPosition(810.0f, 38.0f);
    addChild(seed_label_, 21);

    room_exit_button_ =
        FlatButton::Create(tutorial_ ? "教程菜单" : "返回主菜单（不保存）",
                           Size(220, 44), [this]() {
                             if (tutorial_)
                               ShowMenuModal();
                             else
                               ConfirmRoomExit();
                           });
    room_exit_button_->setPosition(kDesignWidth - 138.0f, 662.0f);
    room_exit_button_->setVisible(false);
    room_exit_button_->SetEnabled(false);
    // 顶部栏的“菜单”按钮始终位于弹窗之上，替代了这个旧的房间退出按钮。
    addChild(room_exit_button_, 105);

    BuildMap();
    BuildLegend();
    RefreshHeader();
    if (tutorial_) {
      const auto& session = Session();
      const auto* target =
          session.map().Find(tutorial_->controller.TargetNode());
      if (target == nullptr || !CanEnterTutorialNode(*target)) {
        ShowTutorialFailure("教程战斗节点不可用。");
      }
      return true;
    }

    auto& session = Session();
    if (session.ShouldResumeRoom() || session.CurrentRoomNeedsResume()) {
      // 读到的存档停在未完成的房间：等地图进入运行状态后自动重新进入。
      // 同时兼容旧存档/标志丢失：战斗房间未完成时也强制回到该房间。
      pending_room_resume_ = session.current_node();
    } else if (!ResumeEvent() && !ResumeShopPotion() && !ResumeMapPotion()) {
      // 战后回到地图或从旧存档恢复时，按正式事件阶段继续，不能重新投票或结算。
      if (SaveStableMap()) {
        session.ClearRoomEntry();
      }
    }
    return true;
  }

  /***************************************************************************
    函数名称：onEnterTransitionDidFinish
    功    能：处理进入过渡已结束时的回调。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Layer::onEnterTransitionDidFinish、scheduleOnce。
   ***************************************************************************/
  void onEnterTransitionDidFinish() override {
    Layer::onEnterTransitionDidFinish();
    if (pending_room_resume_ >= 0) {
      // 等地图的转场动画结束后再重新进入房间，避免在 TransitionFade 中再次替换场景。
      const int node_id = pending_room_resume_;
      pending_room_resume_ = -1;
      scheduleOnce(
          [this, node_id](float) {
            const MapNode* node = Session().map().Find(node_id);
            if (node != nullptr) {
              EnterNode(*node);
            }
          },
          0.0f, "resume_room");
    }
  }

 private:
  /***************************************************************************
    函数名称：MapLayer
    功    能：初始化 MapLayer 对象，接收教程。
    输入参数：tutorial：教程上下文。
    返 回 值：无。
    说    明：由 MapLayer 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit MapLayer(std::shared_ptr<TutorialRunContext> tutorial)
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
    函数名称：MapViewportTop
    功    能：取得地图视口堆顶。
    输入参数：无。
    返 回 值：地图视口堆顶。
    说    明：由 MapLayer 提供，使用当前实例的状态。
   ***************************************************************************/
  float MapViewportTop() const { return tutorial_ ? 512.0f : 624.0f; }

  /***************************************************************************
    类型名称：LegendItem
    功    能：保存图例物品相关的类型、矩形。
    说    明：包含 type、rect 字段。
   ***************************************************************************/
  struct LegendItem {
    NodeType type = NodeType::kBattle;
    Node* node = nullptr;
    DrawNode* hover = nullptr;
    Rect rect;
  };

  /***************************************************************************
    类型名称：MapNodeVisual
    功    能：保存地图节点视觉相关的类型。
    说    明：包含 type 字段。
   ***************************************************************************/
  struct MapNodeVisual {
    NodeType type = NodeType::kBattle;
    Node* root = nullptr;
    Node* highlight = nullptr;
  };

  /***************************************************************************
    函数名称：CanEnterTutorialNode
    功    能：判断能否进入教程节点。
    输入参数：node：当前章节的房间编号。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：处理过程中调用 tutorial_->controller.TargetNode、tutorial_->controller.Step、Session。
   ***************************************************************************/
  bool CanEnterTutorialNode(const MapNode& node) const {
    if (!tutorial_ || tutorial_leaving_ ||
        node.id != tutorial_->controller.TargetNode())
      return false;
    const auto step = tutorial_->controller.Step();
    const auto expected =
        step == TutorialStep::EventMap || step == TutorialStep::PotionMap
            ? NodeType::kEvent
            : NodeType::kBattle;
    if (node.type != expected) return false;
    const auto& session = Session();
    const auto available = session.map().AvailableNodes(session.current_node());
    return std::find(available.begin(), available.end(), node.id) !=
           available.end();
  }

  /***************************************************************************
    函数名称：ShowTutorialFailure
    功    能：显示教程失败。
    输入参数：message：错误提示或待处理的消息。
    返 回 值：无。
    说    明：处理过程中调用 ClearNodeTypeHighlight、CloseModal、tutorial_->controller.Fail。
   ***************************************************************************/
  void ShowTutorialFailure(const char* message) {
    ClearNodeTypeHighlight();
    tutorial_menu_open_ = false;
    CloseModal();
    tutorial_->controller.Fail();
    if (tutorial_overlay_) tutorial_overlay_->Refresh();
    Toast::Show(this, message);
    auto* recovery =
        FlatButton::Create("查看重试选项", Size(200, 46), [this]() {
          if (tutorial_leaving_) return;
          tutorial_leaving_ = true;
          SceneRouter::GoToTutorialEnd(tutorial_, false);
        });
    recovery->SetAccent(true);
    recovery->setPosition(kDesignWidth * 0.5f, 330.0f);
    addChild(recovery, 44);
  }

  /***************************************************************************
    类型名称：PotionOfferSource
    功    能：区分药水候选奖励来源的取值。
    说    明：取值包括 Event、Ancient、Shop。
   ***************************************************************************/
  enum class PotionOfferSource { Event, Ancient, Shop };

  /***************************************************************************
    函数名称：ShowRunRecap
    功    能：显示执行回顾。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 isScheduled、Session、ClearNodeTypeHighlight。
   ***************************************************************************/
  void ShowRunRecap() {
    if (tutorial_ || recap_ || modal_ || deck_panel_ || room_exit_dialog_ ||
        card_receipt_open_ || pending_room_resume_ >= 0 ||
        isScheduled("resume_room"))
      return;
    if (const auto* run = Session().run()) {
      ClearNodeTypeHighlight();
      recap_ = RunRecap::Open(this, run->Statistics(),
                              [this]() { recap_ = nullptr; });
    }
  }

  /***************************************************************************
    函数名称：PresentCard
    功    能：展示指定卡牌及相关信息。
    输入参数：card：卡牌数据；title：标题文本；previous：上一，默认为 nullptr。
    返 回 值：无。
    说    明：处理过程中调用 ClearNodeTypeHighlight、ShowCardReceipt。
   ***************************************************************************/
  void PresentCard(const CardData& card, const char* title,
                   const CardData* previous = nullptr) {
    ClearNodeTypeHighlight();
    card_receipt_open_ =
        ShowCardReceipt(
            this, card, title, [this]() { card_receipt_open_ = false; },
            previous) != nullptr;
  }

  /***************************************************************************
    函数名称：ConfirmRoomExit
    功    能：确认房间退出。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.HasOpenRoomTransaction、session.HasActiveBattle。
   ***************************************************************************/
  void ConfirmRoomExit() {
    if (tutorial_) return;
    auto& session = Session();
    if (!session.HasOpenRoomTransaction() || session.HasActiveBattle() ||
        room_exit_dialog_) {
      return;
    }

    // 保留当前选择器和回执，使取消后仍能恢复原选择。
    ClearNodeTypeHighlight();
    room_exit_dialog_ = Node::create();
    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2::ZERO, Vec2(kDesignWidth, kDesignHeight),
                        Color4F(0, 0, 0, 0.7f));
    room_exit_dialog_->addChild(veil);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [this, active = room_exit_dialog_](Touch*, Event*) {
      return active == room_exit_dialog_;
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

    const float cx = kDesignWidth * 0.5f;
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, Rect(cx - 310.0f, 235.0f, 620.0f, 250.0f), 12.0f,
                     theme::kPanelFill, theme::kPanelBorder);
    room_exit_dialog_->addChild(panel);
    auto* title = theme::MakeLabel("返回主菜单（不保存）", 24.0f, theme::kGold);
    title->setPosition(cx, 441.0f);
    room_exit_dialog_->addChild(title);
    auto* warning = theme::MakeWrappedLabel(
        "上次检查点之后的购买、选择和奖励将丢失。继续游戏时将从上次检查点恢复。",
        18.0f, 500.0f, theme::kText);
    warning->setPosition(cx, 364.0f);
    room_exit_dialog_->addChild(warning);

    auto* cancel = FlatButton::Create("取消", Size(182, 46), [this]() {
      DeferRemove(room_exit_dialog_);
      room_exit_dialog_ = nullptr;
    });
    cancel->SetAccent(true);
    cancel->setPosition(cx - 126.0f, 286.0f);
    room_exit_dialog_->addChild(cancel);
    auto* exit =
        FlatButton::Create("确认不保存并退出", Size(215, 46), [this]() {
          Session().Reset();
          SceneRouter::GoToMainMenu();
        });
    exit->setPosition(cx + 126.0f, 286.0f);
    room_exit_dialog_->addChild(exit);
    addChild(room_exit_dialog_, 10000);
  }

  /***************************************************************************
    函数名称：BeginModal
    功    能：计算节点中的开始弹窗。
    输入参数：title：标题文本；height：高度；width：宽度，默认为 620.0f。
    返 回 值：节点指针。
    说    明：处理过程中调用 ClearNodeTypeHighlight、CloseModal、room_exit_button_->setVisible。
   ***************************************************************************/
  Node* BeginModal(const std::string& title, float height,
                   float width = 620.0f) {
    ClearNodeTypeHighlight();
    CloseModal();
    room_exit_button_->setVisible(false);
    modal_options_.clear();
    modal_ = Node::create();
    modal_->setLocalZOrder(60);
    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                        Color4F(0, 0, 0, 0.6f));
    modal_->addChild(veil);
    // 弹窗选项直接在图层坐标系里按绘制矩形判定，避免按钮自身坐标变换造成的
    // “光标在选项上、点击却落到别处”的问题。
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [this, active = modal_](Touch*, Event*) {
      return active == modal_;
    };
    swallow->onTouchEnded = [this, active = modal_](Touch* touch, Event*) {
      if (active != modal_ || card_receipt_open_) {
        return;
      }
      const Vec2 point = convertTouchToNodeSpace(touch);
      for (const auto& option : modal_options_) {
        if (option.rect.containsPoint(point) && option.callback) {
          std::function<void()> callback = option.callback;
          callback();
          return;
        }
      }
    };
    modal_->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
        swallow, veil);

    const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                    kDesignHeight * 0.5f - height * 0.5f, width, height);
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, rect, 12.0f,
                     theme::ToColor4F(theme::kSurface, 0.98f),
                     theme::ToColor4F(theme::kGold, 0.6f));
    modal_->addChild(panel);
    auto* label = theme::MakeLabel(title, 22.0f);
    label->setPosition(rect.getMidX(), rect.getMaxY() - 36.0f);
    modal_->addChild(label);
    addChild(modal_, 60);
    return modal_;
  }

  // 在按钮自己的点击回调里直接 removeFromParent 会把按钮连同父节点一起销毁，
  // 回调返回后触摸监听继续访问已释放的对象就会闪退；推迟到下一帧再移除。
  /***************************************************************************
    函数名称：DeferRemove
    功    能：延迟移除。
    输入参数：node：当前章节的房间编号。
    返 回 值：无。
    说    明：处理过程中调用 node->setVisible、node->runAction、RemoveSelf::create。
   ***************************************************************************/
  void DeferRemove(Node* node) {
    if (node == nullptr) {
      return;
    }
    node->setVisible(false);
    node->runAction(RemoveSelf::create());
  }

  /***************************************************************************
    类型名称：ModalOption
    功    能：保存弹窗选项相关的矩形、callback。
    说    明：包含 rect、callback 字段。
   ***************************************************************************/
  struct ModalOption {
    Rect rect;
    std::function<void()> callback;
  };

  /***************************************************************************
    函数名称：AddModalOption
    功    能：添加弹窗选项。
    输入参数：center_y：中心y；text：待处理的文本；callback：操作完成时调用的回调；
              accent：是否强调，默认为 false；description：描述，默认为 ""。
    返 回 值：无。
    说    明：处理过程中调用 art::Tile、art::Plaque、background->setPosition。
   ***************************************************************************/
  void AddModalOption(float center_y, const std::string& text,
                      const std::function<void()>& callback,
                      bool accent = false,
                      const std::string& description = "") {
    const float width = 480.0f;
    const float height = description.empty() ? 54.0f : 62.0f;
    const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                    center_y - height * 0.5f, width, height);
    const bool ornate = description.empty() && text.size() <= 39;
    auto* background =
        ornate ? art::Tile(modal_, "tracery", 0, 1, 1, width, height)
               : art::Plaque(modal_, width, height);
    if (background) background->setPosition(rect.getMidX(), center_y);
    auto* label = theme::MakeLabel(text, ornate ? 24.0f : 20.0f,
                                   accent ? theme::kGold : theme::kText);
    theme::FitLabelToBox(label, ornate ? width * 0.62f : width - 24.0f,
                         height * 0.68f);
    label->setPosition(rect.getMidX(),
                       description.empty() ? center_y : center_y + 14.0f);
    modal_->addChild(label);
    if (!description.empty()) {
      auto* desc_label = theme::MakeWrappedLabel(
          description, 12.0f, width - 24.0f, theme::kTextDim);
      desc_label->setAnchorPoint(Vec2(0.5f, 0.5f));
      if (desc_label->getContentSize().height > 28.0f) {
        desc_label->setScale(28.0f / desc_label->getContentSize().height);
      }
      desc_label->setPosition(rect.getMidX(), center_y - 12.0f);
      modal_->addChild(desc_label);
    }
    modal_options_.push_back({rect, callback});
  }

  /***************************************************************************
    函数名称：CloseModal
    功    能：关闭弹窗。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ResetCardPicker、DeferRemove、room_exit_button_->setVisible。
   ***************************************************************************/
  void CloseModal() {
    menu_modal_open_ = false;
    ResetCardPicker();
    if (modal_ != nullptr) {
      modal_options_.clear();
      DeferRemove(modal_);
      modal_ = nullptr;
    }
    shop_gold_label_ = nullptr;
    if (room_exit_button_) room_exit_button_->setVisible(false);
  }

  /***************************************************************************
    函数名称：CloseTutorialMenu
    功    能：关闭教程菜单。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CloseModal、tutorial_->controller.Step、ResumeEvent。
   ***************************************************************************/
  void CloseTutorialMenu() {
    tutorial_menu_open_ = false;
    CloseModal();
    const auto step = tutorial_->controller.Step();
    if (step == TutorialStep::Event || step == TutorialStep::PotionEvent)
      ResumeEvent();
  }

  /***************************************************************************
    函数名称：ShowMenuModal
    功    能：显示菜单弹窗。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 BeginModal、theme::MakeLabel、hint->setPosition。
   ***************************************************************************/
  void ShowMenuModal() {
    if (tutorial_) {
      if (tutorial_leaving_ || tutorial_menu_open_) return;
      tutorial_menu_open_ = true;
      BeginModal("教程菜单", 300.0f);
      auto* hint =
          theme::MakeLabel("退出会丢弃本次教学进度，不影响正式冒险存档。",
                           16.0f, theme::kTextDim);
      hint->setPosition(kDesignWidth * 0.5f, 407.0f);
      modal_->addChild(hint);
      AddModalOption(
          344.0f, "继续教程", [this]() { CloseTutorialMenu(); }, true);
      AddModalOption(276.0f, "退出教程", [this]() {
        if (tutorial_leaving_) return;
        tutorial_leaving_ = true;
        SceneRouter::ExitTutorial(tutorial_);
      });
      return;
    }
    BeginModal("菜单", 360.0f);
    menu_modal_open_ = true;
    if (modal_ != nullptr) {
      modal_->setLocalZOrder(160);
    }
    AddModalOption(430.0f, "继续游戏", [this]() { CloseModal(); });
    AddModalOption(
        360.0f, "保存并退出",
        [this]() {
          auto& session = Session();
          if (!SaveStableMap()) {
            Toast::Show(this, "保存失败，无法退出");
            return;
          }
          session.ClearRoomEntry();
          SceneRouter::GoToMainMenu();
        },
        true);
    AddModalOption(290.0f, "放弃本局游戏", [this]() {
      BeginModal("放弃本局游戏？", 300.0f);
      menu_modal_open_ = true;
      modal_->setLocalZOrder(160);
      auto* hint = theme::MakeLabel("本局将无法继续，已完成的战斗仍可复盘。",
                                    16.0f, theme::kTextDim);
      hint->setPosition(kDesignWidth * 0.5f, 399.0f);
      modal_->addChild(hint);
      AddModalOption(337.0f, "返回", [this]() { ShowMenuModal(); });
      AddModalOption(
          270.0f, "确认放弃",
          [this]() {
            if (!Session().AbandonGame()) {
              Toast::Show(this, "无法放弃本局，请检查当前冒险或存档状态");
              return;
            }
            SceneRouter::GoToAbandonedResult();
          },
          true);
    });
  }

  /***************************************************************************
    函数名称：FinishNode
    功    能：结束节点。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、tutorial_->controller.LeaveEvent、ShowTutorialFailure。
   ***************************************************************************/
  void FinishNode() {
    auto& session = Session();
    if (tutorial_) {
      if (!tutorial_->controller.LeaveEvent(session)) {
        ShowTutorialFailure("教学事件奖励尚未完整结算。");
        return;
      }
      CloseModal();
      RefreshHeader();
      if (tutorial_overlay_) tutorial_overlay_->Refresh();
      // 当前按钮要保留在旧地图中，直到回调结束。
      scheduleOnce([this](float) { BuildMap(); }, 0.0f, "tutorial_next_node");
      return;
    }
    const bool transactional = session.HasOpenRoomTransaction();
    if (transactional && !session.SaveCompletedRoom(SaveFilePath())) {
      if (!session.CanLeaveCompletedRoom()) {
        if (!ResumeEvent() && !ResumeShopPotion())
          Toast::Show(this, "请先完成房间结算");
        return;
      }
      BeginModal("进度保存失败", 340.0f);
      const std::string warning =
          "下次保存成功前退出游戏，将丢失未保存的进度。";
      AddEventOption(405, MeasureEventOptionHeight(warning), warning, {},
                     false);
      AddModalOption(330, "重试保存", [this]() { FinishNode(); }, true);
      AddModalOption(
          260, "暂不保存，返回地图",
          [this]() {
            if (Session().LeaveCompletedRoomWithoutSaving()) ReturnToMap(true);
          },
          false);
      return;
    }
    ReturnToMap(transactional);
  }

  /***************************************************************************
    函数名称：ReturnToMap
    功    能：返回转为地图。
    输入参数：transactional：是否标志参数。
    返 回 值：无。
    说    明：处理过程中调用 Session、CloseModal、MusicManager::Get。
   ***************************************************************************/
  void ReturnToMap(bool transactional) {
    auto& session = Session();
    CloseModal();
    MusicManager::Get().PlayMap();
    RefreshHeader();
    BuildMap();
    if (!transactional) {
      if (SaveStableMap())
        session.ClearRoomEntry();
      else
        Toast::Show(this, "自动存档失败，退出后可能重进当前房间");
    }
  }

  /***************************************************************************
    函数名称：ShowChestModal
    功    能：显示宝箱弹窗。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.OpenRelics、session.ChooseRelic。
   ***************************************************************************/
  void ShowChestModal() {
    auto& session = Session();
    const auto offer = session.OpenRelics();
    if (!offer || offer->slots.empty()) {
      if (offer) {
        session.ChooseRelic(std::nullopt);
      }
      FinishNode();
      return;
    }
    const int count = static_cast<int>(offer->slots.size());
    const float height = 190.0f + count * 86.0f;
    BeginModal("宝箱：选择一件遗物", height);
    const float top = kDesignHeight * 0.5f + height * 0.5f;
    for (int i = 0; i < count; ++i) {
      const auto& slot = offer->slots[static_cast<std::size_t>(i)];
      const std::string name = RelicName(slot.id);
      const std::string desc = RelicDescription(name);
      AddModalOption(
          top - 104.0f - i * 86.0f, name,
          [this, i]() {
            auto& current = Session();
            const auto before = current.deck().size();
            if (current.ChooseRelic(static_cast<std::size_t>(i))) {
              FinishNode();
              if (current.deck().size() == before + 1) {
                PresentCard(current.deck().back(), "宝箱所得 · 已加入牌组");
              }
            } else {
              Toast::Show(this, "领取遗物失败");
            }
          },
          false, desc);
    }
    AddModalOption(top - 104.0f - count * 86.0f, "放弃这件遗物", [this]() {
      if (Session().ChooseRelic(std::nullopt)) {
        FinishNode();
      } else {
        Toast::Show(this, "放弃遗物失败");
      }
    });
  }

  /***************************************************************************
    函数名称：ShowShopModal
    功    能：显示商店弹窗。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ResumeShopPotion、MusicManager::Get、Session。
   ***************************************************************************/
  void ShowShopModal() {
    if (ResumeShopPotion()) {
      return;
    }
    MusicManager::Get().PlayShop();
    auto& session = Session();
    RefreshHeader();
    const float height = 560.0f;
    BeginModal("商店", height);
    const float top = kDesignHeight * 0.5f + height * 0.5f;

    int cards = 0;
    int potions = 0;
    if (const auto stock = session.OpenShopStock()) {
      for (const auto& slot : stock->cards) {
        if (!slot.sold) {
          ++cards;
        }
      }
      for (const auto& slot : stock->potions) {
        if (!slot.sold) {
          ++potions;
        }
      }
    }
    int relics = 0;
    if (const auto offer = session.OpenRelics()) {
      for (const auto& slot : offer->slots) {
        if (!slot.taken) {
          ++relics;
        }
      }
    }

    shop_gold_label_ = theme::MakeLabel(
        "当前金币 " + std::to_string(session.gold()), 14.0f, theme::kTextDim);
    shop_gold_label_->setPosition(kDesignWidth * 0.5f, top - 66.0f);
    modal_->addChild(shop_gold_label_);

    float y = top - 116.0f;
    AddModalOption(
        y, "卡牌  " + std::to_string(cards) + " 件在售",
        [this]() { ShowShopCards(); }, false, "购买角色牌与无色牌");
    y -= 80.0f;
    AddModalOption(
        y, "遗物  " + std::to_string(relics) + " 件在售",
        [this]() { ShowShopRelics(); }, false, "购买本店遗物");
    y -= 80.0f;
    AddModalOption(
        y, "药水  " + std::to_string(potions) + " 瓶在售",
        [this]() { ShowShopPotions(); }, false, "购买药水");
    y -= 80.0f;
    const auto price = session.ShopRemovalPrice();
    AddModalOption(
        y,
        price ? ("删牌服务  " + std::to_string(*price) + " 金币")
              : std::string("删牌服务  已使用"),
        [this]() { ShowShopRemoval(); }, false, "从永久牌组中移除一张牌");
    y -= 80.0f;
    AddModalOption(y, "返回地图", [this]() { FinishNode(); }, true);
  }

  /***************************************************************************
    函数名称：ShowShopCards
    功    能：显示商店卡牌。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.OpenShopStock、BeginModal。
   ***************************************************************************/
  void ShowShopCards() {
    auto& session = Session();
    const auto stock = session.OpenShopStock();
    const float height = 620.0f;
    BeginModal("商店 · 卡牌", height);
    const float top = kDesignHeight * 0.5f + height * 0.5f;
    if (!stock || stock->cards.empty()) {
      AddModalOption(top - 120.0f, "本店暂时没有卡牌", []() {});
      AddModalOption(
          top - 200.0f, "返回商店", [this]() { ShowShopModal(); }, true);
      return;
    }
    float y = top - 100.0f;
    for (std::size_t i = 0; i < stock->cards.size(); ++i) {
      const auto& slot = stock->cards[i];
      std::string name = EntryName(slot.card);
      if (slot.sold) {
        name += "  [已售出]";
      } else {
        name += "   " + std::to_string(slot.price) + " 金币";
      }
      const std::string desc =
          slot.sold ? std::string("已售出") : EntryDescription(slot.card);
      const bool sold = slot.sold;
      AddModalOption(
          y, name,
          [this, i, sold]() {
            if (sold) {
              Toast::Show(this, "这件商品已经售出");
              return;
            }
            auto& session = Session();
            const auto deck_size = session.deck().size();
            if (session.BuyShopCard(i)) {
              RefreshHeader();
              ShowShopCards();
              if (session.deck().size() == deck_size + 1) {
                PresentCard(session.deck().back(), "购买成功 · 已加入牌组");
              }
            } else {
              Toast::Show(this, "金币不足或无法购买");
            }
          },
          false, desc);
      y -= 74.0f;
    }
    AddModalOption(y - 10.0f, "返回商店", [this]() { ShowShopModal(); }, true);
  }

  /***************************************************************************
    函数名称：ShowShopRelics
    功    能：显示商店遗物。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.OpenRelics、BeginModal。
   ***************************************************************************/
  void ShowShopRelics() {
    auto& session = Session();
    const auto offer = session.OpenRelics();
    if (!offer || offer->slots.empty()) {
      BeginModal("商店 · 遗物", 340.0f);
      AddModalOption(480.0f, "本店遗物已售罄", []() {});
      AddModalOption(400.0f, "返回商店", [this]() { ShowShopModal(); }, true);
      return;
    }
    const int count = static_cast<int>(offer->slots.size());
    const float height = 190.0f + count * 84.0f;
    BeginModal("商店 · 遗物", height);
    const float top = kDesignHeight * 0.5f + height * 0.5f;
    float y = top - 100.0f;
    for (int i = 0; i < count; ++i) {
      const auto& slot = offer->slots[static_cast<std::size_t>(i)];
      const std::string relic_name = RelicName(slot.id);
      std::string name = relic_name;
      if (slot.taken) {
        name += "  [已售出]";
      } else {
        name +=
            "   " + std::to_string(slot.Price(session.ShopMember())) + " 金币";
      }
      const bool taken = slot.taken;
      const bool mirror = slot.id == cts::content::ShopRelic(4);
      AddModalOption(
          y, name,
          [this, i, taken, mirror]() {
            if (taken) {
              Toast::Show(this, "这件遗物已经售出");
              return;
            }
            const auto index = static_cast<std::size_t>(i);
            if (mirror) {
              ShowShopMirrorPicker(index);
              return;
            }
            BuyShopRelic(index);
          },
          false, RelicDescription(relic_name));
      y -= 84.0f;
    }
    AddModalOption(y - 10.0f, "返回商店", [this]() { ShowShopModal(); }, true);
  }

  /***************************************************************************
    函数名称：BuyShopRelic
    功    能：购买商店遗物。
    输入参数：slot：目标槽位的索引；copy_target：复制目标，默认为 std::nullopt。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.deck、session.ChooseRelic。
   ***************************************************************************/
  void BuyShopRelic(std::size_t slot,
                    std::optional<std::size_t> copy_target = std::nullopt) {
    auto& session = Session();
    const auto before = session.deck().size();
    if (!session.ChooseRelic(slot, copy_target)) {
      Toast::Show(this, "金币不足或无法购买");
      return;
    }
    RefreshHeader();
    if (!ResumeShopPotion()) ShowShopRelics();
    if (copy_target && session.deck().size() == before + 1) {
      PresentCard(session.deck().back(), "多利之镜 · 已加入牌组");
    }
  }

  /***************************************************************************
    函数名称：ShowShopMirrorPicker
    功    能：显示商店镜像选择器。
    输入参数：slot：目标槽位的索引；page：当前页号，默认为 0；selected：已选中的条目，
              默认为 std::nullopt。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.OpenRelics、session.run。
   ***************************************************************************/
  void ShowShopMirrorPicker(
      std::size_t slot, int page = 0,
      std::optional<std::size_t> selected = std::nullopt) {
    auto& session = Session();
    const auto offer = session.OpenRelics();
    const auto* run = session.run();
    if (!offer || offer->closed || slot >= offer->slots.size() ||
        offer->slots[slot].taken ||
        offer->slots[slot].id != cts::content::ShopRelic(4) || run == nullptr ||
        run->Resources().Players().empty()) {
      ShowShopRelics();
      return;
    }

    const int price = offer->slots[slot].Price(session.ShopMember());
    if (session.gold() < price) {
      Toast::Show(this, "金币不足");
      return;
    }
    const auto& player = run->Resources().Players().front();
    std::vector<std::size_t> legal;
    if (player.canAddCard) {
      for (std::size_t i = 0; i < player.deck.size(); ++i) {
        if (cts::content::CanCopyRelicDeckCard(player.deck[i]))
          legal.push_back(i);
      }
    }
    if (legal.empty()) {
      Toast::Show(this, "没有可复制的牌或牌组已满");
      return;
    }
    if (selected &&
        std::find(legal.begin(), legal.end(), *selected) == legal.end()) {
      selected.reset();
    }

    constexpr int kPageSize = 6;
    const int pages =
        (static_cast<int>(legal.size()) + kPageSize - 1) / kPageSize;
    page = std::clamp(page, 0, pages - 1);
    const int end =
        std::min((page + 1) * kPageSize, static_cast<int>(legal.size()));
    const float width = 1000.0f;
    const float height = 640.0f;
    BeginModal("多利之镜 · 选择要复制的牌  " + std::to_string(price) + " 金币",
               height, width);
    constexpr int kColumns = 3;
    const float card_scale = 0.95f;
    const float card_width = kCardWidth * card_scale;
    const float card_height = kCardHeight * card_scale;
    const float spacing = 200.0f;
    for (int i = page * kPageSize; i < end; ++i) {
      const auto index = legal[static_cast<std::size_t>(i)];
      const auto& entry = player.deck[index];
      const bool chosen = selected.has_value() && *selected == index;
      const int column = (i - page * kPageSize) % kColumns;
      const int row = (i - page * kPageSize) / kColumns;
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
        modal_->addChild(highlight, 4);
      }
      auto* card =
          CardView::Create(ToCardViewData(GameSession::BuildCardData(entry)));
      card->setScale(card_scale);
      card->setPosition(x, y);
      modal_->addChild(card, 5);

      auto* listener = EventListenerTouchOneByOne::create();
      listener->setSwallowTouches(true);
      listener->onTouchBegan = [modal = modal_, card](Touch* touch, Event*) {
        return modal->isVisible() &&
               Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                    kCardHeight)
                   .containsPoint(
                       card->convertToNodeSpace(touch->getLocation()));
      };
      listener->onTouchEnded = [this, modal = modal_, card, slot, page, index](
                                   Touch* touch, Event*) {
        if (!modal->isVisible() ||
            !Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                  kCardHeight)
                 .containsPoint(
                     card->convertToNodeSpace(touch->getLocation()))) {
          return;
        }
        ShowShopMirrorPicker(slot, page, index);
      };
      card->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
          listener, card);
    }
    const std::string summary =
        (selected ? "已选：" + EntryName(player.deck[*selected])
                  : "请选择一张牌") +
        "  ·  " + std::to_string(page + 1) + " / " + std::to_string(pages);
    auto* selection_label = theme::MakeLabel(summary, 14.0f, theme::kTextDim);
    selection_label->setPosition(kDesignWidth * 0.5f, 125.0f);
    modal_->addChild(selection_label);
    if (pages > 1) {
      AddPickerControl(
          "上一页", -300.0f, 125.0f,
          [this, slot, page, selected]() {
            ShowShopMirrorPicker(slot, page - 1, selected);
          },
          page > 0);
      AddPickerControl(
          "下一页", 300.0f, 125.0f,
          [this, slot, page, selected]() {
            ShowShopMirrorPicker(slot, page + 1, selected);
          },
          page + 1 < pages);
    }
    AddPickerControl("取消", -110.0f, 75.0f, [this]() { ShowShopRelics(); });
    AddPickerControl(
        "确认购买", 110.0f, 75.0f,
        [this, slot, selected]() {
          if (selected) BuyShopRelic(slot, selected);
        },
        selected.has_value(), true);
  }

  /***************************************************************************
    函数名称：ShowShopPotions
    功    能：显示商店药水。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.OpenShopStock、BeginModal。
   ***************************************************************************/
  void ShowShopPotions() {
    auto& session = Session();
    const auto stock = session.OpenShopStock();
    if (!stock || stock->potions.empty()) {
      BeginModal("商店 · 药水", 340.0f);
      AddModalOption(480.0f, "本店药水已售罄", []() {});
      AddModalOption(400.0f, "返回商店", [this]() { ShowShopModal(); }, true);
      return;
    }
    const int count = static_cast<int>(stock->potions.size());
    const float height = 310.0f + count * 84.0f;
    BeginModal("商店 · 药水", height);
    const float top = kDesignHeight * 0.5f + height * 0.5f;
    const auto held_count = session.held_potions().size();
    const auto capacity = static_cast<std::size_t>(session.potion_capacity());
    auto* held = theme::MakeLabel(
        "药水栏 " + std::to_string(held_count) + " / " +
            std::to_string(capacity) +
            (held_count >= capacity ? " · 需腾出空栏后购买" : ""),
        14.0f, theme::kTextDim);
    held->setPosition(kDesignWidth * 0.5f, top - 66.0f);
    modal_->addChild(held);
    float y = top - 116.0f;
    for (int i = 0; i < count; ++i) {
      const auto& slot = stock->potions[static_cast<std::size_t>(i)];
      const auto* potion = cts::content::FindPotionInfo(slot.potion);
      std::string name =
          potion == nullptr ? "未知药水" : std::string(potion->name);
      if (slot.sold) {
        name += "  [已售出]";
      } else {
        name += "   " + std::to_string(slot.price) + " 金币";
      }
      const std::string desc =
          potion == nullptr ? std::string() : std::string(potion->effect);
      const bool sold = slot.sold;
      AddModalOption(
          y, name,
          [this, i, sold]() {
            if (sold) {
              Toast::Show(this, "这瓶药水已经售出");
              return;
            }
            auto& current = Session();
            if (current.held_potions().size() >=
                static_cast<std::size_t>(current.potion_capacity())) {
              Toast::Show(this, "药水栏已满，请先使用或丢弃一瓶再购买");
            } else if (current.BuyShopPotion(static_cast<std::size_t>(i))) {
              RefreshHeader();
              ShowShopPotions();
            } else {
              Toast::Show(this, "无法购买这瓶药水");
            }
          },
          false, desc);
      y -= 84.0f;
    }
    AddModalOption(y, "管理药水栏", [this]() { ShowPotionModal(true); });
    AddModalOption(y - 64.0f, "返回商店", [this]() { ShowShopModal(); }, true);
  }

  /***************************************************************************
    函数名称：ShowPotionModal
    功    能：显示药水弹窗。
    输入参数：in_shop：是否中的商店，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.held_potions、BeginModal。
   ***************************************************************************/
  void ShowPotionModal(bool in_shop = false) {
    auto& session = Session();
    const auto held = session.held_potions();
    const int count = static_cast<int>(held.size());
    const float height = 190.0f + std::max(1, count) * 82.0f;
    BeginModal("药水栏 " + std::to_string(held.size()) + " / " +
                   std::to_string(session.potion_capacity()),
               height);
    const float top = kDesignHeight * 0.5f + height * 0.5f;
    float y = top - 100.0f;
    if (held.empty()) {
      AddModalOption(y, "没有药水", []() {});
      // 空栏提示也要占一行，否则会与下方「关闭」按钮的点击区域重叠。
      y -= 82.0f;
    }
    for (int i = 0; i < count; ++i) {
      const auto id = held[static_cast<std::size_t>(i)];
      const auto* info = cts::content::FindPotionInfo(id);
      const std::string name =
          info == nullptr ? "未知药水" : std::string(info->name);
      std::string desc =
          info == nullptr ? std::string() : std::string(info->effect);
      if (info != nullptr && !info->CanUseOutsideBattle()) {
        desc +=
            info->CanUseInBattle() ? "（仅战斗内可用）" : "（不能主动使用）";
      }
      AddModalOption(
          y, "第 " + std::to_string(i + 1) + " 栏 · " + name,
          [this, i, id, in_shop]() {
            ShowPotionActions(static_cast<std::size_t>(i), id, in_shop);
          },
          false, desc);
      y -= 82.0f;
    }
    AddModalOption(
        y - 10.0f, in_shop ? "返回药水商品" : "关闭",
        [this, in_shop]() {
          if (in_shop)
            ShowShopPotions();
          else
            CloseModal();
        },
        true);
  }

  /***************************************************************************
    函数名称：ShowPotionActions
    功    能：显示药水行为。
    输入参数：slot：目标槽位的索引；id：药水编号；in_shop：是否中的商店；
              confirming_discard：是否confirming弃牌，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 cts::content::FindPotionInfo、info->CanUseOutsideBattle、BeginModal。
   ***************************************************************************/
  void ShowPotionActions(std::size_t slot, cts::content::PotionId id,
                         bool in_shop, bool confirming_discard = false) {
    const auto* info = cts::content::FindPotionInfo(id);
    const std::string name =
        info == nullptr ? "未知药水" : std::string(info->name);
    const bool outside = info != nullptr && info->CanUseOutsideBattle();
    BeginModal(confirming_discard ? "确认丢弃 · " + name : name, 340.0f);
    auto* detail = theme::MakeWrappedLabel(
        confirming_discard
            ? "丢弃后不可恢复；不会自动购买或领取其他药水。"
            : (info == nullptr ? std::string() : std::string(info->effect)),
        14.0f, 500.0f, theme::kTextDim);
    detail->setPosition(kDesignWidth * 0.5f, 452.0f);
    modal_->addChild(detail);
    if (confirming_discard) {
      AddModalOption(
          357.0f, "确认丢弃",
          [this, slot, id, in_shop]() {
            CommitPotionAction(slot, id, in_shop, true);
          },
          true);
      AddModalOption(283.0f, "取消", [this, slot, id, in_shop]() {
        ShowPotionActions(slot, id, in_shop);
      });
      return;
    }
    if (outside) {
      AddModalOption(
          391.0f, "使用药水",
          [this, slot, id, in_shop]() {
            CommitPotionAction(slot, id, in_shop, false);
          },
          true);
    }
    AddModalOption(327.0f, "丢弃药水", [this, slot, id, in_shop]() {
      ShowPotionActions(slot, id, in_shop, true);
    });
    AddModalOption(263.0f, "返回药水栏",
                   [this, in_shop]() { ShowPotionModal(in_shop); });
  }

  /***************************************************************************
    函数名称：CommitPotionAction
    功    能：提交药水行为。
    输入参数：slot：目标槽位的索引；id：药水编号；in_shop：是否中的商店；discard：是否弃牌。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.held_potions、ShowPotionModal。
   ***************************************************************************/
  void CommitPotionAction(std::size_t slot, cts::content::PotionId id,
                          bool in_shop, bool discard) {
    auto& session = Session();
    const auto held = session.held_potions();
    if (slot >= held.size() || held[slot] != id) {
      ShowPotionModal(in_shop);
      Toast::Show(this, "药水栏已变更，请重新选择");
      return;
    }
    const bool changed = discard ? session.DiscardPotion(slot)
                                 : session.UsePotionOutsideBattle(slot);
    if (!changed) {
      Toast::Show(this,
                  discard ? "当前无法丢弃该药水" : "现在无法使用这瓶药水");
      return;
    }
    RefreshHeader();
    ShowPotionModal(in_shop);
    Toast::Show(this, discard ? "已丢弃药水" : "已使用药水");
  }

  /***************************************************************************
    函数名称：ResetCardPicker
    功    能：重置牌选择器。
    输入参数：无。
    返 回 值：无。
    说    明：清空已有记录后再处理后续数据。
   ***************************************************************************/
  void ResetCardPicker() {
    card_picker_content_ = nullptr;
    card_picker_preview_ = nullptr;
    card_picker_scrollbar_ = nullptr;
    card_picker_cards_.clear();
    card_picker_highlights_.clear();
    card_picker_indices_.clear();
    card_picker_confirm_ = nullptr;
    card_picker_confirm_button_ = nullptr;
    card_picker_selected_ = -1;
    card_picker_scroll_ = 0.0f;
    card_picker_scroll_max_ = 0.0f;
    card_picker_viewport_height_ = 0.0f;
    card_picker_dragging_ = false;
    card_picker_moved_ = false;
    card_picker_upgrade_ = false;
  }

  /***************************************************************************
    函数名称：ScrollCardPicker
    功    能：滚动牌选择器。
    输入参数：wheel_delta：wheel变化量。
    返 回 值：无。
    说    明：处理过程中调用 UpdateCardPickerScroll。
   ***************************************************************************/
  void ScrollCardPicker(float wheel_delta) {
    if (card_picker_content_ == nullptr || card_picker_scroll_max_ <= 0.0f) {
      return;
    }
    card_picker_scroll_ = std::clamp(card_picker_scroll_ - wheel_delta * 40.0f,
                                     0.0f, card_picker_scroll_max_);
    UpdateCardPickerScroll();
  }

  /***************************************************************************
    函数名称：UpdateCardPickerScroll
    功    能：更新牌选择器滚动。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 card_picker_content_->setPosition、card_picker_scrollbar_->clear、card_picker_scrollbar_->drawSolidRect。
   ***************************************************************************/
  void UpdateCardPickerScroll() {
    if (card_picker_content_ != nullptr) {
      card_picker_content_->setPosition(
          0.0f, card_picker_viewport_height_ + card_picker_scroll_);
    }
    if (card_picker_scrollbar_ == nullptr) {
      return;
    }
    card_picker_scrollbar_->clear();
    const float track_height = card_picker_viewport_height_;
    if (track_height <= 0.0f) {
      return;
    }
    card_picker_scrollbar_->drawSolidRect(
        Vec2(0.0f, 0.0f), Vec2(6.0f, track_height),
        theme::ToColor4F(Color3B(48, 52, 68)));
    if (card_picker_scroll_max_ <= 0.0f) {
      return;
    }
    const float content_height = track_height + card_picker_scroll_max_;
    const float thumb_height =
        std::max(30.0f, track_height * track_height / content_height);
    const float thumb_top =
        track_height - (card_picker_scroll_ / card_picker_scroll_max_) *
                           (track_height - thumb_height);
    card_picker_scrollbar_->drawSolidRect(Vec2(0.0f, thumb_top - thumb_height),
                                          Vec2(6.0f, thumb_top),
                                          theme::ToColor4F(theme::kGold));
  }

  /***************************************************************************
    函数名称：BuildCardPickerPreview
    功    能：组装牌选择器预览区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 card_picker_preview_->removeAllChildren、DrawNode::create、theme::DrawPanel。
   ***************************************************************************/
  void BuildCardPickerPreview() {
    if (card_picker_preview_ == nullptr) {
      return;
    }
    card_picker_preview_->removeAllChildren();
    auto* background = DrawNode::create();
    theme::DrawPanel(background, Rect(0.0f, 0.0f, 520.0f, 460.0f), 10.0f,
                     theme::kPanelFill, theme::kPanelBorder);
    card_picker_preview_->addChild(background);
    auto* title = theme::MakeLabel(
        card_picker_upgrade_ ? "升级预览" : "删除预览", 20.0f, theme::kGold);
    title->setPosition(260.0f, 430.0f);
    card_picker_preview_->addChild(title);
    if (card_picker_selected_ < 0 ||
        card_picker_selected_ >= static_cast<int>(card_picker_cards_.size())) {
      auto* hint =
          theme::MakeLabel(card_picker_upgrade_ ? "选择一张牌查看升级后的效果"
                                                : "选择一张牌查看",
                           16.0f, theme::kTextDim);
      hint->setPosition(260.0f, 250.0f);
      card_picker_preview_->addChild(hint);
      return;
    }

    const int deck_index =
        card_picker_indices_[static_cast<std::size_t>(card_picker_selected_)];
    const auto& deck = Session().deck();
    if (deck_index < 0 || deck_index >= static_cast<int>(deck.size())) {
      return;
    }
    const CardData& card = deck[static_cast<std::size_t>(deck_index)];
    const battle::DeckEntry entry{
        static_cast<battle::CardDefinitionId>(card.definition_id),
        card.upgraded};
    if (card_picker_upgrade_) {
      const auto next = cts::content::NextCardUpgrade(entry);
      if (!next) {
        return;
      }
      auto* original = CardView::Create(ToCardViewData(card));
      original->setPosition(160.0f, 270.0f);
      card_picker_preview_->addChild(original, 2);
      auto* upgraded =
          CardView::Create(ToCardViewData(GameSession::BuildCardData(*next)));
      upgraded->setPosition(360.0f, 270.0f);
      card_picker_preview_->addChild(upgraded, 2);
      auto* current_label = theme::MakeLabel("当前", 14.0f, theme::kTextDim);
      current_label->setPosition(160.0f, 395.0f);
      card_picker_preview_->addChild(current_label);
      auto* upgraded_label = theme::MakeLabel("升级后", 14.0f, theme::kGold);
      upgraded_label->setPosition(360.0f, 395.0f);
      card_picker_preview_->addChild(upgraded_label);
      auto* arrow = theme::MakeLabel("→", 28.0f, theme::kGold);
      arrow->setPosition(260.0f, 270.0f);
      card_picker_preview_->addChild(arrow);
      const std::string effect = EntryDescription(*next);
      auto* effect_label = theme::MakeWrappedLabel(
          effect.empty() ? "升级后暂无说明" : "升级后：" + effect, 14.0f,
          480.0f, Color3B(180, 225, 180));
      effect_label->setPosition(260.0f, 145.0f);
      card_picker_preview_->addChild(effect_label);
      return;
    }

    auto* original = CardView::Create(ToCardViewData(card));
    original->setScale(1.15f);
    original->setPosition(260.0f, 280.0f);
    card_picker_preview_->addChild(original, 2);
    auto* hint = theme::MakeLabel("确认后从牌组中移除", 15.0f, theme::kTextDim);
    hint->setPosition(260.0f, 145.0f);
    card_picker_preview_->addChild(hint);
  }

  /***************************************************************************
    函数名称：SelectCardPicker
    功    能：选择牌选择器。
    输入参数：index：目标索引。
    返 回 值：无。
    说    明：处理过程中调用 card_picker_confirm_button_->SetEnabled、BuildCardPickerPreview。
   ***************************************************************************/
  void SelectCardPicker(int index) {
    if (index < 0 || index >= static_cast<int>(card_picker_cards_.size())) {
      return;
    }
    card_picker_selected_ = index;
    for (std::size_t i = 0; i < card_picker_highlights_.size(); ++i) {
      if (card_picker_highlights_[i] != nullptr) {
        card_picker_highlights_[i]->setVisible(static_cast<int>(i) == index);
      }
    }
    if (card_picker_confirm_button_ != nullptr) {
      card_picker_confirm_button_->SetEnabled(true);
    }
    BuildCardPickerPreview();
  }

  /***************************************************************************
    函数名称：ShowCardPicker
    功    能：显示牌选择器。
    输入参数：title：标题文本；confirm_text：确认文本；upgrade：是否采用升级效果；
              indices：数值列表参数；on_confirm：处理确认；on_cancel：处理取消。
    返 回 值：无。
    说    明：处理过程中调用 BeginModal、DrawNode::create、theme::DrawPanel。
   ***************************************************************************/
  void ShowCardPicker(const std::string& title, const std::string& confirm_text,
                      bool upgrade, std::vector<int> indices,
                      const std::function<void(std::size_t)>& on_confirm,
                      const std::function<void()>& on_cancel) {
    BeginModal(title, 620.0f, 1040.0f);
    card_picker_indices_ = std::move(indices);
    card_picker_upgrade_ = upgrade;
    card_picker_confirm_ = on_confirm;
    card_picker_selected_ = -1;
    card_picker_scroll_ = 0.0f;
    card_picker_viewport_height_ = 460.0f;

    auto* scroll_background = DrawNode::create();
    theme::DrawPanel(scroll_background, Rect(150.0f, 100.0f, 440.0f, 460.0f),
                     10.0f, theme::kPanelFill, theme::kPanelBorder);
    modal_->addChild(scroll_background);

    auto* stencil = DrawNode::create();
    stencil->drawSolidRect(Vec2(0.0f, 0.0f), Vec2(440.0f, 460.0f),
                           Color4F(1, 1, 1, 1));
    auto* clip = ClippingNode::create(stencil);
    clip->setAlphaThreshold(0.05f);
    clip->setPosition(150.0f, 100.0f);
    modal_->addChild(clip, 1);
    card_picker_content_ = Node::create();
    clip->addChild(card_picker_content_);

    card_picker_preview_ = Node::create();
    card_picker_preview_->setPosition(610.0f, 100.0f);
    modal_->addChild(card_picker_preview_, 1);

    card_picker_scrollbar_ = DrawNode::create();
    card_picker_scrollbar_->setPosition(596.0f, 100.0f);
    modal_->addChild(card_picker_scrollbar_, 2);

    auto* hint = theme::MakeLabel(
        "滚轮或拖动上下滚动 · 共 " +
            std::to_string(card_picker_indices_.size()) + " 张",
        14.0f, theme::kTextDim);
    hint->setPosition(370.0f, 590.0f);
    modal_->addChild(hint);

    constexpr float scale = 0.85f;
    const float card_width = kCardWidth * scale;
    const float card_height = kCardHeight * scale;
    constexpr float gap_x = 15.0f;
    constexpr float gap_y = 16.0f;
    constexpr float top_padding = 10.0f;
    constexpr float bottom_padding = 10.0f;
    constexpr int columns = 3;
    const int count = static_cast<int>(card_picker_indices_.size());
    const int rows = (count + columns - 1) / columns;
    const float content_width = columns * card_width + (columns - 1) * gap_x;
    const float left = (440.0f - content_width) * 0.5f;
    const float content_height =
        top_padding + rows * card_height + (rows - 1) * gap_y + bottom_padding;
    card_picker_scroll_max_ = std::max(0.0f, content_height - 460.0f);

    const auto& deck = Session().deck();
    for (int i = 0; i < count; ++i) {
      const int deck_index = card_picker_indices_[static_cast<std::size_t>(i)];
      if (deck_index < 0 || deck_index >= static_cast<int>(deck.size())) {
        continue;
      }
      const int row = i / columns;
      const int column = i % columns;
      const float x = left + column * (card_width + gap_x) + card_width * 0.5f;
      const float y =
          -(top_padding + row * (card_height + gap_y) + card_height * 0.5f);
      auto* highlight = DrawNode::create();
      theme::DrawPanel(
          highlight,
          Rect(-card_width * 0.5f - 6.0f, -card_height * 0.5f - 6.0f,
               card_width + 12.0f, card_height + 12.0f),
          8.0f, theme::ToColor4F(theme::kGold, 0.18f),
          theme::ToColor4F(theme::kGold, 0.95f));
      highlight->setPosition(x, y);
      highlight->setVisible(false);
      card_picker_content_->addChild(highlight, 0);
      auto* card_view = CardView::Create(
          ToCardViewData(deck[static_cast<std::size_t>(deck_index)]));
      card_view->setScale(scale);
      card_view->setPosition(x, y);
      card_picker_content_->addChild(card_view, 1);
      card_picker_highlights_.push_back(highlight);
      card_picker_cards_.push_back(card_view);
    }
    UpdateCardPickerScroll();
    BuildCardPickerPreview();

    auto* confirm =
        FlatButton::Create(confirm_text, Size(200.0f, 46.0f), [this]() {
          if (card_picker_selected_ < 0 ||
              card_picker_selected_ >=
                  static_cast<int>(card_picker_indices_.size())) {
            return;
          }
          const auto callback = card_picker_confirm_;
          const std::size_t index = static_cast<std::size_t>(
              card_picker_indices_[static_cast<std::size_t>(
                  card_picker_selected_)]);
          if (callback) {
            callback(index);
          }
        });
    confirm->SetAccent(true);
    confirm->SetEnabled(false);
    confirm->setPosition(kDesignWidth * 0.5f - 120.0f, 75.0f);
    modal_->addChild(confirm);
    card_picker_confirm_button_ = confirm;

    auto* cancel = FlatButton::Create("取消", Size(200.0f, 46.0f), on_cancel);
    cancel->setPosition(kDesignWidth * 0.5f + 120.0f, 75.0f);
    modal_->addChild(cancel);

    auto* hit = Node::create();
    hit->setPosition(150.0f, 100.0f);
    hit->setContentSize(Size(440.0f, 460.0f));
    hit->setAnchorPoint(Vec2::ZERO);
    modal_->addChild(hit, 6);
    auto* touch = EventListenerTouchOneByOne::create();
    touch->setSwallowTouches(true);
    touch->onTouchBegan = [this, hit](Touch* t, Event*) {
      if (modal_ == nullptr || !modal_->isVisible() ||
          hit->getParent() == nullptr) {
        return false;
      }
      const Vec2 point = hit->convertToNodeSpace(t->getLocation());
      if (!Rect(0.0f, 0.0f, 440.0f, 460.0f).containsPoint(point)) {
        return false;
      }
      card_picker_dragging_ = true;
      card_picker_moved_ = false;
      card_picker_drag_start_y_ = t->getLocation().y;
      card_picker_drag_start_scroll_ = card_picker_scroll_;
      return true;
    };
    touch->onTouchMoved = [this, hit](Touch* t, Event*) {
      if (!card_picker_dragging_ || modal_ == nullptr ||
          hit->getParent() == nullptr) {
        return;
      }
      const float delta = t->getLocation().y - card_picker_drag_start_y_;
      if (std::fabs(delta) > 6.0f) {
        card_picker_moved_ = true;
      }
      card_picker_scroll_ = std::clamp(card_picker_drag_start_scroll_ + delta,
                                       0.0f, card_picker_scroll_max_);
      UpdateCardPickerScroll();
    };
    touch->onTouchEnded = [this, hit](Touch* t, Event*) {
      if (!card_picker_dragging_ || modal_ == nullptr ||
          hit->getParent() == nullptr) {
        return;
      }
      card_picker_dragging_ = false;
      if (card_picker_moved_) {
        return;
      }
      const Vec2 point = hit->convertToNodeSpace(t->getLocation());
      if (!Rect(0.0f, 0.0f, 440.0f, 460.0f).containsPoint(point)) {
        return;
      }
      for (std::size_t i = 0; i < card_picker_cards_.size(); ++i) {
        CardView* card = card_picker_cards_[i];
        if (card == nullptr) {
          continue;
        }
        const Vec2 local = card->convertToNodeSpace(t->getLocation());
        if (Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                 kCardHeight)
                .containsPoint(local)) {
          SelectCardPicker(static_cast<int>(i));
          break;
        }
      }
    };
    touch->onTouchCancelled = [this](Touch*, Event*) {
      card_picker_dragging_ = false;
    };
    hit->getEventDispatcher()->addEventListenerWithSceneGraphPriority(touch,
                                                                      hit);
  }

  /***************************************************************************
    函数名称：ShowShopRemoval
    功    能：显示商店移除。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.ShopRemovalPrice、BeginModal。
   ***************************************************************************/
  void ShowShopRemoval() {
    auto& session = Session();
    const auto price = session.ShopRemovalPrice();
    if (!price) {
      BeginModal("商店 · 删牌服务", 340.0f);
      AddModalOption(480.0f, "本店删牌服务已使用", []() {});
      AddModalOption(400.0f, "返回商店", [this]() { ShowShopModal(); }, true);
      return;
    }
    const auto& deck = session.deck();
    std::vector<int> legal;
    for (int i = 0; i < static_cast<int>(deck.size()); ++i) {
      const auto& card = deck[static_cast<std::size_t>(i)];
      const battle::DeckEntry entry{
          static_cast<battle::CardDefinitionId>(card.definition_id),
          card.upgraded};
      if (cts::content::CanRemoveEventCard(entry)) {
        legal.push_back(i);
      }
    }
    if (legal.empty()) {
      BeginModal("商店 · 删牌服务", 340.0f);
      AddModalOption(480.0f, "没有可以移除的牌", []() {});
      AddModalOption(400.0f, "返回商店", [this]() { ShowShopModal(); }, true);
      return;
    }
    ShowCardPicker(
        "商店 · 删牌服务  " + std::to_string(*price) + " 金币", "确认删除",
        false, std::move(legal),
        [this](std::size_t index) {
          if (Session().RemoveShopCard(index)) {
            Toast::Show(this, "已移除卡牌");
            RefreshHeader();
            ShowShopModal();
          } else {
            Toast::Show(this, "金币不足或无法移除");
          }
        },
        [this]() { ShowShopModal(); });
  }

  /***************************************************************************
    函数名称：EventReceipt
    功    能：取得事件回执。
    输入参数：无。
    返 回 值：事件结果指针，未找到时返回 nullptr。
    说    明：处理过程中调用 Session、run->Rooms。
   ***************************************************************************/
  const cts::content::EventResult* EventReceipt() const {
    const auto* run = Session().run();
    if (run == nullptr) {
      return nullptr;
    }
    const auto node = run->Rooms().Rooms().Current();
    return node ? run->Rooms().Receipt(*node) : nullptr;
  }

  /***************************************************************************
    函数名称：ResumeMapPotion
    功    能：恢复地图药水。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 ResumePotionOffer(PotionOfferSource::Ancient) 为依据，
              返回值随当前状态变化。
   ***************************************************************************/
  bool ResumeMapPotion() {
    return ResumePotionOffer(PotionOfferSource::Ancient);
  }

  /***************************************************************************
    函数名称：ResumeShopPotion
    功    能：恢复商店药水。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Session、ResumePotionOffer。
   ***************************************************************************/
  bool ResumeShopPotion() {
    return Session().current_node_type() == NodeType::kShop &&
           ResumePotionOffer(PotionOfferSource::Shop);
  }

  /***************************************************************************
    函数名称：ResumePotionOffer
    功    能：恢复药水候选奖励。
    输入参数：source：操作来源。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Session、run->Resources、assets->potions.pending。
   ***************************************************************************/
  bool ResumePotionOffer(PotionOfferSource source) {
    auto* run = Session().run();
    const auto* assets =
        run == nullptr ? nullptr : run->Resources().Assets(battle::PlayerId{1});
    if (assets == nullptr || !assets->potions.canGainPotion) {
      return false;
    }
    const bool shop = source == PotionOfferSource::Shop;
    const bool pending =
        shop ? (assets->potions.pending().has_value() || !assets->drops.empty())
             : (assets->startingPotion.has_value() ||
                !assets->mapPotions.empty());
    if (!pending) {
      return false;
    }
    if (shop) {
      MusicManager::Get().PlayShop();
    }
    if (const auto potion = run->RevealPotion(battle::PlayerId{1})) {
      ShowPotionOffer(*potion, source);
    } else {
      BeginModal(
          shop ? "大锅 · 药水暂时无法揭示" : "先古遗物 · 药水暂时无法揭示",
          290.0f);
      AddModalOption(
          360.0f, "重试", [this, source]() { ResumePotionOffer(source); },
          true);
      if (!shop)
        AddModalOption(292.0f, "返回菜单",
                       []() { SceneRouter::GoToMainMenu(); });
    }
    return true;
  }

  /***************************************************************************
    函数名称：SaveStableMap
    功    能：存档稳定地图。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 !tutorial_ && Session().SaveGame(SaveFilePath()) 为依据，
              返回值随当前状态变化。
   ***************************************************************************/
  bool SaveStableMap() const {
    return !tutorial_ && Session().SaveGame(SaveFilePath());
  }

  /***************************************************************************
    函数名称：ResumeEvent
    功    能：恢复事件。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Session、session.run、session.current_event。
   ***************************************************************************/
  bool ResumeEvent() {
    /***************************************************************************
      类型名称：Phase
      功    能：为阶段定义类型别名。
      说    明：对应 cts::content::EventPhase，用于游戏场景中的阶段。
     ***************************************************************************/
    using Phase = cts::content::EventPhase;
    auto& session = Session();
    const auto* run = session.run();
    const auto* event = session.current_event();
    if (event == nullptr || run == nullptr ||
        run->Resources().Players().empty()) {
      return false;
    }
    if (session.HasUnsavedEventVictory() &&
        !session.SaveWonEvent(SaveFilePath())) {
      BeginModal("战斗已获胜 · 存档失败", 300.0f);
      const std::string message =
          "下次保存成功前退出游戏，将丢失未保存的进度。";
      AddEventOption(378.0f, MeasureEventOptionHeight(message), message, {},
                     false);
      AddModalOption(319.0f, "重试保存", [this]() { ResumeEvent(); }, true);
      AddModalOption(
          254.0f, "暂不保存，继续事件",
          [this]() {
            if (Session().ContinueWonEventWithoutSaving())
              ResumeEvent();
            else
              Toast::Show(this, "请先完成战斗奖励结算");
          },
          false);
      return true;
    }
    switch (event->phase) {
      case Phase::Choosing:
      case Phase::Rematch:
        ShowEventModal();
        return true;
      case Phase::Chosen:
      case Phase::Reward: {
        const auto player = run->Resources().Players().front().player;
        const auto vote = event->votes.find(player);
        const auto option =
            event->choice ? event->choice
                          : (vote == event->votes.end()
                                 ? std::nullopt
                                 : std::optional<std::size_t>{vote->second});
        const auto* info = cts::content::FindEvent(event->id);
        if (!option || info == nullptr || *option >= info->options.size()) {
          ShowEventRecovery(
              "存档里的事件选项无效。可返回菜单读取上一份稳定存档。");
          return true;
        }
        if (event->phase == Phase::Chosen &&
            info->decision != cts::content::EventDecision::Individual) {
          for (std::size_t i = 0; i < info->options.size(); ++i) {
            if (run->Rooms().CanChoose(player, i, run->Resources().Players())) {
              ShowEventModal();
              return true;
            }
          }
        }
        event_option_ = *option;
        event_vote_submitted_ = true;
        BeginEventResolution();
        return true;
      }
      case Phase::Done:
        if (session.HasOpenRoomTransaction()) {
          ShowEventRewards();
          return true;
        }
        return false;
      case Phase::Battle:
      case Phase::Defeat:
        ShowEventRecovery(
            "当前事件没有可继续的结算。可返回菜单读取上一份存档。");
        return true;
    }
    return false;
  }

  /***************************************************************************
    函数名称：ShowEventRecovery
    功    能：显示事件恢复。
    输入参数：message：错误提示或待处理的消息。
    返 回 值：无。
    说    明：处理过程中调用 ShowTutorialFailure、BeginModal、AddEventOption。
   ***************************************************************************/
  void ShowEventRecovery(const std::string& message) {
    if (tutorial_) {
      ShowTutorialFailure(message.c_str());
      return;
    }
    BeginModal("无法继续事件", 300.0f);
    AddEventOption(380.0f, MeasureEventOptionHeight(message), message, {},
                   false);
    AddModalOption(
        281.0f, "返回主菜单（不保存）", [this]() { ConfirmRoomExit(); }, true);
  }

  /***************************************************************************
    函数名称：MeasureEventOptionHeight
    功    能：取得测量事件选项高度。
    输入参数：text：待处理的文本。
    返 回 值：测量事件选项高度。
    说    明：处理过程中调用 theme::MakeWrappedLabel、label->getContentSize。
   ***************************************************************************/
  float MeasureEventOptionHeight(const std::string& text) const {
    auto* label = theme::MakeWrappedLabel(text, 15.0f, kEventOptionLabelWidth,
                                          theme::kText);
    return std::max(44.0f, label->getContentSize().height + 18.0f);
  }

  /***************************************************************************
    函数名称：AddEventOption
    功    能：添加事件选项。
    输入参数：center_y：中心y；height：高度；text：待处理的文本；callback：操作完成时调用的回调；
              enabled：是否启用，默认为 true。
    返 回 值：无。
    说    明：处理过程中调用 DrawNode::create、theme::DrawPanel、theme::ToColor4F。
   ***************************************************************************/
  void AddEventOption(float center_y, float height, const std::string& text,
                      const std::function<void()>& callback,
                      bool enabled = true) {
    const Rect rect(kDesignWidth * 0.5f - kEventOptionWidth * 0.5f,
                    center_y - height * 0.5f, kEventOptionWidth, height);
    auto* background = DrawNode::create();
    const auto color = enabled ? theme::kText : theme::kTextDim;
    theme::DrawPanel(
        background, rect, 8.0f, theme::kPanelFillLight,
        theme::ToColor4F(enabled ? theme::kGold : theme::kTextDim, 0.8f));
    modal_->addChild(background);

    auto* label =
        theme::MakeWrappedLabel(text, 15.0f, kEventOptionLabelWidth, color);
    label->setAnchorPoint(Vec2(0.5f, 1.0f));
    label->setPosition(rect.getMidX(), rect.getMaxY() - 8.0f);
    modal_->addChild(label);
    if (enabled && callback) {
      modal_options_.push_back({rect, callback});
    }
  }

  /***************************************************************************
    函数名称：ShowEventModal
    功    能：显示事件弹窗。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.current_event、session.run。
   ***************************************************************************/
  void ShowEventModal() {
    auto& session = Session();
    const auto* event = session.current_event();
    const auto* run = session.run();
    const auto* info =
        event == nullptr ? nullptr : cts::content::FindEvent(event->id);
    if (info == nullptr || run == nullptr ||
        run->Resources().Players().empty()) {
      ShowEventRecovery("无法读取当前事件。可返回菜单读取上一份存档。");
      return;
    }
    const auto& players = run->Resources().Players();
    const auto& player = players.front();
    const bool rematch = event->phase == cts::content::EventPhase::Rematch;
    const bool personal =
        info->decision == cts::content::EventDecision::Individual;
    std::vector<std::string> texts(info->options.begin(), info->options.end());
    if (rematch) {
      const auto options = cts::content::ArenaOptions(true);
      texts.assign(options.begin(), options.end());
    }
    std::vector<float> heights;
    std::vector<bool> available;
    float total = 0.0f;
    for (std::size_t i = 0; i < texts.size(); ++i) {
      const bool taught = !tutorial_ || i == kTutorialEventOption;
      const bool can_choose =
          taught && run->Rooms().CanChoose(player.player, i, players);
      available.push_back(can_choose);
      if (!can_choose) {
        texts[i] += taught ? " 【当前不可选】" : " 【非本次教学选项】";
      }
      heights.push_back(MeasureEventOptionHeight(texts[i]));
      total += heights.back() + 10.0f;
    }
    if (std::none_of(available.begin(), available.end(),
                     [](bool enabled) { return enabled; })) {
      ShowEventRecovery("当前没有可选分支。可返回菜单读取上一份存档。");
      return;
    }
    const float height = 156.0f + total;
    BeginModal((personal ? "个人交易：" : "事件：") + std::string(info->name),
               height);
    const float top = kDesignHeight * 0.5f + height * 0.5f;
    if (personal || rematch) {
      auto* hint = theme::MakeLabel(
          personal ? "当前金币 " + std::to_string(player.gold) + "　最大生命 " +
                         std::to_string(player.maxHp)
                   : "首场获胜 · 选择收手或继续挑战",
          15.0f, theme::kTextDim);
      hint->setPosition(kDesignWidth * 0.5f, top - 66.0f);
      modal_->addChild(hint);
    }
    float y = top - 98.0f;
    for (std::size_t i = 0; i < texts.size(); ++i) {
      AddEventOption(
          y - heights[i] * 0.5f, heights[i], texts[i],
          [this, i]() { ChooseEventOption(i); }, available[i]);
      y -= heights[i] + 10.0f;
    }
  }

  /***************************************************************************
    函数名称：ChooseEventOption
    功    能：选择事件选项。
    输入参数：option：选项下标。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.current_event、cts::content::FindEvent。
   ***************************************************************************/
  void ChooseEventOption(std::size_t option) {
    auto& session = Session();
    const auto* event = session.current_event();
    const auto* info =
        event == nullptr ? nullptr : cts::content::FindEvent(event->id);
    if (info == nullptr) {
      return;
    }
    const bool personal =
        info->decision == cts::content::EventDecision::Individual;
    // 个人交易先在 UI 选定标的，最终确认时才提交；取消选择不会动永久牌组或遗物。
    if (!personal && !session.Vote(option)) {
      Toast::Show(this, "这个选项当前不可选择");
      return;
    }
    event_option_ = option;
    event_vote_submitted_ = !personal;
    event_targets_.clear();
    event_relic_trade_.reset();
    BeginEventResolution();
  }

  /***************************************************************************
    函数名称：BeginEventResolution
    功    能：开始事件结算。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.current_event、session.run。
   ***************************************************************************/
  void BeginEventResolution() {
    auto& session = Session();
    const auto* event = session.current_event();
    const auto* run = session.run();
    if (event == nullptr || run == nullptr ||
        run->Resources().Players().empty()) {
      ShowEventRecovery("无法读取当前事件的玩家数据。");
      return;
    }
    const auto& player = run->Resources().Players().front();
    const bool duo = run->Resources().Players().size() == 2;
    const auto rule = cts::content::EventTargetRuleFor(
        event->id, event_option_, event->victoryRound, player, duo);
    if (rule.relicTrade) {
      ShowEventRelicPicker();
      return;
    }
    if (rule.deck != cts::content::EventDeckTargetMode::None) {
      ShowEventTargetPicker(0);
      return;
    }
    const auto* info = cts::content::FindEvent(event->id);
    if (!event_vote_submitted_ && info != nullptr &&
        info->decision == cts::content::EventDecision::Individual &&
        event_option_ + 1 < info->options.size()) {
      const std::string text(info->options[event_option_]);
      BeginModal("确认交易：" + std::string(info->name), 330.0f);
      AddEventOption(393.0f, MeasureEventOptionHeight(text), text, {}, false);
      AddModalOption(
          319.0f, "确认交易", [this]() { SettleEventAndContinue(); }, true);
      AddModalOption(251.0f, "返回交易", [this]() { ShowEventModal(); });
      return;
    }
    SettleEventAndContinue();
  }

  /***************************************************************************
    函数名称：SettleEventAndContinue
    功    能：结算事件与继续。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.run、run->Resources。
   ***************************************************************************/
  void SettleEventAndContinue() {
    auto& session = Session();
    cts::content::EventTargets targets;
    cts::content::EventRelicTargets trade_ins;
    const auto* run = session.run();
    if (run != nullptr && !run->Resources().Players().empty()) {
      const auto player = run->Resources().Players().front().player;
      if (!event_targets_.empty()) {
        targets[player] = event_targets_;
      }
      if (event_relic_trade_) {
        trade_ins[player] = *event_relic_trade_;
      }
    }
    if (!event_vote_submitted_) {
      if (!session.Vote(event_option_)) {
        ShowEventModal();
        Toast::Show(this, "交易条件已变化，请重新选择");
        return;
      }
      event_vote_submitted_ = true;
    }
    const auto deck_size = session.deck().size();
    const auto target =
        event_targets_.size() == 1 && event_targets_.front() < deck_size
            ? std::optional<std::size_t>{event_targets_.front()}
            : std::nullopt;
    const auto previous = target
                              ? std::optional<CardData>{session.deck()[*target]}
                              : std::nullopt;
    if (session.SettleEventWithTargets(targets, trade_ins)) {
      event_targets_.clear();
      event_relic_trade_.reset();
      RefreshHeader();
      const auto* event = session.current_event();
      if (event && event->phase == cts::content::EventPhase::Defeat && run) {
        if (tutorial_) {
          ShowTutorialFailure("教学事件未能完成。");
          return;
        }
        auto statistics = run->Statistics();
        if (statistics.outcome == battle::BattleOutcome::Defeat) {
          // 保留事件前存档，复盘结束后恢复原有的恢复操作。
          CloseModal();
          const auto recover = [this]() {
            recap_ = nullptr;
            ShowEventRecovery(
                "当前事件没有可继续的结算。可返回菜单读取上一份存档。");
          };
          recap_ = RunRecap::Open(this, std::move(statistics), recover);
          if (recap_ == nullptr) recover();
          return;
        }
      }
      ShowEventRewards();
      if (session.deck().size() == deck_size + 1) {
        PresentCard(session.deck().back(), "事件所得 · 已加入牌组");
      } else if (target && session.deck().size() == deck_size) {
        // 升阶可能改变卡牌定义，需检查对应分支。
        /***************************************************************************
          类型名称：EventId
          功    能：为事件编号定义类型别名。
          说    明：对应 cts::content::EventId，用于游戏场景中的事件编号。
         ***************************************************************************/
        using EventId = cts::content::EventId;
        const auto* result = EventReceipt();
        const bool transformed =
            result != nullptr &&
            (((result->id == EventId::T02 || result->id == EventId::Z05) &&
              event_option_ == 1) ||
             ((result->id == EventId::T10 || result->id == EventId::D08) &&
              event_option_ == 0));
        const auto& committed = session.deck()[*target];
        if (transformed &&
            (committed.definition_id != previous->definition_id ||
             committed.upgraded != previous->upgraded)) {
          PresentCard(committed, "事件所得 · 卡牌已转换", &*previous);
        }
      }
      return;
    }
    // 只有投过票、未开战的共同选项 0 才可能是战斗入口。普通/指定战斗由 B 判定；
    // 目标校验失败、个人交易失败和战后奖励阶段绝不尝试开战。
    const auto* event = session.current_event();
    if (event != nullptr && event->phase == cts::content::EventPhase::Chosen &&
        event->choice == 0 && targets.empty() && trade_ins.empty() &&
        (event->victoryRound == 0 || event->rematch) && session.BeginBattle()) {
      ScheduleEventBattle();
      return;
    }
    if (modal_ == nullptr) {
      ShowEventRecovery("无法继续已选择的事件。可返回菜单读取上一份存档。");
    }
    Toast::Show(this, "当前无法结算或进入这场事件战斗");
  }

  /***************************************************************************
    函数名称：ScheduleEventBattle
    功    能：安排事件战斗。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 BeginModal、scheduleOnce。
   ***************************************************************************/
  void ScheduleEventBattle() {
    BeginModal("进入事件战斗", 220.0f);
    scheduleOnce([](float) { SceneRouter::GoToBattle(); }, 0.0f,
                 "event_battle");
  }

  /***************************************************************************
    函数名称：AddPickerControl
    功    能：添加选择器控件。
    输入参数：text：待处理的文本；x：横坐标；y：纵坐标；callback：操作完成时调用的回调；
              enabled：是否启用，默认为 true；accent：是否强调，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 FlatButton::Create、Size、button->SetAccent。
   ***************************************************************************/
  void AddPickerControl(const std::string& text, float x, float y,
                        const std::function<void()>& callback,
                        bool enabled = true, bool accent = false) {
    auto* button = FlatButton::Create(text, Size(156, 44), callback);
    button->SetAccent(accent);
    button->SetEnabled(enabled);
    button->setPosition(kDesignWidth * 0.5f + x, y);
    modal_->addChild(button);
  }

  /***************************************************************************
    函数名称：ShowEventRelicPicker
    功    能：显示事件遗物选择器。
    输入参数：page：当前页号，默认为 0。
    返 回 值：无。
    说    明：处理过程中调用 Session、run->Resources、ShowEventRecovery。
   ***************************************************************************/
  void ShowEventRelicPicker(int page = 0) {
    const auto* run = Session().run();
    if (run == nullptr || run->Resources().Players().empty()) {
      ShowEventRecovery("无法读取可置换的遗物。");
      return;
    }
    const auto& owned = run->Resources().Players().front().tradeableRelics;
    const std::vector<battle::RelicDefinitionId> relics(owned.begin(),
                                                        owned.end());
    if (relics.empty()) {
      ShowEventModal();
      Toast::Show(this, "没有可以交换的遗物");
      return;
    }
    constexpr int kPageSize = 6;
    const int pages =
        (static_cast<int>(relics.size()) + kPageSize - 1) / kPageSize;
    page = std::clamp(page, 0, pages - 1);
    const auto end = std::min(relics.size(),
                              static_cast<std::size_t>((page + 1) * kPageSize));
    BeginModal("旧物置换 · 选择要交出的遗物", 640.0f);
    float y = 580.0f;
    for (std::size_t i = static_cast<std::size_t>(page * kPageSize); i < end;
         ++i) {
      const auto id = relics[i];
      const std::string name = RelicName(id);
      AddModalOption(
          y, name + (event_relic_trade_ == id ? "  [已选]" : ""),
          [this, id, page]() {
            event_relic_trade_ = id;
            ShowEventRelicPicker(page);
          },
          false, RelicDescription(name));
      y -= 70.0f;
    }
    if (pages > 1) {
      AddPickerControl(
          "上一页", -170.0f, 156.0f,
          [this, page]() { ShowEventRelicPicker(page - 1); }, page > 0);
      AddPickerControl(
          "下一页", 170.0f, 156.0f,
          [this, page]() { ShowEventRelicPicker(page + 1); }, page + 1 < pages);
      AddPickerControl(
          std::to_string(page + 1) + " / " + std::to_string(pages), 0.0f,
          156.0f, []() {}, false);
    }
    AddPickerControl("返回交易", -110.0f, 92.0f,
                     [this]() { ShowEventModal(); });
    AddPickerControl(
        "确认置换", 110.0f, 92.0f, [this]() { SettleEventAndContinue(); },
        event_relic_trade_.has_value(), true);
  }

  /***************************************************************************
    函数名称：ShowEventTargetPicker
    功    能：显示事件目标选择器。
    输入参数：page：当前页号。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.current_event、session.run。
   ***************************************************************************/
  void ShowEventTargetPicker(int page) {
    auto& session = Session();
    const auto* event = session.current_event();
    const auto* run = session.run();
    if (event == nullptr || run == nullptr ||
        run->Resources().Players().empty()) {
      return;
    }
    const auto& player = run->Resources().Players().front();
    const bool duo = run->Resources().Players().size() == 2;
    const auto rule = cts::content::EventTargetRuleFor(
        event->id, event_option_, event->victoryRound, player, duo);
    if (rule.deck == cts::content::EventDeckTargetMode::None) {
      SettleEventAndContinue();
      return;
    }
    const auto legal = cts::content::LegalEventDeckTargets(
        event->id, event_option_, event->victoryRound, player, duo);
    event_targets_.erase(
        std::remove_if(event_targets_.begin(), event_targets_.end(),
                       [&legal](std::size_t index) {
                         return std::find(legal.begin(), legal.end(), index) ==
                                legal.end();
                       }),
        event_targets_.end());
    const int max_count =
        std::min<int>(rule.maxCount, static_cast<int>(legal.size()));
    constexpr int kPageSize = 6;
    const int pages = std::max(
        1, (static_cast<int>(legal.size()) + kPageSize - 1) / kPageSize);
    page = std::max(0, std::min(page, pages - 1));
    const int count =
        std::min(kPageSize, static_cast<int>(legal.size()) - page * kPageSize);
    const bool selling =
        event->id == cts::content::EventId::T25 && event_option_ == 0;
    if (max_count < rule.minCount) {
      if (selling) {
        ShowEventModal();
        Toast::Show(this, "没有可以出售的牌");
      } else {
        ShowEventRecovery("没有满足要求的事件目标。可返回菜单读取上一份存档。");
      }
      return;
    }
    const std::string range = rule.minCount == max_count
                                  ? std::to_string(max_count) + " 张"
                                  : std::to_string(rule.minCount) + "～" +
                                        std::to_string(max_count) + " 张";
    BeginModal(
        selling ? "收牌人 · 选择要出售的牌" : "事件：选择 " + range + "牌",
        640.0f);
    float y = 580.0f;
    for (int i = 0; i < count; ++i) {
      const std::size_t index =
          legal[static_cast<std::size_t>(page * kPageSize + i)];
      const auto& entry = player.deck[index];
      std::string text = EntryName(entry);
      if (selling) {
        text +=
            "  +" +
            std::to_string(cts::content::EventSalePrice(player, entry, duo)) +
            " 金币";
      }
      if (std::find(event_targets_.begin(), event_targets_.end(), index) !=
          event_targets_.end()) {
        text += "  [已选]";
      }
      AddModalOption(
          y, text,
          [this, index, page, max_count]() {
            const auto it =
                std::find(event_targets_.begin(), event_targets_.end(), index);
            if (it != event_targets_.end()) {
              event_targets_.erase(it);
            } else if (max_count == 1) {
              event_targets_ = {index};
            } else if (static_cast<int>(event_targets_.size()) < max_count) {
              event_targets_.push_back(index);
            } else {
              Toast::Show(this,
                          "最多选择 " + std::to_string(max_count) + " 张");
              return;
            }
            ShowEventTargetPicker(page);
          },
          false, EntryDescription(entry));
      y -= 70.0f;
    }
    const int selected = static_cast<int>(event_targets_.size());
    auto* count_label = theme::MakeLabel(
        "已选 " + std::to_string(selected) + " / " + std::to_string(max_count) +
            " 张" +
            (pages > 1 ? "　" + std::to_string(page + 1) + " / " +
                             std::to_string(pages) + " 页"
                       : ""),
        14.0f, theme::kTextDim);
    count_label->setPosition(kDesignWidth * 0.5f, 155.0f);
    modal_->addChild(count_label);
    if (pages > 1) {
      AddPickerControl(
          "上一页", -185.0f, 155.0f,
          [this, page]() { ShowEventTargetPicker(page - 1); }, page > 0);
      AddPickerControl(
          "下一页", 185.0f, 155.0f,
          [this, page]() { ShowEventTargetPicker(page + 1); },
          page + 1 < pages);
    }
    if (selling) {
      AddPickerControl("返回交易", -110.0f, 92.0f,
                       [this]() { ShowEventModal(); });
    }
    AddPickerControl(
        selling
            ? "确认出售"
            : (selected == 0 && rule.minCount == 0 ? "跳过额外选牌" : "确认"),
        selling ? 110.0f : 0.0f, 92.0f, [this]() { SettleEventAndContinue(); },
        selected >= rule.minCount && selected <= max_count, true);
  }

  /***************************************************************************
    函数名称：ShowEventRewards
    功    能：显示事件奖励。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、RefreshHeader、session.NextEventCardGroup。
   ***************************************************************************/
  void ShowEventRewards() {
    auto& session = Session();
    RefreshHeader();
    if (const auto group = session.NextEventCardGroup()) {
      ShowEventCardOffer(*group, session.EventCardOffer(*group));
      return;
    }
    if (session.HasEventPotionReward()) {
      auto* run = session.run();
      const auto potion =
          tutorial_ ? run->RevealPotion(battle::PlayerId{1},
                                        cts::content::PotionRewardSource::Event)
                    : run->RevealPotion(battle::PlayerId{1});
      if (tutorial_ && potion != kTutorialPotion)
        ShowTutorialFailure("未能揭示预期的教学药水。");
      else if (potion)
        ShowPotionOffer(*potion, PotionOfferSource::Event);
      else
        ShowEventRecovery(
            "药水奖励暂时无法揭示，未扣除领取次数，也未覆盖上一份存档。");
      return;
    }
    ShowEventReceipt();  // The receipt is still rollbackable until “返回地图”.
  }

  /***************************************************************************
    函数名称：ShowEventCardOffer
    功    能：显示事件牌候选奖励。
    输入参数：group：当前处理的组号；offer：本次展示的奖励候选。
    返 回 值：无。
    说    明：处理过程中调用 Session、run->Resources、BeginModal。
   ***************************************************************************/
  void ShowEventCardOffer(std::size_t group,
                          const std::vector<cts::battle::DeckEntry>& offer) {
    const auto* run = Session().run();
    const bool can_add = run != nullptr &&
                         !run->Resources().Players().empty() &&
                         run->Resources().Players().front().canAddCard;
    const int count = static_cast<int>(offer.size());
    const float height = 200.0f + count * 80.0f;
    BeginModal("事件奖励 · 第 " + std::to_string(group + 1) + " 组选牌",
               height);
    const float top = kDesignHeight * 0.5f + height * 0.5f;
    auto* hint = theme::MakeLabel(
        can_add ? "本组选择一张加入永久牌组，或跳过" : "牌组已满，可以跳过本组",
        14.0f, theme::kTextDim);
    hint->setPosition(kDesignWidth * 0.5f, top - 66.0f);
    modal_->addChild(hint);
    for (int i = 0; i < count; ++i) {
      const auto& card = offer[static_cast<std::size_t>(i)];
      AddModalOption(
          top - 114.0f - i * 80.0f, EntryName(card),
          [this, group, i, can_add]() {
            if (can_add) {
              ChooseEventCardReward(group, static_cast<std::size_t>(i));
            }
          },
          false, EntryDescription(card));
    }
    AddModalOption(
        top - 114.0f - count * 80.0f, "跳过本组",
        [this, group]() { ChooseEventCardReward(group, std::nullopt); }, true);
  }

  /***************************************************************************
    函数名称：ChooseEventCardReward
    功    能：选择事件牌奖励。
    输入参数：group：当前处理的组号；card：本次操作的卡牌。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.deck、session.ChooseEventCard。
   ***************************************************************************/
  void ChooseEventCardReward(std::size_t group,
                             std::optional<std::size_t> card) {
    auto& session = Session();
    const auto deck_size = session.deck().size();
    if (session.ChooseEventCard(group, card)) {
      ShowEventRewards();
      if (card && session.deck().size() == deck_size + 1) {
        PresentCard(session.deck().back(), "事件奖励 · 已加入牌组");
      }
    } else {
      Toast::Show(this, "无法处理该组选牌奖励");
    }
  }

  /***************************************************************************
    函数名称：ShowPotionOffer
    功    能：显示药水候选奖励。
    输入参数：id：药水编号；source：操作来源；replacing：是否标志参数，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 Session、cts::content::FindPotionInfo、session.held_potions。
   ***************************************************************************/
  void ShowPotionOffer(cts::content::PotionId id, PotionOfferSource source,
                       bool replacing = false) {
    auto& session = Session();
    const auto* info = cts::content::FindPotionInfo(id);
    const std::string name =
        info == nullptr ? "未知药水" : std::string(info->name);
    const auto held = session.held_potions();
    const bool full =
        held.size() >= static_cast<std::size_t>(session.potion_capacity());
    const float height = replacing ? 200.0f + held.size() * 68.0f : 360.0f;
    const std::string prefix = source == PotionOfferSource::Shop ? "大锅 · "
                               : source == PotionOfferSource::Ancient
                                   ? "先古遗物 · "
                                   : "领取药水 · ";
    BeginModal(replacing ? "选择要替换的药水" : prefix + name, height);
    const float top = kDesignHeight * 0.5f + height * 0.5f;
    const std::string text =
        replacing
            ? "即将获得：" + name
            : (info == nullptr ? std::string() : std::string(info->effect));
    auto* hint = theme::MakeWrappedLabel(text, 14.0f, 510.0f, theme::kTextDim);
    hint->setPosition(kDesignWidth * 0.5f, top - 70.0f);
    modal_->addChild(hint);
    float y = top - 123.0f;
    if (replacing) {
      for (std::size_t i = 0; i < held.size(); ++i) {
        const auto* old = cts::content::FindPotionInfo(held[i]);
        const std::string old_name =
            old == nullptr ? "未知药水" : std::string(old->name);
        AddModalOption(
            y, "替换第 " + std::to_string(i + 1) + " 栏 · " + old_name,
            [this, i, source]() { ResolvePotionOffer(source, true, i); }, false,
            old == nullptr ? std::string() : std::string(old->effect));
        y -= 68.0f;
      }
      AddModalOption(y, "返回药水奖励",
                     [this, id, source]() { ShowPotionOffer(id, source); });
      return;
    }
    const std::string capacity = "药水栏 " + std::to_string(held.size()) +
                                 " / " +
                                 std::to_string(session.potion_capacity());
    auto* slots = theme::MakeLabel(capacity, 14.0f, theme::kTextDim);
    slots->setPosition(kDesignWidth * 0.5f, y);
    modal_->addChild(slots);
    if (!full || !held.empty()) {
      AddModalOption(
          y - 62.0f, full ? "药水栏已满 · 选择替换" : "领取药水",
          [this, full, id, source]() {
            if (full)
              ShowPotionOffer(id, source, true);
            else
              ResolvePotionOffer(source, true);
          },
          true);
    }
    if (!tutorial_)
      AddModalOption(y - 128.0f, "跳过这瓶",
                     [this, source]() { ResolvePotionOffer(source, false); });
  }

  /***************************************************************************
    函数名称：ResolvePotionOffer
    功    能：结算药水候选奖励。
    输入参数：source：操作来源；take：是否领取奖励；replacement：用于替换的条目，
              默认为 std::nullopt。
    返 回 值：无。
    说    明：处理过程中调用 Session、run->ResolvePotion、Toast::Show。
   ***************************************************************************/
  void ResolvePotionOffer(
      PotionOfferSource source, bool take,
      std::optional<std::size_t> replacement = std::nullopt) {
    auto* run = Session().run();
    if (run == nullptr ||
        !run->ResolvePotion(battle::PlayerId{1}, take, replacement)) {
      Toast::Show(this, "无法处理该药水奖励");
      return;
    }
    if (source == PotionOfferSource::Event) {
      ShowEventRewards();
      return;
    }
    if (source == PotionOfferSource::Shop) {
      ShowShopModal();
      return;
    }
    RefreshHeader();
    if (!ResumeMapPotion()) {
      CloseModal();
      SaveStableMap();
    }
  }

  /***************************************************************************
    函数名称：ShowEventReceipt
    功    能：显示事件回执。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 EventReceipt、Session、BeginModal。
   ***************************************************************************/
  void ShowEventReceipt() {
    const auto* receipt = EventReceipt();
    const auto* run = Session().run();
    if (receipt == nullptr || run == nullptr) {
      BeginModal("事件已完成", 240.0f);
      AddModalOption(321.0f, "返回地图", [this]() { FinishNode(); }, true);
      return;
    }
    const auto* info = cts::content::FindEvent(receipt->id);
    std::string text;
    const auto add_line = [&text](const std::string& line) {
      if (!text.empty()) {
        text += '\n';
      }
      text += line;
    };
    for (const auto& change : receipt->changes) {
      if (change.player != battle::PlayerId{1}) {
        continue;
      }
      const auto add_delta = [&add_line](const std::string& name, int delta) {
        if (delta != 0) {
          add_line(name + (delta > 0 ? " +" : " ") + std::to_string(delta));
        }
      };
      add_delta("金币", change.goldDelta);
      add_delta("生命", change.hpDelta);
      add_delta("最大生命", change.maxHpDelta);
      if (change.soldCard) {
        add_line("已出售所选卡牌");
      } else if (change.changedDeck) {
        add_line("永久牌组已更新");
      }
      if (change.tradedRelic) {
        add_line("已交出「" + RelicName(*change.tradedRelic) + "」");
      }
      if (change.eventRelic) {
        add_line("获得遗物「" + RelicName(*change.eventRelic) + "」");
      }
      if (change.request == cts::content::EventRequest::CommonRelic ||
          change.request == cts::content::EventRequest::UncommonRelic) {
        const auto* assets = run->Resources().Assets(change.player);
        const auto& rooms = run->Rooms().Rooms();
        const auto node = rooms.Current();
        if (assets != nullptr && node) {
          const auto offer =
              assets->relicOffers.find({rooms.Map().stage, *node});
          if (offer != assets->relicOffers.end()) {
            for (const auto& slot : offer->second.slots) {
              if (slot.taken) {
                add_line("获得遗物「" + RelicName(slot.id) + "」");
              }
            }
          }
        }
      }
      if (tutorial_ && receipt->id == kTutorialPotionEvent &&
          change.request == cts::content::EventRequest::Potion) {
        const auto* potion = cts::content::FindPotionInfo(kTutorialPotion);
        const auto held = Session().held_potions();
        if (potion &&
            std::find(held.begin(), held.end(), kTutorialPotion) != held.end())
          add_line("已放入药水栏：「" + std::string(potion->name) + "」");
      }
      if (change.request == cts::content::EventRequest::NextBattle ||
          change.request == cts::content::EventRequest::DragonPreparation) {
        add_line("后续战斗效果已记录");
      }
    }
    if (text.empty()) {
      text = "事件已完成。";
    }
    const float body = MeasureEventOptionHeight(text);
    BeginModal(
        info == nullptr ? "事件已完成" : std::string(info->name) + " · 结果",
        220.0f + body);
    AddEventOption(380.0f, body, text, {});
    AddModalOption(
        313.0f - body * 0.5f, "返回地图", [this]() { FinishNode(); }, true);
  }

  /***************************************************************************
    函数名称：ShowRestModal
    功    能：显示休息弹窗。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 BeginModal、AddModalOption。
   ***************************************************************************/
  void ShowRestModal() {
    BeginModal("火堆：选择一项", 360.0f);
    AddModalOption(430.0f, "休息：恢复 25% 最大生命", [this]() {
      auto& session = Session();
      const int before = session.hp();
      if (!session.Camp(cts::content::CampAction::Rest)) {
        Toast::Show(this, "休息失败");
        return;
      }
      Toast::Show(this, "休息：恢复 " + std::to_string(session.hp() - before) +
                            " 点生命");
      FinishNode();
    });
    AddModalOption(360.0f, "升级一张牌", [this]() { ShowDeckPick(true); });
    AddModalOption(290.0f, "删除一张牌", [this]() { ShowDeckPick(false); });
  }

  /***************************************************************************
    函数名称：ShowDeckPick
    功    能：显示牌组选择。
    输入参数：upgrade：是否采用升级效果。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.deck、cts::content::CanUpgradeEventCard。
   ***************************************************************************/
  void ShowDeckPick(bool upgrade) {
    auto& session = Session();
    std::vector<int> candidates;
    for (int i = 0; i < static_cast<int>(session.deck().size()); ++i) {
      const auto& card = session.deck()[static_cast<std::size_t>(i)];
      const battle::DeckEntry entry{
          static_cast<battle::CardDefinitionId>(card.definition_id),
          card.upgraded};
      if (upgrade) {
        if (cts::content::CanUpgradeEventCard(entry) &&
            cts::content::NextCardUpgrade(entry).has_value()) {
          candidates.push_back(i);
        }
      } else if (cts::content::CanRemoveEventCard(entry)) {
        candidates.push_back(i);
      }
    }
    if (candidates.empty()) {
      Toast::Show(this, upgrade ? "没有可升级的牌" : "没有可删除的牌");
      return;
    }

    ShowCardPicker(
        upgrade ? "选择一张牌升级" : "选择一张牌删除",
        upgrade ? "升级此牌" : "删除此牌", upgrade, std::move(candidates),
        [this, upgrade](std::size_t index) {
          auto& s = Session();
          const auto& deck = s.deck();
          const std::string name = index < deck.size()
                                       ? ToCardViewData(deck[index]).ListLabel()
                                       : std::string("卡牌");
          if (!s.Camp(upgrade ? cts::content::CampAction::Upgrade
                              : cts::content::CampAction::Remove,
                      index)) {
            Toast::Show(this, "这张牌无法处理");
            return;
          }
          Toast::Show(this, (upgrade ? "升级：" : "删除：") + name);
          FinishNode();
        },
        [this]() { ShowRestModal(); });
  }
  /***************************************************************************
    函数名称：NodePosition
    功    能：取得节点位置。
    输入参数：node：当前章节的房间编号。
    返 回 值：列表2。
    说    明：处理过程中调用 Session、Vec2。
   ***************************************************************************/
  Vec2 NodePosition(const MapNode& node) const {
    // 5 列 × 11 层（最终地图 2 层），自下而上。最终地图层数少，垂直居中显示。
    const bool final_map = Session().IsFinalMap();
    const float x = 640.0f + (node.column - 2) * 170.0f;
    const float y = final_map ? 320.0f + (node.floor - 1) * 140.0f
                              : 120.0f + (node.floor - 1) * 110.0f;
    return Vec2(x, y);
  }

  /***************************************************************************
    函数名称：BuildHeader
    功    能：组装帧头区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Node::create、top_bar_->setLocalZOrder、addChild。
   ***************************************************************************/
  void BuildHeader() {
    top_bar_ = Node::create();
    top_bar_->setLocalZOrder(200);
    addChild(top_bar_);

    auto* bar = DrawNode::create();
    bar->drawSolidRect(Vec2(0, 660), Vec2(kDesignWidth, kDesignHeight),
                       theme::ToColor4F(Color3B(16, 18, 26), 0.9f));
    bar->drawSegment(Vec2(0, 660), Vec2(kDesignWidth, 660), 1.0f,
                     theme::ToColor4F(Color3B(64, 70, 92)));
    top_bar_->addChild(bar);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    // 只拦截顶部栏区域内的点击；否则这个监听会盖住整张地图，
    // 导致进入地图后所有按钮都无法点击。按钮所在区域让给按钮自己处理，
    // 避免监听顺序不同时把“查看牌组 / 地图 / 菜单”一起吞掉。
    swallow->onTouchBegan = [](Touch* touch, Event*) {
      const Vec2 point = touch->getLocation();
      if (point.y < 660.0f || point.y > kDesignHeight) {
        return false;
      }
      const Rect deck_button(1055.0f, 668.0f, 110.0f, 44.0f);
      const Rect map_button(945.0f, 668.0f, 100.0f, 44.0f);
      const Rect menu_button(1170.0f, 668.0f, 110.0f, 44.0f);
      return !deck_button.containsPoint(point) &&
             !map_button.containsPoint(point) &&
             !menu_button.containsPoint(point);
    };
    bar->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                      bar);

    floor_label_ = theme::MakeLabel("", 20.0f);
    floor_label_->setAnchorPoint(Vec2(0, 0.5f));
    floor_label_->setPosition(40.0f, 690.0f);
    top_bar_->addChild(floor_label_, 21);

    hp_bar_ = HealthBar::Create(180.0f, true);
    hp_bar_->setPosition(320.0f, 682.0f);
    top_bar_->addChild(hp_bar_, 21);
    if (auto* heart = art::Icon(top_bar_, 12, 29, 21))
      heart->setPosition(289, 690);

    gold_label_ = theme::MakeLabel("", 18.0f, theme::kGold);
    gold_label_->setAnchorPoint(Vec2(0, 0.5f));
    gold_label_->setPosition(550.0f, 690.0f);
    if (auto* coin = art::Icon(top_bar_, 13, 29, 21))
      coin->setPosition(516, 690);
    top_bar_->addChild(gold_label_, 21);

    deck_label_ = theme::MakeLabel("", 18.0f, theme::kTextDim);
    deck_label_->setAnchorPoint(Vec2(0, 0.5f));
    deck_label_->setPosition(650.0f, 690.0f);
    top_bar_->addChild(deck_label_, 21);

    // 遗物单独占顶部栏下方一行，避免被右侧按钮挤掉。
    auto* relic_row = DrawNode::create();
    relic_row->drawSolidRect(Vec2(0, 624), Vec2(kDesignWidth, 660),
                             theme::ToColor4F(Color3B(20, 22, 32), 0.92f));
    relic_row->drawSegment(Vec2(0, 624), Vec2(kDesignWidth, 624), 1.0f,
                           theme::ToColor4F(Color3B(48, 52, 68)));
    addChild(relic_row, 20);

    relic_bar_ = RelicBar::Create();
    relic_bar_->setPosition(40.0f, 642.0f);
    addChild(relic_bar_, 21);

    auto* deck_button = FlatButton::Create("查看牌组", Size(110, 44), [this]() {
      if (map_preview_ != nullptr) {
        CloseMapPreview();
      }
      if (menu_modal_open_) {
        CloseModal();
      }
      ToggleDeck();
    });
    potion_bar_ = PotionBar::Create();
    potion_bar_->setPosition(24.0f, 38.0f);
    potion_bar_->SetUseHandler(
        [this](std::size_t slot) { OpenPotionSlot(slot); });
    addChild(potion_bar_, 22);
    deck_button->setPosition(1110.0f, 690.0f);
    top_bar_->addChild(deck_button, 21);

    auto* map_button = FlatButton::Create("地图", Size(100, 44), [this]() {
      if (map_preview_ != nullptr) {
        CloseMapPreview();
        return;
      }
      if (deck_panel_ != nullptr) {
        ToggleDeck();
      }
      if (menu_modal_open_) {
        CloseModal();
      }
      ShowMapPreview();
    });
    map_button->setPosition(995.0f, 690.0f);
    top_bar_->addChild(map_button, 21);

    auto* menu_button = FlatButton::Create(
        tutorial_ ? "教程菜单" : "菜单", Size(110, 44), [this]() {
          if (map_preview_ != nullptr) {
            CloseMapPreview();
          }
          if (tutorial_) {
            if (deck_panel_ != nullptr) {
              ToggleDeck();
            }
            if (tutorial_menu_open_) {
              CloseTutorialMenu();
            } else {
              ShowMenuModal();
            }
            return;
          }
          if (menu_modal_open_) {
            CloseModal();
            return;
          }
          if (Session().HasOpenRoomTransaction()) {
            ConfirmRoomExit();
            return;
          }
          if (modal_ != nullptr) {
            CloseModal();
          }
          if (deck_panel_ != nullptr) {
            ToggleDeck();
          }
          ShowMenuModal();
        });
    menu_button->setPosition(1225.0f, 690.0f);
    top_bar_->addChild(menu_button, 21);
  }

  /***************************************************************************
    函数名称：RefreshHeader
    功    能：更新帧头的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、floor_label_->setString、session.IsFinalMap。
   ***************************************************************************/
  void RefreshHeader() {
    auto& session = Session();
    if (tutorial_) {
      floor_label_->setString("教程地图");
    } else if (session.IsFinalMap()) {
      floor_label_->setString(
          "最终地图 · " + std::to_string(session.floor_number()) + " / 2 层");
    } else {
      floor_label_->setString(
          "第 " + std::to_string(session.act() + 1) + " 阶段 · " +
          std::to_string(session.floor_number()) + " / 11 层");
    }
    theme::FitLabelToBox(floor_label_, 222, 32);
    hp_bar_->SetValue(session.hp(), session.max_hp(), false);
    hp_bar_->SetBlock(0);
    gold_label_->setString(std::to_string(session.gold()));
    deck_label_->setString("牌组 " + std::to_string(session.deck().size()) +
                           " 张");
    theme::FitLabelToBox(gold_label_, 90, 28);
    theme::FitLabelToBox(deck_label_, 270, 28);
    if (seed_label_ != nullptr) {
      seed_label_->setString("种子 " + std::to_string(session.seed()));
      theme::FitLabelToBox(seed_label_, 260, 26);
    }
    if (relic_bar_ != nullptr) {
      relic_bar_->SetRelics(session.relics());
    }
    if (shop_gold_label_ != nullptr) {
      shop_gold_label_->setString("当前金币 " + std::to_string(session.gold()));
    }
    if (potion_bar_ != nullptr) {
      potion_bar_->SetPotions(
          session.held_potions(),
          static_cast<std::size_t>(std::max(0, session.potion_capacity())));
      potion_bar_->setVisible(session.potion_capacity() > 0);
    }
  }

  /***************************************************************************
    函数名称：OpenPotionSlot
    功    能：打开药水槽位。
    输入参数：slot：目标槽位的索引。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.held_potions、ShowPotionActions。
   ***************************************************************************/
  void OpenPotionSlot(std::size_t slot) {
    auto& session = Session();
    const auto held = session.held_potions();
    if (slot >= held.size()) {
      return;
    }
    if (!modal_ && !deck_panel_ && !map_preview_ && !tutorial_)
      ShowPotionActions(slot, held[slot], false);
  }

  /***************************************************************************
    函数名称：SetScroll
    功    能：设置滚动。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：处理过程中调用 map_content_->setPositionY。
   ***************************************************************************/
  void SetScroll(float value) {
    scroll_ = std::max(min_scroll_, std::min(0.0f, value));
    if (map_content_ != nullptr) {
      map_content_->setPositionY(kMapViewportBottom + scroll_);
    }
  }

  /***************************************************************************
    函数名称：ApplyNodeTypeHighlight
    功    能：应用节点类型高亮。
    输入参数：type：要处理的类别。
    返 回 值：无。
    说    明：处理过程中调用 visual.highlight->setVisible、item.hover->setVisible。
   ***************************************************************************/
  void ApplyNodeTypeHighlight(int type) {
    legend_hover_type_ = type;
    for (auto& visual : map_node_visuals_) {
      if (visual.highlight != nullptr) {
        visual.highlight->setVisible(type >= 0 &&
                                     static_cast<int>(visual.type) == type);
      }
    }
    for (auto& item : legend_items_) {
      if (item.hover != nullptr) {
        item.hover->setVisible(type >= 0 &&
                               static_cast<int>(item.type) == type);
      }
    }
  }

  /***************************************************************************
    函数名称：ClearNodeTypeHighlight
    功    能：清空节点类型高亮。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ApplyNodeTypeHighlight。
   ***************************************************************************/
  void ClearNodeTypeHighlight() { ApplyNodeTypeHighlight(-1); }

  /***************************************************************************
    函数名称：UpdateLegendHover
    功    能：更新图例悬停。
    输入参数：point：当前处理位置。
    返 回 值：无。
    说    明：处理过程中调用 item.rect.containsPoint、ApplyNodeTypeHighlight。
   ***************************************************************************/
  void UpdateLegendHover(const Vec2& point) {
    int hovered = -1;
    if (modal_ == nullptr && deck_panel_ == nullptr && recap_ == nullptr &&
        !card_receipt_open_ && map_preview_ == nullptr &&
        room_exit_dialog_ == nullptr) {
      for (const auto& item : legend_items_) {
        if (item.rect.containsPoint(point)) {
          hovered = static_cast<int>(item.type);
          break;
        }
      }
    }
    if (hovered != legend_hover_type_) {
      ApplyNodeTypeHighlight(hovered);
    }
  }

  /***************************************************************************
    函数名称：BuildLegend
    功    能：组装图例区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Node::create、legend->setLocalZOrder、addChild。
   ***************************************************************************/
  void BuildLegend() {
    legend_items_.clear();
    legend_hover_type_ = -1;
    auto* legend = Node::create();
    legend->setLocalZOrder(30);
    addChild(legend);

    constexpr float bar_x = 40.0f;
    constexpr float bar_y = 62.0f;
    constexpr float bar_width = 1200.0f;
    constexpr float bar_height = 42.0f;
    auto* bar = DrawNode::create();
    theme::DrawPanel(bar, Rect(bar_x, bar_y, bar_width, bar_height), 10.0f,
                     theme::ToColor4F(Color3B(16, 18, 26), 0.92f),
                     theme::ToColor4F(theme::kGold, 0.35f));
    legend->addChild(bar);

    const NodeType types[] = {NodeType::kBattle, NodeType::kElite,
                              NodeType::kRest,   NodeType::kTreasure,
                              NodeType::kBoss,   NodeType::kShop,
                              NodeType::kEvent,  NodeType::kDragon};
    const char* names[] = {"普通战斗", "精英", "火堆", "宝箱",
                           "首领",     "商店", "事件", "巨龙"};
    constexpr int count = 8;
    const float item_width = bar_width / count;
    for (int i = 0; i < count; ++i) {
      const NodeType type = types[i];
      const float center_x =
          bar_x + item_width * (static_cast<float>(i) + 0.5f);
      const float center_y = bar_y + bar_height * 0.5f;
      auto* item = Node::create();
      item->setPosition(center_x, center_y);
      legend->addChild(item, 1);

      auto* hover = DrawNode::create();
      theme::DrawPanel(
          hover,
          Rect(-item_width * 0.5f + 3.0f, -bar_height * 0.5f + 3.0f,
               item_width - 6.0f, bar_height - 6.0f),
          8.0f, theme::ToColor4F(theme::kGold, 0.16f),
          theme::ToColor4F(theme::kGold, 0.75f));
      hover->setVisible(false);
      item->addChild(hover, 0);

      auto* label = theme::MakeLabel(names[i], 14.0f, theme::kText);
      constexpr float icon_size = 26.0f;
      constexpr float gap = 6.0f;
      const float label_width = label->getContentSize().width;
      const float total_width = icon_size + gap + label_width;
      const float left = -total_width * 0.5f;
      auto* icon_holder = Node::create();
      icon_holder->setPosition(left + icon_size * 0.5f, 0.0f);
      item->addChild(icon_holder, 1);
      art::Room(icon_holder, type, icon_size, false);
      label->setAnchorPoint(Vec2(0.0f, 0.5f));
      label->setPosition(left + icon_size + gap, 0.0f);
      item->addChild(label, 1);

      legend_items_.push_back({type, item, hover,
                               Rect(bar_x + item_width * static_cast<float>(i),
                                    bar_y, item_width, bar_height)});
    }

    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [=](Touch* touch, Event*) {
      const Vec2 point = touch->getLocation();
      return point.x >= bar_x && point.x <= bar_x + bar_width &&
             point.y >= bar_y && point.y <= bar_y + bar_height;
    };
    bar->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                      bar);

    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](Event* event) {
      auto* mouse_event = dynamic_cast<EventMouse*>(event);
      if (mouse_event != nullptr) {
        UpdateLegendHover(mouse_event->getLocationInView());
      }
    };
    legend->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
        mouse, legend);
  }

  /***************************************************************************
    函数名称：BuildMap
    功    能：组装地图区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 map_content_->removeAllChildren、Session、session.map。
   ***************************************************************************/
  void BuildMap() {
    map_node_visuals_.clear();
    map_content_->removeAllChildren();
    auto& session = Session();
    const auto& nodes = session.map().nodes();
    const std::vector<int> available =
        session.map().AvailableNodes(session.current_node());

    std::map<int, Vec2> positions;
    for (const auto& node : nodes) {
      positions[node.id] = NodePosition(node);
    }

    auto* edges = DrawNode::create();
    for (const auto& node : nodes) {
      for (int next_id : node.next) {
        const bool walked = node.cleared;
        edges->drawSegment(
            positions[node.id], positions[next_id], walked ? 2.5f : 1.5f,
            theme::ToColor4F(walked ? theme::kGold : Color3B(64, 70, 92),
                             walked ? 0.7f : 0.5f));
      }
    }
    map_content_->addChild(edges, -1);

    float max_y = 0.0f;
    for (const auto& node : nodes) {
      const bool is_available =
          tutorial_ ? CanEnterTutorialNode(node)
                    : std::find(available.begin(), available.end(), node.id) !=
                          available.end();
      auto* button = CreateNodeButton(node, positions[node.id], is_available,
                                      node.id == session.current_node());
      map_content_->addChild(button, is_available ? 5 : 2);
      auto* highlight = DrawNode::create();
      highlight->drawSolidCircle(Vec2::ZERO, kNodeRadius + 14.0f, 0, 32,
                                 theme::ToColor4F(theme::kGold, 0.16f));
      highlight->drawCircle(Vec2::ZERO, kNodeRadius + 14.0f, 0, 32, false,
                            theme::ToColor4F(theme::kGold, 0.95f));
      highlight->setVisible(false);
      button->addChild(highlight, -2);
      MapNodeVisual visual;
      visual.type = node.type;
      visual.root = button;
      visual.highlight = highlight;
      map_node_visuals_.push_back(visual);
      max_y = std::max(max_y, positions[node.id].y);
    }

    // 内容总高与可滚动范围；进入地图时滚到当前位置（没有则停在底部）。
    content_height_ = max_y + 90.0f;
    min_scroll_ =
        std::min(0.0f, MapViewportTop() - kMapViewportBottom - content_height_);
    const int target_node = tutorial_ ? tutorial_->controller.TargetNode() : -1;
    const int focus_node =
        target_node >= 0 ? target_node : session.current_node();
    if (focus_node >= 0) {
      const auto it = positions.find(focus_node);
      if (it != positions.end()) {
        scroll_ = -(it->second.y - 290.0f);
      }
    } else {
      scroll_ = 0.0f;
    }
    SetScroll(scroll_);
    ApplyNodeTypeHighlight(legend_hover_type_);
  }

  /***************************************************************************
    函数名称：CreateNodeButton
    功    能：创建地图图层。
    输入参数：node：当前章节的房间编号；position：目标位置；available：是否可用；
              current：是否当前记录。
    返 回 值：创建的地图图层节点指针。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  Node* CreateNodeButton(const MapNode& node, const Vec2& position,
                         bool available, bool current) {
    auto* root = Node::create();
    root->setPosition(position);

    if (available) {
      auto* ring = DrawNode::create();
      ring->drawCircle(Vec2::ZERO, kNodeRadius + 8.0f, 0, 32, false,
                       theme::ToColor4F(theme::kGold, 0.85f));
      root->addChild(ring);
      ring->runAction(RepeatForever::create(Sequence::create(
          ScaleTo::create(0.7f, 1.12f), ScaleTo::create(0.7f, 1.0f), nullptr)));
    }

    auto* body = DrawNode::create();
    Color3B color = NodeColor(node.type);
    if (!available && !node.cleared) {
      color = theme::LerpColor(color, Color3B(40, 44, 56), 0.55f);
    }
    body->drawSolidCircle(Vec2::ZERO, kNodeRadius, 0, 32,
                          theme::ToColor4F(color));
    body->drawCircle(
        Vec2::ZERO, kNodeRadius, 0, 32, false,
        theme::ToColor4F(current ? theme::kGold : Color3B(210, 216, 230),
                         current ? 0.95f : 0.5f));
    root->addChild(body);

    art::Room(root, node.type, 42, node.cleared);

    if (tutorial_ && available) {
      const auto step = tutorial_->controller.Step();
      const bool event =
          step == TutorialStep::EventMap || step == TutorialStep::PotionMap;
      auto* hint = theme::MakeLabel(event ? "进入事件" : "进入普通战斗", 16.0f,
                                    theme::kGold);
      hint->setPosition(0.0f, 48.0f);
      root->addChild(hint, 2);
    }

    if (available) {
      auto* listener = EventListenerTouchOneByOne::create();
      listener->setSwallowTouches(true);
      listener->onTouchBegan = [this, root](Touch* touch, Event*) {
        const Vec2 point = touch->getLocation();
        if (point.y < kMapViewportBottom || point.y > MapViewportTop()) {
          return false;
        }
        return root->convertToNodeSpace(point).length() <= kNodeRadius + 12.0f;
      };
      listener->onTouchEnded = [this, root, node](Touch* touch, Event*) {
        const Vec2 point = touch->getLocation();
        if (point.y < kMapViewportBottom || point.y > MapViewportTop()) {
          return;
        }
        if (root->convertToNodeSpace(point).length() <= kNodeRadius + 12.0f) {
          EnterNode(node);
        }
      };
      root->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
          listener, root);
    }
    return root;
  }

  /***************************************************************************
    函数名称：DebugNextFloor
    功    能：调试下一项楼层。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Session、session.HasRun、session.map。
   ***************************************************************************/
  void DebugNextFloor() {
    if (tutorial_) return;
    auto& session = Session();
    if (!session.HasRun()) {
      return;
    }
    const auto available = session.map().AvailableNodes(session.current_node());
    if (available.empty()) {
      Toast::Show(this, "当前没有可进入的下一层");
      return;
    }
    const MapNode* target = nullptr;
    for (int id : available) {
      const auto* node = session.map().Find(id);
      if (node == nullptr) {
        continue;
      }
      if (target == nullptr || node->floor < target->floor) {
        target = node;
      }
    }
    if (target == nullptr) {
      Toast::Show(this, "当前没有可进入的下一层");
      return;
    }
    EnterNode(*target);
  }

  /***************************************************************************
    函数名称：EnterNode
    功    能：进入节点。
    输入参数：node：当前章节的房间编号。
    返 回 值：无。
    说    明：处理过程中调用 Session、CanEnterTutorialNode、session.EnterNode。
   ***************************************************************************/
  void EnterNode(const MapNode& node) {
    auto& session = Session();
    if (tutorial_) {
      if (modal_ || deck_panel_ || !CanEnterTutorialNode(node)) return;
      const auto room = session.EnterNode(node.id);
      if (room) {
        tutorial_->controller.EnterRoom(session);
        const auto step = tutorial_->controller.Step();
        if (step == TutorialStep::Hand || step == TutorialStep::PotionUse) {
          tutorial_leaving_ = true;
          SceneRouter::GoToBattle(tutorial_);
          return;
        }
        if (step == TutorialStep::Event || step == TutorialStep::PotionEvent) {
          RefreshHeader();
          if (tutorial_overlay_) tutorial_overlay_->Refresh();
          if (ResumeEvent()) return;
        }
      }
      ShowTutorialFailure("无法进入标出的教学房间。");
      scheduleOnce([this](float) { BuildMap(); }, 0.0f,
                   "disable_tutorial_node");
      return;
    }
    const bool reopening =
        session.ShouldResumeRoom() && node.id == session.current_node();
    const auto room = session.EnterNode(node.id);
    if (!room) {
      Toast::Show(this, "当前房间尚未完成，或这条路线无法进入");
      return;
    }
    session.ClearResumeRoom();

    // 新进入的房间保存操作前状态，续玩时已有该快照。
    if (!reopening && !session.SaveRoomEntry(SaveFilePath())) {
      Toast::Show(this, "自动存档失败，退出后可能无法重进当前房间");
    }

    switch (room->type) {
      case cts::content::RoomType::Campfire:
        ShowRestModal();
        break;
      case cts::content::RoomType::Chest:
        ShowChestModal();
        break;
      case cts::content::RoomType::Shop:
        ShowShopModal();
        break;
      case cts::content::RoomType::Event:
        RefreshHeader();
        ResumeEvent();
        break;
      case cts::content::RoomType::Monster:
      case cts::content::RoomType::Elite:
      case cts::content::RoomType::Boss:
      case cts::content::RoomType::Dragon:
        SceneRouter::GoToBattle();
        break;
    }
  }

  /***************************************************************************
    函数名称：CloseMapPreview
    功    能：关闭地图预览。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 old->setVisible、old->runAction、Sequence::create。
   ***************************************************************************/
  void CloseMapPreview() {
    if (map_preview_ == nullptr) {
      return;
    }
    Node* old = map_preview_;
    map_preview_ = nullptr;
    old->setVisible(false);
    old->runAction(Sequence::create(DelayTime::create(0.0f),
                                    RemoveSelf::create(), nullptr));
  }

  /***************************************************************************
    函数名称：ShowMapPreview
    功    能：显示地图预览。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CloseMapPreview、ClearNodeTypeHighlight、Node::create。
   ***************************************************************************/
  void ShowMapPreview() {
    CloseMapPreview();
    ClearNodeTypeHighlight();
    map_preview_ = Node::create();
    map_preview_->setLocalZOrder(190);
    addChild(map_preview_);

    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                        Color4F(0, 0, 0, 0.6f));
    map_preview_->addChild(veil);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [panel = map_preview_](Touch*, Event*) {
      return panel->isVisible();
    };
    veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                       veil);

    const Rect rect(kDesignWidth * 0.5f - 470.0f, 20.0f, 940.0f, 620.0f);
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, rect, 12.0f,
                     theme::ToColor4F(theme::kSurface, 0.98f),
                     theme::ToColor4F(theme::kGold, 0.6f));
    map_preview_->addChild(panel);
    auto* title = theme::MakeLabel("地图 · 仅查看", 24.0f);
    title->setPosition(rect.getMidX(), rect.getMaxY() - 32.0f);
    map_preview_->addChild(title);

    std::optional<cts::protocol::BattleMapView> map;
    if (const auto* run = Session().run()) {
      map = cts::network::ProjectBattleMap(*run);
    }
    if (map) {
      auto* preview = CreateBattleMapPreview(*map);
      preview->setPosition(kDesignWidth * 0.5f, 330.0f);
      map_preview_->addChild(preview);
    } else {
      auto* label =
          theme::MakeLabel("当前没有可查看的地图", 22.0f, theme::kTextDim);
      label->setPosition(kDesignWidth * 0.5f, 330.0f);
      map_preview_->addChild(label);
    }
    auto* close = FlatButton::Create("关闭", Size(140, 46),
                                     [this]() { CloseMapPreview(); });
    close->setPosition(kDesignWidth * 0.5f, 60.0f);
    map_preview_->addChild(close);
  }

  /***************************************************************************
    函数名称：ToggleDeck
    功    能：切换牌组。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ClearNodeTypeHighlight、DeferRemove、Session。
   ***************************************************************************/
  void ToggleDeck() {
    ClearNodeTypeHighlight();
    if (deck_panel_ != nullptr) {
      DeferRemove(deck_panel_);
      deck_panel_ = nullptr;
      deck_cards_ = nullptr;
      deck_page_label_ = nullptr;
      deck_prev_ = nullptr;
      deck_next_ = nullptr;
      return;
    }
    auto& session = Session();
    deck_panel_ = Node::create();

    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                        Color4F(0, 0, 0, 0.6f));
    deck_panel_->addChild(veil);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [](Touch*, Event*) { return true; };
    veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                       veil);

    const float width = 940.0f;
    const float height = 720.0f;
    const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                    kDesignHeight * 0.5f - height * 0.5f, width, height);
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, rect, 12.0f,
                     theme::ToColor4F(theme::kSurface, 0.98f),
                     theme::ToColor4F(theme::kGold, 0.6f));
    deck_panel_->addChild(panel);

    auto* title = theme::MakeLabel(
        "当前牌组（" + std::to_string(session.deck().size()) + " 张）", 22.0f);
    title->setPosition(rect.getMidX(), rect.getMaxY() - 75.0f);
    deck_panel_->addChild(title);

    deck_page_label_ = theme::MakeLabel("", 14.0f, theme::kTextDim);
    deck_page_label_->setPosition(rect.getMidX(), rect.getMaxY() - 105.0f);
    deck_panel_->addChild(deck_page_label_);

    deck_cards_ = Node::create();
    deck_panel_->addChild(deck_cards_, 2);

    deck_prev_ = FlatButton::Create("上一页", Size(140, 44), [this]() {
      if (deck_page_ > 0) {
        --deck_page_;
        RefreshDeckPage();
      }
    });
    deck_prev_->setPosition(rect.getMidX() - 250.0f, rect.origin.y + 44.0f);
    deck_panel_->addChild(deck_prev_);

    deck_next_ = FlatButton::Create("下一页", Size(140, 44), [this]() {
      if (deck_page_ + 1 < deck_page_count_) {
        ++deck_page_;
        RefreshDeckPage();
      }
    });
    deck_next_->setPosition(rect.getMidX() + 250.0f, rect.origin.y + 44.0f);
    deck_panel_->addChild(deck_next_);

    auto* close = FlatButton::Create("关闭", Size(140, 46), [this]() {
      if (deck_panel_ != nullptr) {
        DeferRemove(deck_panel_);
        deck_panel_ = nullptr;
        deck_cards_ = nullptr;
        deck_page_label_ = nullptr;
        deck_prev_ = nullptr;
        deck_next_ = nullptr;
      }
    });
    close->setPosition(rect.getMidX(), rect.origin.y + 44.0f);
    deck_panel_->addChild(close);

    addChild(deck_panel_, 180);
    deck_page_ = 0;
    RefreshDeckPage();
  }

  /***************************************************************************
    函数名称：RefreshDeckPage
    功    能：更新牌组页面的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 deck_cards_->removeAllChildren、Session、deck_page_label_->setString。
   ***************************************************************************/
  void RefreshDeckPage() {
    if (deck_cards_ == nullptr) {
      return;
    }
    deck_cards_->removeAllChildren();
    const auto& deck = Session().deck();
    const int per_page = 8;
    deck_page_count_ =
        std::max(1, (static_cast<int>(deck.size()) + per_page - 1) / per_page);
    deck_page_ = std::max(0, std::min(deck_page_, deck_page_count_ - 1));
    if (deck_page_label_ != nullptr) {
      deck_page_label_->setString("第 " + std::to_string(deck_page_ + 1) +
                                  " / " + std::to_string(deck_page_count_) +
                                  " 页 · 共 " + std::to_string(deck.size()) +
                                  " 张");
    }
    if (deck_prev_ != nullptr) {
      deck_prev_->SetEnabled(deck_page_ > 0);
    }
    if (deck_next_ != nullptr) {
      deck_next_->SetEnabled(deck_page_ + 1 < deck_page_count_);
    }
    if (deck.empty()) {
      auto* empty = theme::MakeLabel("牌组为空", 20.0f, theme::kTextDim);
      empty->setPosition(kDesignWidth * 0.5f, 360.0f);
      deck_cards_->addChild(empty);
      return;
    }

    const int start = deck_page_ * per_page;
    const int count = std::min(per_page, static_cast<int>(deck.size()) - start);
    const float scale = 1.2f;
    const float card_width = kCardWidth * scale;
    const float card_height = kCardHeight * scale;
    const float gap_x = 24.0f;
    const float gap_y = 24.0f;
    const float top = 599.0f;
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
      deck_cards_->addChild(card_view);
    }
  }

  const std::shared_ptr<TutorialRunContext> tutorial_;
  TutorialOverlay* tutorial_overlay_ = nullptr;
  bool tutorial_leaving_ = false;
  bool tutorial_menu_open_ = false;
  Node* map_content_ = nullptr;
  RunRecap* recap_ = nullptr;
  Node* deck_panel_ = nullptr;
  Node* deck_cards_ = nullptr;
  Label* deck_page_label_ = nullptr;
  FlatButton* deck_prev_ = nullptr;
  FlatButton* deck_next_ = nullptr;
  int deck_page_ = 0;
  int deck_page_count_ = 1;
  int pending_room_resume_ = -1;
  RelicBar* relic_bar_ = nullptr;
  PotionBar* potion_bar_ = nullptr;
  Label* shop_gold_label_ = nullptr;
  FlatButton* room_exit_button_ = nullptr;
  Node* room_exit_dialog_ = nullptr;
  Node* modal_ = nullptr;
  Node* top_bar_ = nullptr;
  Node* map_preview_ = nullptr;
  std::vector<LegendItem> legend_items_;
  std::vector<MapNodeVisual> map_node_visuals_;
  int legend_hover_type_ = -1;
  Node* card_picker_content_ = nullptr;
  Node* card_picker_preview_ = nullptr;
  DrawNode* card_picker_scrollbar_ = nullptr;
  std::vector<CardView*> card_picker_cards_;
  std::vector<DrawNode*> card_picker_highlights_;
  std::vector<int> card_picker_indices_;
  std::function<void(std::size_t)> card_picker_confirm_;
  FlatButton* card_picker_confirm_button_ = nullptr;
  int card_picker_selected_ = -1;
  float card_picker_scroll_ = 0.0f;
  float card_picker_scroll_max_ = 0.0f;
  float card_picker_viewport_height_ = 0.0f;
  float card_picker_drag_start_y_ = 0.0f;
  float card_picker_drag_start_scroll_ = 0.0f;
  bool card_picker_dragging_ = false;
  bool card_picker_moved_ = false;
  bool card_picker_upgrade_ = false;
  bool menu_modal_open_ = false;
  bool card_receipt_open_ = false;
  std::vector<ModalOption> modal_options_;
  std::size_t event_option_ = 0;
  bool event_vote_submitted_ = false;
  std::vector<std::size_t> event_targets_;
  std::optional<cts::battle::RelicDefinitionId> event_relic_trade_;
  float content_height_ = 554.0f;
  float min_scroll_ = 0.0f;
  float scroll_ = 0.0f;
  float last_touch_y_ = 0.0f;
  bool scroll_dragging_ = false;
  HealthBar* hp_bar_ = nullptr;
  Label* floor_label_ = nullptr;
  Label* gold_label_ = nullptr;
  Label* deck_label_ = nullptr;
  Label* seed_label_ = nullptr;
};

}  // namespace

/***************************************************************************
  函数名称：CreateMapScene
  功    能：创建地图场景。
  输入参数：tutorial：教程上下文。
  返 回 值：创建的地图场景节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* CreateMapScene(std::shared_ptr<TutorialRunContext> tutorial) {
  auto* scene = Scene::create();
  if (scene == nullptr) return nullptr;
  auto* layer = MapLayer::Create(std::move(tutorial));
  if (layer == nullptr) return nullptr;
  scene->addChild(layer);
  return scene;
}

}  // namespace cocosthespire
