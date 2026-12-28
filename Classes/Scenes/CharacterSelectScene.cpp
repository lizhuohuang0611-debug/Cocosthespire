/***************************************************************************
  文件名称：CharacterSelectScene.cpp
  功    能：实现处理角色选择和冒险初始化。
  调用关系：由游戏场景模块编译，主要使用 MusicManager、Constants、GameSession 中的声明。
  说    明：本文件属于游戏场景模块，负责处理角色选择和冒险初始化。
 ***************************************************************************/
#include "Audio/MusicManager.h"
#include "Common/Constants.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "Common/GameSession.h"
#include "Common/RelicInfo.h"
#include "Common/SceneRouter.h"
#include "Common/UiRandom.h"
#include "Content/Characters.h"
#include "Content/Relics/AncientRelics.h"
#include "Scenes/Scenes.h"
#include "UI/CardReceipt.h"
#include "UI/CardView.h"
#include "UI/Theme.h"
#include "UI/Art.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kPanelWidth = 354.0f;
constexpr float kPanelHeight = 476.0f;
const Rect kSeedField(56, 36, 334, 50);

/***************************************************************************
  函数名称：MakeRunSeed
  功    能：构造执行种子。
  输入参数：无。
  返 回 值：创建执行种子。
  说    明：处理过程中调用 device。
 ***************************************************************************/
unsigned MakeRunSeed() {
  std::random_device device;
  const std::uint64_t now = static_cast<std::uint64_t>(
      std::chrono::high_resolution_clock::now().time_since_epoch().count());
  const std::uint64_t mixed = now ^
                              (static_cast<std::uint64_t>(device()) << 32) ^
                              (static_cast<std::uint64_t>(device()) << 1);
  return static_cast<unsigned>(mixed);
}

/***************************************************************************
  类型名称：CharacterPanel
  功    能：保存角色面板相关的数据、处理选择、本地矩形。
  说    明：继承 Node，实现 Create、SetSelected、data。
 ***************************************************************************/
class CharacterPanel : public Node {
 public:
  /***************************************************************************
    函数名称：Create
    功    能：创建角色面板。
    输入参数：data：待处理的数据；on_select：选中条目时调用的回调。
    返 回 值：创建的角色面板节点指针，失败时返回 nullptr。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static CharacterPanel* Create(const CharacterData& data,
                                const std::function<void()>& on_select) {
    auto* panel = new (std::nothrow) CharacterPanel();
    if (panel != nullptr && panel->Init(data, on_select)) {
      panel->autorelease();
      return panel;
    }
    CC_SAFE_DELETE(panel);
    return nullptr;
  }

  /***************************************************************************
    函数名称：SetSelected
    功    能：设置选中。
    输入参数：selected：是否已选中的条目。
    返 回 值：无。
    说    明：处理过程中调用 Redraw。
   ***************************************************************************/
  void SetSelected(bool selected) {
    selected_ = selected;
    Redraw();
  }

  /***************************************************************************
    函数名称：data
    功    能：计算角色信息中的读取数据。
    输入参数：无。
    返 回 值：角色信息的引用。
    说    明：直接访问成员 data_。
   ***************************************************************************/
  const CharacterData& data() const { return data_; }

 private:
  /***************************************************************************
    函数名称：Init
    功    能：初始化角色面板的界面节点和交互状态。
    输入参数：data：待处理的数据；on_select：选中条目时调用的回调。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：处理过程中调用 Node::init、setContentSize、Size。
   ***************************************************************************/
  bool Init(const CharacterData& data, const std::function<void()>& on_select) {
    if (!Node::init()) {
      return false;
    }
    data_ = data;
    on_select_ = on_select;
    setContentSize(Size(kPanelWidth, kPanelHeight));

    background_ = art::Portrait(this, data.id, kPanelWidth, kPanelHeight);
    auto* name = theme::MakeLabel(data.name, 52, theme::kGold);
    name->enableOutline(Color4B::BLACK, 2);
    name->enableShadow(Color4B::BLACK, Size(1, -3));
    theme::FitLabelToBox(name, kPanelWidth - 40, 68);
    name->setPosition(0, -175);
    addChild(name);

    auto* listener = EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [this](Touch* touch, Event*) {
      return local_rect_.containsPoint(
          convertToNodeSpace(touch->getLocation()));
    };
    listener->onTouchEnded = [this](Touch* touch, Event*) {
      if (local_rect_.containsPoint(convertToNodeSpace(touch->getLocation())) &&
          on_select_) {
        on_select_();
      }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener,
                                                                 this);

    Redraw();
    return true;
  }

  /***************************************************************************
    函数名称：Redraw
    功    能：重绘。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 background_->setColor、Color3B、stopAllActions。
   ***************************************************************************/
  void Redraw() {
    if (background_)
      background_->setColor(selected_ ? Color3B::WHITE
                                      : Color3B(180, 172, 158));
    stopAllActions();
    runAction(
        EaseSineOut::create(ScaleTo::create(0.18f, selected_ ? 1.04f : 1.0f)));
  }

