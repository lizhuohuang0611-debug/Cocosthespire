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
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kPanelWidth = 380.0f;
constexpr float kPanelHeight = 460.0f;

unsigned MakeRunSeed()
{
    std::random_device device;
    const std::uint64_t now = static_cast<std::uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
    const std::uint64_t mixed = now ^ (static_cast<std::uint64_t>(device()) << 32) ^
                                (static_cast<std::uint64_t>(device()) << 1);
    return static_cast<unsigned>(mixed);
}

std::string BuildDeckSummary(const std::vector<CardData>& deck)
{
    std::vector<std::pair<std::string, int>> counts;
    for (const auto& card : deck)
    {
        const std::string name = card.name + (card.upgraded ? "+" : "");
        bool found = false;
        for (auto& entry : counts)
        {
            if (entry.first == name)
            {
                ++entry.second;
                found = true;
                break;
            }
        }
        if (!found)
        {
            counts.emplace_back(name, 1);
        }
    }
    std::string summary = "初始牌组（" + std::to_string(deck.size()) + " 张）\n";
    for (size_t i = 0; i < counts.size(); ++i)
    {
        summary += counts[i].first + " ×" + std::to_string(counts[i].second);
        summary += (i % 2 == 1) ? "\n" : "   ";
    }
    return summary;
}

class CharacterPanel : public Node
{
public:
    static CharacterPanel* Create(const CharacterData& data, const std::function<void()>& on_select)
    {
        auto* panel = new (std::nothrow) CharacterPanel();
        if (panel != nullptr && panel->Init(data, on_select))
        {
            panel->autorelease();
            return panel;
        }
        CC_SAFE_DELETE(panel);
        return nullptr;
    }

    void SetSelected(bool selected)
    {
        selected_ = selected;
        Redraw();
    }

    const CharacterData& data() const
    {
        return data_;
    }

private:
    bool Init(const CharacterData& data, const std::function<void()>& on_select)
    {
        if (!Node::init())
        {
            return false;
        }
        data_ = data;
        on_select_ = on_select;
        setContentSize(Size(kPanelWidth, kPanelHeight));

        background_ = DrawNode::create();
        addChild(background_, -1);

        auto* portrait = DrawNode::create();
        portrait->drawSolidCircle(Vec2(0, 128), 58.0f, 0, 40,
                                  theme::ToColor4F(theme::CardColor(CardType::kPower), 0.85f));
        portrait->drawCircle(Vec2(0, 128), 58.0f, 0, 40, false,
                             theme::ToColor4F(theme::kGold, 0.55f));
        portrait->drawSolidCircle(Vec2(0, 150), 22.0f, 0, 24,
                                  theme::ToColor4F(Color3B(226, 232, 245), 0.85f));
        portrait->drawSolidCircle(Vec2(0, 96), 34.0f, 0, 28,
                                  theme::ToColor4F(Color3B(226, 232, 245), 0.7f));
        addChild(portrait);

        auto* name = theme::MakeLabel(data.name, 28.0f);
        name->setPosition(0, 44);
        addChild(name);

        auto* title = theme::MakeLabel(data.title, 14.0f, theme::kTextDim);
        title->setPosition(0, 16);
        addChild(title);

        auto* hp = theme::MakeLabel("生命上限 " + std::to_string(data.max_hp), 17.0f, theme::kHp);
        hp->setPosition(0, -12);
        addChild(hp);

        auto* relic = theme::MakeLabel("初始遗物：" + data.starting_relic, 14.0f, theme::kGold);
        relic->setPosition(0, -38);
        addChild(relic);

        const std::string relic_text = RelicDescription(data.starting_relic);
        auto* relic_desc = theme::MakeWrappedLabel(
            relic_text.empty() ? "（暂无说明）" : relic_text, 12.0f, 310.0f, theme::kTextDim);
        relic_desc->setPosition(0, -54);
        addChild(relic_desc);

        auto* mechanic = theme::MakeWrappedLabel(
            "角色特色：" + data.mechanic, 13.0f, 310.0f, Color3B(178, 184, 200));
        mechanic->setPosition(0, -96);
        addChild(mechanic);

        auto* deck = theme::MakeWrappedLabel(BuildDeckSummary(data.starting_deck), 13.0f, 310.0f,
                                             theme::kTextDim);
        deck->setPosition(0, -148);
        addChild(deck);

        auto* listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);
        listener->onTouchBegan = [this](Touch* touch, Event*) {
            return local_rect_.containsPoint(convertToNodeSpace(touch->getLocation()));
        };
        listener->onTouchEnded = [this](Touch* touch, Event*) {
            if (local_rect_.containsPoint(convertToNodeSpace(touch->getLocation())) && on_select_)
            {
                on_select_();
            }
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, this);

