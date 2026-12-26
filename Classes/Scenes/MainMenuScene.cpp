#include "Common/Constants.h"
#include "Common/Display.h"
#include "Common/GameSession.h"
#include "Common/SceneRouter.h"
#include "Content/CardCatalog.h"
#include "Scenes/Scenes.h"
#include "UI/CardView.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

#include <algorithm>
#include <string>
#include <vector>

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

        auto* sigil = DrawNode::create();
        Vec2 outer[4] = {Vec2(640, 494), Vec2(656, 478), Vec2(640, 462), Vec2(624, 478)};
        sigil->drawPolygon(outer, 4, theme::ToColor4F(theme::kGold, 0.14f), 1.5f,
                           theme::ToColor4F(theme::kGold, 0.7f));
        sigil->drawSegment(Vec2(640, 458), Vec2(640, 498), 1.0f,
                           theme::ToColor4F(Color3B(130, 170, 222), 0.75f));
        sigil->drawSegment(Vec2(620, 478), Vec2(660, 478), 1.0f,
                           theme::ToColor4F(Color3B(130, 170, 222), 0.55f));
        sigil->drawSolidCircle(Vec2(640, 478), 4.0f, 0, 18,
                               theme::ToColor4F(theme::kGold, 0.95f));
        addChild(sigil);

        auto* start = FlatButton::Create("开始冒险", Size(320, 62),
                                         []() { SceneRouter::GoToCharacterSelect(); });
        start->SetAccent(true);
        start->setPosition(kDesignWidth * 0.5f, 438.0f);
        addChild(start);

        auto* online = FlatButton::Create("联机合作", Size(320, 62),
                                          []() { SceneRouter::GoToOnline(); });
        online->setPosition(kDesignWidth * 0.5f, 362.0f);
        addChild(online);

        auto* quit =
            FlatButton::Create("退出游戏", Size(320, 62), []() { Director::getInstance()->end(); });
        quit->setPosition(kDesignWidth * 0.5f, 286.0f);
        addChild(quit);

        auto* codex = FlatButton::Create("卡牌图鉴", Size(150, 42), [this]() { ToggleCodex(); });
        codex->SetFontSize(16.0f);
        codex->setPosition(520.0f, 208.0f);
        addChild(codex);

        auto* hint = theme::MakeLabel("鼠标拖拽手牌出牌 · 空格结束回合 · Tab 查看日志 · F11 全屏",
                                      15.0f, theme::kTextDim);
        hint->setPosition(kDesignWidth * 0.5f, 112.0f);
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
        fullscreen->setPosition(700.0f, 208.0f);
        addChild(fullscreen);

        auto* footer =
            theme::MakeLabel("程序设计范式 2026 · 选题三 · 卡组构筑冒险", 14.0f, theme::kTextDim);
        footer->setPosition(kDesignWidth * 0.5f, 36.0f);
        addChild(footer);
        return true;
    }