  CharacterData data_;
  std::function<void()> on_select_;
  Sprite* background_ = nullptr;
  Rect local_rect_ = Rect(-kPanelWidth * 0.5f, -kPanelHeight * 0.5f,
                          kPanelWidth, kPanelHeight);
  bool selected_ = false;
};

/***************************************************************************
  类型名称：CharacterSelectLayer
  功    能：组织处理角色选择和冒险初始化所需的界面和事件处理。
  说    明：继承 Cocos2d-x 的 Layer，通过场景树管理子节点。
 ***************************************************************************/
class CharacterSelectLayer : public Layer {
 public:
  /***************************************************************************
    函数名称：Create
    功    能：创建角色选择图层。
    输入参数：无。
    返 回 值：创建的角色选择图层节点指针，失败时返回 nullptr。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static CharacterSelectLayer* Create() {
    auto* layer = new (std::nothrow) CharacterSelectLayer();
    if (layer != nullptr && layer->init()) {
      layer->autorelease();
      return layer;
    }
    CC_SAFE_DELETE(layer);
    return nullptr;
  }

  /***************************************************************************
    函数名称：init
    功    能：初始化角色选择图层的界面节点和交互状态。
    输入参数：无。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：处理过程中调用 Layer::init、theme::AddBackground、MusicManager::Get。
   ***************************************************************************/
  bool init() override {
    if (!Layer::init()) {
      return false;
    }
    theme::AddBackground(this);
    MusicManager::Get().PlayMainMenu();

    auto* title = theme::MakeLabel("选择你的角色", 36.0f);
    title->setPosition(kDesignWidth * 0.5f, 636.0f);
    addChild(title);

    auto* back = FlatButton::Create("← 返回", Size(120, 44), [this]() {
      if (!run_started_) SceneRouter::GoToMainMenu();
    });
    back->setPosition(90.0f, 660.0f);
    addChild(back);
    CreateMusicToggleButton(this, Vec2(kDesignWidth - 132.0f, 660.0f));

    const auto& heroes = cts::content::Characters();
    for (size_t i = 0; i < heroes.size(); ++i) {
      const CharacterData data = GameSession::BuildCharacterData(
          static_cast<std::uint32_t>(heroes[i].id));
      auto* panel = CharacterPanel::Create(data, [this, i]() { Select(i); });
      panel->setPosition(
          kDesignWidth * 0.5f + (static_cast<float>(i) - 1.0f) * 400.0f,
          362.0f);
      addChild(panel);
      panels_.push_back(panel);
    }

    start_button_ =
        FlatButton::Create("开始冒险", Size(300, 60), [this]() { StartRun(); });
    start_button_->SetAccent(true);
    start_button_->SetEnabled(false);
    start_button_->SetOnDisabledClick(
        [this]() { Toast::Show(this, "请先选择一名角色"); });
    start_button_->setPosition(1052.0f, 61.0f);
    addChild(start_button_);

    // 本局种子：默认随机，可重掷或手动输入；开始冒险与先古抽取都使用这里显示的种子。
    run_seed_ = MakeRunSeed();
    seed_box_ = DrawNode::create();
    addChild(seed_box_, 20);
    seed_label_ = theme::MakeLabel("", 18.0f, theme::kGold);
    seed_label_->setAnchorPoint(Vec2(0, 0.5f));
    seed_label_->setPosition(kSeedField.getMinX() + 16, kSeedField.getMidY());
    addChild(seed_label_, 21);

    auto* seed_touch = EventListenerTouchOneByOne::create();
    seed_touch->setSwallowTouches(true);
    seed_touch->onTouchBegan = [this](Touch* touch, Event*) {
      if (ancient_modal_ != nullptr) {
        return false;
      }
      return kSeedField.containsPoint(convertTouchToNodeSpace(touch));
    };
    seed_touch->onTouchEnded = [this](Touch*, Event*) {
      if (ancient_modal_ != nullptr) {
        return;
      }
      seed_input_active_ = true;
      seed_input_text_.clear();
      RefreshSeedLabel();
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(seed_touch,
                                                                 seed_box_);

    auto* reroll = FlatButton::Create("随机种子", Size(130, 40), [this]() {
      if (ancient_modal_ != nullptr) {
        return;
      }
      seed_input_active_ = false;
      seed_input_text_.clear();
      run_seed_ = MakeRunSeed();
      RefreshSeedLabel();
    });
    reroll->setPosition(632.0f, 61.0f);
    addChild(reroll);

    seed_input_button_ =
        FlatButton::Create("输入种子", Size(130, 40), [this]() {
          if (ancient_modal_ != nullptr) {
            return;
          }
          if (seed_input_active_) {
            ConfirmSeedInput();
            return;
          }
          seed_input_active_ = true;
          seed_input_text_.clear();
          RefreshSeedLabel();
        });
    seed_input_button_->setPosition(480.0f, 61.0f);
    addChild(seed_input_button_);

    auto* keyboard = EventListenerKeyboard::create();
    keyboard->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
      OnSeedKeyPressed(code);
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard,
                                                                 this);
    RefreshSeedLabel();
    return true;
  }

