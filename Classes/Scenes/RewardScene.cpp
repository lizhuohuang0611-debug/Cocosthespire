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
#include "Scenes/Scenes.h"
#include "UI/CardReceipt.h"
#include "UI/CardView.h"
#include "UI/Theme.h"
#include "UI/Toast.h"
#include "UI/TutorialOverlay.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr auto kCallingBell = cts::content::GeneralBossRelicId(11);
constexpr auto kAstrolabe = cts::content::GeneralBossRelicId(12);
constexpr auto kPandorasBox = cts::content::GeneralBossRelicId(15);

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
    static RewardLayer* Create(std::shared_ptr<TutorialRunContext> tutorial)
    {
        auto* layer = new (std::nothrow) RewardLayer(std::move(tutorial));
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
        MusicManager::Get().PlayMap();
        auto* title = theme::MakeLabel("战斗胜利", 46.0f, theme::kGold);
        title->enableShadow(Color4B(0, 0, 0, 170), Size(3, -3));
        title->setPosition(kDesignWidth * 0.5f, tutorial_ ? 565.0f : 596.0f);
        addChild(title);

        gold_label_ = theme::MakeLabel("", 20.0f, theme::kTextDim);
        gold_label_->setPosition(kDesignWidth * 0.5f, tutorial_ ? 525.0f : 552.0f);
        addChild(gold_label_);

        if (tutorial_)
        {
            tutorial_overlay_ = TutorialOverlay::Create(tutorial_);
            if (tutorial_overlay_)
            {
                // Keep the shared controls above the card receipt heading, not on top of it.
                tutorial_overlay_->setPositionY(54.0f);
                addChild(tutorial_overlay_, 110);
            }
            auto* keys = EventListenerKeyboard::create();
            keys->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
                if (code == EventKeyboard::KeyCode::KEY_ESCAPE && !tutorial_leaving_)
                {
                    ShowTutorialExit();
                }
            };
            getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);
            if (!tutorial_->session || tutorial_->controller.Step() != TutorialStep::Reward ||
                !IsTutorialRoom())
            {
                ShowTutorialFailure("无法加载本场战斗的奖励。");
                return true;
            }
        }
        ShowNextCardGroup();
        return true;
    }