private:
    void DeferRemove(Node* node)
    {
        if (node == nullptr)
        {
            return;
        }
        node->retain();
        node->runAction(Sequence::create(
            DelayTime::create(0.0f),
            CallFunc::create([node]() {
                node->removeFromParent();
                node->release();
            }),
            nullptr));
    }

    void ToggleCodex()
    {
        if (codex_modal_ != nullptr)
        {
            DeferRemove(codex_modal_);
            codex_modal_ = nullptr;
            codex_cards_ = nullptr;
            codex_page_label_ = nullptr;
            codex_prev_ = nullptr;
            codex_next_ = nullptr;
            codex_filters_.clear();
            return;
        }

        codex_modal_ = Node::create();
        codex_modal_->setLocalZOrder(5000);
        auto* veil = DrawNode::create();
        veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.68f));
        codex_modal_->addChild(veil);
        auto* swallow = EventListenerTouchOneByOne::create();
        swallow->setSwallowTouches(true);
        swallow->onTouchBegan = [](Touch*, Event*) { return true; };
        veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

        const Rect panel_rect(56.0f, 28.0f, 1168.0f, 664.0f);
        auto* panel = DrawNode::create();
        theme::DrawPanel(panel, panel_rect, 16.0f, theme::ToColor4F(Color3B(20, 24, 35), 0.99f),
                         theme::ToColor4F(theme::kGold, 0.78f));
        codex_modal_->addChild(panel);

        auto* title = theme::MakeLabel("卡牌图鉴", 28.0f, theme::kGold);
        title->setPosition(640.0f, 654.0f);
        codex_modal_->addChild(title);
        auto* subtitle = theme::MakeLabel("查看正式卡牌目录 · 卡面颜色代表类型，边框颜色代表品质", 13.0f,
                                          theme::kTextDim);
        subtitle->setPosition(640.0f, 626.0f);
        codex_modal_->addChild(subtitle);

        const std::vector<std::string> filters = {"全部", "战士", "猎手", "浪人", "无色"};
        for (int i = 0; i < static_cast<int>(filters.size()); ++i)
        {
            auto* filter = FlatButton::Create(
                filters[static_cast<std::size_t>(i)], Size(112, 38), [this, i]() {
                    codex_filter_ = i;
                    codex_page_ = 0;
                    for (int filter_index = 0;
                         filter_index < static_cast<int>(codex_filters_.size()); ++filter_index)
                    {
                        codex_filters_[static_cast<std::size_t>(filter_index)]->SetAccent(
                            filter_index == codex_filter_);
                    }
                    RefreshCodex();
                });
            filter->SetFontSize(14.0f);
            filter->SetAccent(i == codex_filter_);
            filter->setPosition(370.0f + static_cast<float>(i) * 116.0f, 588.0f);
            codex_modal_->addChild(filter);
            codex_filters_.push_back(filter);
        }

        codex_cards_ = Node::create();
        codex_modal_->addChild(codex_cards_, 2);
        codex_page_label_ = theme::MakeLabel("", 13.0f, theme::kTextDim);
        codex_page_label_->setPosition(640.0f, 78.0f);
        codex_modal_->addChild(codex_page_label_, 3);

        codex_prev_ = FlatButton::Create("上一页", Size(120, 40), [this]() {
            if (codex_page_ > 0)
            {
                --codex_page_;
                RefreshCodex();
            }
        });
        codex_prev_->SetFontSize(14.0f);
        codex_prev_->setPosition(470.0f, 78.0f);
        codex_modal_->addChild(codex_prev_, 3);

        codex_next_ = FlatButton::Create("下一页", Size(120, 40), [this]() {
            if (codex_page_ + 1 < codex_page_count_)
            {
                ++codex_page_;
                RefreshCodex();
            }
        });
        codex_next_->SetFontSize(14.0f);
        codex_next_->setPosition(810.0f, 78.0f);
        codex_modal_->addChild(codex_next_, 3);

        auto* close = FlatButton::Create("关闭", Size(100, 40), [this]() { ToggleCodex(); });
        close->SetFontSize(14.0f);
        close->setPosition(1138.0f, 654.0f);
        codex_modal_->addChild(close, 3);

        addChild(codex_modal_, 5000);
        codex_page_ = 0;
        RefreshCodex();
    }

    bool MatchesFilter(const cts::content::CardInfo& info) const
    {
        if (codex_filter_ == 0)
        {
            return info.pool == cts::content::CardPool::Ironclad ||
                   info.pool == cts::content::CardPool::Silent ||
                   info.pool == cts::content::CardPool::Ronin ||
                   info.pool == cts::content::CardPool::Colorless;
        }
        const auto pool = codex_filter_ == 1 ? cts::content::CardPool::Ironclad
                         : codex_filter_ == 2 ? cts::content::CardPool::Silent
                         : codex_filter_ == 3 ? cts::content::CardPool::Ronin
                                              : cts::content::CardPool::Colorless;
        return info.pool == pool;
    }

    void RefreshCodex()
    {
        if (codex_cards_ == nullptr)
        {
            return;
        }
        codex_cards_->removeAllChildren();
        const auto& catalog = cts::content::CardCatalog();
        std::vector<const cts::content::CardInfo*> cards;
        for (const auto& info : catalog)
        {
            if (MatchesFilter(info))
            {
                cards.push_back(&info);
            }
        }

        constexpr int kPerPage = 12;
        codex_page_count_ = std::max(1, (static_cast<int>(cards.size()) + kPerPage - 1) / kPerPage);
        codex_page_ = std::max(0, std::min(codex_page_, codex_page_count_ - 1));
        codex_page_label_->setString("第 " + std::to_string(codex_page_ + 1) + " / " +
                                     std::to_string(codex_page_count_) + " 页 · 共 " +
                                     std::to_string(cards.size()) + " 张");
        codex_prev_->SetEnabled(codex_page_ > 0);
        codex_next_->SetEnabled(codex_page_ + 1 < codex_page_count_);

        const int start = codex_page_ * kPerPage;
        const int count = std::min(kPerPage, static_cast<int>(cards.size()) - start);
        constexpr float scale = 0.72f;
        const float card_width = kCardWidth * scale;
        const float card_height = kCardHeight * scale;
        for (int i = 0; i < count; ++i)
        {
            const int row = i / 6;
            const int column = i % 6;
            const int row_count = std::min(6, count - row * 6);
            const float gap = 13.0f;
            const float row_width = row_count * card_width + (row_count - 1) * gap;
            const float start_x = 640.0f - row_width * 0.5f + card_width * 0.5f;
            const auto* info = cards[static_cast<std::size_t>(start + i)];
            const CardData card = GameSession::BuildCardData({info->id, false});
            CardViewData view;
            view.name = card.name;
            view.description = card.description;
            view.cost = card.cost;
            view.type = card.type;
            view.rarity = card.rarity;
            view.target = card.target;
            view.upgraded = false;
            view.playable = info->playable.has_value();
            view.damage = card.damage;
            auto* card_view = CardView::Create(view);
            card_view->setScale(scale);
            card_view->setPosition(start_x + column * (card_width + gap),
                                   490.0f - row * (card_height + 16.0f));
            codex_cards_->addChild(card_view);
        }
    }

    Node* codex_modal_ = nullptr;
    Node* codex_cards_ = nullptr;
    Label* codex_page_label_ = nullptr;
    FlatButton* codex_prev_ = nullptr;
    FlatButton* codex_next_ = nullptr;
    std::vector<FlatButton*> codex_filters_;
    int codex_filter_ = 0;
    int codex_page_ = 0;
    int codex_page_count_ = 1;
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