 private:
  /***************************************************************************
    函数名称：Select
    功    能：选择当前列表中的指定条目。
    输入参数：index：目标索引。
    返 回 值：无。
    说    明：处理过程中调用 start_button_->SetEnabled。
   ***************************************************************************/
  void Select(size_t index) {
    selected_ = index;
    for (size_t i = 0; i < panels_.size(); ++i) {
      panels_[i]->SetSelected(i == index);
    }
    start_button_->SetEnabled(true);
  }

  /***************************************************************************
    函数名称：StartRun
    功    能：开始执行。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ConfirmSeedInput、cts::content::FindCharacterInfo、Toast::Show。
   ***************************************************************************/
  void StartRun() {
    if (run_started_ || selected_ >= panels_.size()) {
      return;
    }
    if (seed_input_active_) {
      ConfirmSeedInput();
      if (seed_input_active_) {
        return;
      }
    }
    selected_character_ = panels_[selected_]->data();
    random_ = std::make_unique<UiRandom>(run_seed_);
    const auto* hero = cts::content::FindCharacterInfo(
        static_cast<cts::battle::CharacterDefinitionId>(
            selected_character_.definition_id));
    if (hero == nullptr) {
      Toast::Show(this, "角色资料不可用");
      return;
    }
    ancient_offer_ =
        cts::content::AncientOffer::DrawPlayable(hero->pool, false, *random_);
    if (!ancient_offer_) {
      // 先古抽取失败不阻断开局：由 B 的默认开局资源直接开始。
      GameSession::Get().StartNewRun(selected_character_, run_seed_,
                                     std::nullopt);
      if (GameSession::Get().HasRun()) {
        run_started_ = true;
        SceneRouter::GoToMap();
      } else {
        Toast::Show(this, "冒险初始化失败");
      }
      return;
    }
    ShowAncientModal();
  }

  /***************************************************************************
    函数名称：RefreshSeedLabel
    功    能：更新种子标签的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 seed_box_->clear、theme::DrawPanel、theme::ToColor4F。
   ***************************************************************************/
  void RefreshSeedLabel() {
    if (seed_label_ == nullptr) {
      return;
    }
    if (seed_box_ != nullptr) {
      seed_box_->clear();
      theme::DrawPanel(
          seed_box_, kSeedField, 6.0f,
          theme::ToColor4F(Color3B(26, 29, 40), 0.96f),
          theme::ToColor4F(
              seed_input_active_ ? theme::kGold : Color3B(70, 76, 94), 0.9f));
    }
    if (seed_input_active_) {
      const std::string content = seed_input_text_.empty()
                                      ? std::string("1～10 位数字")
                                      : seed_input_text_ + "|";
      seed_label_->setString("输入种子：" + content);
      theme::SetLabelColor(seed_label_, theme::kText);
    } else {
      seed_label_->setString("本局种子：" + std::to_string(run_seed_));
      theme::SetLabelColor(seed_label_, theme::kGold);
    }
    theme::FitLabelToBox(seed_label_, kSeedField.size.width - 32, 36);
    if (seed_input_button_ != nullptr) {
      seed_input_button_->SetText(seed_input_active_ ? "确认种子" : "输入种子");
    }
  }

  /***************************************************************************
    函数名称：ConfirmSeedInput
    功    能：确认种子输入。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Toast::Show、RefreshSeedLabel。
   ***************************************************************************/
  void ConfirmSeedInput() {
    if (seed_input_text_.empty()) {
      Toast::Show(this, "请输入 1～10 位数字种子");
      return;
    }
    try {
      const unsigned long long value = std::stoull(seed_input_text_);
      if (value > 0xFFFFFFFFULL) {
        Toast::Show(this, "种子不能超过 4294967295");
        return;
      }
      run_seed_ = static_cast<unsigned>(value);
    } catch (...) {
      Toast::Show(this, "种子格式错误");
      return;
    }
    seed_input_active_ = false;
    seed_input_text_.clear();
    RefreshSeedLabel();
    Toast::Show(this, "已设置种子：" + std::to_string(run_seed_));
  }

