#include "Common/Constants.h"

#include <algorithm>
#include <string>
#include <vector>

#include "Common/GameSession.h"
#include "Common/RelicInfo.h"
#include "Common/SceneRouter.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Potions/PotionCatalog.h"
#include "Content/StageBoss.h"
#include "Scenes/Scenes.h"
#include "UI/CardView.h"
#include "UI/PotionBar.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

CardViewData ToViewData(const CardData& card)
{
    CardViewData data;
    data.name = card.name;
    data.description = card.description;
    data.cost = card.cost;
    data.type = card.type;
    data.rarity = card.rarity;
    data.target = card.target;
    data.upgraded = card.upgraded;
    data.damage = card.damage;
    data.playable = true;
    return data;
}

class RewardLayer : public Layer
{
public:
    static RewardLayer* Create()
    {
        auto* layer = new (std::nothrow) RewardLayer();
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
        auto& session = GameSession::Get();

        auto* title = theme::MakeLabel("战斗胜利", 46.0f, theme::kGold);
        title->enableShadow(Color4B(0, 0, 0, 170), Size(3, -3));
        title->setPosition(kDesignWidth * 0.5f, 596.0f);
        addChild(title);

        auto* gold_label =
            theme::MakeLabel("当前金币 " + std::to_string(session.gold()), 20.0f, theme::kTextDim);
        gold_label->setPosition(kDesignWidth * 0.5f, 552.0f);
        addChild(gold_label);

        auto* hint = theme::MakeLabel("选择一张牌加入牌组，或跳过本次奖励", 16.0f, theme::kTextDim);
        hint->setPosition(kDesignWidth * 0.5f, 512.0f);
        addChild(hint);

        const auto offer = session.OpenCardRewards();
        if (!offer || offer->choices.empty())
        {
            // 候选不足时 B 允许显式跳过；零候选也通过同一入口结算，
            // 不能把“没有可展示的牌”留成未完成奖励而卡住下一房间。
            session.ChooseCard(std::nullopt);
        }
        else
        {
            for (const auto& entry : offer->choices)
            {
                choices_.push_back(GameSession::BuildCardData(entry));
            }
            BuildCards();
            confirm_ = FlatButton::Create("加入牌组", Size(240, 58), [this]() { ConfirmCard(); });
            confirm_->SetAccent(true);
            confirm_->SetEnabled(false);
            confirm_->setPosition(kDesignWidth * 0.5f - 140.0f, 120.0f);
            addChild(confirm_);

            auto* skip = FlatButton::Create("跳过奖励", Size(240, 58), [this]() { SkipCard(); });
            skip->setPosition(kDesignWidth * 0.5f + 140.0f, 120.0f);
            addChild(skip);
        }
        return true;
    }

