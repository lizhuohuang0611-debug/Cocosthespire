/***************************************************************************
  文件名称：CustomDeckBuilder.cpp
  功    能：实现组织自定义牌组的编辑与选择。
  调用关系：BossTestScene 引用本文件的实现，
            主要使用 BossTestConfig、Constants、GameTypes 中的声明。
  说    明：对应 CustomDeckBuilder.h 的接口，文件内辅助逻辑服务于组织自定义牌组的编辑与选择。
 ***************************************************************************/
#include "UI/CustomDeckBuilder.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Common/BossTestConfig.h"
#include "Common/Constants.h"
#include "Common/GameTypes.h"
#include "Content/CardCatalog.h"
#include "Content/CardDescriptions.h"
#include "UI/CardLibraryData.h"
#include "UI/CardView.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr int kCardPageSize = 8;
constexpr int kColumns = 4;
constexpr float kGridX[kColumns] = {150.0f, 350.0f, 550.0f, 750.0f};
constexpr float kGridY[2] = {430.0f, 200.0f};
constexpr int kDeckPageSize = 10;
constexpr float kDeckRowStartY = 570.0f;
constexpr float kDeckRowStep = 38.0f;
constexpr float kDeckLabelX = 880.0f;
constexpr float kDeckRemoveX = 1180.0f;

const char* const kTypeLabels[] = {"全部", "攻击", "技能",
                                   "能力", "状态", "诅咒"};
const char* const kRarityLabels[] = {"全部", "基础", "普通", "罕见",
                                     "稀有", "先古", "特殊"};

/***************************************************************************
  函数名称：MakeBuilderCardView
  功    能：构造构建器牌视图。
  输入参数：info：目录条目；upgraded：是否使用升级形态。
  返 回 值：卡面数据。
  说    明：处理过程中调用 CardLibraryCardIsPending、ToCardViewData、ToCardData。
 ***************************************************************************/
CardViewData MakeBuilderCardView(const cts::content::CardInfo& info,
                                 bool upgraded) {
  if (CardLibraryCardIsPending(info)) {
    CardViewData data = ToCardViewData(ToCardData(info, upgraded));
    data.name = std::string(info.name);
    data.description = cts::content::DescribeCard(info.id, upgraded);
    if (data.description.empty()) {
      data.description = "暂无说明";
    }
    data.description += "\n（未实装：当前版本不可执行）";
    const std::optional<int> cost =
        upgraded ? info.upgradedCost : info.baseCost;
    data.cost_missing = !cost.has_value();
    data.cost = cost.value_or(0);
    data.x_cost = cost.has_value() && *cost == cts::content::kXCost;
    data.unplayable = cost.has_value() && *cost == cts::content::kUnplayable;
    data.playable = false;
    data.upgraded = upgraded;
    return data;
  }
  return ToCardViewData(ToCardData(info, upgraded));
}

/***************************************************************************
  函数名称：FitLabelWidth
  功    能：适配标签宽度。
  输入参数：label：待更新的标签；width：宽度。
  返 回 值：无。
  说    明：处理过程中调用 label->setScale、label->getContentSize。
 ***************************************************************************/
void FitLabelWidth(Label* label, float width) {
  if (label == nullptr) {
    return;
  }
  label->setScale(1.0f);
  const Size size = label->getContentSize();
  if (size.width > width && width > 0.0f) {
    label->setScale(width / size.width);
  }
}

/***************************************************************************
  函数名称：CardRect
  功    能：取得牌矩形。
  输入参数：card：卡牌控件。
  返 回 值：矩形。
  说    明：处理过程中调用 card->getPosition、card->getScale、Rect。
 ***************************************************************************/
Rect CardRect(const CardView* card) {
  const Vec2 position = card->getPosition();
  const float scale = card->getScale();
  const float width = kCardWidth * scale;
  const float height = kCardHeight * scale;
  return Rect(position.x - width * 0.5f, position.y - height * 0.5f, width,
              height);
}

/***************************************************************************
  类型名称：CustomDeckBuilder
  功    能：组织自定义牌组的编辑与选择。
  说    明：继承 Node，实现 Init、onExit、BuildTopBar。
 ***************************************************************************/
class CustomDeckBuilder : public Node {
 public:
  /***************************************************************************
    函数名称：CustomDeckBuilder
    功    能：初始化 CustomDeckBuilder 对象，接收牌组、初始牌组、处理关闭。
    输入参数：deck：玩家永久牌组；initial_deck：初始牌组；on_close：关闭时调用的回调。
    返 回 值：无。
    说    明：由 CustomDeckBuilder 提供，使用当前实例的状态。
   ***************************************************************************/
  CustomDeckBuilder(std::vector<cts::battle::DeckEntry>& deck,
                    std::vector<cts::battle::DeckEntry> initial_deck,
                    std::function<void()> on_close)
      : deck_(&deck),
        initial_deck_(std::move(initial_deck)),
        on_close_(std::move(on_close)) {}