        Redraw();
        return true;
    }

    void Redraw()
    {
        background_->clear();
        const Rect rect(-kPanelWidth * 0.5f, -kPanelHeight * 0.5f, kPanelWidth, kPanelHeight);
        theme::DrawPanel(background_, rect, 14.0f,
                         theme::ToColor4F(selected_ ? Color3B(34, 39, 54) : Color3B(26, 29, 40)),
                         theme::ToColor4F(selected_ ? theme::kGold : Color3B(64, 70, 92)));
        if (selected_)
        {
            Rect inner(rect.origin.x + 6, rect.origin.y + 6, rect.size.width - 12,
                       rect.size.height - 12);
            theme::StrokeRoundRect(background_, inner, 10.0f, theme::ToColor4F(theme::kGold, 0.35f),
                                   1.0f);
        }
    }

    CharacterData data_;
    std::function<void()> on_select_;
    DrawNode* background_ = nullptr;
    Rect local_rect_ = Rect(-kPanelWidth * 0.5f, -kPanelHeight * 0.5f, kPanelWidth, kPanelHeight);
    bool selected_ = false;
};

class CharacterSelectLayer : public Layer
{
public:
    static CharacterSelectLayer* Create()
    {
        auto* layer = new (std::nothrow) CharacterSelectLayer();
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

        auto* title = theme::MakeLabel("选择你的角色", 36.0f);
        title->setPosition(kDesignWidth * 0.5f, 636.0f);
        addChild(title);

        auto* hint =
            theme::MakeLabel("三名角色拥有不同的初始牌组与专属机制，策略差异明显。", 15.0f,
                             theme::kTextDim);
        hint->setPosition(kDesignWidth * 0.5f, 600.0f);
        addChild(hint);

        auto* back = FlatButton::Create("← 返回", Size(120, 44), [this]() {
            if (!run_started_) SceneRouter::GoToMainMenu();
        });
        back->setPosition(90.0f, 660.0f);
        addChild(back);
        CreateMusicToggleButton(this, Vec2(kDesignWidth - 132.0f, 660.0f));

        const auto& heroes = cts::content::Characters();
        for (size_t i = 0; i < heroes.size(); ++i)
        {
            const CharacterData data =
                GameSession::BuildCharacterData(static_cast<std::uint32_t>(heroes[i].id));
            auto* panel = CharacterPanel::Create(data, [this, i]() { Select(i); });
            panel->setPosition(kDesignWidth * 0.5f +
                                   (static_cast<float>(i) - 1.0f) * 400.0f,
                               350.0f);
            addChild(panel);
            panels_.push_back(panel);
        }

        start_button_ = FlatButton::Create("开始冒险", Size(300, 60), [this]() { StartRun(); });
        start_button_->SetAccent(true);
        start_button_->SetEnabled(false);
        start_button_->SetOnDisabledClick([this]() { Toast::Show(this, "请先选择一名角色"); });
        start_button_->setPosition(kDesignWidth * 0.5f, 78.0f);
        addChild(start_button_);

        // 本局种子：默认随机，可重掷或手动输入；开始冒险与先古抽取都使用这里显示的种子。
        run_seed_ = MakeRunSeed();
        seed_box_ = DrawNode::create();
        addChild(seed_box_, 20);
        seed_label_ = theme::MakeLabel("", 15.0f, theme::kGold);
        seed_label_->setAnchorPoint(Vec2(0, 0.5f));
        seed_label_->setPosition(54.0f, 72.0f);
        addChild(seed_label_, 21);

        auto* seed_touch = EventListenerTouchOneByOne::create();
        seed_touch->setSwallowTouches(true);
        seed_touch->onTouchBegan = [this](Touch* touch, Event*) {
            if (ancient_modal_ != nullptr)
            {
                return false;
            }
            return Rect(40.0f, 56.0f, 380.0f, 32.0f).containsPoint(touch->getLocation());
        };
        seed_touch->onTouchEnded = [this](Touch*, Event*) {
            if (ancient_modal_ != nullptr)
            {
                return;
            }
            seed_input_active_ = true;
            seed_input_text_.clear();
            RefreshSeedLabel();
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(seed_touch, seed_box_);

        auto* reroll = FlatButton::Create("随机种子", Size(130, 40), [this]() {
            if (ancient_modal_ != nullptr)
            {
                return;
            }
            seed_input_active_ = false;
            seed_input_text_.clear();
            run_seed_ = MakeRunSeed();
            RefreshSeedLabel();
        });
        reroll->setPosition(240.0f, 36.0f);
        addChild(reroll);

        seed_input_button_ = FlatButton::Create("输入种子", Size(130, 40), [this]() {
            if (ancient_modal_ != nullptr)
            {
                return;
            }
            if (seed_input_active_)
            {
                ConfirmSeedInput();
                return;
            }
            seed_input_active_ = true;
            seed_input_text_.clear();
            RefreshSeedLabel();
        });
        seed_input_button_->setPosition(370.0f, 36.0f);
        addChild(seed_input_button_);

        auto* keyboard = EventListenerKeyboard::create();
        keyboard->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
            OnSeedKeyPressed(code);
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);
        RefreshSeedLabel();
        return true;
    }

private:
    void Select(size_t index)
    {
        selected_ = index;
        for (size_t i = 0; i < panels_.size(); ++i)
        {
            panels_[i]->SetSelected(i == index);
        }
        start_button_->SetEnabled(true);
    }