    void onEnter() override
    {
        Layer::onEnter();
        if (!flow_started_)
        {
            flow_started_ = true;
            if (choices_.empty())
            {
                scheduleOnce([this](float) { AfterCards(); }, 0.0f, "after_cards");
            }
        }
    }

private:
    void BuildCards()
    {
        const int count = static_cast<int>(choices_.size());
        for (int i = 0; i < count; ++i)
        {
            auto* card = CardView::Create(ToViewData(choices_[static_cast<std::size_t>(i)]));
            const Vec2 home(kDesignWidth * 0.5f +
                                (static_cast<float>(i) - (count - 1) * 0.5f) * 210.0f,
                            330.0f);
            card->setPosition(home);
            card->SetBasePosition(home, 0.0f, false);
            addChild(card, 5);
            cards_.push_back(card);

            auto* listener = EventListenerTouchOneByOne::create();
            listener->setSwallowTouches(true);
            listener->onTouchBegan = [card](Touch* touch, Event*) {
                return Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight)
                    .containsPoint(card->convertToNodeSpace(touch->getLocation()));
            };
            listener->onTouchEnded = [this, card, i](Touch* touch, Event*) {
                if (Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight)
                        .containsPoint(card->convertToNodeSpace(touch->getLocation())))
                {
                    Select(i);
                }
            };
            card->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, card);
        }
    }

    void Select(int index)
    {
        selected_ = index;
        for (size_t i = 0; i < cards_.size(); ++i)
        {
            const bool chosen = static_cast<int>(i) == index;
            CardView* card = cards_[i];
            card->stopAllActions();
            const Vec2 home = card->base_position();
            card->runAction(
                Spawn::create(MoveTo::create(0.14f, Vec2(home.x, home.y + (chosen ? 22.0f : 0.0f))),
                              ScaleTo::create(0.14f, chosen ? 1.12f : 1.0f), nullptr));
        }
        confirm_->SetEnabled(true);
        confirm_->SetText("加入牌组");
    }

    void ConfirmCard()
    {
        auto& session = GameSession::Get();
        if (selected_ < 0 || selected_ >= static_cast<int>(choices_.size()))
        {
            return;
        }
        if (!session.ChooseCard(static_cast<std::size_t>(selected_)))
        {
            Toast::Show(this, "领取奖励失败");
            return;
        }
        AfterCards();
    }

    void SkipCard()
    {
        auto& session = GameSession::Get();
        if (!session.ChooseCard(std::nullopt))
        {
            Toast::Show(this, "跳过奖励失败");
            return;
        }
        AfterCards();
    }

    void AfterCards()
    {
        if (ShowPotionReward())
        {
            return;
        }
        ContinueAfterPotion();
    }

    bool ShowPotionReward()
    {
        auto& session = GameSession::Get();
        const auto potion = session.RevealPotion();
        if (!potion)
        {
            return false;
        }
        const auto* info = cts::content::FindPotionInfo(*potion);
        if (info == nullptr)
        {
            session.ResolvePendingPotion(false);
            return false;
        }

        potion_modal_ = Node::create();
        potion_modal_->setLocalZOrder(100);
        addChild(potion_modal_);
        auto* veil = DrawNode::create();
        veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.64f));
        potion_modal_->addChild(veil);
        auto* swallow = EventListenerTouchOneByOne::create();
        swallow->setSwallowTouches(true);
        swallow->onTouchBegan = [](Touch*, Event*) { return true; };
        veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

        const float height = session.potions().size() >= session.potion_capacity() ? 470.0f : 380.0f;
        const Rect rect(kDesignWidth * 0.5f - 310.0f, kDesignHeight * 0.5f - height * 0.5f,
                        620.0f, height);
        auto* panel = DrawNode::create();
        theme::DrawPanel(panel, rect, 14.0f, theme::ToColor4F(Color3B(22, 26, 37), 0.99f),
                         theme::ToColor4F(theme::kGold, 0.72f));
        potion_modal_->addChild(panel);

        auto* title = theme::MakeLabel("发现药水", 26.0f, theme::kGold);
        title->setPosition(rect.getMidX(), rect.getMaxY() - 42.0f);
        potion_modal_->addChild(title);
        auto* preview = PotionBar::Create();
        preview->setPosition(rect.getMidX() - 25.0f, rect.getMaxY() - 108.0f);
        preview->SetPotions({*potion}, 1, false);
        potion_modal_->addChild(preview, 2);
        auto* name = theme::MakeLabel(std::string(info->name), 20.0f, theme::kText);
        name->setPosition(rect.getMidX() + 55.0f, rect.getMaxY() - 96.0f);
        potion_modal_->addChild(name);
        auto* description = theme::MakeWrappedLabel(std::string(info->effect), 14.0f, 320.0f,
                                                   theme::kTextDim);
        description->setPosition(rect.getMidX() + 55.0f, rect.getMaxY() - 116.0f);
        potion_modal_->addChild(description);

        const bool full = session.potions().size() >= session.potion_capacity();
        if (full)
        {
            auto* hint = theme::MakeLabel("药水栏已满，选择一个槽位替换", 15.0f, theme::kTextDim);
            hint->setPosition(rect.getMidX(), rect.getMidY() + 22.0f);
            potion_modal_->addChild(hint);
            for (std::size_t i = 0; i < session.potions().size(); ++i)
            {
                const auto* held = cts::content::FindPotionInfo(session.potions()[i]);
                const std::string held_name = held == nullptr ? "未知药水" : std::string(held->name);
                auto* replace = FlatButton::Create("替换 " + std::to_string(i + 1) + " · " + held_name,
                                                  Size(360, 42), [this, i]() {
                                                      if (GameSession::Get().ResolvePendingPotion(true, i))
                                                      {
                                                          FinishPotionReward();
                                                      }
                                                      else
                                                      {
                                                          Toast::Show(this, "替换药水失败");
                                                      }
                                                  });
                replace->SetFontSize(14.0f);
                replace->setPosition(rect.getMidX(), rect.getMidY() - 24.0f -
                                                      static_cast<float>(i) * 48.0f);
                potion_modal_->addChild(replace);
            }
        }
        else
        {
            auto* take = FlatButton::Create("收入药水", Size(220, 50), [this]() {
                if (GameSession::Get().ResolvePendingPotion(true))
                {
                    FinishPotionReward();
                }
                else
                {
                    Toast::Show(this, "收入药水失败");
                }
            });
            take->SetAccent(true);
            take->setPosition(rect.getMidX(), rect.getMidY() - 56.0f);
            potion_modal_->addChild(take);
        }
        auto* skip = FlatButton::Create("放弃药水", Size(180, 44), [this]() {
            if (GameSession::Get().ResolvePendingPotion(false))
            {
                FinishPotionReward();
            }
            else
            {
                Toast::Show(this, "放弃药水失败");
            }
        });
        skip->setPosition(rect.getMidX(), rect.origin.y + 42.0f);
        potion_modal_->addChild(skip);
        return true;
    }

    void FinishPotionReward()
    {
        if (potion_modal_ != nullptr)
        {
            potion_modal_->retain();
            potion_modal_->runAction(Sequence::create(
                DelayTime::create(0.0f),
                CallFunc::create([this]() {
                    potion_modal_->removeFromParent();
                    potion_modal_->release();
                    potion_modal_ = nullptr;
                    ContinueAfterPotion();
                }),
                nullptr));
        }
        else
        {
            ContinueAfterPotion();
        }
    }

    void ContinueAfterPotion()
    {
        auto& session = GameSession::Get();
        const NodeType type = session.current_node_type();
        if (type == NodeType::kEvent)
        {
            if (!session.SettleEvent())
            {
                Toast::Show(this, "事件还需要选择目标，暂未结算");
            }
            SceneRouter::GoToMap();
            return;
        }
        if (type == NodeType::kElite)
        {
            const auto offer = session.OpenRelics();
            if (offer && !offer->slots.empty())
            {
                ShowEliteRelicModal(*offer);
                return;
            }
            if (offer)
            {
                session.ChooseRelic(std::nullopt);
            }
            SceneRouter::GoToMap();
            return;
        }
        if (type == NodeType::kBoss)
        {
            const auto offer = session.OpenBossRelics();
            if (offer)
            {
                ShowBossRelicModal(*offer);
                return;
            }
            SceneRouter::GoToMap();
            return;
        }
        SceneRouter::GoToMap();
    }

    void BeginRelicModal(const std::string& title, float height)
    {
        relic_modal_ = Node::create();
        relic_modal_->setLocalZOrder(100);
        addChild(relic_modal_);

        auto* veil = DrawNode::create();
        veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.6f));
        relic_modal_->addChild(veil);
        auto* swallow = EventListenerTouchOneByOne::create();
        swallow->setSwallowTouches(true);
        swallow->onTouchBegan = [](Touch*, Event*) { return true; };
        veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

        const float width = 660.0f;
        const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                        kDesignHeight * 0.5f - height * 0.5f, width, height);
        auto* panel = DrawNode::create();
        theme::DrawPanel(panel, rect, 12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                         theme::ToColor4F(theme::kGold, 0.6f));
        relic_modal_->addChild(panel);
        auto* label = theme::MakeLabel(title, 24.0f);
        label->setPosition(rect.getMidX(), rect.getMaxY() - 40.0f);
        relic_modal_->addChild(label);
    }

    void ShowEliteRelicModal(const cts::content::RelicOffer& offer)
    {
        const int count = static_cast<int>(offer.slots.size());
        BeginRelicModal("选择一件遗物", 200.0f + count * 94.0f);
        const float panel_top = kDesignHeight * 0.5f + (200.0f + count * 94.0f) * 0.5f;
        for (int i = 0; i < count; ++i)
        {
            const auto& slot = offer.slots[static_cast<std::size_t>(i)];
            const std::string name = RelicName(slot.id);
            const std::string description = RelicDescription(name);
            const float y = panel_top - 116.0f - i * 94.0f;
            auto* button = FlatButton::Create(name, Size(500, 48), [this, i]() {
                auto& session = GameSession::Get();
                if (session.ChooseRelic(static_cast<std::size_t>(i)))
                {
                    SceneRouter::GoToMap();
                }
                else
                {
                    Toast::Show(this, "领取遗物失败");
                }
            });
            button->setPosition(kDesignWidth * 0.5f, y);
            relic_modal_->addChild(button);

            auto* desc = theme::MakeWrappedLabel(description.empty() ? "（暂无说明）" : description,
                                                 13.0f, 560.0f, theme::kTextDim);
            desc->setPosition(kDesignWidth * 0.5f, y - 28.0f);
            relic_modal_->addChild(desc);
        }
        auto* skip = FlatButton::Create("放弃这件遗物", Size(260, 46), [this]() {
            auto& session = GameSession::Get();
            if (session.ChooseRelic(std::nullopt))
            {
                SceneRouter::GoToMap();
            }
            else
            {
                Toast::Show(this, "放弃遗物失败");
            }
        });
        skip->setPosition(kDesignWidth * 0.5f, 150.0f);
        relic_modal_->addChild(skip);
    }

    void ShowBossRelicModal(const cts::content::BossRelicOffer& offer)
    {
        BeginRelicModal("选择一件首领遗物", 460.0f);
        const float panel_top = kDesignHeight * 0.5f + 230.0f;
        for (int i = 0; i < 3; ++i)
        {
            const auto id = offer.relics[static_cast<std::size_t>(i)];
            const std::string name = RelicName(id);
            const std::string description = RelicDescription(name);
            const float y = panel_top - 116.0f - i * 104.0f;
            auto* button = FlatButton::Create(name, Size(500, 48), [this, id]() {
                auto& session = GameSession::Get();
                std::vector<std::size_t> targets;
                if (id == cts::content::GeneralBossRelicId(12))
                {
                    targets = {0, 1, 2};
                }
                else if (id == cts::content::GeneralBossRelicId(14))
                {
                    targets = {0, 1};
                }
                else if (id == cts::content::BossRelicId(cts::content::StageBoss::Mirror, 3))
                {
                    targets = {0};
                }
                if (session.ChooseBossRelic(id, targets))
                {
                    session.AdvanceStage();
                    SceneRouter::GoToMap();
                }
                else
                {
                    Toast::Show(this, "选择首领遗物失败");
                }
            });
            button->setPosition(kDesignWidth * 0.5f, y);
            relic_modal_->addChild(button);

            auto* desc = theme::MakeWrappedLabel(description.empty() ? "（暂无说明）" : description,
                                                 13.0f, 560.0f, theme::kTextDim);
            desc->setPosition(kDesignWidth * 0.5f, y - 28.0f);
            relic_modal_->addChild(desc);
        }
        auto* hint = theme::MakeLabel("选择后进入下一阶段", 13.0f, theme::kTextDim);
        hint->setPosition(kDesignWidth * 0.5f, 166.0f);
        relic_modal_->addChild(hint);
    }

    std::vector<CardData> choices_;
    std::vector<CardView*> cards_;
    FlatButton* confirm_ = nullptr;
    int selected_ = -1;
    bool flow_started_ = false;
    Node* relic_modal_ = nullptr;
    Node* potion_modal_ = nullptr;
};

} // namespace

Scene* CreateRewardScene()
{
    auto* scene = Scene::create();
    if (auto* layer = RewardLayer::Create())
    {
        scene->addChild(layer);
    }
    return scene;
}

} // namespace cocosthespire