  /***************************************************************************
    函数名称：OnSeedKeyPressed
    功    能：响应种子键按下操作。
    输入参数：code：用于区分错误或状态的编号。
    返 回 值：无。
    说    明：处理过程中调用 seed_input_text_.pop_back、RefreshSeedLabel、ConfirmSeedInput。
   ***************************************************************************/
  void OnSeedKeyPressed(EventKeyboard::KeyCode code) {
    if (!seed_input_active_ || ancient_modal_ != nullptr) {
      return;
    }
    char ch = '\0';
    switch (code) {
      case EventKeyboard::KeyCode::KEY_0:
        ch = '0';
        break;
      case EventKeyboard::KeyCode::KEY_1:
        ch = '1';
        break;
      case EventKeyboard::KeyCode::KEY_2:
        ch = '2';
        break;
      case EventKeyboard::KeyCode::KEY_3:
        ch = '3';
        break;
      case EventKeyboard::KeyCode::KEY_4:
        ch = '4';
        break;
      case EventKeyboard::KeyCode::KEY_5:
        ch = '5';
        break;
      case EventKeyboard::KeyCode::KEY_6:
        ch = '6';
        break;
      case EventKeyboard::KeyCode::KEY_7:
        ch = '7';
        break;
      case EventKeyboard::KeyCode::KEY_8:
        ch = '8';
        break;
      case EventKeyboard::KeyCode::KEY_9:
        ch = '9';
        break;
      case EventKeyboard::KeyCode::KEY_BACKSPACE:
        if (!seed_input_text_.empty()) {
          seed_input_text_.pop_back();
        }
        RefreshSeedLabel();
        return;
      case EventKeyboard::KeyCode::KEY_ENTER:
        ConfirmSeedInput();
        return;
      case EventKeyboard::KeyCode::KEY_ESCAPE:
        seed_input_active_ = false;
        seed_input_text_.clear();
        RefreshSeedLabel();
        return;
      default:
        return;
    }
    if (ch != '\0' && seed_input_text_.size() < 10) {
      seed_input_text_.push_back(ch);
      RefreshSeedLabel();
    }
  }

  /***************************************************************************
    函数名称：CloseAncientModal
    功    能：关闭先古遗物弹窗。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ancient_modal_->setVisible、ancient_modal_->runAction、RemoveSelf::create。
   ***************************************************************************/
  void CloseAncientModal() {
    if (ancient_modal_ != nullptr) {
      // 旧按钮可能仍在执行触摸回调。
      ancient_modal_->setVisible(false);
      ancient_modal_->runAction(RemoveSelf::create());
      ancient_modal_ = nullptr;
    }
  }

  /***************************************************************************
    函数名称：CreateModal
    功    能：创建角色选择图层。
    输入参数：title：标题文本；width：宽度；height：高度；hint：提示。
    返 回 值：创建的角色选择图层节点指针。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  Node* CreateModal(const std::string& title, float width, float height,
                    const std::string& hint) {
    CloseAncientModal();
    auto* modal = Node::create();
    modal->setLocalZOrder(100);
    addChild(modal);
    ancient_modal_ = modal;

    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                        Color4F(0, 0, 0, 0.6f));
    modal->addChild(veil);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [modal](Touch*, Event*) {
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
    modal->addChild(panel);

    auto* title_label = theme::MakeLabel(title, 24.0f);
    title_label->setPosition(rect.getMidX(), rect.getMaxY() - 40.0f);
    modal->addChild(title_label);
    if (!hint.empty()) {
      auto* hint_label =
          theme::MakeWrappedLabel(hint, 13.0f, width - 60.0f, theme::kTextDim);
      hint_label->setAnchorPoint(Vec2(0.5f, 1.0f));
      hint_label->setPosition(rect.getMidX(), rect.getMaxY() - 64.0f);
      modal->addChild(hint_label);
    }
    return modal;
  }

  /***************************************************************************
    函数名称：ShowAncientModal
    功    能：显示先古遗物弹窗。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CreateModal、ancient_offer_->preview、rect.getMaxY。
   ***************************************************************************/
  void ShowAncientModal() {
    if (!ancient_offer_.has_value()) {
      return;
    }
    pending_ancient_ = -1;
    selected_starters_.clear();
    selected_picks_.clear();
    starter_page_ = 0;

    const float width = 680.0f;
    const float height = 500.0f;
    auto* modal = CreateModal("选择一件先古遗物（三选一）", width, height,
                              "需要删牌或变化的遗物会继续让你选择具体卡牌。");
    const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                    kDesignHeight * 0.5f - height * 0.5f, width, height);