    void StartRun()
    {
        if (run_started_ || selected_ >= panels_.size())
        {
            return;
        }
        if (seed_input_active_)
        {
            ConfirmSeedInput();
            if (seed_input_active_)
            {
                return;
            }
        }
        selected_character_ = panels_[selected_]->data();
        random_ = std::make_unique<UiRandom>(run_seed_);
        const auto* hero = cts::content::FindCharacterInfo(
            static_cast<cts::battle::CharacterDefinitionId>(selected_character_.definition_id));
        if (hero == nullptr)
        {
            Toast::Show(this, "角色资料不可用");
            return;
        }
        ancient_offer_ = cts::content::AncientOffer::DrawPlayable(hero->pool, false, *random_);
        if (!ancient_offer_)
        {
            // 先古抽取失败不阻断开局：由 B 的默认开局资源直接开始。
            GameSession::Get().StartNewRun(selected_character_, run_seed_, std::nullopt);
            if (GameSession::Get().HasRun())
            {
                run_started_ = true;
                SceneRouter::GoToMap();
            }
            else
            {
                Toast::Show(this, "冒险初始化失败");
            }
            return;
        }
        ShowAncientModal();
    }

    void RefreshSeedLabel()
    {
        if (seed_label_ == nullptr)
        {
            return;
        }
        if (seed_box_ != nullptr)
        {
            seed_box_->clear();
            const Rect rect(40.0f, 56.0f, 380.0f, 32.0f);
            theme::DrawPanel(seed_box_, rect, 6.0f,
                             theme::ToColor4F(Color3B(26, 29, 40), 0.96f),
                             theme::ToColor4F(seed_input_active_ ? theme::kGold
                                                                 : Color3B(70, 76, 94),
                                              0.9f));
        }
        if (seed_input_active_)
        {
            const std::string content =
                seed_input_text_.empty() ? std::string("请输入 1～10 位数字")
                                         : seed_input_text_ + "|";
            seed_label_->setString("输入种子：" + content);
            theme::SetLabelColor(seed_label_, theme::kText);
        }
        else
        {
            seed_label_->setString("本局种子：" + std::to_string(run_seed_));
            theme::SetLabelColor(seed_label_, theme::kGold);
        }
        if (seed_input_button_ != nullptr)
        {
            seed_input_button_->SetText(seed_input_active_ ? "确认种子" : "输入种子");
        }
    }

    void ConfirmSeedInput()
    {
        if (seed_input_text_.empty())
        {
            Toast::Show(this, "请输入 1～10 位数字种子");
            return;
        }
        try
        {
            const unsigned long long value = std::stoull(seed_input_text_);
            if (value > 0xFFFFFFFFULL)
            {
                Toast::Show(this, "种子不能超过 4294967295");
                return;
            }
            run_seed_ = static_cast<unsigned>(value);
        }
        catch (...)
        {
            Toast::Show(this, "种子格式错误");
            return;
        }
        seed_input_active_ = false;
        seed_input_text_.clear();
        RefreshSeedLabel();
        Toast::Show(this, "已设置种子：" + std::to_string(run_seed_));
    }

