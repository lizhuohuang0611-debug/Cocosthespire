#include "Common/Constants.h"

#include <algorithm>
#include <string>
#include <vector>

#include "Common/GameSession.h"
#include "Common/RelicInfo.h"
#include "Common/SceneRouter.h"
#include "Content/CardCatalog.h"
#include "Content/Events/EventCatalog.h"
#include "Content/Relics/BossRewards.h"
#include "Content/StageBoss.h"
#include "Scenes/Scenes.h"
#include "UI/CardView.h"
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

std::string DeckEntryName(const cts::battle::DeckEntry& entry)
{
    const auto* info = cts::content::FindCardInfo(entry.definition);
    std::string name = info == nullptr ? "未知卡牌" : std::string(info->name);
    if (entry.upgraded)
    {
        name += "+";
    }
    return name;
}

bool BossEditable(const cts::battle::DeckEntry& entry)
{
    const auto* info = cts::content::FindCardInfo(entry.definition);
    if (info == nullptr || info->pool == cts::content::CardPool::Event ||
        info->pool == cts::content::CardPool::Special ||
        info->rarity == cts::content::Rarity::Special)
    {
        return false;
    }
    return cts::content::CanRemoveEventCard(entry);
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
            // 候选不足或本次没有可发的牌时，不替玩家做决定：明确提示后由玩家确认跳过。
            hint->setString("本次奖励没有可选的牌");
            skip_ = FlatButton::Create("确认跳过", Size(240, 58), [this]() { SkipCard(); });
            skip_->SetAccent(true);
            skip_->setPosition(kDesignWidth * 0.5f, 120.0f);
            addChild(skip_);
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
        flow_started_ = true;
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
        auto& session = GameSession::Get();
        const NodeType type = session.current_node_type();
        if (type == NodeType::kEvent)
        {
            const auto* event = session.current_event();
            const auto* run = session.run();
            if (event != nullptr &&
                (event->phase == cts::content::EventPhase::Rematch ||
                 event->phase == cts::content::EventPhase::Choosing))
            {
                // 擂台加赛或尚未完成的投票回到地图后继续展示事件选项。
                SceneRouter::GoToMap();
                return;
            }
            if (event != nullptr && run != nullptr && !run->Resources().Players().empty())
            {
                const auto& player = run->Resources().Players().front();
                std::optional<std::size_t> option = event->choice;
                if (!option)
                {
                    const auto vote = event->votes.find(player.player);
                    if (vote != event->votes.end())
                    {
                        option = vote->second;
                    }
                }
                if (option)
                {
                    const auto rule = cts::content::EventTargetRuleFor(
                        event->id, *option, event->victoryRound, player,
                        run->Resources().Players().size() == 2);
                    if (rule.deck != cts::content::EventDeckTargetMode::None)
                    {
                        event_option_ = *option;
                        event_targets_.clear();
                        ShowEventTargetPicker(0);
                        return;
                    }
                }
            }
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

    void SettleEventAndContinue()
    {
        auto& session = GameSession::Get();
        cts::content::EventTargets targets;
        const auto* run = session.run();
        if (run != nullptr && !run->Resources().Players().empty())
        {
            const auto player = run->Resources().Players().front().player;
            if (!event_targets_.empty())
            {
                targets[player] = event_targets_;
            }
        }
        if (!session.SettleEventWithTargets(targets, {}))
        {
            Toast::Show(this, "这个事件选项无法结算");
            return;
        }
        event_targets_.clear();
        SceneRouter::GoToMap();
    }

    void ShowEventTargetPicker(int page)
    {
        auto& session = GameSession::Get();
        const auto* event = session.current_event();
        const auto* run = session.run();
        if (event == nullptr || run == nullptr || run->Resources().Players().empty())
        {
            SceneRouter::GoToMap();
            return;
        }
        const auto& player = run->Resources().Players().front();
        const bool duo = run->Resources().Players().size() == 2;
        const auto rule = cts::content::EventTargetRuleFor(
            event->id, event_option_, event->victoryRound, player, duo);
        if (rule.deck == cts::content::EventDeckTargetMode::None)
        {
            SettleEventAndContinue();
            return;
        }
        const auto legal = cts::content::LegalEventDeckTargets(
            event->id, event_option_, event->victoryRound, player, duo);
        event_targets_.erase(
            std::remove_if(event_targets_.begin(), event_targets_.end(),
                           [&legal](std::size_t index) {
                               return std::find(legal.begin(), legal.end(), index) == legal.end();
                           }),
            event_targets_.end());
        const int max_count = std::min<int>(rule.maxCount, static_cast<int>(legal.size()));
        constexpr int kPageSize = 6;
        const int pages =
            std::max(1, (static_cast<int>(legal.size()) + kPageSize - 1) / kPageSize);
        page = std::max(0, std::min(page, pages - 1));
        const int count =
            std::min(kPageSize, static_cast<int>(legal.size()) - page * kPageSize);
        const float height = 640.0f;
        const std::string range = rule.minCount == max_count
                                      ? std::to_string(max_count) + " 张"
                                      : std::to_string(rule.minCount) + "～" +
                                            std::to_string(max_count) + " 张";
        BeginRelicModal("事件：选择 " + range + "牌", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        float y = top - 100.0f;
        for (int i = 0; i < count; ++i)
        {
            const std::size_t index =
                legal[static_cast<std::size_t>(page * kPageSize + i)];
            const auto& entry = player.deck[index];
            std::string text = DeckEntryName(entry);
            if (std::find(event_targets_.begin(), event_targets_.end(), index) !=
                event_targets_.end())
            {
                text += "  [已选]";
            }
            auto* button = FlatButton::Create(text, Size(520, 46), [this, index, page]() {
                const auto it =
                    std::find(event_targets_.begin(), event_targets_.end(), index);
                if (it != event_targets_.end())
                {
                    event_targets_.erase(it);
                }
                else
                {
                    auto& current = GameSession::Get();
                    const auto* ev = current.current_event();
                    const auto* r = current.run();
                    if (ev != nullptr && r != nullptr && !r->Resources().Players().empty())
                    {
                        const auto& p = r->Resources().Players().front();
                        const auto current_rule = cts::content::EventTargetRuleFor(
                            ev->id, event_option_, ev->victoryRound, p,
                            r->Resources().Players().size() == 2);
                        if (static_cast<int>(event_targets_.size()) < current_rule.maxCount)
                        {
                            event_targets_.push_back(index);
                        }
                        else
                        {
                            Toast::Show(this, "最多选择 " +
                                                  std::to_string(current_rule.maxCount) + " 张");
                        }
                    }
                }
                ShowEventTargetPicker(page);
            });
            button->setPosition(kDesignWidth * 0.5f, y);
            relic_modal_->addChild(button);
            y -= 62.0f;
        }
        auto* count_label = theme::MakeLabel(
            "已选 " + std::to_string(event_targets_.size()) + " / " +
                std::to_string(max_count) + " 张",
            14.0f, theme::kTextDim);
        count_label->setPosition(kDesignWidth * 0.5f, y - 4.0f);
        relic_modal_->addChild(count_label);
        if (rule.minCount == 0)
        {
            auto* hint = theme::MakeLabel("可以不选牌，直接确认跳过", 13.0f, theme::kTextDim);
            hint->setPosition(kDesignWidth * 0.5f, y - 30.0f);
            relic_modal_->addChild(hint);
        }
        if (pages > 1)
        {
            auto* prev = FlatButton::Create("上一页", Size(160, 42), [this, page]() {
                ShowEventTargetPicker(page - 1);
            });
            prev->setPosition(kDesignWidth * 0.5f - 110.0f, 190.0f);
            relic_modal_->addChild(prev);
            auto* next = FlatButton::Create("下一页", Size(160, 42), [this, page]() {
                ShowEventTargetPicker(page + 1);
            });
            next->setPosition(kDesignWidth * 0.5f + 110.0f, 190.0f);
            relic_modal_->addChild(next);
            auto* page_label = theme::MakeLabel(
                std::to_string(page + 1) + " / " + std::to_string(pages), 14.0f,
                theme::kTextDim);
            page_label->setPosition(kDesignWidth * 0.5f, 190.0f);
            relic_modal_->addChild(page_label);
        }
        auto* confirm = FlatButton::Create("确认", Size(220, 48), [this]() {
            auto& current = GameSession::Get();
            const auto* ev = current.current_event();
            const auto* r = current.run();
            if (ev == nullptr || r == nullptr || r->Resources().Players().empty())
            {
                return;
            }
            const auto& p = r->Resources().Players().front();
            const auto current_rule = cts::content::EventTargetRuleFor(
                ev->id, event_option_, ev->victoryRound, p,
                r->Resources().Players().size() == 2);
            if (static_cast<int>(event_targets_.size()) < current_rule.minCount)
            {
                Toast::Show(this, "还需要选择 " +
                                      std::to_string(current_rule.minCount -
                                                     static_cast<int>(event_targets_.size())) +
                                      " 张牌");
                return;
            }
            SettleEventAndContinue();
        });
        confirm->SetAccent(true);
        confirm->SetEnabled(static_cast<int>(event_targets_.size()) >= rule.minCount &&
                            static_cast<int>(event_targets_.size()) <= max_count);
        confirm->setPosition(kDesignWidth * 0.5f, 120.0f);
        relic_modal_->addChild(confirm);
    }

    void CloseRelicModal()
    {
        if (relic_modal_ == nullptr)
        {
            return;
        }
        Node* old = relic_modal_;
        relic_modal_ = nullptr;
        // 回调里可能正处在旧按钮的触摸事件中，推迟一帧再移除，避免释放正在使用的节点。
        old->retain();
        old->runAction(Sequence::create(
            DelayTime::create(0.0f),
            CallFunc::create([old]() {
                old->removeFromParent();
                old->release();
            }),
            nullptr));
    }

    void BeginRelicModal(const std::string& title, float height)
    {
        CloseRelicModal();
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

    int BossTargetCount(cts::battle::RelicDefinitionId id) const
    {
        if (id == cts::content::GeneralBossRelicId(12))
        {
            return 3;
        }
        if (id == cts::content::GeneralBossRelicId(14))
        {
            return 2;
        }
        if (id == cts::content::BossRelicId(cts::content::StageBoss::Mirror, 3))
        {
            return 1;
        }
        return 0;
    }

    void ConfirmBossRelic(cts::battle::RelicDefinitionId id)
    {
        auto& session = GameSession::Get();
        const int need = BossTargetCount(id);
        if (need > 0)
        {
            ShowBossTargetModal(id, 0);
            return;
        }
        if (session.ChooseBossRelic(id, {}))
        {
            session.AdvanceStage();
            SceneRouter::GoToMap();
        }
        else
        {
            Toast::Show(this, "选择首领遗物失败");
        }
    }

    void ShowBossTargetModal(cts::battle::RelicDefinitionId id, int page)
    {
        auto& session = GameSession::Get();
        const auto* run = session.run();
        if (run == nullptr || run->Resources().Players().empty())
        {
            return;
        }
        const auto& deck = run->Resources().Players().front().deck;
        const int need = BossTargetCount(id);
        if (pending_boss_relic_ != id)
        {
            pending_boss_relic_ = id;
            boss_targets_.clear();
        }
        std::vector<std::size_t> legal;
        for (std::size_t i = 0; i < deck.size(); ++i)
        {
            if (BossEditable(deck[i]))
            {
                legal.push_back(i);
            }
        }
        if (static_cast<int>(legal.size()) < need)
        {
            Toast::Show(this, "可选择的牌不足");
            ShowBossRelicModalIfAvailable();
            return;
        }
        constexpr int kPageSize = 6;
        const int pages =
            std::max(1, (static_cast<int>(legal.size()) + kPageSize - 1) / kPageSize);
        page = std::max(0, std::min(page, pages - 1));
        const int count =
            std::min(kPageSize, static_cast<int>(legal.size()) - page * kPageSize);
        const float height = 640.0f;
        BeginRelicModal("选择 " + std::to_string(need) + " 张牌作为目标", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        float y = top - 100.0f;
        for (int i = 0; i < count; ++i)
        {
            const std::size_t index =
                legal[static_cast<std::size_t>(page * kPageSize + i)];
            const bool chosen =
                std::find(boss_targets_.begin(), boss_targets_.end(), index) != boss_targets_.end();
            std::string text = DeckEntryName(deck[index]);
            if (chosen)
            {
                text += "  [已选]";
            }
            auto* button = FlatButton::Create(text, Size(520, 46), [this, id, index, page]() {
                const auto it = std::find(boss_targets_.begin(), boss_targets_.end(), index);
                if (it != boss_targets_.end())
                {
                    boss_targets_.erase(it);
                }
                else if (static_cast<int>(boss_targets_.size()) < BossTargetCount(id))
                {
                    boss_targets_.push_back(index);
                }
                else
                {
                    Toast::Show(this, "已选满 " + std::to_string(BossTargetCount(id)) + " 张");
                }
                ShowBossTargetModal(id, page);
            });
            button->setPosition(kDesignWidth * 0.5f, y);
            relic_modal_->addChild(button);
            y -= 62.0f;
        }
        auto* count_label = theme::MakeLabel(
            "已选 " + std::to_string(boss_targets_.size()) + " / " + std::to_string(need),
            14.0f, theme::kTextDim);
        count_label->setPosition(kDesignWidth * 0.5f, y - 6.0f);
        relic_modal_->addChild(count_label);

        if (pages > 1)
        {
            auto* prev = FlatButton::Create("上一页", Size(160, 42), [this, id, page]() {
                ShowBossTargetModal(id, page - 1);
            });
            prev->setPosition(kDesignWidth * 0.5f - 110.0f, 190.0f);
            relic_modal_->addChild(prev);
            auto* next = FlatButton::Create("下一页", Size(160, 42), [this, id, page]() {
                ShowBossTargetModal(id, page + 1);
            });
            next->setPosition(kDesignWidth * 0.5f + 110.0f, 190.0f);
            relic_modal_->addChild(next);
            auto* page_label = theme::MakeLabel(
                std::to_string(page + 1) + " / " + std::to_string(pages), 14.0f,
                theme::kTextDim);
            page_label->setPosition(kDesignWidth * 0.5f, 190.0f);
            relic_modal_->addChild(page_label);
        }

        auto* confirm = FlatButton::Create("确认选择", Size(200, 48), [this, id]() {
            if (static_cast<int>(boss_targets_.size()) != BossTargetCount(id))
            {
                Toast::Show(this, "请先选满目标");
                return;
            }
            std::vector<std::size_t> targets = boss_targets_;
            std::sort(targets.begin(), targets.end());
            auto& current = GameSession::Get();
            if (current.ChooseBossRelic(id, targets))
            {
                pending_boss_relic_ = cts::battle::RelicDefinitionId{};
                boss_targets_.clear();
                current.AdvanceStage();
                SceneRouter::GoToMap();
            }
            else
            {
                Toast::Show(this, "这些目标无法选择，请重新选择");
            }
        });
        confirm->SetAccent(true);
        confirm->SetEnabled(static_cast<int>(boss_targets_.size()) == need);
        confirm->setPosition(kDesignWidth * 0.5f - 120.0f, 120.0f);
        relic_modal_->addChild(confirm);

        auto* cancel = FlatButton::Create("取消", Size(200, 48), [this]() {
            pending_boss_relic_ = cts::battle::RelicDefinitionId{};
            boss_targets_.clear();
            ShowBossRelicModalIfAvailable();
        });
        cancel->setPosition(kDesignWidth * 0.5f + 120.0f, 120.0f);
        relic_modal_->addChild(cancel);
    }

    void ShowBossRelicModalIfAvailable()
    {
        const auto offer = GameSession::Get().OpenBossRelics();
        if (offer)
        {
            ShowBossRelicModal(*offer);
        }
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
                ConfirmBossRelic(id);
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
    FlatButton* skip_ = nullptr;
    int selected_ = -1;
    bool flow_started_ = false;
    Node* relic_modal_ = nullptr;
    cts::battle::RelicDefinitionId pending_boss_relic_{};
    std::vector<std::size_t> boss_targets_;
    std::size_t event_option_ = 0;
    std::vector<std::size_t> event_targets_;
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