private:
    explicit RewardLayer(std::shared_ptr<TutorialRunContext> tutorial)
        : tutorial_(std::move(tutorial)) {}

    GameSession& Session() const
    {
        return tutorial_ ? *tutorial_->session : GameSession::Get();
    }

    bool IsTutorialRoom() const
    {
        const auto& session = Session();
        return session.HasRun() && session.finished_battle().has_value() &&
               !session.HasActiveBattle() && !session.IsDead() &&
               session.current_node() == (tutorial_->controller.IsFinalBattle() ? kTutorialFinalNode : kTutorialNode) &&
               session.current_node_type() == NodeType::kBattle;
    }

    bool CanFinishTutorial() const
    {
        if (!IsTutorialRoom() || tutorial_->controller.Step() != TutorialStep::Reward ||
            !tutorial_->controller.RewardResolved()) return false;
        const auto& session = Session();
        if (session.PendingCardRewardGroup() || session.CurrentRoomNeedsResume()) return false;
        const auto& resources = session.run()->Resources();
        const auto* assets = resources.Assets(battle::PlayerId{1});
        return resources.Ready() && assets != nullptr && assets->drops.empty() &&
               !assets->potions.pending();
    }

    void OpenTutorialRetry()
    {
        if (tutorial_leaving_) return;
        tutorial_leaving_ = true;
        SceneRouter::GoToTutorialEnd(tutorial_, false);
    }

    void ShowTutorialFailure(const std::string& message)
    {
        tutorial_->controller.Fail();
        if (tutorial_overlay_) tutorial_overlay_->Refresh();
        BeginRelicModal("无法完成本次教程", 280.0f);
        auto* hint = theme::MakeLabel(message, 16.0f, theme::kTextDim);
        hint->setPosition(kDesignWidth * 0.5f, 386.0f);
        relic_modal_->addChild(hint);
        AddPotionButton("查看重试选项", 310.0f, [this]() { OpenTutorialRetry(); }, true);
    }

    void ShowTutorialExit()
    {
        if (tutorial_exit_)
        {
            auto* dialog = tutorial_exit_;
            tutorial_exit_ = nullptr;
            dialog->setVisible(false);
            dialog->runAction(RemoveSelf::create());
            return;
        }
        tutorial_exit_ = Node::create();
        auto* panel = DrawNode::create();
        panel->drawSolidRect(Vec2::ZERO, Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.65f));
        const float cx = kDesignWidth * 0.5f;
        theme::DrawPanel(panel, Rect(cx - 310.0f, 245.0f, 620.0f, 230.0f), 12.0f,
                         theme::kPanelFill, theme::kPanelBorder);
        tutorial_exit_->addChild(panel);
        auto* swallow = EventListenerTouchOneByOne::create();
        swallow->setSwallowTouches(true);
        swallow->onTouchBegan = [dialog = tutorial_exit_](Touch*, Event*) { return dialog->isVisible(); };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, panel);
        auto* title = theme::MakeLabel("退出教程？", 24.0f, theme::kGold);
        title->setPosition(cx, 428.0f);
        tutorial_exit_->addChild(title);
        auto* hint = theme::MakeLabel("本次教学进度不会保留，正式冒险存档不受影响。",
                                      16.0f, theme::kTextDim);
        hint->setPosition(cx, 370.0f);
        tutorial_exit_->addChild(hint);
        auto* cancel = FlatButton::Create("继续教程", Size(184, 46), [this]() { ShowTutorialExit(); });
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

    void ShowTutorialCompletion()
    {
        if (!CanFinishTutorial())
        {
            ShowTutorialFailure("本场奖励尚未完整结算，可重新开始练习。");
            return;
        }
        BeginRelicModal("房间奖励已结算", 280.0f);
        auto* summary = theme::MakeWrappedLabel(tutorial_deck_summary_, 18.0f, 580.0f, theme::kText);
        summary->setPosition(kDesignWidth * 0.5f, 390.0f);
        relic_modal_->addChild(summary);
        const bool final_battle = tutorial_->controller.IsFinalBattle();
        AddPotionButton(final_battle ? "完成教程" : "返回地图 · 继续教程", 309.0f, [this, final_battle]() {
            if (tutorial_leaving_) return;
            if (!CanFinishTutorial())
            {
                ShowTutorialFailure("本场奖励尚未完整结算，可重新开始练习。");
                return;
            }
            tutorial_->controller.LeaveReward();
            const auto expected = final_battle ? TutorialStep::Complete : TutorialStep::EventMap;
            if (tutorial_->controller.Step() != expected)
            {
                ShowTutorialFailure("无法确认奖励步骤，可重新开始练习。");
                return;
            }
            tutorial_leaving_ = true;
            if (final_battle) SceneRouter::GoToTutorialEnd(tutorial_, true);
            else SceneRouter::GoToMap(tutorial_);
        }, true);
    }

    void ShowNextCardGroup()
    {
        auto& session = Session();
        gold_label_->setString("当前金币 " + std::to_string(session.gold()));
        if (cards_panel_ != nullptr)
        {
            cards_panel_->removeFromParent();
            cards_panel_ = nullptr;
        }
        cards_.clear();
        choices_.clear();
        selected_ = -1;
        confirm_ = nullptr;
        skip_ = nullptr;
        group_ = session.PendingCardRewardGroup();
        if (!group_)
        {
            scheduleOnce([this](float) { AfterCards(); }, 0.0f, "finish_card_rewards");
            return;
        }

        cards_panel_ = Node::create();
        addChild(cards_panel_);
        const bool bonus = *group_ != 0;
        auto* hint = theme::MakeLabel(
            bonus ? "狩猎斩杀追加奖励：选择一张牌加入牌组，或跳过这一组"
                : session.current_node_type() == NodeType::kBoss
                    ? "阶段首领奖励：选择一张稀有牌加入牌组（可跳过），随后选择首领遗物"
                    : "选择一张牌加入牌组，或跳过本次奖励",
            16.0f, theme::kTextDim);
        hint->setPosition(kDesignWidth * 0.5f, tutorial_ ? 494.0f : 512.0f);
        cards_panel_->addChild(hint);

        const auto offer = session.OpenCardRewards(*group_);
        if (!offer || offer->choices.empty())
        {
            // 候选不足或本次没有可发的牌时，不替玩家做决定：明确提示后由玩家确认跳过。
            hint->setString(bonus ? "狩猎斩杀追加奖励：本组没有可选的牌" : "本次奖励没有可选的牌");
            skip_ = FlatButton::Create("确认跳过", Size(240, 58), [this]() { SkipCard(); });
            skip_->SetAccent(true);
            skip_->setPosition(kDesignWidth * 0.5f, 120.0f);
            cards_panel_->addChild(skip_);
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
            cards_panel_->addChild(confirm_);

            skip_ = FlatButton::Create(bonus ? "跳过此组" : "跳过奖励", Size(240, 58),
                                       [this]() { SkipCard(); });
            skip_->setPosition(kDesignWidth * 0.5f + 140.0f, 120.0f);
            cards_panel_->addChild(skip_);
        }
    }

    void BuildCards()
    {
        const int count = static_cast<int>(choices_.size());
        for (int i = 0; i < count; ++i)
        {
            auto* card = CardView::Create(ToCardViewData(choices_[static_cast<std::size_t>(i)]));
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
        if (!group_)
        {
            return;
        }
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
        if (!group_ || selected_ < 0 || selected_ >= static_cast<int>(choices_.size()))
        {
            return;
        }
        ResolveCardReward(static_cast<std::size_t>(selected_));
    }

    void SkipCard()
    {
        ResolveCardReward(std::nullopt);
    }

    void ResolveCardReward(std::optional<std::size_t> selected)
    {
        if (!group_ || tutorial_leaving_) return;
        auto& session = Session();
        const auto before = session.deck().size();
        if (!session.ChooseCard(selected, *group_))
        {
            Toast::Show(this, selected ? "领取奖励失败" : "跳过奖励失败");
            return;
        }
        const auto after = session.deck().size();
        const auto* committed = selected && after == before + 1 ? &session.deck().back() : nullptr;
        if (tutorial_)
        {
            if ((selected && !committed) || (!selected && after != before))
            {
                group_.reset();
                ShowTutorialFailure("牌组变化与本次选择不一致，可重新开始练习。");
                return;
            }
            tutorial_->controller.CardRewardResolved(before, after);
            if (tutorial_overlay_) tutorial_overlay_->Refresh();
            if (!tutorial_deck_summary_.empty()) tutorial_deck_summary_ += '\n';
            tutorial_deck_summary_ += committed ? ("已加入「" + ToCardViewData(*committed).ListLabel() + "」")
                                                : "已跳过这组奖励";
            tutorial_deck_summary_ += " · 牌组 " + std::to_string(before) + " → " +
                                      std::to_string(after) + " 张";
        }
        AdvanceCardGroup(committed);
    }

    void AdvanceCardGroup(const CardData* committed = nullptr)
    {
        // 当前按钮仍处于触摸回调；先锁定本组，再于下一帧替换节点。
        group_.reset();
        if (confirm_ != nullptr) confirm_->SetEnabled(false);
        skip_->SetEnabled(false);
        auto& session = Session();
        if (!tutorial_ && session.HasUnsavedEventVictory() && !session.PendingCardRewardGroup())
        {
            // 普通事件战到最后一组战利品选牌确认后才有可序列化的胜利快照。
            if (!session.SaveWonEvent(SaveFilePath()))
            {
                Toast::Show(this, "战斗已获胜，但存档失败；继续后可重试保存");
            }
        }
        const auto advance = [this]() {
            scheduleOnce([this](float) { ShowNextCardGroup(); }, 0.0f, "next_card_reward");
        };
        if (committed == nullptr ||
            ShowCardReceipt(this, *committed, "已加入牌组", advance) == nullptr)
        {
            advance();
        }
    }

    void AfterCards()
    {
        if (tutorial_leaving_) return;
        auto& session = Session();
        const NodeType type = session.current_node_type();
        if (tutorial_ && !IsTutorialRoom())
        {
            ShowTutorialFailure("无法继续处理教程房间的奖励。");
            return;
        }
        if (type == NodeType::kEvent)
        {
            // 普通事件战先完成全部战后选牌，再由地图从正式 Reward 阶段继续处理事件。
            SceneRouter::GoToMap();
            return;
        }
        if (type == NodeType::kBattle || type == NodeType::kElite)
        {
            auto* run = session.run();
            const auto* assets = run == nullptr ? nullptr : run->Resources().Assets(battle::PlayerId{1});
            if (assets != nullptr && assets->potions.canGainPotion &&
                (!assets->drops.empty() || (tutorial_ && assets->potions.pending())))
            {
                if (const auto potion = run->RevealPotion(battle::PlayerId{1}))
                {
                    ShowPotionDrop(*potion);
                }
                else
                {
                    BeginRelicModal("战利品 · 药水暂时无法揭示", tutorial_ ? 290.0f : 240.0f);
                    AddPotionButton("重试", kDesignHeight * 0.5f - 25.0f,
                                    [this]() { AfterCards(); }, true);
                    if (tutorial_)
                    {
                        AddPotionButton("查看教程重试选项", 275.0f, [this]() { OpenTutorialRetry(); });
                    }
                }
                return;
            }
        }
        if (tutorial_)
        {
            ShowTutorialCompletion();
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

    void CloseRelicModal()
    {
        if (relic_modal_ == nullptr)
        {
            return;
        }
        Node* old = relic_modal_;
        relic_modal_ = nullptr;
        // 回调里可能正处在旧按钮的触摸事件中，推迟一帧再移除，避免释放正在使用的节点。
        old->setVisible(false);
        old->runAction(Sequence::create(DelayTime::create(0.0f), RemoveSelf::create(), nullptr));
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
        swallow->onTouchBegan = [modal = relic_modal_](Touch*, Event*) { return modal->isVisible(); };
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

    void AddPotionButton(const std::string& text, float y, std::function<void()> action,
                         bool accent = false)
    {
        auto* button = FlatButton::Create(text, Size(480, 46), std::move(action));
        button->SetAccent(accent);
        button->setPosition(kDesignWidth * 0.5f, y);
        relic_modal_->addChild(button);
    }

    void ShowPotionDrop(cts::content::PotionId id, bool replacing = false)
    {
        const auto& session = Session();
        const auto held = session.held_potions();
        const int capacity = session.potion_capacity();
        const bool full = held.size() >= static_cast<std::size_t>(capacity);
        const auto* info = cts::content::FindPotionInfo(id);
        const std::string name = info == nullptr ? "未知药水" : std::string(info->name);
        const float height = replacing ? 180.0f + held.size() * 58.0f : 340.0f;
        BeginRelicModal("战利品 · " + name, height);
        const float top = (kDesignHeight + height) * 0.5f;
        auto* hint = theme::MakeWrappedLabel(
            replacing ? "选择要替换的一瓶；没有确认前不会丢弃当前药水" :
                (info == nullptr ? std::string() : std::string(info->effect)),
            15.0f, 550.0f, theme::kTextDim);
        hint->setPosition(kDesignWidth * 0.5f, top - 82.0f);
        relic_modal_->addChild(hint);
        if (replacing)
        {
            float y = top - 133.0f;
            for (std::size_t slot = 0; slot < held.size(); ++slot)
            {
                const auto* old = cts::content::FindPotionInfo(held[slot]);
                const std::string old_name = old == nullptr ? "未知药水" : std::string(old->name);
                AddPotionButton("替换第 " + std::to_string(slot + 1) + " 栏 · " + old_name, y,
                                [this, slot]() { ResolvePotionDrop(true, slot); });
                y -= 58.0f;
            }
            AddPotionButton("返回药水奖励", y, [this, id]() { ShowPotionDrop(id); });
            return;
        }
        auto* slots = theme::MakeLabel("药水栏 " + std::to_string(held.size()) + " / " +
                                          std::to_string(capacity), 14.0f, theme::kTextDim);
        slots->setPosition(kDesignWidth * 0.5f, top - 133.0f);
        relic_modal_->addChild(slots);
        if (!full || !held.empty())
        {
            AddPotionButton(full ? "药水栏已满 · 选择替换" : "领取药水", top - 194.0f,
                            [this, id, full]() {
                                if (full) ShowPotionDrop(id, true);
                                else ResolvePotionDrop(true);
                            }, true);
        }
        AddPotionButton("跳过这瓶", top - 254.0f, [this]() { ResolvePotionDrop(false); });
    }

    void ResolvePotionDrop(bool take, std::optional<std::size_t> replacement = std::nullopt)
    {
        auto* run = Session().run();
        if (run != nullptr && run->ResolvePotion(battle::PlayerId{1}, take, replacement))
        {
            AfterCards();
        }
        else
        {
            Toast::Show(this, "无法处理该药水奖励");
        }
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
                auto& session = Session();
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
            auto& session = Session();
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
        if (id == kAstrolabe)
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
        if (BossTargetCount(id) > 0)
        {
            ShowBossTargetModal(id, 0);
            return;
        }
        CommitBossRelic(id, {}, "选择首领遗物失败");
    }

    void CommitBossRelic(cts::battle::RelicDefinitionId id,
                         const std::vector<std::size_t>& targets, const char* failure_message)
    {
        if (boss_relic_committed_)
        {
            return;
        }
        auto& session = Session();
        const bool has_card_effect = id == kAstrolabe || id == kPandorasBox || id == kCallingBell;
        const std::vector<CardData> before = has_card_effect ? session.deck() : std::vector<CardData>{};
        if (!session.ChooseBossRelic(id, targets))
        {
            Toast::Show(this, failure_message);
            return;
        }
        boss_relic_committed_ = true;
        pending_boss_relic_ = cts::battle::RelicDefinitionId{};
        boss_targets_.clear();
        CloseRelicModal();

        std::vector<CardReceiptEntry> entries;
        const auto& after = session.deck();
        if (id == kAstrolabe && before.size() == after.size())
        {
            // Target slots remain stable and contain the actual upgraded transformations.
            for (const auto slot : targets)
            {
                if (slot < after.size()) entries.push_back({after[slot], before[slot]});
            }
        }
        else if ((id == kPandorasBox && before.size() == after.size()) ||
                 (id == kCallingBell && after.size() == before.size() + 1))
        {
            // The box transforms in place. The bell appends its curse and can upgrade other cards.
            for (std::size_t i = 0; i < before.size(); ++i)
            {
                if (before[i].definition_id != after[i].definition_id ||
                    before[i].upgraded != after[i].upgraded)
                    entries.push_back({after[i], before[i]});
            }
            if (id == kCallingBell) entries.push_back({after.back(), std::nullopt});
        }
        ShowCardReceipts(this, std::move(entries), RelicName(id) + " · 牌组结果", [this]() {
            Session().AdvanceStage();
            SceneRouter::GoToMap();
        });
    }

    void ShowBossTargetModal(cts::battle::RelicDefinitionId id, int page)
    {
        auto& session = Session();
        const auto* run = session.run();
        if (run == nullptr || run->Resources().Players().empty())
        {
            return;
        }
        const auto& player = run->Resources().Players().front();
        const auto& deck = player.deck;
        const bool stamp = id == cts::content::BossRelicId(cts::content::StageBoss::Mirror, 3);
        const int need = BossTargetCount(id);
        if (pending_boss_relic_ != id)
        {
            pending_boss_relic_ = id;
            boss_targets_.clear();
        }
        std::vector<std::size_t> legal;
        if (stamp)
        {
            const auto offer = session.OpenBossRelics();
            if (offer && player.canAddCard) legal = offer->ValidStampSlots(deck);
            if (!boss_targets_.empty() &&
                !std::binary_search(legal.begin(), legal.end(), boss_targets_.front()))
            {
                boss_targets_.clear();
            }
        }
        else
        {
            for (std::size_t i = 0; i < deck.size(); ++i)
            {
                if (BossEditable(deck[i])) legal.push_back(i);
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
        BeginRelicModal(stamp ? "仿制印章 · 选择要升级并复制的牌" :
                        "选择 " + std::to_string(need) + " 张牌作为目标", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        float y = top - 100.0f;
        for (int i = 0; i < count; ++i)
        {
            const std::size_t index =
                legal[static_cast<std::size_t>(page * kPageSize + i)];
            const bool chosen =
                std::find(boss_targets_.begin(), boss_targets_.end(), index) != boss_targets_.end();
            std::string text = DeckEntryName(deck[index]);
            if (stamp)
            {
                text = "#" + std::to_string(index + 1) + "  " + text;
                const auto result = cts::content::BossStampForm(deck[index]);
                if (result && (result->definition != deck[index].definition || result->upgraded != deck[index].upgraded))
                {
                    text += "  →  " + DeckEntryName(*result);
                }
            }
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
            CommitBossRelic(id, targets, "这些目标无法选择，请重新选择");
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
        const auto offer = Session().OpenBossRelics();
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
        auto* hint = theme::MakeLabel("选择遗物；随机牌组变更会先展示结果", 13.0f, theme::kTextDim);
        hint->setPosition(kDesignWidth * 0.5f, 166.0f);
        relic_modal_->addChild(hint);
    }

    const std::shared_ptr<TutorialRunContext> tutorial_;
    TutorialOverlay* tutorial_overlay_ = nullptr;
    Node* tutorial_exit_ = nullptr;
    bool tutorial_leaving_ = false;
    std::string tutorial_deck_summary_;
    std::vector<CardData> choices_;
    std::vector<CardView*> cards_;
    Label* gold_label_ = nullptr;
    Node* cards_panel_ = nullptr;
    FlatButton* confirm_ = nullptr;
    FlatButton* skip_ = nullptr;
    int selected_ = -1;
    std::optional<std::size_t> group_;
    Node* relic_modal_ = nullptr;
    bool boss_relic_committed_ = false;
    cts::battle::RelicDefinitionId pending_boss_relic_{};
    std::vector<std::size_t> boss_targets_;
};

} // namespace

Scene* CreateRewardScene(std::shared_ptr<TutorialRunContext> tutorial)
{
    auto* scene = Scene::create();
    if (scene == nullptr) return nullptr;
    auto* layer = RewardLayer::Create(std::move(tutorial));
    if (layer == nullptr) return nullptr;
    scene->addChild(layer);
    return scene;
}

} // namespace cocosthespire