    void OnSeedKeyPressed(EventKeyboard::KeyCode code)
    {
        if (!seed_input_active_ || ancient_modal_ != nullptr)
        {
            return;
        }
        char ch = '\0';
        switch (code)
        {
            case EventKeyboard::KeyCode::KEY_0: ch = '0'; break;
            case EventKeyboard::KeyCode::KEY_1: ch = '1'; break;
            case EventKeyboard::KeyCode::KEY_2: ch = '2'; break;
            case EventKeyboard::KeyCode::KEY_3: ch = '3'; break;
            case EventKeyboard::KeyCode::KEY_4: ch = '4'; break;
            case EventKeyboard::KeyCode::KEY_5: ch = '5'; break;
            case EventKeyboard::KeyCode::KEY_6: ch = '6'; break;
            case EventKeyboard::KeyCode::KEY_7: ch = '7'; break;
            case EventKeyboard::KeyCode::KEY_8: ch = '8'; break;
            case EventKeyboard::KeyCode::KEY_9: ch = '9'; break;
            case EventKeyboard::KeyCode::KEY_BACKSPACE:
                if (!seed_input_text_.empty())
                {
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
        if (ch != '\0' && seed_input_text_.size() < 10)
        {
            seed_input_text_.push_back(ch);
            RefreshSeedLabel();
        }
    }

    void CloseAncientModal()
    {
        if (ancient_modal_ != nullptr)
        {
            // The old button may still be running its touch callback.
            ancient_modal_->setVisible(false);
            ancient_modal_->runAction(RemoveSelf::create());
            ancient_modal_ = nullptr;
        }
    }

    Node* CreateModal(const std::string& title, float width, float height,
                      const std::string& hint)
    {
        CloseAncientModal();
        auto* modal = Node::create();
        modal->setLocalZOrder(100);
        addChild(modal);
        ancient_modal_ = modal;

        auto* veil = DrawNode::create();
        veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.6f));
        modal->addChild(veil);
        auto* swallow = EventListenerTouchOneByOne::create();
        swallow->setSwallowTouches(true);
        swallow->onTouchBegan = [modal](Touch*, Event*) { return modal->isVisible(); };
        veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

        const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                        kDesignHeight * 0.5f - height * 0.5f, width, height);
        auto* panel = DrawNode::create();
        theme::DrawPanel(panel, rect, 12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                         theme::ToColor4F(theme::kGold, 0.6f));
        modal->addChild(panel);