    const auto& preview = ancient_offer_->preview();
    for (int i = 0; i < 3; ++i) {
      const auto& candidate = preview.candidates[static_cast<std::size_t>(i)];
      const float y = rect.getMaxY() - 136.0f - i * 98.0f;
      auto* button =
          FlatButton::Create(std::string(candidate.name), Size(520, 48),
                             [this, i]() { BeginAncientChoice(i); });
      button->SetAccent(i == 0);
      button->setPosition(rect.getMidX(), y);
      modal->addChild(button);

      auto* effect = theme::MakeWrappedLabel(
          std::string(candidate.effect), 13.0f, width - 80.0f, theme::kTextDim);
      effect->setPosition(rect.getMidX(), y - 32.0f);
      modal->addChild(effect);
    }
  }

  /***************************************************************************
    函数名称：BeginAncientChoice
    功    能：开始先古遗物选择。
    输入参数：index：目标索引。
    返 回 值：无。
    说    明：处理过程中调用 ancient_offer_->preview、ShowStarterSelection、ContinueAfterStarters。
   ***************************************************************************/
  void BeginAncientChoice(int index) {
    if (!ancient_offer_ || index < 0 || index >= 3) {
      return;
    }
    pending_ancient_ = index;
    selected_starters_.clear();
    selected_picks_.clear();
    starter_page_ = 0;
    const auto& candidate =
        ancient_offer_->preview().candidates[static_cast<std::size_t>(index)];
    if (candidate.starterCount > 0) {
      ShowStarterSelection();
      return;
    }
    ContinueAfterStarters();
  }

  /***************************************************************************
    函数名称：ContinueAfterStarters
    功    能：继续之后初始牌。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ancient_offer_->preview、selected_picks_.assign、ShowPickGroup。
   ***************************************************************************/
  void ContinueAfterStarters() {
    if (!ancient_offer_ || pending_ancient_ < 0) {
      return;
    }
    const auto& preview = ancient_offer_->preview();
    if (pending_ancient_ == 0 && !preview.groups.empty()) {
      selected_picks_.assign(preview.groups.size(), std::nullopt);
      ShowPickGroup(0);
      return;
    }
    ConfirmAncient();
  }

  /***************************************************************************
    函数名称：ShowStarterSelection
    功    能：显示初始选择结果。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ancient_offer_->preview、CreateModal、rect.getMidX。
   ***************************************************************************/
  void ShowStarterSelection() {
    if (!ancient_offer_ || pending_ancient_ < 0) {
      return;
    }
    const auto& candidate =
        ancient_offer_->preview()
            .candidates[static_cast<std::size_t>(pending_ancient_)];
    const int required = static_cast<int>(candidate.starterCount);
    const auto& deck = selected_character_.starting_deck;
    const bool revision = candidate.id == cts::content::ancient::B05;

    std::string title = "选择初始牌";
    std::string hint = "已选 " + std::to_string(selected_starters_.size()) +
                       " / " + std::to_string(required) + " 张";
    if (revision) {
      if (selected_starters_.empty()) {
        title = "修订稿：选择要删除的牌";
        hint = "点击一张初始牌作为删除目标。";
      } else if (selected_starters_.size() == 1) {
        title = "修订稿：选择要变化的牌";
        hint = "已选删除：" + deck[selected_starters_[0]].name +
               "；再选择一张不同的牌作为变化目标。";
      } else {
        title = "确认修订稿";
        hint = "删除：" + deck[selected_starters_[0]].name + "；变化：" +
               deck[selected_starters_[1]].name;
      }
    } else {
      hint += "；点击卡牌选择或取消。";
    }

    constexpr int kPageSize = 5;
    const int pages = std::max(
        1, (static_cast<int>(deck.size()) + kPageSize - 1) / kPageSize);
    starter_page_ = std::max(0, std::min(starter_page_, pages - 1));
    const int start = starter_page_ * kPageSize;
    const int shown =
        std::min(kPageSize, static_cast<int>(deck.size()) - start);

    const float width = 1040.0f;
    const float height = 660.0f;
    auto* modal = CreateModal(title, width, height, hint);
    const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                    kDesignHeight * 0.5f - height * 0.5f, width, height);

    const float card_scale = 1.2f;
    const float card_width = kCardWidth * card_scale;
    const float card_height = kCardHeight * card_scale;
    const float spacing = 190.0f;
    const float card_y = rect.origin.y + 370.0f;
    for (int k = 0; k < shown; ++k) {
      const int i = start + k;
      const bool selected =
          std::find(selected_starters_.begin(), selected_starters_.end(),
                    static_cast<std::size_t>(i)) != selected_starters_.end();
      const float x = rect.getMidX() +
                      (static_cast<float>(k) - (shown - 1) * 0.5f) * spacing;
      if (selected) {
        auto* highlight = DrawNode::create();
        theme::DrawPanel(highlight,
                         Rect(x - card_width * 0.5f - 7.0f,
                              card_y - card_height * 0.5f - 7.0f,
                              card_width + 14.0f, card_height + 14.0f),
                         10.0f, theme::ToColor4F(theme::kGold, 0.22f),
                         theme::ToColor4F(theme::kGold, 0.95f));
        modal->addChild(highlight, 4);
      }

      auto* card_view =
          CardView::Create(ToCardViewData(deck[static_cast<std::size_t>(i)]));
      card_view->setScale(card_scale);
      card_view->setPosition(x, card_y);
      modal->addChild(card_view, 5);

      if (selected) {
        std::string tag = "已选";
        if (revision) {
          if (selected_starters_[0] == static_cast<std::size_t>(i)) {
            tag = "删除";
          } else if (selected_starters_.size() > 1 &&
                     selected_starters_[1] == static_cast<std::size_t>(i)) {
            tag = "变化";
          }
        }
        auto* tag_label = theme::MakeLabel(tag, 14.0f, theme::kGold);
        tag_label->setPosition(x, card_y + card_height * 0.5f + 16.0f);
        modal->addChild(tag_label, 6);
      }

      auto* listener = EventListenerTouchOneByOne::create();
      listener->setSwallowTouches(true);
      listener->onTouchBegan = [modal, card_view](Touch* touch, Event*) {
        return modal->isVisible() &&
               Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                    kCardHeight)
                   .containsPoint(
                       card_view->convertToNodeSpace(touch->getLocation()));
      };
      listener->onTouchEnded = [this, modal, card_view, i](Touch* touch,
                                                           Event*) {
        if (modal->isVisible() &&
            Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                 kCardHeight)
                .containsPoint(
                    card_view->convertToNodeSpace(touch->getLocation()))) {
          OnStarterClicked(i);
        }
      };
      card_view->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
          listener, card_view);
    }

    const float page_y = rect.origin.y + 175.0f;
    if (pages > 1) {
      auto* prev = FlatButton::Create("上一页", Size(150, 44), [this]() {
        --starter_page_;
        ShowStarterSelection();
      });
      prev->SetEnabled(starter_page_ > 0);
      prev->setPosition(rect.getMidX() - 180.0f, page_y);
      modal->addChild(prev);

      auto* next = FlatButton::Create("下一页", Size(150, 44), [this]() {
        ++starter_page_;
        ShowStarterSelection();
      });
      next->SetEnabled(starter_page_ + 1 < pages);
      next->setPosition(rect.getMidX() + 180.0f, page_y);
      modal->addChild(next);

      auto* page_label = theme::MakeLabel(
          std::to_string(starter_page_ + 1) + " / " + std::to_string(pages),
          15.0f, theme::kTextDim);
      page_label->setPosition(rect.getMidX(), page_y);
      modal->addChild(page_label);
    }

    auto* confirm = FlatButton::Create("确认", Size(200, 50),
                                       [this]() { ContinueAfterStarters(); });
    confirm->SetAccent(true);
    confirm->SetEnabled(static_cast<int>(selected_starters_.size()) ==
                        required);
    confirm->setPosition(rect.getMidX() - 140.0f, rect.origin.y + 60.0f);
    modal->addChild(confirm);

    auto* back = FlatButton::Create("返回", Size(200, 50),
                                    [this]() { ShowAncientModal(); });
    back->setPosition(rect.getMidX() + 140.0f, rect.origin.y + 60.0f);
    modal->addChild(back);
  }

  /***************************************************************************
    函数名称：OnStarterClicked
    功    能：响应初始已点击操作。
    输入参数：index：目标索引。
    返 回 值：无。
    说    明：处理过程中调用 ancient_offer_->preview、selected_starters_.pop_back、ShowStarterSelection。
   ***************************************************************************/
  void OnStarterClicked(int index) {
    if (!ancient_offer_ || pending_ancient_ < 0) {
      return;
    }
    const auto& candidate =
        ancient_offer_->preview()
            .candidates[static_cast<std::size_t>(pending_ancient_)];
    if (candidate.id == cts::content::ancient::B05) {
      if (selected_starters_.empty()) {
        selected_starters_.push_back(static_cast<std::size_t>(index));
      } else if (selected_starters_.size() == 1) {
        if (selected_starters_[0] == static_cast<std::size_t>(index)) {
          selected_starters_.clear();
        } else {
          selected_starters_.push_back(static_cast<std::size_t>(index));
        }
      } else if (selected_starters_[1] == static_cast<std::size_t>(index)) {
        selected_starters_.pop_back();
      } else if (selected_starters_[0] == static_cast<std::size_t>(index)) {
        selected_starters_.clear();
      }
      ShowStarterSelection();
      return;
    }

    const auto it =
        std::find(selected_starters_.begin(), selected_starters_.end(),
                  static_cast<std::size_t>(index));
    if (it != selected_starters_.end()) {
      selected_starters_.erase(it);
    } else if (selected_starters_.size() < candidate.starterCount) {
      selected_starters_.push_back(static_cast<std::size_t>(index));
    }
    ShowStarterSelection();
  }

  /***************************************************************************
    函数名称：ShowPickGroup
    功    能：显示选择分组。
    输入参数：group_index：奖励组下标。
    返 回 值：无。
    说    明：处理过程中调用 ancient_offer_->preview、ConfirmAncient、CreateModal。
   ***************************************************************************/
  void ShowPickGroup(int group_index) {
    if (!ancient_offer_) {
      return;
    }
    const auto& preview = ancient_offer_->preview();
    if (group_index < 0 ||
        group_index >= static_cast<int>(preview.groups.size())) {
      ConfirmAncient();
      return;
    }
    const auto& group = preview.groups[static_cast<std::size_t>(group_index)];
    const bool can_skip =
        preview.candidates[0].id != cts::content::ancient::A03;

    const float width = 820.0f;
    const float height = 520.0f;
    auto* modal = CreateModal(
        "选择一张牌（第 " + std::to_string(group_index + 1) + " 组）", width,
        height,
        can_skip ? "选择后加入牌组，也可以跳过这一组。"
                 : "无字书必须选择一张无色牌。");
    const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                    kDesignHeight * 0.5f - height * 0.5f, width, height);

    for (int i = 0; i < 3; ++i) {
      const CardData card =
          GameSession::BuildCardData(group[static_cast<std::size_t>(i)]);
      auto* card_view = CardView::Create(ToCardViewData(card));
      card_view->setScale(1.3f);
      card_view->setPosition(kDesignWidth * 0.5f + (i - 1) * 230.0f, 330.0f);
      modal->addChild(card_view, 5);

      auto* listener = EventListenerTouchOneByOne::create();
      listener->setSwallowTouches(true);
      listener->onTouchBegan = [card_view, modal](Touch* touch, Event*) {
        return modal->isVisible() &&
               Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                    kCardHeight)
                   .containsPoint(
                       card_view->convertToNodeSpace(touch->getLocation()));
      };
      listener->onTouchEnded = [this, card_view, modal, group_index, i](
                                   Touch* touch, Event*) {
        if (modal->isVisible() &&
            Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth,
                 kCardHeight)
                .containsPoint(
                    card_view->convertToNodeSpace(touch->getLocation()))) {
          OnPickClicked(group_index, i);
        }
      };
      card_view->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
          listener, card_view);
    }

    auto* back = FlatButton::Create("返回", Size(200, 48),
                                    [this]() { ShowAncientModal(); });
    back->setPosition(rect.getMidX() - (can_skip ? 140.0f : 0.0f),
                      rect.origin.y + 50.0f);
    modal->addChild(back);
    if (can_skip) {
      auto* skip = FlatButton::Create(
          "跳过这组", Size(200, 48),
          [this, group_index]() { SkipPickGroup(group_index); });
      skip->setPosition(rect.getMidX() + 140.0f, rect.origin.y + 50.0f);
      modal->addChild(skip);
    }
  }

  /***************************************************************************
    函数名称：OnPickClicked
    功    能：响应选择已点击操作。
    输入参数：group_index：奖励组下标；card_index：牌索引。
    返 回 值：无。
    说    明：处理过程中调用 AdvancePickGroup。
   ***************************************************************************/
  void OnPickClicked(int group_index, int card_index) {
    if (!ancient_offer_ || group_index < 0 ||
        group_index >= static_cast<int>(selected_picks_.size())) {
      return;
    }
    selected_picks_[static_cast<std::size_t>(group_index)] =
        static_cast<std::size_t>(card_index);
    AdvancePickGroup(group_index);
  }

  /***************************************************************************
    函数名称：SkipPickGroup
    功    能：跳过选择分组。
    输入参数：group_index：奖励组下标。
    返 回 值：无。
    说    明：处理过程中调用 AdvancePickGroup。
   ***************************************************************************/
  void SkipPickGroup(int group_index) {
    if (!ancient_offer_ || group_index < 0 ||
        group_index >= static_cast<int>(selected_picks_.size())) {
      return;
    }
    selected_picks_[static_cast<std::size_t>(group_index)] = std::nullopt;
    AdvancePickGroup(group_index);
  }

  /***************************************************************************
    函数名称：AdvancePickGroup
    功    能：推进选择分组。
    输入参数：group_index：奖励组下标。
    返 回 值：无。
    说    明：处理过程中调用 ancient_offer_->preview、ShowPickGroup、ConfirmAncient。
   ***************************************************************************/
  void AdvancePickGroup(int group_index) {
    if (!ancient_offer_) {
      return;
    }
    const auto& preview = ancient_offer_->preview();
    if (group_index + 1 < static_cast<int>(preview.groups.size())) {
      ShowPickGroup(group_index + 1);
      return;
    }
    ConfirmAncient();
  }

  /***************************************************************************
    函数名称：AncientCardResults
    功    能：取得先古遗物牌结果。
    输入参数：choice：本次选择；chose_a：是否标志参数。
    返 回 值：牌回执条目列表。
    说    明：处理过程中调用 GameSession::Get。
   ***************************************************************************/
  std::vector<CardReceiptEntry> AncientCardResults(
      const cts::content::AncientChoice& choice, bool chose_a) const {
    using namespace cts::content::ancient;
    const auto& original = selected_character_.starting_deck;
    const auto& committed = GameSession::Get().deck();
    std::vector<CardReceiptEntry> entries;
    if (choice.id == B02 || choice.id == B04) {
      for (const auto index : choice.starters) {
        if (index < original.size() && index < committed.size())
          entries.push_back({committed[index], original[index]});
      }
    } else if (choice.id == B05 && choice.starters.size() == 2) {
      const auto removed = choice.starters[0];
      const auto changed = choice.starters[1];
      // 删除只影响其后的牌位，原牌从旧位置读取。
      const auto index = changed - (removed < changed ? 1u : 0u);
      if (changed < original.size() && index < committed.size())
        entries.push_back({committed[index], original[changed]});
    } else if (chose_a) {
      // 固定赠牌和已选牌追加到末尾，跳过的组不添加牌。
      for (std::size_t i = original.size(); i < committed.size(); ++i)
        entries.push_back({committed[i], std::nullopt});
      if (choice.id == A02 && committed.size() >= original.size()) {
        // 常规遗物拾取也可能升级已有初始牌。
        for (std::size_t i = 0; i < original.size(); ++i) {
          if (original[i].definition_id != committed[i].definition_id ||
              original[i].upgraded != committed[i].upgraded)
            entries.push_back({committed[i], original[i]});
        }
      }
    }
    return entries;
  }

  /***************************************************************************
    函数名称：ConfirmAncient
    功    能：确认先古遗物。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ancient_offer_->preview、cts::content::FindCharacterInfo、Toast::Show。
   ***************************************************************************/
  void ConfirmAncient() {
    if (run_started_ || !ancient_offer_ || pending_ancient_ < 0 ||
        pending_ancient_ >= 3) {
      return;
    }
    const auto& preview = ancient_offer_->preview();
    const auto& candidate =
        preview.candidates[static_cast<std::size_t>(pending_ancient_)];
    cts::content::AncientChoice choice;
    choice.id = candidate.id;
    choice.starters = selected_starters_;
    choice.picks = selected_picks_;
    const auto* hero = cts::content::FindCharacterInfo(
        static_cast<cts::battle::CharacterDefinitionId>(
            selected_character_.definition_id));
    if (hero == nullptr || !hero->definition) {
      Toast::Show(this, "角色资料不可用");
      return;
    }
    auto result =
        ancient_offer_->Confirm(choice, hero->definition->baseMaxHp,
                                hero->definition->baseMaxHp, *random_);
    if (!result) {
      Toast::Show(this, "这件先古遗物无法确认，请重新选择");
      ShowAncientModal();
      return;
    }
    const bool chose_a = pending_ancient_ == 0;
    const std::string name(candidate.name);
    auto& session = GameSession::Get();
    session.StartNewRun(selected_character_, run_seed_, std::move(*result));
    const bool ancient_committed = session.HasRun();
    if (!ancient_committed) {
      // 先古组合若因资源越界被正式规则拒绝，退回该角色的默认正式开局。
      session.StartNewRun(selected_character_, run_seed_, std::nullopt);
    }
    ancient_offer_.reset();
    CloseAncientModal();
    if (!session.HasRun()) {
      Toast::Show(this, "冒险初始化失败");
      return;
    }
    run_started_ = true;
    if (!ancient_committed) {
      SceneRouter::GoToMap();
      return;
    }
    auto entries = AncientCardResults(choice, chose_a);
    ShowCardReceipts(this, std::move(entries), name + " · 牌组结果",
                     []() { SceneRouter::GoToMap(); });
  }

  std::vector<CharacterPanel*> panels_;
  FlatButton* start_button_ = nullptr;
  DrawNode* seed_box_ = nullptr;
  Label* seed_label_ = nullptr;
  FlatButton* seed_input_button_ = nullptr;
  bool seed_input_active_ = false;
  bool run_started_ = false;
  std::string seed_input_text_;
  size_t selected_ = 999;
  CharacterData selected_character_;
  std::unique_ptr<UiRandom> random_;
  std::optional<cts::content::AncientOffer> ancient_offer_;
  Node* ancient_modal_ = nullptr;
  int pending_ancient_ = -1;
  std::vector<std::size_t> selected_starters_;
  std::vector<std::optional<std::size_t>> selected_picks_;
  int starter_page_ = 0;
  unsigned run_seed_ = 0;
};

}  // namespace

/***************************************************************************
  函数名称：CreateCharacterSelectScene
  功    能：创建角色选择场景。
  输入参数：无。
  返 回 值：创建的角色选择场景节点指针。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* CreateCharacterSelectScene() {
  auto* scene = Scene::create();
  if (auto* layer = CharacterSelectLayer::Create()) {
    scene->addChild(layer);
  }
  return scene;
}

}  // namespace cocosthespire
