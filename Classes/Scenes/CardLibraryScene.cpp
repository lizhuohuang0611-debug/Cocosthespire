#include "Scenes/Scenes.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Audio/MusicManager.h"
#include "Common/Constants.h"
#include "Common/GameTypes.h"
#include "Common/SceneRouter.h"
#include "Content/CardCatalog.h"
#include "Content/CardDescriptions.h"
#include "UI/CardLibraryData.h"
#include "UI/CardView.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr int kPageSize = 10;
constexpr int kColumns = 5;
constexpr float kGridX[kColumns] = {280.0f, 460.0f, 640.0f, 820.0f, 1000.0f};
constexpr float kGridY[2] = {420.0f, 190.0f};
constexpr float kDetailCardScale = 1.55f;
constexpr float kDetailBaseX = 250.0f;
constexpr float kDetailUpgradeX = 540.0f;
constexpr float kDetailTextX = 770.0f;
constexpr float kDetailTextWidth = 410.0f;

CardViewData MakeLibraryCardView(const cts::content::CardInfo& info, bool upgraded)
{
    if (CardLibraryCardIsPending(info))
    {
        CardViewData data = ToCardViewData(ToCardData(info, upgraded));
        data.name = std::string(info.name);
        data.description = cts::content::DescribeCard(info.id, upgraded);
        if (data.description.empty())
        {
            data.description = "暂无说明";
        }
        data.description += "\n（未实装：当前版本不可执行）";
        const std::optional<int> cost = upgraded ? info.upgradedCost : info.baseCost;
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

std::string LibraryDescription(const cts::content::CardInfo& info, bool upgraded)
{
    std::string text = cts::content::DescribeCard(info.id, upgraded);
    if (text.empty())
    {
        text = "暂无说明";
    }
    if (CardLibraryCardIsPending(info))
    {
        text += "\n（未实装：当前版本不可执行）";
    }
    return text;
}

void FitLabelWidth(Label* label, float width)
{
    if (label == nullptr)
    {
        return;
    }
    const Size size = label->getContentSize();
    if (size.width > width && width > 0.0f)
    {
        label->setScale(width / size.width);
    }
}

Rect CardRect(const CardView* card)
{
    const Vec2 position = card->getPosition();
    const float scale = card->getScale();
    const float width = kCardWidth * scale;
    const float height = kCardHeight * scale;
    return Rect(position.x - width * 0.5f, position.y - height * 0.5f, width, height);
}

const char* const kTypeLabels[] = {"全部", "攻击", "技能", "能力", "状态", "诅咒"};
const char* const kRarityLabels[] = {"全部", "基础", "普通", "罕见", "稀有", "先古", "特殊"};
const char* const kMultiplayerLabels[] = {"全部", "非联机", "仅联机"};

class CardLibraryLayer : public Layer
{
public:
    static CardLibraryLayer* Create(std::function<void()> on_close)
    {
        auto* layer = new (std::nothrow) CardLibraryLayer();
        if (layer != nullptr)
        {
            layer->on_close_ = std::move(on_close);
            if (layer->init())
            {
                layer->autorelease();
                return layer;
            }
            CC_SAFE_DELETE(layer);
        }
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
        BuildTopBar();
        BuildTabs();
        BuildFilters();
        BuildGrid();
        BuildPagination();
        BuildListeners();
        RebuildFilteredCards();
        return true;
    }

    void onExit() override
    {
        if (keyboard_listener_ != nullptr)
        {
            _eventDispatcher->removeEventListener(keyboard_listener_);
            keyboard_listener_ = nullptr;
        }
        if (mouse_listener_ != nullptr)
        {
            _eventDispatcher->removeEventListener(mouse_listener_);
            mouse_listener_ = nullptr;
        }
        Layer::onExit();
    }

private:
    void BuildTopBar()
    {
        auto* bar = DrawNode::create();
        bar->drawSolidRect(Vec2(0, 660), Vec2(kDesignWidth, kDesignHeight),
                           theme::ToColor4F(Color3B(16, 18, 26), 0.92f));
        bar->drawSegment(Vec2(0, 660), Vec2(kDesignWidth, 660), 1.0f,
                         theme::ToColor4F(Color3B(64, 70, 92)));
        addChild(bar, 0);

        auto* title = theme::MakeLabel("卡牌图鉴", 32.0f, theme::kGold);
        title->enableShadow(Color4B(0, 0, 0, 180), Size(2, -2));
        title->setPosition(kDesignWidth * 0.5f, 690.0f);
        addChild(title, 1);

        auto* back = FlatButton::Create("← 返回", Size(140, 44), [this]() { CloseLibrary(); });
        back->setPosition(90.0f, 690.0f);
        addChild(back, 1);

        CreateMusicToggleButton(this, Vec2(kDesignWidth - 132.0f, 690.0f));

        const std::size_t total = CardLibraryTotalCount();
        const std::size_t pending = CardLibraryPendingCount();
        auto* summary = theme::MakeLabel(
            "全目录 " + std::to_string(total) + " 张 · 未实装 " + std::to_string(pending) + " 张",
            14.0f, theme::kTextDim);
        summary->setPosition(900.0f, 690.0f);
        addChild(summary, 1);
    }

    void BuildTabs()
    {
        tab_values_ = CardLibraryTabs();
        const int count = static_cast<int>(tab_values_.size());
        for (int i = 0; i < count; ++i)
        {
            const CardLibraryTab tab = tab_values_[static_cast<std::size_t>(i)];
            const std::string text = CardLibraryTabName(tab) + " " +
                                     std::to_string(CardLibraryCount(tab));
            auto* button = FlatButton::Create(text, Size(180, 44), [this, tab]() { SetTab(tab); });
            button->SetFontSize(18.0f);
            button->setPosition(kDesignWidth * 0.5f + (i - (count - 1) * 0.5f) * 188.0f, 628.0f);
            addChild(button, 1);
            tab_buttons_.push_back(button);
        }
        RefreshTabButtons();
    }

    void BuildFilters()
    {
        type_button_ = FlatButton::Create("类型：全部", Size(220, 40),
                                          [this]() { CycleTypeFilter(); });
        type_button_->SetFontSize(16.0f);
        type_button_->setPosition(190.0f, 580.0f);
        addChild(type_button_, 1);

        rarity_button_ = FlatButton::Create("稀有度：全部", Size(220, 40),
                                            [this]() { CycleRarityFilter(); });
        rarity_button_->SetFontSize(16.0f);
        rarity_button_->setPosition(430.0f, 580.0f);
        addChild(rarity_button_, 1);

        multiplayer_button_ = FlatButton::Create("联机：全部", Size(220, 40),
                                                 [this]() { CycleMultiplayerFilter(); });
        multiplayer_button_->SetFontSize(16.0f);
        multiplayer_button_->setPosition(670.0f, 580.0f);
        addChild(multiplayer_button_, 1);

        clear_button_ = FlatButton::Create("清除筛选", Size(140, 40), [this]() { ClearFilters(); });
        clear_button_->SetFontSize(16.0f);
        clear_button_->setPosition(850.0f, 580.0f);
        addChild(clear_button_, 1);

        result_label_ = theme::MakeLabel("", 15.0f, theme::kTextDim);
        result_label_->setPosition(1040.0f, 580.0f);
        addChild(result_label_, 1);
        RefreshFilterButtons();
    }

    void BuildGrid()
    {
        for (int slot = 0; slot < kPageSize; ++slot)
        {
            const CardViewData placeholder;
            auto* card = CardView::Create(placeholder);
            if (card == nullptr)
            {
                card_slots_.push_back(nullptr);
                card_badges_.push_back(nullptr);
                continue;
            }
            const int row = slot / kColumns;
            const int column = slot % kColumns;
            card->setPosition(kGridX[column], kGridY[row]);
            card->setScale(1.0f);
            card->setVisible(false);
            addChild(card, 10);
            card_slots_.push_back(card);

            auto* badge = theme::MakeLabel("", 10.0f, theme::kGold);
            badge->setAnchorPoint(Vec2(1.0f, 0.5f));
            badge->setPosition(42.0f, 94.0f);
            badge->enableShadow(Color4B(0, 0, 0, 200), Size(1, -1));
            badge->setVisible(false);
            card->addChild(badge, 10);
            card_badges_.push_back(badge);

            auto* listener = EventListenerTouchOneByOne::create();
            listener->setSwallowTouches(true);
            listener->onTouchBegan = [this, slot](Touch* touch, Event*) {
                if (detail_panel_ != nullptr || slot >= static_cast<int>(card_slots_.size()))
                {
                    return false;
                }
                CardView* card = card_slots_[static_cast<std::size_t>(slot)];
                if (card == nullptr || !card->isVisible())
                {
                    return false;
                }
                const Vec2 point = card->getParent()->convertToNodeSpace(touch->getLocation());
                return CardRect(card).containsPoint(point);
            };
            listener->onTouchEnded = [this, slot](Touch* touch, Event*) {
                if (detail_panel_ != nullptr || slot >= static_cast<int>(card_slots_.size()))
                {
                    return;
                }
                CardView* card = card_slots_[static_cast<std::size_t>(slot)];
                if (card == nullptr || !card->isVisible())
                {
                    return;
                }
                const Vec2 point = card->getParent()->convertToNodeSpace(touch->getLocation());
                if (CardRect(card).containsPoint(point))
                {
                    OpenDetail(slot);
                }
            };
            card->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, card);
        }

        empty_label_ = theme::MakeWrappedLabel("没有符合条件的卡牌\n请调整或清除筛选", 22.0f, 520.0f,
                                               theme::kTextDim);
        empty_label_->setPosition(kDesignWidth * 0.5f, 300.0f);
        empty_label_->setVisible(false);
        addChild(empty_label_, 9);
    }

    void BuildPagination()
    {
        prev_button_ = FlatButton::Create("上一页", Size(140, 44), [this]() { ChangePage(-1); });
        prev_button_->setPosition(500.0f, 45.0f);
        addChild(prev_button_, 1);

        page_label_ = theme::MakeLabel("", 16.0f, theme::kTextDim);
        page_label_->setPosition(640.0f, 45.0f);
        addChild(page_label_, 1);

        next_button_ = FlatButton::Create("下一页", Size(140, 44), [this]() { ChangePage(1); });
        next_button_->setPosition(780.0f, 45.0f);
        addChild(next_button_, 1);

        auto* hint = theme::MakeLabel("点击卡牌查看详情 · 滚轮翻页 · ESC 返回", 13.0f,
                                      theme::kTextDim);
        hint->setAnchorPoint(Vec2(0.0f, 0.5f));
        hint->setPosition(40.0f, 18.0f);
        addChild(hint, 1);
    }

    void BuildListeners()
    {
        keyboard_listener_ = EventListenerKeyboard::create();
        keyboard_listener_->onKeyReleased = [this](EventKeyboard::KeyCode key, Event*) {
            if (key == EventKeyboard::KeyCode::KEY_ESCAPE)
            {
                if (detail_panel_ != nullptr)
                {
                    CloseDetail();
                }
                else
                {
                    CloseLibrary();
                }
                return;
            }
            if (detail_panel_ != nullptr)
            {
                return;
            }
            if (key == EventKeyboard::KeyCode::KEY_LEFT_ARROW)
            {
                ChangePage(-1);
            }
            else if (key == EventKeyboard::KeyCode::KEY_RIGHT_ARROW)
            {
                ChangePage(1);
            }
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboard_listener_, this);

        mouse_listener_ = EventListenerMouse::create();
        mouse_listener_->onMouseScroll = [this](Event* event) {
            if (detail_panel_ != nullptr)
            {
                return;
            }
            auto* mouse = dynamic_cast<EventMouse*>(event);
            if (mouse == nullptr)
            {
                return;
            }
            if (mouse->getScrollY() > 0.0f)
            {
                ChangePage(-1);
            }
            else if (mouse->getScrollY() < 0.0f)
            {
                ChangePage(1);
            }
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse_listener_, this);
    }

    void RefreshTabButtons()
    {
        for (std::size_t i = 0; i < tab_buttons_.size() && i < tab_values_.size(); ++i)
        {
            FlatButton* button = tab_buttons_[i];
            if (button == nullptr)
            {
                continue;
            }
            const CardLibraryTab tab = tab_values_[i];
            button->SetText(CardLibraryTabName(tab) + " " + std::to_string(CardLibraryCount(tab)));
            button->SetAccent(tab == active_tab_);
        }
    }

    void RefreshFilterButtons()
    {
        if (type_button_ != nullptr)
        {
            type_button_->SetText(std::string("类型：") + kTypeLabels[type_filter_index_]);
        }
        if (rarity_button_ != nullptr)
        {
            rarity_button_->SetText(std::string("稀有度：") + kRarityLabels[rarity_filter_index_]);
        }
        if (multiplayer_button_ != nullptr)
        {
            multiplayer_button_->SetText(std::string("联机：") +
                                         kMultiplayerLabels[multiplayer_filter_index_]);
        }
    }

    void ApplyFilters()
    {
        filter_ = CardLibraryFilter{};
        if (type_filter_index_ > 0)
        {
            filter_.kind = static_cast<cts::content::CardKind>(type_filter_index_ - 1);
        }
        if (rarity_filter_index_ > 0)
        {
            filter_.rarity = static_cast<cts::content::Rarity>(rarity_filter_index_ - 1);
        }
        if (multiplayer_filter_index_ == 1)
        {
            filter_.multiplayer_only = false;
        }
        else if (multiplayer_filter_index_ == 2)
        {
            filter_.multiplayer_only = true;
        }
        page_ = 0;
        RefreshFilterButtons();
        RebuildFilteredCards();
    }

    void RebuildFilteredCards()
    {
        filtered_cards_ = CardLibraryCards(active_tab_, filter_);
        page_count_ = std::max<std::size_t>(
            1, (filtered_cards_.size() + static_cast<std::size_t>(kPageSize) - 1) /
                   static_cast<std::size_t>(kPageSize));
        if (page_ >= page_count_)
        {
            page_ = page_count_ - 1;
        }
        RefreshPage();
    }

    void RefreshPage()
    {
        const std::size_t start = page_ * static_cast<std::size_t>(kPageSize);
        for (int slot = 0; slot < kPageSize; ++slot)
        {
            if (slot >= static_cast<int>(card_slots_.size()))
            {
                break;
            }
            CardView* card = card_slots_[static_cast<std::size_t>(slot)];
            if (card == nullptr)
            {
                continue;
            }
            const std::size_t index = start + static_cast<std::size_t>(slot);
            const bool has_card = index < filtered_cards_.size();
            card->setVisible(has_card);
            Label* badge = slot < static_cast<int>(card_badges_.size())
                               ? card_badges_[static_cast<std::size_t>(slot)]
                               : nullptr;
            if (!has_card)
            {
                if (badge != nullptr)
                {
                    badge->setVisible(false);
                }
                continue;
            }
            const cts::content::CardInfo& info = *filtered_cards_[index];
            card->SetData(MakeLibraryCardView(info, false));
            if (badge != nullptr)
            {
                const bool pending = CardLibraryCardIsPending(info);
                std::string text;
                if (pending && info.multiplayerOnly)
                {
                    text = "联机 · 未实装";
                }
                else if (pending)
                {
                    text = "未实装";
                }
                else if (info.multiplayerOnly)
                {
                    text = "联机";
                }
                badge->setString(text);
                badge->setColor(pending ? Color3B(255, 190, 120) : Color3B(150, 210, 255));
                badge->setVisible(!text.empty());
            }
        }
        if (empty_label_ != nullptr)
        {
            empty_label_->setVisible(filtered_cards_.empty());
        }
        if (page_label_ != nullptr)
        {
            page_label_->setString(
                "第 " + std::to_string(page_ + 1) + " / " + std::to_string(page_count_) +
                " 页 · 共 " + std::to_string(filtered_cards_.size()) + " 张");
        }
        if (prev_button_ != nullptr)
        {
            prev_button_->SetEnabled(page_ > 0);
        }
        if (next_button_ != nullptr)
        {
            next_button_->SetEnabled(page_ + 1 < page_count_);
        }
        if (result_label_ != nullptr)
        {
            result_label_->setString("当前显示 " + std::to_string(filtered_cards_.size()) + " 张");
        }
    }

    void SetTab(CardLibraryTab tab)
    {
        if (active_tab_ == tab)
        {
            return;
        }
        active_tab_ = tab;
        page_ = 0;
        RefreshTabButtons();
        RebuildFilteredCards();
    }

    void CycleTypeFilter()
    {
        type_filter_index_ = (type_filter_index_ + 1) % 6;
        ApplyFilters();
    }

    void CycleRarityFilter()
    {
        rarity_filter_index_ = (rarity_filter_index_ + 1) % 7;
        ApplyFilters();
    }

    void CycleMultiplayerFilter()
    {
        multiplayer_filter_index_ = (multiplayer_filter_index_ + 1) % 3;
        ApplyFilters();
    }

    void ClearFilters()
    {
        type_filter_index_ = 0;
        rarity_filter_index_ = 0;
        multiplayer_filter_index_ = 0;
        ApplyFilters();
    }

    void ChangePage(int delta)
    {
        if (detail_panel_ != nullptr)
        {
            return;
        }
        const long next = static_cast<long>(page_) + delta;
        if (next < 0 || next >= static_cast<long>(page_count_))
        {
            return;
        }
        page_ = static_cast<std::size_t>(next);
        RefreshPage();
    }

    const cts::content::CardInfo* CardAtSlot(int slot) const
    {
        if (slot < 0)
        {
            return nullptr;
        }
        const std::size_t index = page_ * static_cast<std::size_t>(kPageSize) +
                                  static_cast<std::size_t>(slot);
        if (index >= filtered_cards_.size())
        {
            return nullptr;
        }
        return filtered_cards_[index];
    }

    void OpenDetail(int slot)
    {
        const cts::content::CardInfo* info = CardAtSlot(slot);
        if (info == nullptr)
        {
            return;
        }
        CloseDetail();
        detail_panel_ = Node::create();
        detail_panel_->setLocalZOrder(5000);
        addChild(detail_panel_);

        auto* veil = DrawNode::create();
        veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.72f));
        detail_panel_->addChild(veil);
        auto* swallow = EventListenerTouchOneByOne::create();
        swallow->setSwallowTouches(true);
        swallow->onTouchBegan = [](Touch*, Event*) { return true; };
        veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

        const Rect panel_rect(50.0f, 50.0f, 1180.0f, 620.0f);
        auto* panel = DrawNode::create();
        theme::DrawPanel(panel, panel_rect, 14.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                         theme::ToColor4F(theme::kGold, 0.55f));
        detail_panel_->addChild(panel, 1);

        auto* title = theme::MakeLabel("卡牌详情", 26.0f, theme::kGold);
        title->setPosition(panel_rect.getMidX(), 642.0f);
        detail_panel_->addChild(title, 3);

        const bool pending = CardLibraryCardIsPending(*info);
        const cts::content::CardInfo* upgrade_info = nullptr;
        bool upgrade_form = false;
        bool upgrade_is_special = false;
        bool has_upgrade = false;
        if (!pending)
        {
            const std::optional<cts::battle::DeckEntry> next =
                cts::content::NextCardUpgrade({info->id, false});
            if (next.has_value())
            {
                upgrade_info = cts::content::FindCardInfo(next->definition);
                if (upgrade_info != nullptr)
                {
                    upgrade_form = next->upgraded;
                    upgrade_is_special = upgrade_info->id != info->id;
                    has_upgrade = true;
                }
            }
        }

        auto* base_card = CardView::Create(MakeLibraryCardView(*info, false));
        if (base_card != nullptr)
        {
            base_card->setScale(kDetailCardScale);
            base_card->setPosition(kDetailBaseX, 360.0f);
            detail_panel_->addChild(base_card, 2);
        }
        auto* base_title = theme::MakeLabel(pending ? "当前 · 未实装" : "当前", 18.0f, theme::kGold);
        base_title->setPosition(kDetailBaseX, 558.0f);
        detail_panel_->addChild(base_title, 3);

        auto* upgrade_title = theme::MakeLabel("升级后", 18.0f, theme::kGold);
        upgrade_title->setPosition(kDetailUpgradeX, 558.0f);
        detail_panel_->addChild(upgrade_title, 3);

        if (has_upgrade)
        {
            auto* upgrade_card = CardView::Create(MakeLibraryCardView(*upgrade_info, upgrade_form));
            if (upgrade_card != nullptr)
            {
                upgrade_card->setScale(kDetailCardScale);
                upgrade_card->setPosition(kDetailUpgradeX, 360.0f);
                detail_panel_->addChild(upgrade_card, 2);
            }
            if (upgrade_is_special)
            {
                auto* note = theme::MakeLabel("变为【" + std::string(upgrade_info->name) + "】",
                                              13.0f, theme::kTextDim);
                note->setPosition(kDetailUpgradeX, 534.0f);
                detail_panel_->addChild(note, 3);
            }
        }
        else
        {
            auto* placeholder = DrawNode::create();
            theme::DrawPanel(placeholder,
                             Rect(kDetailUpgradeX - kCardWidth * kDetailCardScale * 0.5f,
                                  360.0f - kCardHeight * kDetailCardScale * 0.5f,
                                  kCardWidth * kDetailCardScale,
                                  kCardHeight * kDetailCardScale),
                             10.0f, theme::kPanelFillLight, theme::kPanelBorder);
            detail_panel_->addChild(placeholder, 2);
            auto* note = theme::MakeWrappedLabel(
                pending ? "未实装\n暂不可预览升级" : "这张牌没有升级形态", 16.0f, 190.0f,
                theme::kTextDim);
            note->setAnchorPoint(Vec2(0.5f, 0.5f));
            note->setPosition(kDetailUpgradeX, 360.0f);
            detail_panel_->addChild(note, 3);
        }

        const std::string base_cost = CardLibraryCostText(*info, false);
        std::string upgrade_cost;
        if (has_upgrade)
        {
            upgrade_cost = CardLibraryCostText(*upgrade_info, upgrade_form);
        }
        else if (pending && info->upgradedCost.has_value())
        {
            upgrade_cost = CardLibraryCostText(*info, true);
        }
        std::string cost_line = "费用：" + base_cost;
        if (!upgrade_cost.empty())
        {
            cost_line += "　升级：" + upgrade_cost;
        }
        const std::string type_line =
            "类型：" + CardLibraryTypeName(info->kind) + "　稀有度：" +
            CardLibraryRarityName(info->rarity);
        const std::string pool_line =
            "所属：" + CardLibraryPoolName(info->pool) + "　联机专属：" +
            (info->multiplayerOnly ? "是" : "否");
        std::string status_line = "状态：";
        if (pending)
        {
            status_line += "未实装（当前版本不可执行）";
        }
        else if (info->playable && info->playable->base.unplayable)
        {
            status_line += "不可打出";
        }
        else
        {
            status_line += "已实装";
        }

        float y = 566.0f;
        auto* name_label = theme::MakeLabel(std::string(info->name), 26.0f, theme::kGold);
        name_label->setAnchorPoint(Vec2(0.0f, 0.5f));
        name_label->setPosition(kDetailTextX, y);
        FitLabelWidth(name_label, kDetailTextWidth);
        detail_panel_->addChild(name_label, 3);
        y -= 42.0f;

        const auto add_meta = [&](const std::string& text) {
            auto* label = theme::MakeLabel(text, 16.0f);
            label->setAnchorPoint(Vec2(0.0f, 0.5f));
            label->setPosition(kDetailTextX, y);
            FitLabelWidth(label, kDetailTextWidth);
            detail_panel_->addChild(label, 3);
            y -= 28.0f;
        };
        add_meta(cost_line);
        add_meta(type_line);
        add_meta(pool_line);
        add_meta(status_line);
        y -= 8.0f;

        auto* base_effect_title = theme::MakeLabel("当前效果", 17.0f, theme::kGold);
        base_effect_title->setAnchorPoint(Vec2(0.0f, 0.5f));
        base_effect_title->setPosition(kDetailTextX, y);
        detail_panel_->addChild(base_effect_title, 3);
        y -= 24.0f;
        auto* base_description = theme::MakeWrappedLabel(LibraryDescription(*info, false), 14.0f,
                                                         kDetailTextWidth);
        base_description->setAnchorPoint(Vec2(0.0f, 1.0f));
        base_description->setPosition(kDetailTextX, y);
        float base_height = base_description->getContentSize().height;
        const float base_max = 110.0f;
        if (base_height > base_max)
        {
            base_description->setScale(base_max / base_height);
            base_height = base_max;
        }
        detail_panel_->addChild(base_description, 3);
        y -= base_height + 18.0f;

        auto* upgrade_effect_title = theme::MakeLabel("升级后效果", 17.0f, theme::kGold);
        upgrade_effect_title->setAnchorPoint(Vec2(0.0f, 0.5f));
        upgrade_effect_title->setPosition(kDetailTextX, y);
        detail_panel_->addChild(upgrade_effect_title, 3);
        y -= 24.0f;
        if (has_upgrade)
        {
            std::string description = LibraryDescription(*upgrade_info, upgrade_form);
            if (upgrade_is_special)
            {
                description = "变为【" + std::string(upgrade_info->name) + "】：\n" + description;
            }
            auto* label = theme::MakeWrappedLabel(description, 14.0f, kDetailTextWidth);
            label->setAnchorPoint(Vec2(0.0f, 1.0f));
            label->setPosition(kDetailTextX, y);
            float height = label->getContentSize().height;
            const float max_height = std::max(40.0f, std::min(110.0f, y - 150.0f));
            if (height > max_height)
            {
                label->setScale(max_height / height);
            }
            detail_panel_->addChild(label, 3);
        }
        else
        {
            auto* note = theme::MakeWrappedLabel(
                pending ? "未实装，暂不可预览升级。" : "这张牌没有升级形态。", 14.0f,
                kDetailTextWidth, theme::kTextDim);
            note->setAnchorPoint(Vec2(0.0f, 1.0f));
            note->setPosition(kDetailTextX, y);
            detail_panel_->addChild(note, 3);
        }

        auto* hint = theme::MakeLabel("按 ESC 或点击关闭返回图鉴", 13.0f, theme::kTextDim);
        hint->setAnchorPoint(Vec2(0.0f, 0.5f));
        hint->setPosition(70.0f, 90.0f);
        detail_panel_->addChild(hint, 3);

        auto* close = FlatButton::Create("关闭", Size(120, 44), [this]() { CloseDetail(); });
        close->setPosition(1150.0f, 90.0f);
        detail_panel_->addChild(close, 4);
    }

    void CloseDetail()
    {
        if (detail_panel_ == nullptr)
        {
            return;
        }
        // 关闭按钮本身属于详情层，不能在它的点击回调里立刻销毁整棵子树。
        Node* panel = detail_panel_;
        detail_panel_ = nullptr;
        panel->setVisible(false);
        panel->runAction(Sequence::create(DelayTime::create(0.0f), RemoveSelf::create(), nullptr));
    }

    void CloseLibrary()
    {
        if (closing_)
        {
            return;
        }
        closing_ = true;
        if (on_close_)
        {
            on_close_();
        }
    }

    std::function<void()> on_close_;
    CardLibraryTab active_tab_ = CardLibraryTab::All;
    CardLibraryFilter filter_;
    int type_filter_index_ = 0;
    int rarity_filter_index_ = 0;
    int multiplayer_filter_index_ = 0;
    std::vector<const cts::content::CardInfo*> filtered_cards_;
    std::size_t page_ = 0;
    std::size_t page_count_ = 1;
    std::vector<CardView*> card_slots_;
    std::vector<Label*> card_badges_;
    std::vector<FlatButton*> tab_buttons_;
    std::vector<CardLibraryTab> tab_values_;
    FlatButton* type_button_ = nullptr;
    FlatButton* rarity_button_ = nullptr;
    FlatButton* multiplayer_button_ = nullptr;
    FlatButton* clear_button_ = nullptr;
    Label* result_label_ = nullptr;
    Label* page_label_ = nullptr;
    Label* empty_label_ = nullptr;
    FlatButton* prev_button_ = nullptr;
    FlatButton* next_button_ = nullptr;
    Node* detail_panel_ = nullptr;
    EventListenerKeyboard* keyboard_listener_ = nullptr;
    EventListenerMouse* mouse_listener_ = nullptr;
    bool closing_ = false;
};

}  // namespace

Scene* CreateCardLibraryScene(std::function<void()> on_close)
{
    if (!on_close)
    {
        on_close = []() { SceneRouter::GoToMainMenu(); };
    }
    auto* scene = Scene::create();
    if (auto* layer = CardLibraryLayer::Create(std::move(on_close)))
    {
        scene->addChild(layer);
    }
    return scene;
}

}  // namespace cocosthespire