        auto* title_label = theme::MakeLabel(title, 24.0f);
        title_label->setPosition(rect.getMidX(), rect.getMaxY() - 40.0f);
        modal->addChild(title_label);
        if (!hint.empty())
        {
            auto* hint_label =
                theme::MakeWrappedLabel(hint, 13.0f, width - 60.0f, theme::kTextDim);
            hint_label->setAnchorPoint(Vec2(0.5f, 1.0f));
            hint_label->setPosition(rect.getMidX(), rect.getMaxY() - 64.0f);
            modal->addChild(hint_label);
        }
        return modal;
    }

    void ShowAncientModal()
    {
        if (!ancient_offer_.has_value())
        {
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
        for (int i = 0; i < 3; ++i)
        {
            const auto& candidate = preview.candidates[static_cast<std::size_t>(i)];
            const float y = rect.getMaxY() - 136.0f - i * 98.0f;
            auto* button =
                FlatButton::Create(std::string(candidate.name), Size(520, 48),
                                   [this, i]() { BeginAncientChoice(i); });
            button->SetAccent(i == 0);
            button->setPosition(rect.getMidX(), y);
            modal->addChild(button);

            auto* effect = theme::MakeWrappedLabel(std::string(candidate.effect), 13.0f,
                                                   width - 80.0f, theme::kTextDim);
            effect->setPosition(rect.getMidX(), y - 32.0f);
            modal->addChild(effect);
        }

        auto* tip = theme::MakeLabel("点击选择后继续下一步", 13.0f, theme::kTextDim);
        tip->setPosition(rect.getMidX(), rect.origin.y + 28.0f);
        modal->addChild(tip);
    }

    void BeginAncientChoice(int index)
    {
        if (!ancient_offer_ || index < 0 || index >= 3)
        {
            return;
        }
        pending_ancient_ = index;
        selected_starters_.clear();
        selected_picks_.clear();
        starter_page_ = 0;
        const auto& candidate =
            ancient_offer_->preview().candidates[static_cast<std::size_t>(index)];
        if (candidate.starterCount > 0)
        {
            ShowStarterSelection();
            return;
        }
        ContinueAfterStarters();
    }

    void ContinueAfterStarters()
    {
        if (!ancient_offer_ || pending_ancient_ < 0)
        {
            return;
        }
        const auto& preview = ancient_offer_->preview();
        if (pending_ancient_ == 0 && !preview.groups.empty())
        {
            selected_picks_.assign(preview.groups.size(), std::nullopt);
            ShowPickGroup(0);
            return;
        }
        ConfirmAncient();
    }

    void ShowStarterSelection()
    {
        if (!ancient_offer_ || pending_ancient_ < 0)
        {
            return;
        }
        const auto& candidate =
            ancient_offer_->preview().candidates[static_cast<std::size_t>(pending_ancient_)];
        const int required = static_cast<int>(candidate.starterCount);
        const auto& deck = selected_character_.starting_deck;
        const bool revision = candidate.id == cts::content::ancient::B05;

        std::string title = "选择初始牌";
        std::string hint = "已选 " + std::to_string(selected_starters_.size()) + " / " +
                           std::to_string(required) + " 张";
        if (revision)
        {
            if (selected_starters_.empty())
            {
                title = "修订稿：选择要删除的牌";
                hint = "点击一张初始牌作为删除目标。";
            }
            else if (selected_starters_.size() == 1)
            {
                title = "修订稿：选择要变化的牌";
                hint = "已选删除：" + deck[selected_starters_[0]].name +
                       "；再选择一张不同的牌作为变化目标。";
            }
            else
            {
                title = "确认修订稿";
                hint = "删除：" + deck[selected_starters_[0]].name +
                       "；变化：" + deck[selected_starters_[1]].name;
            }
        }
        else
        {
            hint += "；点击卡牌选择或取消。";
        }

        constexpr int kPageSize = 5;
        const int pages = std::max(
            1, (static_cast<int>(deck.size()) + kPageSize - 1) / kPageSize);
        starter_page_ = std::max(0, std::min(starter_page_, pages - 1));
        const int start = starter_page_ * kPageSize;
        const int shown = std::min(kPageSize, static_cast<int>(deck.size()) - start);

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
        for (int k = 0; k < shown; ++k)
        {
            const int i = start + k;
            const bool selected =
                std::find(selected_starters_.begin(), selected_starters_.end(),
                          static_cast<std::size_t>(i)) != selected_starters_.end();
            const float x = rect.getMidX() +
                (static_cast<float>(k) - (shown - 1) * 0.5f) * spacing;
            if (selected)
            {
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

            if (selected)
            {
                std::string tag = "已选";
                if (revision)
                {
                    if (selected_starters_[0] == static_cast<std::size_t>(i))
                    {
                        tag = "删除";
                    }
                    else if (selected_starters_.size() > 1 &&
                             selected_starters_[1] == static_cast<std::size_t>(i))
                    {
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
                    Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight)
                        .containsPoint(card_view->convertToNodeSpace(touch->getLocation()));
            };
            listener->onTouchEnded = [this, modal, card_view, i](Touch* touch, Event*) {
                if (modal->isVisible() &&
                    Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight)
                        .containsPoint(card_view->convertToNodeSpace(touch->getLocation())))
                {
                    OnStarterClicked(i);
                }
            };
            card_view->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
                listener, card_view);
        }

        const float page_y = rect.origin.y + 175.0f;
        if (pages > 1)
        {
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
                std::to_string(starter_page_ + 1) + " / " + std::to_string(pages), 15.0f,
                theme::kTextDim);
            page_label->setPosition(rect.getMidX(), page_y);
            modal->addChild(page_label);
        }

        auto* confirm = FlatButton::Create("确认", Size(200, 50), [this]() { ContinueAfterStarters(); });
        confirm->SetAccent(true);
        confirm->SetEnabled(static_cast<int>(selected_starters_.size()) == required);
        confirm->setPosition(rect.getMidX() - 140.0f, rect.origin.y + 60.0f);
        modal->addChild(confirm);

        auto* back =
            FlatButton::Create("返回", Size(200, 50), [this]() { ShowAncientModal(); });
        back->setPosition(rect.getMidX() + 140.0f, rect.origin.y + 60.0f);
        modal->addChild(back);
    }

    void OnStarterClicked(int index)
    {
        if (!ancient_offer_ || pending_ancient_ < 0)
        {
            return;
        }
        const auto& candidate =
            ancient_offer_->preview().candidates[static_cast<std::size_t>(pending_ancient_)];
        if (candidate.id == cts::content::ancient::B05)
        {
            if (selected_starters_.empty())
            {
                selected_starters_.push_back(static_cast<std::size_t>(index));
            }
            else if (selected_starters_.size() == 1)
            {
                if (selected_starters_[0] == static_cast<std::size_t>(index))
                {
                    selected_starters_.clear();
                }
                else
                {
                    selected_starters_.push_back(static_cast<std::size_t>(index));
                }
            }
            else if (selected_starters_[1] == static_cast<std::size_t>(index))
            {
                selected_starters_.pop_back();
            }
            else if (selected_starters_[0] == static_cast<std::size_t>(index))
            {
                selected_starters_.clear();
            }
            ShowStarterSelection();
            return;
        }

        const auto it = std::find(selected_starters_.begin(), selected_starters_.end(),
                                  static_cast<std::size_t>(index));
        if (it != selected_starters_.end())
        {
            selected_starters_.erase(it);
        }
        else if (selected_starters_.size() < candidate.starterCount)
        {
            selected_starters_.push_back(static_cast<std::size_t>(index));
        }
        ShowStarterSelection();
    }

    void ShowPickGroup(int group_index)
    {
        if (!ancient_offer_)
        {
            return;
        }
        const auto& preview = ancient_offer_->preview();
        if (group_index < 0 || group_index >= static_cast<int>(preview.groups.size()))
        {
            ConfirmAncient();
            return;
        }
        const auto& group = preview.groups[static_cast<std::size_t>(group_index)];
        const bool can_skip = preview.candidates[0].id != cts::content::ancient::A03;

        const float width = 820.0f;
        const float height = 520.0f;
        auto* modal = CreateModal(
            "选择一张牌（第 " + std::to_string(group_index + 1) + " 组）", width, height,
            can_skip ? "选择后加入牌组，也可以跳过这一组。" : "无字书必须选择一张无色牌。");
        const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                        kDesignHeight * 0.5f - height * 0.5f, width, height);

        for (int i = 0; i < 3; ++i)
        {
            const CardData card = GameSession::BuildCardData(
                group[static_cast<std::size_t>(i)]);
            auto* card_view = CardView::Create(ToCardViewData(card));
            card_view->setScale(1.3f);
            card_view->setPosition(kDesignWidth * 0.5f + (i - 1) * 230.0f, 330.0f);
            modal->addChild(card_view, 5);

            auto* listener = EventListenerTouchOneByOne::create();
            listener->setSwallowTouches(true);
            listener->onTouchBegan = [card_view, modal](Touch* touch, Event*) {
                return modal->isVisible() &&
                    Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight)
                        .containsPoint(card_view->convertToNodeSpace(touch->getLocation()));
            };
            listener->onTouchEnded = [this, card_view, modal, group_index, i](Touch* touch, Event*) {
                if (modal->isVisible() &&
                    Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight)
                        .containsPoint(card_view->convertToNodeSpace(touch->getLocation())))
                {
                    OnPickClicked(group_index, i);
                }
            };
            card_view->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener,
                                                                                   card_view);
        }

        auto* back =
            FlatButton::Create("返回", Size(200, 48), [this]() { ShowAncientModal(); });
        back->setPosition(rect.getMidX() - (can_skip ? 140.0f : 0.0f), rect.origin.y + 50.0f);
        modal->addChild(back);
        if (can_skip)
        {
            auto* skip = FlatButton::Create("跳过这组", Size(200, 48), [this, group_index]() {
                SkipPickGroup(group_index);
            });
            skip->setPosition(rect.getMidX() + 140.0f, rect.origin.y + 50.0f);
            modal->addChild(skip);
        }
    }

    void OnPickClicked(int group_index, int card_index)
    {
        if (!ancient_offer_ || group_index < 0 ||
            group_index >= static_cast<int>(selected_picks_.size()))
        {
            return;
        }
        selected_picks_[static_cast<std::size_t>(group_index)] =
            static_cast<std::size_t>(card_index);
        AdvancePickGroup(group_index);
    }

    void SkipPickGroup(int group_index)
    {
        if (!ancient_offer_ || group_index < 0 ||
            group_index >= static_cast<int>(selected_picks_.size()))
        {
            return;
        }
        selected_picks_[static_cast<std::size_t>(group_index)] = std::nullopt;
        AdvancePickGroup(group_index);
    }

    void AdvancePickGroup(int group_index)
    {
        if (!ancient_offer_)
        {
            return;
        }
        const auto& preview = ancient_offer_->preview();
        if (group_index + 1 < static_cast<int>(preview.groups.size()))
        {
            ShowPickGroup(group_index + 1);
            return;
        }
        ConfirmAncient();
    }

    std::vector<CardReceiptEntry> AncientCardResults(const cts::content::AncientChoice& choice,
                                                      bool chose_a) const
    {
        using namespace cts::content::ancient;
        const auto& original = selected_character_.starting_deck;
        const auto& committed = GameSession::Get().deck();
        std::vector<CardReceiptEntry> entries;
        if (choice.id == B02 || choice.id == B04)
        {
            for (const auto index : choice.starters)
            {
                if (index < original.size() && index < committed.size())
                    entries.push_back({committed[index], original[index]});
            }
        }
        else if (choice.id == B05 && choice.starters.size() == 2)
        {
            const auto removed = choice.starters[0];
            const auto changed = choice.starters[1];
            // The deleted card only shifts slots after it; the original comes from the old slot.
            const auto index = changed - (removed < changed ? 1u : 0u);
            if (changed < original.size() && index < committed.size())
                entries.push_back({committed[index], original[changed]});
        }
        else if (chose_a)
        {
            // Fixed gifts and accepted picks are appended. Skipped groups add nothing.
            for (std::size_t i = original.size(); i < committed.size(); ++i)
                entries.push_back({committed[i], std::nullopt});
            if (choice.id == A02 && committed.size() >= original.size())
            {
                // The regular relic pickup can also upgrade existing starters.
                for (std::size_t i = 0; i < original.size(); ++i)
                {
                    if (original[i].definition_id != committed[i].definition_id ||
                        original[i].upgraded != committed[i].upgraded)
                        entries.push_back({committed[i], original[i]});
                }
            }
        }
        return entries;
    }

    void ConfirmAncient()
    {
        if (run_started_ || !ancient_offer_ || pending_ancient_ < 0 || pending_ancient_ >= 3)
        {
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
            static_cast<cts::battle::CharacterDefinitionId>(selected_character_.definition_id));
        if (hero == nullptr || !hero->definition)
        {
            Toast::Show(this, "角色资料不可用");
            return;
        }
        auto result = ancient_offer_->Confirm(choice, hero->definition->baseMaxHp,
                                              hero->definition->baseMaxHp, *random_);
        if (!result)
        {
            Toast::Show(this, "这件先古遗物无法确认，请重新选择");
            ShowAncientModal();
            return;
        }
        const bool chose_a = pending_ancient_ == 0;
        const std::string name(candidate.name);
        auto& session = GameSession::Get();
        session.StartNewRun(selected_character_, run_seed_, std::move(*result));
        const bool ancient_committed = session.HasRun();
        if (!ancient_committed)
        {
            // 先古组合若因资源越界被正式规则拒绝，退回该角色的默认正式开局。
            session.StartNewRun(selected_character_, run_seed_, std::nullopt);
        }
        ancient_offer_.reset();
        CloseAncientModal();
        if (!session.HasRun())
        {
            Toast::Show(this, "冒险初始化失败");
            return;
        }
        run_started_ = true;
        if (!ancient_committed)
        {
            SceneRouter::GoToMap();
            return;
        }
        auto entries = AncientCardResults(choice, chose_a);
        ShowCardReceipts(this, std::move(entries), name + " · 牌组结果", []() {
            SceneRouter::GoToMap();
        });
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

} // namespace

Scene* CreateCharacterSelectScene()
{
    auto* scene = Scene::create();
    if (auto* layer = CharacterSelectLayer::Create())
    {
        scene->addChild(layer);
    }
    return scene;
}

} // namespace cocosthespire