  /***************************************************************************
    函数名称：Init
    功    能：初始化自定义牌组构建器的界面节点和交互状态。
    输入参数：无。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：处理过程中调用 Node::init、setContentSize、Size。
   ***************************************************************************/
  bool Init() {
    if (!Node::init() || deck_ == nullptr) {
      return false;
    }
    setContentSize(Size(kDesignWidth, kDesignHeight));

    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                        Color4F(0, 0, 0, 0.82f));
    addChild(veil, 0);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [](Touch*, Event*) { return true; };
    veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                       veil);

    auto* main_panel = DrawNode::create();
    theme::DrawPanel(main_panel, Rect(20.0f, 10.0f, 1240.0f, 700.0f), 14.0f,
                     theme::ToColor4F(Color3B(22, 25, 35), 0.98f),
                     theme::ToColor4F(theme::kGold, 0.5f));
    addChild(main_panel, 1);

    auto* deck_panel = DrawNode::create();
    theme::DrawPanel(deck_panel, Rect(860.0f, 30.0f, 360.0f, 650.0f), 10.0f,
                     theme::kPanelFill, theme::kPanelBorder);
    addChild(deck_panel, 2);

    BuildTopBar();
    BuildTabs();
    BuildFilters();
    BuildGrid();
    BuildDeckPanel();
    BuildListeners();
    RebuildFilteredCards();
    RefreshDeckList();
    return true;
  }

  /***************************************************************************
    函数名称：onExit
    功    能：离开场景树时处理自定义牌组构建器的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由 Cocos2d-x 在节点退出场景树时调用。
   ***************************************************************************/
  void onExit() override {
    if (keyboard_listener_ != nullptr) {
      _eventDispatcher->removeEventListener(keyboard_listener_);
      keyboard_listener_ = nullptr;
    }
    if (mouse_listener_ != nullptr) {
      _eventDispatcher->removeEventListener(mouse_listener_);
      mouse_listener_ = nullptr;
    }
    Node::onExit();
  }

 private:
  /***************************************************************************
    函数名称：BuildTopBar
    功    能：组装堆顶栏区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 theme::MakeLabel、title->enableShadow、Color4B。
   ***************************************************************************/
  void BuildTopBar() {
    auto* title = theme::MakeLabel("自定义卡组", 28.0f, theme::kGold);
    title->enableShadow(Color4B(0, 0, 0, 180), Size(2, -2));
    title->setPosition(kDesignWidth * 0.5f, 690.0f);
    addChild(title, 6);

    auto* subtitle = theme::MakeLabel(
        "从全卡池选择卡牌，最多 " + std::to_string(kCustomDeckLimit) + " 张",
        14.0f, theme::kTextDim);
    subtitle->setPosition(kDesignWidth * 0.5f, 660.0f);
    addChild(subtitle, 6);

    auto* done =
        FlatButton::Create("完成", Size(120, 40), [this]() { Close(); });
    done->SetAccent(true);
    done->setPosition(1170.0f, 690.0f);
    addChild(done, 6);
  }

  /***************************************************************************
    函数名称：BuildTabs
    功    能：组装标签页区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CardLibraryTabs、CardLibraryTabName、CardLibraryCount。
   ***************************************************************************/
  void BuildTabs() {
    tab_values_ = CardLibraryTabs();
    const int count = static_cast<int>(tab_values_.size());
    for (int i = 0; i < count; ++i) {
      const CardLibraryTab tab = tab_values_[static_cast<std::size_t>(i)];
      const std::string text =
          CardLibraryTabName(tab) + " " + std::to_string(CardLibraryCount(tab));
      auto* button = FlatButton::Create(text, Size(150, 40),
                                        [this, tab]() { SetTab(tab); });
      button->SetFontSize(15.0f);
      button->setPosition(125.0f + 158.0f * i, 625.0f);
      addChild(button, 6);
      tab_buttons_.push_back(button);
    }
    RefreshTabButtons();
  }

  /***************************************************************************
    函数名称：BuildFilters
    功    能：组装筛选条件区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 FlatButton::Create、Size、type_button_->SetFontSize。
   ***************************************************************************/
  void BuildFilters() {
    type_button_ = FlatButton::Create("类型：全部", Size(140, 36),
                                      [this]() { CycleTypeFilter(); });
    type_button_->SetFontSize(14.0f);
    type_button_->setPosition(120.0f, 580.0f);
    addChild(type_button_, 6);

    rarity_button_ = FlatButton::Create("稀有度：全部", Size(160, 36),
                                        [this]() { CycleRarityFilter(); });
    rarity_button_->SetFontSize(14.0f);
    rarity_button_->setPosition(270.0f, 580.0f);
    addChild(rarity_button_, 6);

    form_button_ = FlatButton::Create("加入：基础", Size(180, 36),
                                      [this]() { ToggleForm(); });
    form_button_->SetFontSize(14.0f);
    form_button_->setPosition(450.0f, 580.0f);
    addChild(form_button_, 6);

    mode_button_ = FlatButton::Create("模式：添加", Size(160, 36),
                                      [this]() { ToggleMode(); });
    mode_button_->SetFontSize(14.0f);
    mode_button_->setPosition(630.0f, 580.0f);
    addChild(mode_button_, 6);

    clear_button_ = FlatButton::Create("清除筛选", Size(110, 36),
                                       [this]() { ClearFilters(); });
    clear_button_->SetFontSize(14.0f);
    clear_button_->setPosition(780.0f, 580.0f);
    addChild(clear_button_, 6);
    RefreshFilterButtons();
  }

  /***************************************************************************
    函数名称：BuildGrid
    功    能：组装网格区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CardView::Create、card->setPosition、card->setScale。
   ***************************************************************************/
  void BuildGrid() {
    for (int slot = 0; slot < kCardPageSize; ++slot) {
      const CardViewData placeholder;
      auto* card = CardView::Create(placeholder);
      if (card == nullptr) {
        card_slots_.push_back(nullptr);
        card_badges_.push_back(nullptr);
        continue;
      }
      const int row = slot / kColumns;
      const int column = slot % kColumns;
      card->setPosition(kGridX[column], kGridY[row]);
      card->setScale(1.0f);
      card->setVisible(false);
      addChild(card, 5);
      card_slots_.push_back(card);

      auto* badge = theme::MakeLabel("", 11.0f, theme::kGold);
      badge->setAnchorPoint(Vec2(1.0f, 0.5f));
      badge->setPosition(42.0f, 94.0f);
      badge->enableShadow(Color4B(0, 0, 0, 200), Size(1, -1));
      badge->setVisible(false);
      card->addChild(badge, 10);
      card_badges_.push_back(badge);

      auto* listener = EventListenerTouchOneByOne::create();
      listener->setSwallowTouches(true);
      listener->onTouchBegan = [this, slot](Touch* touch, Event*) {
        if (closing_ || slot >= static_cast<int>(card_slots_.size())) {
          return false;
        }
        CardView* card = card_slots_[static_cast<std::size_t>(slot)];
        if (card == nullptr || !card->isVisible()) {
          return false;
        }
        const Vec2 point =
            card->getParent()->convertToNodeSpace(touch->getLocation());
        return CardRect(card).containsPoint(point);
      };
      listener->onTouchEnded = [this, slot](Touch* touch, Event*) {
        if (closing_ || slot >= static_cast<int>(card_slots_.size())) {
          return;
        }
        CardView* card = card_slots_[static_cast<std::size_t>(slot)];
        if (card == nullptr || !card->isVisible()) {
          return;
        }
        const Vec2 point =
            card->getParent()->convertToNodeSpace(touch->getLocation());
        if (CardRect(card).containsPoint(point)) {
          OnCardClicked(slot);
        }
      };
      card->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
          listener, card);
    }

    empty_label_ = theme::MakeWrappedLabel(
        "没有符合条件的卡牌\n请调整或清除筛选", 20.0f, 520.0f, theme::kTextDim);
    empty_label_->setPosition(450.0f, 300.0f);
    empty_label_->setVisible(false);
    addChild(empty_label_, 4);

    prev_button_ = FlatButton::Create("上一页", Size(120, 40),
                                      [this]() { ChangeCardPage(-1); });
    prev_button_->SetFontSize(15.0f);
    prev_button_->setPosition(250.0f, 60.0f);
    addChild(prev_button_, 6);

    page_label_ = theme::MakeLabel("", 15.0f, theme::kTextDim);
    page_label_->setPosition(450.0f, 60.0f);
    addChild(page_label_, 6);

    next_button_ = FlatButton::Create("下一页", Size(120, 40),
                                      [this]() { ChangeCardPage(1); });
    next_button_->SetFontSize(15.0f);
    next_button_->setPosition(650.0f, 60.0f);
    addChild(next_button_, 6);
  }

  /***************************************************************************
    函数名称：BuildDeckPanel
    功    能：组装牌组面板区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 theme::MakeLabel、deck_title_->setPosition、addChild。
   ***************************************************************************/
  void BuildDeckPanel() {
    deck_title_ = theme::MakeLabel("当前卡组 0 / 50", 20.0f, theme::kGold);
    deck_title_->setPosition(1040.0f, 650.0f);
    addChild(deck_title_, 5);

    auto* clear =
        FlatButton::Create("清空", Size(140, 36), [this]() { ClearDeck(); });
    clear->SetFontSize(15.0f);
    clear->setPosition(945.0f, 612.0f);
    addChild(clear, 6);

    auto* reset = FlatButton::Create("初始牌组", Size(170, 36),
                                     [this]() { ResetToInitialDeck(); });
    reset->SetFontSize(15.0f);
    reset->setPosition(1105.0f, 612.0f);
    addChild(reset, 6);

    for (int i = 0; i < kDeckPageSize; ++i) {
      const float y = kDeckRowStartY - static_cast<float>(i) * kDeckRowStep;
      auto* label = theme::MakeLabel("", 15.0f);
      label->setAnchorPoint(Vec2(0.0f, 0.5f));
      label->setPosition(kDeckLabelX, y);
      label->setVisible(false);
      addChild(label, 5);
      deck_row_labels_.push_back(label);

      auto* remove = FlatButton::Create("−", Size(40, 30),
                                        [this, i]() { RemoveDeckRow(i); });
      remove->SetFontSize(16.0f);
      remove->setPosition(kDeckRemoveX, y);
      remove->setVisible(false);
      addChild(remove, 6);
      deck_row_remove_.push_back(remove);
    }

    deck_empty_ = theme::MakeWrappedLabel("卡组为空\n点击左侧卡牌加入", 16.0f,
                                          300.0f, theme::kTextDim);
    deck_empty_->setAnchorPoint(Vec2(0.5f, 0.5f));
    deck_empty_->setPosition(1040.0f, 400.0f);
    deck_empty_->setVisible(false);
    addChild(deck_empty_, 5);

    deck_page_label_ = theme::MakeLabel("", 14.0f, theme::kTextDim);
    deck_page_label_->setPosition(1040.0f, 190.0f);
    addChild(deck_page_label_, 5);

    deck_prev_ = FlatButton::Create("上一页", Size(120, 36),
                                    [this]() { ChangeDeckPage(-1); });
    deck_prev_->SetFontSize(14.0f);
    deck_prev_->setPosition(930.0f, 150.0f);
    addChild(deck_prev_, 6);

    deck_next_ = FlatButton::Create("下一页", Size(120, 36),
                                    [this]() { ChangeDeckPage(1); });
    deck_next_->SetFontSize(14.0f);
    deck_next_->setPosition(1150.0f, 150.0f);
    addChild(deck_next_, 6);
  }

  /***************************************************************************
    函数名称：BuildListeners
    功    能：组装监听器区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 EventListenerKeyboard::create、EventListenerMouse::create。
   ***************************************************************************/
  void BuildListeners() {
    keyboard_listener_ = EventListenerKeyboard::create();
    keyboard_listener_->onKeyReleased = [this](EventKeyboard::KeyCode key,
                                               Event*) {
      if (closing_) {
        return;
      }
      if (key == EventKeyboard::KeyCode::KEY_ESCAPE) {
        Close();
      } else if (key == EventKeyboard::KeyCode::KEY_LEFT_ARROW) {
        ChangeCardPage(-1);
      } else if (key == EventKeyboard::KeyCode::KEY_RIGHT_ARROW) {
        ChangeCardPage(1);
      }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboard_listener_,
                                                             this);

    mouse_listener_ = EventListenerMouse::create();
    mouse_listener_->onMouseScroll = [this](Event* event) {
      if (closing_) {
        return;
      }
      auto* mouse = dynamic_cast<EventMouse*>(event);
      if (mouse == nullptr) {
        return;
      }
      if (mouse->getScrollY() > 0.0f) {
        ChangeCardPage(-1);
      } else if (mouse->getScrollY() < 0.0f) {
        ChangeCardPage(1);
      }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse_listener_,
                                                             this);
  }

  /***************************************************************************
    函数名称：RefreshTabButtons
    功    能：更新标签页按钮的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 button->SetText、CardLibraryTabName、CardLibraryCount。
   ***************************************************************************/
  void RefreshTabButtons() {
    for (std::size_t i = 0; i < tab_buttons_.size() && i < tab_values_.size();
         ++i) {
      FlatButton* button = tab_buttons_[i];
      if (button == nullptr) {
        continue;
      }
      const CardLibraryTab tab = tab_values_[i];
      button->SetText(CardLibraryTabName(tab) + " " +
                      std::to_string(CardLibraryCount(tab)));
      button->SetAccent(tab == active_tab_);
    }
  }

  /***************************************************************************
    函数名称：RefreshFilterButtons
    功    能：更新筛选按钮的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 type_button_->SetText、type_button_->SetAccent、rarity_button_->SetText。
   ***************************************************************************/
  void RefreshFilterButtons() {
    if (type_button_ != nullptr) {
      type_button_->SetText(std::string("类型：") +
                            kTypeLabels[type_filter_index_]);
      type_button_->SetAccent(type_filter_index_ > 0);
    }
    if (rarity_button_ != nullptr) {
      rarity_button_->SetText(std::string("稀有度：") +
                              kRarityLabels[rarity_filter_index_]);
      rarity_button_->SetAccent(rarity_filter_index_ > 0);
    }
    if (form_button_ != nullptr) {
      form_button_->SetText(add_upgraded_ ? "加入：升级" : "加入：基础");
      form_button_->SetAccent(add_upgraded_);
    }
    if (mode_button_ != nullptr) {
      mode_button_->SetText(remove_mode_ ? "模式：移除" : "模式：添加");
      mode_button_->SetAccent(remove_mode_);
    }
  }

  /***************************************************************************
    函数名称：ApplyFilters
    功    能：应用筛选条件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 RefreshFilterButtons、RebuildFilteredCards。
   ***************************************************************************/
  void ApplyFilters() {
    filter_ = CardLibraryFilter{};
    if (type_filter_index_ > 0) {
      filter_.kind =
          static_cast<cts::content::CardKind>(type_filter_index_ - 1);
    }
    if (rarity_filter_index_ > 0) {
      filter_.rarity =
          static_cast<cts::content::Rarity>(rarity_filter_index_ - 1);
    }
    card_page_ = 0;
    RefreshFilterButtons();
    RebuildFilteredCards();
  }

  /***************************************************************************
    函数名称：RebuildFilteredCards
    功    能：重建筛选后的卡牌。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CardLibraryCards、RefreshGrid。
   ***************************************************************************/
  void RebuildFilteredCards() {
    filtered_cards_ = CardLibraryCards(active_tab_, filter_);
    card_page_count_ = std::max<std::size_t>(
        1,
        (filtered_cards_.size() + static_cast<std::size_t>(kCardPageSize) - 1) /
            static_cast<std::size_t>(kCardPageSize));
    if (card_page_ >= card_page_count_) {
      card_page_ = card_page_count_ - 1;
    }
    RefreshGrid();
  }

  /***************************************************************************
    函数名称：DeckCount
    功    能：取得牌组数量。
    输入参数：info：目录条目。
    返 回 值：牌组数量。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  int DeckCount(const cts::content::CardInfo& info) const {
    int count = 0;
    for (const auto& entry : *deck_) {
      if (entry.definition == info.id && entry.upgraded == add_upgraded_) {
        ++count;
      }
    }
    return count;
  }

  /***************************************************************************
    函数名称：RefreshGrid
    功    能：更新网格的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 card->setVisible、badge->setVisible、card->SetData。
   ***************************************************************************/
  void RefreshGrid() {
    const std::size_t start =
        card_page_ * static_cast<std::size_t>(kCardPageSize);
    for (int slot = 0; slot < kCardPageSize; ++slot) {
      if (slot >= static_cast<int>(card_slots_.size())) {
        break;
      }
      CardView* card = card_slots_[static_cast<std::size_t>(slot)];
      if (card == nullptr) {
        continue;
      }
      const std::size_t index = start + static_cast<std::size_t>(slot);
      const bool has_card = index < filtered_cards_.size();
      card->setVisible(has_card);
      Label* badge = slot < static_cast<int>(card_badges_.size())
                         ? card_badges_[static_cast<std::size_t>(slot)]
                         : nullptr;
      if (!has_card) {
        if (badge != nullptr) {
          badge->setVisible(false);
        }
        continue;
      }
      const cts::content::CardInfo& info = *filtered_cards_[index];
      card->SetData(MakeBuilderCardView(info, add_upgraded_));
      if (badge != nullptr) {
        const int count = DeckCount(info);
        std::string text;
        Color3B color(242, 193, 78);
        if (count > 0) {
          text = "×" + std::to_string(count);
        } else if (CardLibraryCardIsPending(info)) {
          text = "未实装";
          color = Color3B(255, 190, 120);
        } else if (info.multiplayerOnly) {
          text = "联机";
          color = Color3B(150, 210, 255);
        }
        badge->setString(text);
        badge->setColor(color);
        badge->setVisible(!text.empty());
      }
    }
    if (empty_label_ != nullptr) {
      empty_label_->setVisible(filtered_cards_.empty());
    }
    if (page_label_ != nullptr) {
      page_label_->setString("第 " + std::to_string(card_page_ + 1) + " / " +
                             std::to_string(card_page_count_) + " 页 · 共 " +
                             std::to_string(filtered_cards_.size()) + " 张");
    }
    if (prev_button_ != nullptr) {
      prev_button_->SetEnabled(card_page_ > 0);
    }
    if (next_button_ != nullptr) {
      next_button_->SetEnabled(card_page_ + 1 < card_page_count_);
    }
  }

  /***************************************************************************
    函数名称：RefreshDeckList
    功    能：更新牌组列表的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 cts::content::FindCardInfo、deck_title_->setString、deck_->size。
   ***************************************************************************/
  void RefreshDeckList() {
    std::map<std::pair<std::uint32_t, bool>, int> counts;
    for (const auto& entry : *deck_) {
      ++counts[{static_cast<std::uint32_t>(entry.definition), entry.upgraded}];
    }
    deck_rows_.clear();
    deck_rows_.reserve(counts.size());
    for (const auto& item : counts) {
      const auto id =
          static_cast<cts::battle::CardDefinitionId>(item.first.first);
      deck_rows_.push_back(
          DeckRow{cts::battle::DeckEntry{id, item.first.second}, item.second,
                  cts::content::FindCardInfo(id)});
    }
    deck_page_count_ = std::max<std::size_t>(
        1, (deck_rows_.size() + static_cast<std::size_t>(kDeckPageSize) - 1) /
               static_cast<std::size_t>(kDeckPageSize));
    if (deck_page_ >= deck_page_count_) {
      deck_page_ = deck_page_count_ - 1;
    }

    if (deck_title_ != nullptr) {
      deck_title_->setString("当前卡组 " + std::to_string(deck_->size()) +
                             " / " + std::to_string(kCustomDeckLimit));
    }
    if (deck_empty_ != nullptr) {
      deck_empty_->setVisible(deck_rows_.empty());
    }

    for (int i = 0; i < kDeckPageSize; ++i) {
      const std::size_t index =
          deck_page_ * static_cast<std::size_t>(kDeckPageSize) +
          static_cast<std::size_t>(i);
      const bool has_row = index < deck_rows_.size();
      Label* label = i < static_cast<int>(deck_row_labels_.size())
                         ? deck_row_labels_[static_cast<std::size_t>(i)]
                         : nullptr;
      FlatButton* remove = i < static_cast<int>(deck_row_remove_.size())
                               ? deck_row_remove_[static_cast<std::size_t>(i)]
                               : nullptr;
      if (label != nullptr) {
        label->setVisible(has_row);
      }
      if (remove != nullptr) {
        remove->setVisible(has_row);
      }
      if (!has_row) {
        continue;
      }
      const DeckRow& row = deck_rows_[index];
      std::string text =
          row.info != nullptr ? std::string(row.info->name) : "未知卡牌";
      if (row.entry.upgraded) {
        text += "+";
      }
      text += "  ×" + std::to_string(row.count);
      if (label != nullptr) {
        label->setString(text);
        label->setColor(row.entry.upgraded ? theme::kGold : theme::kText);
        FitLabelWidth(label, 270.0f);
      }
    }

    if (deck_page_label_ != nullptr) {
      deck_page_label_->setString("第 " + std::to_string(deck_page_ + 1) +
                                  " / " + std::to_string(deck_page_count_) +
                                  " 页");
    }
    if (deck_prev_ != nullptr) {
      deck_prev_->SetEnabled(deck_page_ > 0);
    }
    if (deck_next_ != nullptr) {
      deck_next_->SetEnabled(deck_page_ + 1 < deck_page_count_);
    }
  }

  /***************************************************************************
    函数名称：SetTab
    功    能：设置标签页。
    输入参数：tab：当前标签页。
    返 回 值：无。
    说    明：处理过程中调用 RefreshTabButtons、RebuildFilteredCards。
   ***************************************************************************/
  void SetTab(CardLibraryTab tab) {
    if (active_tab_ == tab) {
      return;
    }
    active_tab_ = tab;
    card_page_ = 0;
    RefreshTabButtons();
    RebuildFilteredCards();
  }

  /***************************************************************************
    函数名称：CycleTypeFilter
    功    能：循环类型筛选。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ApplyFilters。
   ***************************************************************************/
  void CycleTypeFilter() {
    type_filter_index_ = (type_filter_index_ + 1) % 6;
    ApplyFilters();
  }

  /***************************************************************************
    函数名称：CycleRarityFilter
    功    能：循环稀有度筛选。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ApplyFilters。
   ***************************************************************************/
  void CycleRarityFilter() {
    rarity_filter_index_ = (rarity_filter_index_ + 1) % 7;
    ApplyFilters();
  }

  /***************************************************************************
    函数名称：ToggleForm
    功    能：切换卡牌形态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 RefreshFilterButtons、RefreshGrid。
   ***************************************************************************/
  void ToggleForm() {
    add_upgraded_ = !add_upgraded_;
    RefreshFilterButtons();
    RefreshGrid();
  }

  /***************************************************************************
    函数名称：ToggleMode
    功    能：切换模式。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 RefreshFilterButtons。
   ***************************************************************************/
  void ToggleMode() {
    remove_mode_ = !remove_mode_;
    RefreshFilterButtons();
  }

  /***************************************************************************
    函数名称：ClearFilters
    功    能：清空筛选条件。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ApplyFilters。
   ***************************************************************************/
  void ClearFilters() {
    type_filter_index_ = 0;
    rarity_filter_index_ = 0;
    ApplyFilters();
  }

  /***************************************************************************
    函数名称：ChangeCardPage
    功    能：变化牌页面。
    输入参数：delta：变化量。
    返 回 值：无。
    说    明：处理过程中调用 RefreshGrid。
   ***************************************************************************/
  void ChangeCardPage(int delta) {
    if (closing_) {
      return;
    }
    const long next = static_cast<long>(card_page_) + delta;
    if (next < 0 || next >= static_cast<long>(card_page_count_)) {
      return;
    }
    card_page_ = static_cast<std::size_t>(next);
    RefreshGrid();
  }

  /***************************************************************************
    函数名称：ChangeDeckPage
    功    能：变化牌组页面。
    输入参数：delta：变化量。
    返 回 值：无。
    说    明：处理过程中调用 RefreshDeckList。
   ***************************************************************************/
  void ChangeDeckPage(int delta) {
    if (closing_) {
      return;
    }
    const long next = static_cast<long>(deck_page_) + delta;
    if (next < 0 || next >= static_cast<long>(deck_page_count_)) {
      return;
    }
    deck_page_ = static_cast<std::size_t>(next);
    RefreshDeckList();
  }

  /***************************************************************************
    函数名称：CardAtSlot
    功    能：取得牌位于槽位。
    输入参数：slot：目标槽位的索引。
    返 回 值：卡牌目录条目指针，未找到时返回 nullptr。
    说    明：遇到不满足条件的输入时提前返回 nullptr。
   ***************************************************************************/
  const cts::content::CardInfo* CardAtSlot(int slot) const {
    if (slot < 0) {
      return nullptr;
    }
    const std::size_t index =
        card_page_ * static_cast<std::size_t>(kCardPageSize) +
        static_cast<std::size_t>(slot);
    if (index >= filtered_cards_.size()) {
      return nullptr;
    }
    return filtered_cards_[index];
  }

  /***************************************************************************
    函数名称：OnCardClicked
    功    能：响应牌已点击操作。
    输入参数：slot：目标槽位的索引。
    返 回 值：无。
    说    明：处理过程中调用 CardAtSlot、deck_->begin、deck_->end。
   ***************************************************************************/
  void OnCardClicked(int slot) {
    const cts::content::CardInfo* info = CardAtSlot(slot);
    if (info == nullptr) {
      return;
    }
    if (remove_mode_) {
      const auto found =
          std::find_if(deck_->begin(), deck_->end(), [&](const auto& entry) {
            return entry.definition == info->id &&
                   entry.upgraded == add_upgraded_;
          });
      if (found == deck_->end()) {
        Toast::Show(getParent(), "卡组里没有这张牌");
        return;
      }
      deck_->erase(found);
      RefreshGrid();
      RefreshDeckList();
      return;
    }

    if (CardLibraryCardIsPending(*info)) {
      Toast::Show(getParent(), "未实装，不能加入卡组");
      return;
    }
    if (!info->CanPlayForm(add_upgraded_)) {
      Toast::Show(getParent(), "这张牌没有升级形态");
      return;
    }
    if (deck_->size() >= static_cast<std::size_t>(kCustomDeckLimit)) {
      Toast::Show(getParent(),
                  "卡组最多 " + std::to_string(kCustomDeckLimit) + " 张");
      return;
    }
    deck_->push_back(cts::battle::DeckEntry{info->id, add_upgraded_});
    RefreshGrid();
    RefreshDeckList();
  }

  /***************************************************************************
    函数名称：RemoveDeckRow
    功    能：移除牌组行。
    输入参数：row_index：行索引。
    返 回 值：无。
    说    明：处理过程中调用 deck_->begin、deck_->end、deck_->erase。
   ***************************************************************************/
  void RemoveDeckRow(int row_index) {
    if (row_index < 0) {
      return;
    }
    const std::size_t index =
        deck_page_ * static_cast<std::size_t>(kDeckPageSize) +
        static_cast<std::size_t>(row_index);
    if (index >= deck_rows_.size()) {
      return;
    }
    const cts::battle::DeckEntry entry = deck_rows_[index].entry;
    const auto found =
        std::find_if(deck_->begin(), deck_->end(), [&](const auto& item) {
          return item.definition == entry.definition &&
                 item.upgraded == entry.upgraded;
        });
    if (found == deck_->end()) {
      return;
    }
    deck_->erase(found);
    RefreshGrid();
    RefreshDeckList();
  }

  /***************************************************************************
    函数名称：ClearDeck
    功    能：清空牌组。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 deck_->clear、RefreshGrid、RefreshDeckList。
   ***************************************************************************/
  void ClearDeck() {
    deck_->clear();
    RefreshGrid();
    RefreshDeckList();
  }

  /***************************************************************************
    函数名称：ResetToInitialDeck
    功    能：重置转为初始牌组。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 deck_->size、deck_->resize、RefreshGrid。
   ***************************************************************************/
  void ResetToInitialDeck() {
    *deck_ = initial_deck_;
    if (deck_->size() > static_cast<std::size_t>(kCustomDeckLimit)) {
      deck_->resize(static_cast<std::size_t>(kCustomDeckLimit));
    }
    RefreshGrid();
    RefreshDeckList();
  }

  /***************************************************************************
    函数名称：Close
    功    能：关闭自定义牌组构建器。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 on_close_、setVisible、runAction。
   ***************************************************************************/
  void Close() {
    if (closing_) {
      return;
    }
    closing_ = true;
    if (on_close_) {
      on_close_();
    }
    setVisible(false);
    runAction(Sequence::create(DelayTime::create(0.0f), RemoveSelf::create(),
                               nullptr));
  }

  /***************************************************************************
    类型名称：DeckRow
    功    能：表示自定义牌组中的一行卡牌。
    说    明：按牌面汇总副本数量，关联静态资料供展示。
   ***************************************************************************/
  struct DeckRow {
    cts::battle::DeckEntry entry;
    int count = 0;
    const cts::content::CardInfo* info = nullptr;
  };

  std::vector<cts::battle::DeckEntry>* deck_ = nullptr;
  std::vector<cts::battle::DeckEntry> initial_deck_;
  std::function<void()> on_close_;
  CardLibraryTab active_tab_ = CardLibraryTab::All;
  CardLibraryFilter filter_;
  int type_filter_index_ = 0;
  int rarity_filter_index_ = 0;
  bool add_upgraded_ = false;
  bool remove_mode_ = false;
  std::vector<const cts::content::CardInfo*> filtered_cards_;
  std::size_t card_page_ = 0;
  std::size_t card_page_count_ = 1;
  std::vector<CardView*> card_slots_;
  std::vector<Label*> card_badges_;
  std::vector<FlatButton*> tab_buttons_;
  std::vector<CardLibraryTab> tab_values_;
  FlatButton* type_button_ = nullptr;
  FlatButton* rarity_button_ = nullptr;
  FlatButton* form_button_ = nullptr;
  FlatButton* mode_button_ = nullptr;
  FlatButton* clear_button_ = nullptr;
  Label* empty_label_ = nullptr;
  FlatButton* prev_button_ = nullptr;
  FlatButton* next_button_ = nullptr;
  Label* page_label_ = nullptr;
  Label* deck_title_ = nullptr;
  std::vector<Label*> deck_row_labels_;
  std::vector<FlatButton*> deck_row_remove_;
  Label* deck_empty_ = nullptr;
  Label* deck_page_label_ = nullptr;
  FlatButton* deck_prev_ = nullptr;
  FlatButton* deck_next_ = nullptr;
  std::vector<DeckRow> deck_rows_;
  std::size_t deck_page_ = 0;
  std::size_t deck_page_count_ = 1;
  EventListenerKeyboard* keyboard_listener_ = nullptr;
  EventListenerMouse* mouse_listener_ = nullptr;
  bool closing_ = false;
};

}  // namespace

/***************************************************************************
  函数名称：CreateCustomDeckBuilder
  功    能：创建自定义牌组构建器。
  输入参数：deck：玩家永久牌组；initial_deck：初始牌组；on_close：关闭时调用的回调。
  返 回 值：创建的自定义牌组构建器节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Node* CreateCustomDeckBuilder(std::vector<cts::battle::DeckEntry>& deck,
                              std::vector<cts::battle::DeckEntry> initial_deck,
                              std::function<void()> on_close) {
  auto* builder = new (std::nothrow)
      CustomDeckBuilder(deck, std::move(initial_deck), std::move(on_close));
  if (builder != nullptr && builder->Init()) {
    builder->autorelease();
    return builder;
  }
  CC_SAFE_DELETE(builder);
  return nullptr;
}

}  // namespace cocosthespire
