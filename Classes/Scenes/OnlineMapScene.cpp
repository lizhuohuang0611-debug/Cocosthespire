#include "Common/Constants.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Common/GameSession.h"
#include "Common/GameTypes.h"
#include "Common/OnlineGame.h"
#include "Common/RelicInfo.h"
#include "Common/SceneRouter.h"
#include "Content/CardCatalog.h"
#include "Content/Characters.h"
#include "Content/Events/EventCatalog.h"
#include "Content/Potions/PotionCatalog.h"
#include "Content/Relics/BossRewards.h"
#include "Network/OnlineLobby.h"
#include "Scenes/Scenes.h"
#include "UI/CardReceipt.h"
#include "UI/CardView.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr auto kBossStampId = static_cast<std::uint64_t>(
    cts::content::BossRelicId(cts::content::StageBoss::Mirror, 3));

const char* RoomGlyph(cts::content::RoomType type)
{
    switch (type)
    {
        case cts::content::RoomType::Monster:
            return "战";
        case cts::content::RoomType::Elite:
            return "精";
        case cts::content::RoomType::Campfire:
            return "火";
        case cts::content::RoomType::Chest:
            return "宝";
        case cts::content::RoomType::Boss:
            return "首";
        case cts::content::RoomType::Shop:
            return "商";
        case cts::content::RoomType::Event:
            return "事";
        case cts::content::RoomType::Dragon:
            return "龙";
    }
    return "?";
}

Color3B RoomColor(cts::content::RoomType type)
{
    switch (type)
    {
        case cts::content::RoomType::Monster:
            return Color3B(126, 82, 82);
        case cts::content::RoomType::Elite:
            return Color3B(150, 104, 58);
        case cts::content::RoomType::Campfire:
            return Color3B(74, 118, 88);
        case cts::content::RoomType::Chest:
            return Color3B(138, 116, 52);
        case cts::content::RoomType::Boss:
            return Color3B(126, 54, 70);
        case cts::content::RoomType::Shop:
            return Color3B(64, 112, 138);
        case cts::content::RoomType::Event:
            return Color3B(104, 78, 140);
        case cts::content::RoomType::Dragon:
            return Color3B(152, 52, 64);
    }
    return Color3B(90, 96, 112);
}

std::string CardName(const cts::network::OnlineCardRef& card)
{
    const auto* info =
        cts::content::FindCardInfo(cts::battle::CardDefinitionId{card.definition});
    std::string name = info != nullptr ? std::string(info->name) : "卡牌";
    if (card.upgraded)
    {
        name += "+";
    }
    return name;
}

cts::battle::DeckEntry ToDeckEntry(const cts::network::OnlineCardRef& card)
{
    cts::battle::DeckEntry entry;
    entry.definition = cts::battle::CardDefinitionId{card.definition};
    entry.upgraded = card.upgraded;
    return entry;
}

CardViewData ToViewData(const cts::network::OnlineCardRef& card)
{
    return ToCardViewData(GameSession::BuildCardData(ToDeckEntry(card)));
}

std::string RelicLabel(std::uint64_t id)
{
    const cts::battle::RelicDefinitionId relic{static_cast<std::uint32_t>(id)};
    return RelicName(relic);
}

std::string RelicDesc(const std::string& name)
{
    const std::string text = RelicDescription(name);
    return text.empty() ? "（暂无说明）" : text;
}

std::string PotionLabel(std::uint32_t id)
{
    const auto* info = cts::content::FindPotionInfo(static_cast<cts::content::PotionId>(id));
    return info != nullptr ? std::string(info->name) : "药水";
}

std::string PotionDesc(std::uint32_t id)
{
    const auto* info = cts::content::FindPotionInfo(static_cast<cts::content::PotionId>(id));
    if (info != nullptr && !info->effect.empty())
    {
        return std::string(info->effect);
    }
    return "（暂无说明）";
}

class OnlineMapLayer : public Layer
{
public:
    static OnlineMapLayer* Create()
    {
        auto* layer = new (std::nothrow) OnlineMapLayer();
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
        content_ = Node::create();
        addChild(content_);
        Tick();
        schedule([this](float) { Tick(); }, 0.1f, "online_map_poll");
        return true;
    }

    void onExit() override
    {
        unschedule("online_map_poll");
        unschedule("online_map_leave");
        Layer::onExit();
    }

private:
    using ActionType = cts::network::OnlineAdventureActionType;
    using Phase = cts::network::OnlineAdventurePhase;
    using CardRef = cts::network::OnlineCardRef;
    using Clock = std::chrono::steady_clock;

    struct PendingCardAction
    {
        Phase phase;
        std::uint64_t revision;
        int stage;
        int node;
        std::uint64_t player;
        int index;
        int group;
        std::size_t deckSize;
        CardRef offer;
        Clock::time_point deadline;
    };

    struct CardReceipt
    {
        CardRef card;
        std::optional<CardRef> previous;
        const char* title;
    };

    static bool SameCard(const CardRef& a, const CardRef& b)
    {
        return a.definition == b.definition && a.upgraded == b.upgraded;
    }

    static battle::DeckEntry Entry(const CardRef& card)
    {
        return {battle::CardDefinitionId{card.definition}, card.upgraded};
    }

    static bool MatchesOffer(const CardRef& offer, const CardRef& committed)
    {
        if (SameCard(offer, committed))
        {
            return true;
        }
        // Relics can upgrade the acquisition (including an event card's tier ID).
        const auto upgraded = cts::content::NextCardUpgrade(Entry(offer));
        return upgraded && static_cast<std::uint32_t>(upgraded->definition) == committed.definition &&
               upgraded->upgraded == committed.upgraded;
    }

    void Tick()
    {
        auto& lobby = OnlineGame::Get().lobby();
        lobby.Poll();
        if (leaving_)
        {
            return;
        }
        const bool host = lobby.Hosting();
        const cts::network::OnlineAdventureView view = lobby.AdventureView();
        const bool wantDisconnected = !host && lobby.GuestAdventureStarted() &&
            (lobby.GuestDisconnected() || !lobby.GuestConnected());
        if (wantDisconnected)
        {
            if (!disconnected_)
            {
                pendingCard_.reset();
                cardReceipts_.clear();
                if (activeReceipt_ != nullptr)
                {
                    activeReceipt_->removeFromParent();
                    activeReceipt_ = nullptr;
                }
                CloseDeckPanel();
                CloseInfoPanel();
                routeDrawRev_ = 0;
            }
            if (!disconnected_ || !built_ || view.revision != shownRevision_)
            {
                disconnected_ = true;
                dirty_ = false;
                Rebuild(view);
            }
            return;
        }
        if (disconnected_)
        {
            disconnected_ = false;
            dirty_ = true;
        }

        const auto localSeat = static_cast<std::size_t>(host ? 0 : 1);
        if (localSeat < view.players.size())
        {
            ReadCardConfirmations(view, view.players[localSeat]);
        }
        ShowNextCardReceipt();
        if (!HasCardReceipt() && (host ? lobby.HostBattleStarted() : lobby.GuestBattleStarted()))
        {
            EnterBattle();
            return;
        }

        int step = -1;
        if (view.phase == Phase::RouteDraw)
        {
            const auto now = Clock::now();
            if (routeDrawRev_ != view.revision)
            {
                routeDrawRev_ = view.revision;
                routeDrawStart_ = now;
            }
            const float elapsed = std::chrono::duration<float>(now - routeDrawStart_).count();
            step = elapsed < 1.2f ? static_cast<int>(elapsed / 0.15f) : 99;
        }
        else
        {
            routeDrawRev_ = 0;
        }
        if (!built_ || dirty_ || view.revision != shownRevision_ || view.phase != shownPhase_ ||
            step != shownAnimStep_)
        {
            dirty_ = false;
            shownAnimStep_ = step;
            Rebuild(view);
        }
    }

    void ReadCardConfirmations(const cts::network::OnlineAdventureView& view,
                               const cts::network::OnlinePlayerAdventureView& me)
    {
        const bool newEventNotice = view.eventCardNoticeId > lastEventCardNotice_;
        if (pendingCard_)
        {
            const auto& pending = *pendingCard_;
            const bool sameRoom = view.stage == pending.stage && view.current == pending.node;
            const bool advancedAfterReward = pending.phase == Phase::RewardCards &&
                view.phase == Phase::Map && view.stage == pending.stage + 1 && view.current < 0;
            if (me.player != pending.player || (!sameRoom && !advancedAfterReward))
            {
                pendingCard_.reset();
            }
            else if (view.revision > pending.revision)
            {
                const bool samePhase = view.phase == pending.phase;
                const bool shop = pending.phase == Phase::Shop;
                const auto slot = static_cast<std::size_t>(pending.index);
                const bool sold = shop && samePhase && slot < me.shopCards.size() &&
                                  me.shopCards[slot].sold && SameCard(me.shopCards[slot].card, pending.offer);
                const bool rewardDone = !shop && (!samePhase || me.done ||
                    (pending.phase == Phase::RewardCards ? me.rewardCardGroup : view.eventGroup) != pending.group);
                // The guest has no dedicated action ACK. Only a newer committed deck and
                // the corresponding finished reward group / sold slot can confirm this click.
                const auto extra = newEventNotice ? static_cast<std::size_t>(std::count_if(
                    me.eventCardNotices.begin(), me.eventCardNotices.end(),
                    [](const auto& notice) { return !notice.previous; })) : 0;
                // The last battle choice can also settle an event in this same published view.
                // Event additions are appended later and get their own authoritative receipts.
                if (pending.index >= 0 && (sold || rewardDone) &&
                    me.deckCards.size() == pending.deckSize + 1 + extra &&
                    MatchesOffer(pending.offer, me.deckCards[pending.deckSize]))
                {
                    const char* title = shop ? "购买成功 · 已加入牌组" : pending.phase == Phase::EventCards
                        ? "事件奖励 · 已加入牌组" : "已加入牌组";
                    cardReceipts_.push_back({me.deckCards[pending.deckSize], std::nullopt, title});
                }
                if (sold || rewardDone || !samePhase || me.deckCards.size() != pending.deckSize)
                {
                    pendingCard_.reset();
                }
            }
        }

        if (newEventNotice)
        {
            lastEventCardNotice_ = view.eventCardNoticeId;
            for (const auto& notice : me.eventCardNotices)
            {
                cardReceipts_.push_back({notice.card, notice.previous, notice.previous
                    ? "事件所得 · 卡牌已转换" : "事件所得 · 已加入牌组"});
            }
        }
    }

    void ShowNextCardReceipt()
    {
        while (activeReceipt_ == nullptr && !cardReceipts_.empty())
        {
            const auto receipt = cardReceipts_.front();
            cardReceipts_.pop_front();
            const auto before = receipt.previous ? std::optional<CardData>{
                GameSession::BuildCardData(Entry(*receipt.previous))} : std::nullopt;
            activeReceipt_ = ShowCardReceipt(this, GameSession::BuildCardData(Entry(receipt.card)),
                receipt.title, [this]() { activeReceipt_ = nullptr; }, before ? &*before : nullptr);
        }
    }

    bool HasCardReceipt() const
    {
        return activeReceipt_ != nullptr || !cardReceipts_.empty();
    }

    bool ContentInputBlocked() const
    {
        return leaving_ || HasCardReceipt() || deckPanel_ != nullptr || infoPanel_ != nullptr;
    }

    void EnterBattle()
    {
        if (leaving_)
        {
            return;
        }
        leaving_ = true;
        unschedule("online_map_poll");
        scheduleOnce([](float) { SceneRouter::GoToOnlineBattle(); }, 0.0f, "online_map_leave");
    }

    void Submit(cts::network::OnlineAdventureAction action)
    {
        if (disconnected_ || ContentInputBlocked() ||
            (pendingCard_ && Clock::now() < pendingCard_->deadline))
        {
            return;
        }
        auto& lobby = OnlineGame::Get().lobby();
        std::optional<PendingCardAction> pending;
        if (action.type == ActionType::ChooseCard || action.type == ActionType::EventCard ||
            action.type == ActionType::ShopBuyCard)
        {
            const auto view = lobby.AdventureView();
            const std::size_t seat = lobby.Hosting() ? 0 : 1;
            const bool shop = action.type == ActionType::ShopBuyCard;
            const auto phase = shop ? Phase::Shop : action.type == ActionType::ChooseCard
                ? Phase::RewardCards : Phase::EventCards;
            if (view.revision != shownRevision_ || view.phase != phase || seat >= view.players.size())
            {
                return;
            }
            const auto& me = view.players[seat];
            const int group = phase == Phase::RewardCards ? me.rewardCardGroup : view.eventGroup;
            const auto index = static_cast<std::size_t>(action.arg);
            if (me.done || (phase == Phase::RewardCards && group != action.arg2) ||
                (shop && (index >= me.shopCards.size() || me.shopCards[index].sold)) ||
                (!shop && action.arg >= 0 && index >= me.cards.size()))
            {
                return;
            }
            // Track skips to suppress a double click, but never attach a card to them.
            const auto offer = shop ? me.shopCards[index].card : action.arg >= 0 ? me.cards[index] : CardRef{};
            pending = PendingCardAction{phase, view.revision, view.stage, view.current, me.player,
                action.arg, group, me.deckCards.size(), offer, Clock::now() + std::chrono::seconds(2)};
        }
        if (lobby.SubmitAdventureAction(action))
        {
            pendingCard_ = pending;
        }
        else if (!lobby.LastError().empty())
        {
            Toast::Show(this, lobby.LastError());
        }
        dirty_ = true;
    }

    void SubmitMapVote(int node)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::MapVote;
        action.arg = node;
        Submit(action);
    }

    void SubmitChooseCard(int index, int group)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::ChooseCard;
        action.arg = index;
        action.arg2 = group;
        Submit(action);
    }

    void SubmitChooseRelic(int index)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::ChooseRelic;
        action.arg = index;
        Submit(action);
    }

    void SubmitBossRelic(int index, int stampTarget = -1)
    {
        if (stampTarget >= 0)
        {
            auto& lobby = OnlineGame::Get().lobby();
            const auto view = lobby.AdventureView();
            const std::size_t seat = lobby.Hosting() ? 0 : 1;
            if (view.revision != shownRevision_ ||
                view.phase != cts::network::OnlineAdventurePhase::RewardBossRelic ||
                seat >= view.players.size()) return;
            const auto& me = view.players[seat];
            const auto slot = static_cast<std::size_t>(index);
            if (me.done || slot >= me.relicChoices.size() || me.relicChoices[slot].id != kBossStampId ||
                !std::binary_search(me.bossStampTargets.begin(), me.bossStampTargets.end(),
                                    static_cast<std::size_t>(stampTarget))) return;
        }
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::ChooseBossRelic;
        action.arg = index;
        action.arg2 = stampTarget;
        Submit(action);
    }

    void SubmitCamp(int type, int target)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::Camp;
        action.arg = type;
        action.arg2 = target;
        Submit(action);
    }

    void SubmitEventVote(int option, int target = -1)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::EventVote;
        action.arg = option;
        action.arg2 = target;
        Submit(action);
    }

    void SubmitEventCard(int index)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::EventCard;
        action.arg = index;
        Submit(action);
    }

    void SubmitShop(cts::network::OnlineAdventureActionType type, int arg, int arg2 = -1)
    {
        cts::network::OnlineAdventureAction action;
        action.type = type;
        action.arg = arg;
        action.arg2 = arg2;
        Submit(action);
    }

    void SubmitLeave()
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::LeaveRoom;
        Submit(action);
    }

    void SubmitChooseCharacter(std::uint32_t id)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::ChooseCharacter;
        action.arg = static_cast<int>(id);
        Submit(action);
    }

    void SubmitConfirmCharacter()
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::ConfirmCharacter;
        Submit(action);
    }

    void SubmitChooseAncient(int index)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::ChooseAncient;
        action.arg = index;
        Submit(action);
    }

    void SubmitConfirmAncient()
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::ConfirmAncient;
        Submit(action);
    }

    FlatButton* AddButton(const std::string& text, const Size& size, const Vec2& pos,
                          const std::function<void()>& callback, bool enabled = true,
                          bool accent = false, float font = 18.0f)
    {
        auto* button = FlatButton::Create(text, size, [this, callback]() {
            if (!ContentInputBlocked())
            {
                callback();
            }
        });
        button->SetEnabled(enabled);
        button->SetAccent(accent);
        button->SetFontSize(font);
        button->setPosition(pos);
        content_->addChild(button, 60);
        return button;
    }

    Label* AddLabel(const std::string& text, float size, const Vec2& pos,
                    const Color3B& color = theme::kText, float width = 0.0f)
    {
        Label* label = width > 0.0f ? theme::MakeWrappedLabel(text, size, width, color)
                                    : theme::MakeLabel(text, size, color);
        label->setPosition(pos);
        content_->addChild(label, 60);
        return label;
    }

    void BeginPanel(const std::string& title, float width, float height)
    {
        const Rect rect(kDesignWidth * 0.5f - width * 0.5f, kDesignHeight * 0.5f - height * 0.5f,
                        width, height);
        auto* panel = DrawNode::create();
        theme::DrawPanel(panel, rect, 12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                         theme::ToColor4F(theme::kGold, 0.6f));
        content_->addChild(panel, 40);
        AddLabel(title, 24.0f, Vec2(rect.getMidX(), rect.getMaxY() - 34.0f));
    }

    std::string LocalOffersKey(const cts::network::OnlineAdventureView& view,
                               int localSeat) const
    {
        std::string key = std::to_string(static_cast<int>(view.phase));
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return key;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        key += "|c";
        for (const auto& card : me.cards)
        {
            key += std::to_string(card.definition);
            key += card.upgraded ? "+" : "";
            key += ",";
        }
        key += "|r";
        for (const auto& relic : me.relicChoices)
        {
            key += std::to_string(relic.id);
            key += relic.taken ? "*" : "";
            key += ",";
        }
        key += "|s";
        for (const auto& card : me.shopCards)
        {
            key += std::to_string(card.card.definition);
            key += card.sold ? "*" : "";
            key += ",";
        }
        key += "|p";
        for (const auto& potion : me.shopPotions)
        {
            key += std::to_string(potion.potion);
            key += potion.sold ? "*" : "";
            key += ",";
        }
        // Hunt groups may repeat the same offers; never carry a selection across groups.
        key += "|h" + std::to_string(me.rewardCardGroup);
        key += "|d" + std::to_string(me.deckSize);
        key += "|g" + std::to_string(me.gold);
        key += "|e" + std::to_string(view.eventGroup) + ":" + std::to_string(view.eventChoice);
        return key;
    }

    static void DismissModal(Node*& panel)
    {
        if (panel != nullptr)
        {
            // Close buttons run inside the modal's own touch callback.
            panel->setVisible(false);
            panel->runAction(RemoveSelf::create());
            panel = nullptr;
        }
    }

    void CloseDeckPanel()
    {
        if (deckPanel_ != nullptr)
        {
            DismissModal(deckPanel_);
            deckCards_ = nullptr;
            deckPageLabel_ = nullptr;
            deckPrev_ = nullptr;
            deckNext_ = nullptr;
            deckTitle_ = nullptr;
            deckSwitch_ = nullptr;
        }
    }

    void CloseInfoPanel()
    {
        DismissModal(infoPanel_);
    }

    Node* MakeModalRoot(const Rect& rect)
    {
        auto* root = Node::create();
        addChild(root, 90); // Card receipts are above inspection panels.
        auto* veil = LayerColor::create(Color4B(0, 0, 0, 170), kDesignWidth, kDesignHeight);
        auto* listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);
        listener->onTouchBegan = [root](Touch*, Event*) { return root->isVisible(); };
        veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, veil);
        root->addChild(veil);
        auto* panel = DrawNode::create();
        theme::DrawPanel(panel, rect, 12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                         theme::ToColor4F(theme::kGold, 0.7f));
        root->addChild(panel);
        return root;
    }

    void OpenDeckPanel(int owner)
    {
        CloseDeckPanel();
        deckOwner_ = owner;
        deckPage_ = 0;
        const Rect rect(170.0f, 10.0f, 940.0f, 700.0f);
        deckPanel_ = MakeModalRoot(rect);

        deckTitle_ = theme::MakeLabel("当前牌组", 22.0f);
        deckTitle_->setPosition(rect.getMidX(), rect.getMaxY() - 32.0f);
        deckPanel_->addChild(deckTitle_);

        deckPageLabel_ = theme::MakeLabel("", 14.0f, theme::kTextDim);
        deckPageLabel_->setPosition(rect.getMidX(), rect.getMaxY() - 62.0f);
        deckPanel_->addChild(deckPageLabel_);

        deckCards_ = Node::create();
        deckPanel_->addChild(deckCards_, 2);

        deckPrev_ = FlatButton::Create("上一页", Size(140, 44), [this]() {
            if (deckPage_ > 0)
            {
                --deckPage_;
                RefreshDeckPage();
            }
        });
        deckPrev_->setPosition(rect.getMidX() - 260.0f, rect.origin.y + 44.0f);
        deckPanel_->addChild(deckPrev_);

        deckNext_ = FlatButton::Create("下一页", Size(140, 44), [this]() {
            if (deckPage_ + 1 < deckPageCount_)
            {
                ++deckPage_;
                RefreshDeckPage();
            }
        });
        deckNext_->setPosition(rect.getMidX() + 260.0f, rect.origin.y + 44.0f);
        deckPanel_->addChild(deckNext_);

        deckSwitch_ = FlatButton::Create("查看队友牌组", Size(160, 44), [this]() {
            deckOwner_ = 1 - deckOwner_;
            deckPage_ = 0;
            RefreshDeckPage();
        });
        deckSwitch_->setPosition(rect.getMidX() - 80.0f, rect.origin.y + 44.0f);
        deckPanel_->addChild(deckSwitch_);

        auto* close = FlatButton::Create("关闭", Size(140, 46), [this]() { CloseDeckPanel(); });
        close->setPosition(rect.getMidX() + 90.0f, rect.origin.y + 44.0f);
        deckPanel_->addChild(close);

        RefreshDeckPage();
    }

    void RefreshDeckPage()
    {
        if (deckCards_ == nullptr)
        {
            return;
        }
        deckCards_->removeAllChildren();
        const cts::network::OnlineAdventureView view = OnlineGame::Get().lobby().AdventureView();
        std::vector<cts::network::OnlineCardRef> deck;
        if (deckOwner_ >= 0 && deckOwner_ < static_cast<int>(view.players.size()))
        {
            deck = view.players[static_cast<std::size_t>(deckOwner_)].deckCards;
        }
        if (deckTitle_ != nullptr)
        {
            std::string who = deckOwner_ == 0 ? "房主牌组" : "访客牌组";
            if (OnlineGame::Get().lobby().Hosting() && deckOwner_ == 0)
            {
                who = "我的牌组（房主）";
            }
            else if (!OnlineGame::Get().lobby().Hosting() && deckOwner_ == 1)
            {
                who = "我的牌组（访客）";
            }
            else
            {
                who = "队友牌组（" + who + "）";
            }
            deckTitle_->setString(who + " · 共 " + std::to_string(deck.size()) + " 张");
        }
        if (deckSwitch_ != nullptr)
        {
            const int localSeat = OnlineGame::Get().lobby().Hosting() ? 0 : 1;
            deckSwitch_->SetText(deckOwner_ == localSeat ? "查看队友牌组" : "查看我的牌组");
        }
        const int perPage = 8;
        deckPageCount_ =
            std::max(1, (static_cast<int>(deck.size()) + perPage - 1) / perPage);
        deckPage_ = std::max(0, std::min(deckPage_, deckPageCount_ - 1));
        if (deckPageLabel_ != nullptr)
        {
            deckPageLabel_->setString("第 " + std::to_string(deckPage_ + 1) + " / " +
                                      std::to_string(deckPageCount_) + " 页");
        }
        if (deckPrev_ != nullptr)
        {
            deckPrev_->SetEnabled(deckPage_ > 0);
        }
        if (deckNext_ != nullptr)
        {
            deckNext_->SetEnabled(deckPage_ + 1 < deckPageCount_);
        }
        if (deck.empty())
        {
            auto* empty = theme::MakeLabel("牌组为空", 20.0f, theme::kTextDim);
            empty->setPosition(kDesignWidth * 0.5f, 360.0f);
            deckCards_->addChild(empty);
            return;
        }
        const int start = deckPage_ * perPage;
        const int count = std::min(perPage, static_cast<int>(deck.size()) - start);
        const float scale = 1.2f;
        const float cardWidth = kCardWidth * scale;
        const float cardHeight = kCardHeight * scale;
        const float gapX = 24.0f;
        const float gapY = 24.0f;
        const float top = 620.0f;
        for (int i = 0; i < count; ++i)
        {
            const int row = i / 4;
            const int column = i % 4;
            const int rowStart = row * 4;
            const int rowCount = std::min(4, count - rowStart);
            const float rowWidth = rowCount * cardWidth + (rowCount - 1) * gapX;
            const float startX = kDesignWidth * 0.5f - rowWidth * 0.5f + cardWidth * 0.5f;
            const float x = startX + column * (cardWidth + gapX);
            const float y = top - row * (cardHeight + gapY) - cardHeight * 0.5f;
            auto* cardView = CardView::Create(
                ToViewData(deck[static_cast<std::size_t>(start + i)]));
            cardView->setScale(scale);
            cardView->setPosition(x, y);
            deckCards_->addChild(cardView);
        }
    }

    void OpenInfoPanel()
    {
        CloseInfoPanel();
        const Rect rect(160.0f, 10.0f, 960.0f, 700.0f);
        infoPanel_ = MakeModalRoot(rect);
        const cts::network::OnlineAdventureView view = OnlineGame::Get().lobby().AdventureView();
        const int localSeat = OnlineGame::Get().lobby().Hosting() ? 0 : 1;

        auto* title = theme::MakeLabel("遗物与药水", 22.0f);
        title->setPosition(rect.getMidX(), rect.getMaxY() - 32.0f);
        infoPanel_->addChild(title);

        const char* seatNames[2] = {"房主", "访客"};
        for (int p = 0; p < 2 && p < static_cast<int>(view.players.size()); ++p)
        {
            const auto& player = view.players[static_cast<std::size_t>(p)];
            const float colX = rect.origin.x + 36.0f + static_cast<float>(p) * 470.0f;
            const float colWidth = 430.0f;
            float y = rect.getMaxY() - 86.0f;

            std::string head = std::string(p == localSeat ? "你" : "队友") + "（" + seatNames[p] + "）";
            head += "  HP " + std::to_string(player.hp) + "/" + std::to_string(player.maxHp);
            head += "  金币 " + std::to_string(player.gold);
            head += "  牌组 " + std::to_string(player.deckSize);
            if (player.character != 0)
            {
                if (const auto* info = cts::content::FindCharacterInfo(
                        static_cast<cts::battle::CharacterDefinitionId>(player.character)))
                {
                    head += "  ";
                    head += std::string(info->name);
                }
            }
            addInfoLine(head, 16.0f, colX, y, colWidth, theme::kGold, 0.0f);
            y -= 34.0f;

            auto addSection = [&](const std::string& text, float size, const Color3B& color,
                                  float gap) {
                auto* label = theme::MakeWrappedLabel(text, size, colWidth, color);
                label->setAnchorPoint(Vec2(0.0f, 1.0f));
                label->setPosition(colX, y);
                infoPanel_->addChild(label);
                y -= label->getContentSize().height + gap;
            };

            addSection("遗物（" + std::to_string(player.relics.size()) + "）", 15.0f,
                       theme::kText, 4.0f);
            if (player.relics.empty())
            {
                addSection("  无", 13.0f, theme::kTextDim, 8.0f);
            }
            for (const auto relic : player.relics)
            {
                if (y < rect.origin.y + 180.0f)
                {
                    addSection("  …其余遗物请在战斗中查看", 13.0f, theme::kTextDim, 6.0f);
                    break;
                }
                const std::string name = RelicLabel(relic);
                addSection("· " + name + "：" + RelicDesc(name), 13.0f, theme::kTextDim, 6.0f);
            }

            std::string potionHead = "药水（" + std::to_string(player.potions.size()) + "/" +
                                     std::to_string(player.potionCapacity > 0
                                                        ? player.potionCapacity
                                                        : 3) +
                                     "）";
            addSection(potionHead, 15.0f, theme::kText, 4.0f);
            if (player.potions.empty())
            {
                addSection("  无", 13.0f, theme::kTextDim, 8.0f);
            }
            for (const auto potion : player.potions)
            {
                if (y < rect.origin.y + 80.0f)
                {
                    addSection("  …", 13.0f, theme::kTextDim, 6.0f);
                    break;
                }
                addSection("· " + PotionLabel(potion) + "：" + PotionDesc(potion), 13.0f,
                           theme::kTextDim, 6.0f);
            }
        }

        auto* close = FlatButton::Create("关闭", Size(150, 46), [this]() { CloseInfoPanel(); });
        close->setPosition(rect.getMidX(), rect.origin.y + 42.0f);
        infoPanel_->addChild(close);
    }

    void addInfoLine(const std::string& text, float size, float x, float y, float width,
                     const Color3B& color, float gap)
    {
        (void)width;
        (void)gap;
        auto* label = theme::MakeLabel(text, size, color);
        label->setAnchorPoint(Vec2(0.0f, 0.5f));
        label->setPosition(x, y);
        infoPanel_->addChild(label);
    }

    void BuildHeader(const cts::network::OnlineAdventureView& view, int localSeat,
                     const std::string& title)
    {
        AddLabel(title, 24.0f, Vec2(24.0f, 694.0f), theme::kGold)->setAnchorPoint(
            Vec2(0.0f, 0.5f));

        AddButton("退出联机", Size(120, 44), Vec2(1200.0f, 690.0f), []() {
            OnlineGame::Get().lobby().CloseAll();
            OnlineGame::Get().Reset();
            SceneRouter::GoToMainMenu();
        });
        AddButton("查看牌组", Size(130, 44), Vec2(1050.0f, 690.0f), [this, localSeat]() {
            OpenDeckPanel(localSeat);
        }, !disconnected_);
        AddButton("遗物/药水", Size(130, 44), Vec2(900.0f, 690.0f), [this]() {
            OpenInfoPanel();
        }, !disconnected_);

        const char* seatNames[2] = {"房主", "访客"};
        std::string players;
        for (std::size_t i = 0; i < view.players.size() && i < 2; ++i)
        {
            const auto& p = view.players[i];
            if (i > 0)
            {
                players += "   |   ";
            }
            players += seatNames[i];
            if (static_cast<int>(i) == localSeat)
            {
                players += "(你)";
            }
            if (p.character != 0)
            {
                if (const auto* info = cts::content::FindCharacterInfo(
                        static_cast<cts::battle::CharacterDefinitionId>(p.character)))
                {
                    players += " " + std::string(info->name);
                }
            }
            players += " HP " + std::to_string(p.hp) + "/" + std::to_string(p.maxHp) +
                       " 金币 " + std::to_string(p.gold) +
                       " 牌组 " + std::to_string(p.deckSize);
            if (view.phase == cts::network::OnlineAdventurePhase::Map)
            {
                players += p.vote >= 0 ? " 已投票" : " 未投票";
            }
            else if (p.done)
            {
                players += " 已完成";
            }
        }
        AddLabel(players, 15.0f, Vec2(24.0f, 668.0f), theme::kTextDim)->setAnchorPoint(
            Vec2(0.0f, 0.5f));

        if (view.phase == cts::network::OnlineAdventurePhase::CharacterSelect ||
            view.phase == cts::network::OnlineAdventurePhase::AncientSelect ||
            localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        std::string line = "你的遗物：";
        if (me.relics.empty())
        {
            line += "无";
        }
        for (std::size_t i = 0; i < me.relics.size() && i < 4; ++i)
        {
            if (i > 0)
            {
                line += "、";
            }
            line += RelicLabel(me.relics[i]);
        }
        if (me.relics.size() > 4)
        {
            line += " 等" + std::to_string(me.relics.size()) + "件";
        }
        line += "   药水（" + std::to_string(me.potions.size()) + "/" +
                std::to_string(me.potionCapacity > 0 ? me.potionCapacity : 3) + "）：";
        if (me.potions.empty())
        {
            line += "无";
        }
        for (std::size_t i = 0; i < me.potions.size(); ++i)
        {
            if (i > 0)
            {
                line += "、";
            }
            line += PotionLabel(me.potions[i]);
        }
        AddLabel(line, 13.0f, Vec2(24.0f, 644.0f), theme::kTextDim)->setAnchorPoint(
            Vec2(0.0f, 0.5f));
    }

    void Rebuild(const cts::network::OnlineAdventureView& view)
    {
        const bool first = !built_;
        const bool phaseChanged = first || view.phase != shownPhase_;
        const std::uint64_t previousRevision = shownRevision_;
        (void)previousRevision;
        built_ = true;
        shownRevision_ = view.revision;
        shownPhase_ = view.phase;

        auto& lobby = OnlineGame::Get().lobby();
        const int localSeat = lobby.Hosting() ? 0 : 1;

        if (!lobby.Hosting() && !lobby.GuestAdventureStarted())
        {
            content_->removeAllChildren();
            AddLabel("尚未进入联机冒险，正在返回主菜单", 26.0f, Vec2(640.0f, 380.0f));
            AddButton("返回主菜单", Size(200, 50), Vec2(640.0f, 300.0f), []() {
                OnlineGame::Get().Reset();
                SceneRouter::GoToMainMenu();
            });
            return;
        }

        const std::string localKey = LocalOffersKey(view, localSeat);
        bool localDone = true;
        if (localSeat >= 0 && localSeat < static_cast<int>(view.players.size()))
        {
            localDone = view.players[static_cast<std::size_t>(localSeat)].done;
        }
        if (first || phaseChanged || localDone || localKey != lastLocalKey_)
        {
            campMode_ = -1;
            shopRemoveMode_ = false;
            selectedCard_ = -1;
        }
        lastLocalKey_ = localKey;
        if (!view.eventTrade || view.current != shownTradeNode_)
        {
            eventTradePage_ = 0;
        }
        shownTradeNode_ = view.eventTrade ? view.current : -1;
        if (view.phase != Phase::RewardBossRelic || view.stage != shownBossStage_ ||
            view.current != shownBossNode_)
        {
            bossStampChoice_ = -1;
            bossStampPage_ = 0;
        }
        shownBossStage_ = view.stage;
        shownBossNode_ = view.current;
        if (phaseChanged)
        {
            CloseDeckPanel();
            CloseInfoPanel();
        }

        content_->removeAllChildren();

        std::string title = "联机合作 · " +
                            (view.finalMap ? std::string("最终地图")
                                           : ("第 " + std::to_string(view.stage) + " 阶段"));
        if (view.phase == cts::network::OnlineAdventurePhase::CharacterSelect)
        {
            title = "联机合作 · 选择角色";
        }
        else if (view.phase == cts::network::OnlineAdventurePhase::AncientSelect)
        {
            title = "联机合作 · 先古遗物";
        }
        BuildHeader(view, localSeat, title);

        if (!view.message.empty())
        {
            AddLabel(view.message, 15.0f, Vec2(640.0f, 78.0f), theme::kHp);
        }

        if (disconnected_)
        {
            BuildDisconnected();
            return;
        }

        switch (view.phase)
        {
            case cts::network::OnlineAdventurePhase::CharacterSelect:
                BuildCharacterSelect(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::AncientSelect:
                BuildAncientSelect(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::Map:
                BuildMap(view, 0);
                break;
            case cts::network::OnlineAdventurePhase::RouteDraw:
                BuildMap(view, shownAnimStep_);
                break;
            case cts::network::OnlineAdventurePhase::Battle:
                if (lobby.Hosting() && lobby.Host() != nullptr && !lobby.Host()->BattleRunning())
                {
                    AddLabel("等待队友重新连接并同步战斗…", 24.0f, Vec2(640.0f, 360.0f),
                             theme::kGold);
                }
                else
                {
                    AddLabel("双方正在战斗中…", 26.0f, Vec2(640.0f, 360.0f));
                }
                break;
            case cts::network::OnlineAdventurePhase::RewardCards:
                BuildRewardCards(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::RewardRelic:
                BuildRelicChoice(view, localSeat, "精英遗物奖励", "放弃遗物");
                break;
            case cts::network::OnlineAdventurePhase::RewardBossRelic:
                BuildBossRelic(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::Chest:
                BuildRelicChoice(view, localSeat, "宝箱遗物", "放弃离开");
                break;
            case cts::network::OnlineAdventurePhase::Campfire:
                BuildCampfire(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::Event:
                BuildEvent(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::EventCards:
                BuildEventCards(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::Shop:
                BuildShop(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::Finished:
                BuildResult(true);
                break;
            case cts::network::OnlineAdventurePhase::Defeat:
                BuildResult(false);
                break;
        }
    }

    void BuildDisconnected()
    {
        BeginPanel("连接已断开", 660.0f, 280.0f);
        AddLabel("与房主的连接已断开", 22.0f, Vec2(640.0f, 430.0f), theme::kHp);
        AddLabel("当前战斗与地图进度保留在房主处，重新连接即可恢复。", 15.0f,
                 Vec2(640.0f, 380.0f), theme::kTextDim);
        AddButton("重新连接", Size(220, 54), Vec2(540.0f, 300.0f), [this]() {
            auto& lobby = OnlineGame::Get().lobby();
            if (!lobby.ReconnectGuest())
            {
                const std::string error = lobby.LastError();
                Toast::Show(this, error.empty() ? "无法重新连接" : error);
                return;
            }
            Toast::Show(this, "正在重新连接…");
            dirty_ = true;
        }, true, true);
        AddButton("返回主菜单", Size(220, 54), Vec2(760.0f, 300.0f), []() {
            OnlineGame::Get().lobby().LeaveGuest();
            OnlineGame::Get().lobby().CloseAll();
            OnlineGame::Get().Reset();
            SceneRouter::GoToMainMenu();
        });
    }

    void BuildCharacterSelect(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        AddLabel("双方各自选择角色并确定后，进入先古遗物选择", 17.0f, Vec2(640.0f, 600.0f),
                 theme::kTextDim);
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        const int mateSeat = 1 - localSeat;
        const auto& all = cts::content::Characters();
        const int count = static_cast<int>(all.size());
        for (int i = 0; i < count; ++i)
        {
            const auto& info = all[static_cast<std::size_t>(i)];
            const std::uint32_t id = static_cast<std::uint32_t>(info.id);
            const bool selected = me.character == id;
            const float x = 640.0f + (static_cast<float>(i) - (count - 1) * 0.5f) * 300.0f;
            std::string buttonText = std::string(info.name);
            if (selected)
            {
                buttonText += "（已选）";
            }
            AddButton(buttonText, Size(250, 120), Vec2(x, 400.0f),
                      [this, id]() { SubmitChooseCharacter(id); },
                      !me.characterConfirmed, selected, 22.0f);
            int maxHp = 0;
            if (info.definition.has_value())
            {
                maxHp = info.definition->baseMaxHp;
            }
            std::string detail = "生命 " + std::to_string(maxHp) +
                                 "\n初始遗物：" + std::string(info.relicName);
            Label* label = theme::MakeWrappedLabel(detail, 14.0f, 260.0f, theme::kTextDim);
            label->setPosition(x, 295.0f);
            content_->addChild(label, 60);
        }

        std::string status;
        if (me.characterConfirmed)
        {
            status = "你已确定角色，等待队友确定…";
        }
        else if (me.character != 0)
        {
            status = "已选择角色，点击「确定角色」";
        }
        else
        {
            status = "请选择一个角色";
        }
        AddLabel(status, 18.0f, Vec2(640.0f, 200.0f), theme::kGold);
        AddButton("确定角色", Size(240, 56), Vec2(640.0f, 140.0f),
                  [this]() { SubmitConfirmCharacter(); },
                  me.character != 0 && !me.characterConfirmed, true, 20.0f);

        if (mateSeat >= 0 && mateSeat < static_cast<int>(view.players.size()))
        {
            const auto& mate = view.players[static_cast<std::size_t>(mateSeat)];
            std::string mateText = mate.characterConfirmed
                                       ? "队友已确定角色"
                                       : (mate.character != 0 ? "队友已选择角色，尚未确定"
                                                              : "队友尚未选择角色");
            AddLabel(mateText, 16.0f, Vec2(640.0f, 92.0f), theme::kTextDim);
        }
    }

    void BuildAncientSelect(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        AddLabel("双方各自选择一件先古遗物并确定后，进入地图", 17.0f, Vec2(640.0f, 610.0f),
                 theme::kTextDim);
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        const int mateSeat = 1 - localSeat;

        if (me.ancientConfirmed)
        {
            std::string chosenName = "已确定的先古遗物";
            for (const auto& choice : me.ancientChoices)
            {
                if (choice.id == me.ancientId)
                {
                    chosenName = choice.name;
                    break;
                }
            }
            AddLabel("你已确定：" + chosenName, 24.0f, Vec2(640.0f, 390.0f), theme::kGold);
            AddLabel("等待队友选择并确定先古遗物…", 18.0f, Vec2(640.0f, 330.0f),
                     theme::kTextDim);
        }
        else if (me.ancientChoices.empty())
        {
            AddLabel("等待双方确定角色后生成先古遗物…", 20.0f, Vec2(640.0f, 380.0f),
                     theme::kTextDim);
        }
        else
        {
            const int count = static_cast<int>(me.ancientChoices.size());
            for (int i = 0; i < count; ++i)
            {
                const auto& choice = me.ancientChoices[static_cast<std::size_t>(i)];
                const bool selected = me.ancientSelection == i;
                const float x = 640.0f +
                                (static_cast<float>(i) - (count - 1) * 0.5f) * 350.0f;
                std::string buttonText = choice.name;
                if (selected)
                {
                    buttonText += "（已选）";
                }
                AddButton(buttonText, Size(310, 62), Vec2(x, 440.0f),
                          [this, i]() { SubmitChooseAncient(i); }, true, selected, 20.0f);
                Label* effect = theme::MakeWrappedLabel(choice.effect, 14.0f, 300.0f,
                                                        theme::kTextDim);
                effect->setPosition(x, 340.0f);
                content_->addChild(effect, 60);
                std::string cost;
                if (choice.hpCost > 0)
                {
                    cost += "生命 -" + std::to_string(choice.hpCost) + "  ";
                }
                if (choice.maxHpCost > 0)
                {
                    cost += "最大生命 -" + std::to_string(choice.maxHpCost) + "  ";
                }
                if (choice.starterCount > 0)
                {
                    cost += "初始牌 " + std::to_string(choice.starterCount) + " 张";
                }
                if (!cost.empty())
                {
                    AddLabel(cost, 13.0f, Vec2(x, 250.0f), theme::kTextDim);
                }
            }
            AddLabel(me.ancientSelection >= 0 ? "已选择先古遗物，点击「确定先古遗物」"
                                              : "请选择一件先古遗物",
                     18.0f, Vec2(640.0f, 190.0f), theme::kGold);
            AddButton("确定先古遗物", Size(260, 56), Vec2(640.0f, 130.0f),
                      [this]() { SubmitConfirmAncient(); },
                      me.ancientSelection >= 0, true, 20.0f);
        }

        if (mateSeat >= 0 && mateSeat < static_cast<int>(view.players.size()))
        {
            const auto& mate = view.players[static_cast<std::size_t>(mateSeat)];
            std::string mateText = mate.ancientConfirmed
                                       ? "队友已确定先古遗物"
                                       : (mate.ancientSelection >= 0
                                              ? "队友已选择先古遗物，尚未确定"
                                              : "队友正在选择先古遗物…");
            AddLabel(mateText, 16.0f, Vec2(640.0f, 82.0f), theme::kTextDim);
        }
    }

    Vec2 NodePosition(const cts::network::OnlineAdventureView& view,
                      const cts::network::OnlineMapNodeView& node) const
    {
        const float x = 640.0f + static_cast<float>(node.column - 2) * 150.0f;
        const float y = view.finalMap
                            ? 330.0f + static_cast<float>(node.floor - 1) * 180.0f
                            : 125.0f + static_cast<float>(node.floor - 1) * 44.0f;
        return Vec2(x, y);
    }

    void BuildMap(const cts::network::OnlineAdventureView& view, int animStep)
    {
        const bool routeDraw = view.phase == cts::network::OnlineAdventurePhase::RouteDraw;
        float topY = view.finalMap ? 520.0f : 565.0f;
        std::vector<int> votedNodes;
        for (const auto& player : view.players)
        {
            if (player.vote >= 0 &&
                std::find(votedNodes.begin(), votedNodes.end(), player.vote) == votedNodes.end())
            {
                votedNodes.push_back(player.vote);
            }
        }
        int highlightNode = -1;
        if (routeDraw)
        {
            if (animStep < 0 || animStep >= 99 || votedNodes.empty())
            {
                highlightNode = view.drawChosen;
            }
            else
            {
                highlightNode = votedNodes[static_cast<std::size_t>(animStep) %
                                           votedNodes.size()];
            }
        }
        std::string hint;
        if (!routeDraw)
        {
            hint = "选择路线：双方选择相同路线会直接进入；不同则随机选一条（金色=房主 青色=访客）";
        }
        else if (highlightNode == view.drawChosen && animStep >= 99)
        {
            std::string who = "队伍";
            for (std::size_t p = 0; p < view.players.size() && p < 2; ++p)
            {
                if (view.players[p].vote == view.drawChosen)
                {
                    who = p == 0 ? "房主" : "访客";
                }
            }
            hint = "随机抽取结果：抽中了" + who + "的选择";
        }
        else
        {
            hint = "双方路线不同，正在随机抽取…";
        }
        AddLabel(hint, 16.0f, Vec2(640.0f, topY + 32.0f),
                 routeDraw ? theme::kGold : theme::kTextDim);

        std::map<int, Vec2> positions;
        std::map<int, bool> visited;
        for (const auto& node : view.nodes)
        {
            positions[node.id] = NodePosition(view, node);
            visited[node.id] = node.visited;
        }
        auto* edges = DrawNode::create();
        for (const auto& node : view.nodes)
        {
            for (const int next : node.next)
            {
                const auto it = positions.find(next);
                if (it == positions.end())
                {
                    continue;
                }
                const bool nextVisited = visited[next];
                const bool walked = node.visited && nextVisited;
                edges->drawSegment(positions[node.id], it->second, walked ? 2.5f : 1.5f,
                                   theme::ToColor4F(walked ? theme::kGold : Color3B(64, 70, 92),
                                                    walked ? 0.7f : 0.5f));
            }
        }
        content_->addChild(edges, 5);
        for (const auto& node : view.nodes)
        {
            const bool available =
                !routeDraw &&
                std::find(view.available.begin(), view.available.end(), node.id) !=
                    view.available.end();
            const bool isVoted =
                routeDraw &&
                std::find(votedNodes.begin(), votedNodes.end(), node.id) != votedNodes.end();
            const bool isHighlight = routeDraw && node.id == highlightNode;
            auto* root = Node::create();
            root->setPosition(positions[node.id]);
            content_->addChild(root, (available || isVoted) ? 20 : 10);
            if (available)
            {
                auto* ring = DrawNode::create();
                ring->drawCircle(Vec2::ZERO, 26.0f, 0, 32, false,
                                 theme::ToColor4F(theme::kGold, 0.85f));
                root->addChild(ring);
            }
            if (isVoted)
            {
                auto* ring = DrawNode::create();
                const float radius = isHighlight ? 31.0f : 26.0f;
                ring->drawCircle(Vec2::ZERO, radius, 0, 32, false,
                                 theme::ToColor4F(isHighlight ? Color3B(255, 230, 130)
                                                              : Color3B(130, 150, 190),
                                                  isHighlight ? 1.0f : 0.8f));
                if (isHighlight)
                {
                    ring->drawSolidCircle(Vec2::ZERO, radius + 6.0f, 0, 32,
                                          theme::ToColor4F(Color3B(255, 220, 110), 0.28f));
                }
                root->addChild(ring);
            }
            auto* body = DrawNode::create();
            Color3B color = RoomColor(node.type);
            if (!available && !isVoted && !node.visited &&
                (routeDraw || node.id != view.current))
            {
                color = theme::LerpColor(color, Color3B(40, 44, 56), 0.55f);
            }
            const bool displayCurrent = !routeDraw && node.id == view.current;
            body->drawSolidCircle(Vec2::ZERO, 18.0f, 0, 24, theme::ToColor4F(color));
            body->drawCircle(Vec2::ZERO, 18.0f, 0, 24, false,
                             theme::ToColor4F(displayCurrent ? theme::kGold
                                                             : Color3B(210, 216, 230),
                                              displayCurrent ? 0.95f : 0.55f));
            root->addChild(body);
            auto* glyph = theme::MakeLabel(node.visited ? "✓" : RoomGlyph(node.type),
                                           node.visited ? 15.0f : 14.0f);
            root->addChild(glyph, 2);

            for (std::size_t p = 0; p < view.players.size() && p < 2; ++p)
            {
                if (view.players[p].vote == node.id)
                {
                    auto* marker = DrawNode::create();
                    const Vec2 offset(p == 0 ? -13.0f : 13.0f, 17.0f);
                    marker->drawSolidCircle(offset, 7.5f, 0, 16,
                                            theme::ToColor4F(p == 0 ? Color3B(255, 208, 96)
                                                                    : Color3B(96, 210, 220)));
                    root->addChild(marker, 4);
                    auto* tag = theme::MakeLabel(p == 0 ? "房" : "访", 10.0f);
                    tag->setPosition(offset);
                    root->addChild(tag, 5);
                }
            }
            if (isHighlight)
            {
                auto* tag = theme::MakeLabel("抽取中", 12.0f, Color3B(255, 235, 150));
                tag->setPosition(Vec2(0.0f, -32.0f));
                root->addChild(tag, 6);
            }
            if (available)
            {
                const int nodeId = node.id;
                auto* listener = EventListenerTouchOneByOne::create();
                listener->setSwallowTouches(true);
                listener->onTouchBegan = [root](Touch* touch, Event*) {
                    return root->convertToNodeSpace(touch->getLocation()).length() <= 28.0f;
                };
                listener->onTouchEnded = [this, root, nodeId](Touch* touch, Event*) {
                    if (root->convertToNodeSpace(touch->getLocation()).length() <= 28.0f)
                    {
                        SubmitMapVote(nodeId);
                    }
                };
                root->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener,
                                                                                  root);
            }
        }
    }

    std::string WaitText(const cts::network::OnlineAdventureView& view, int localSeat) const
    {
        const int other = 1 - localSeat;
        if (other >= 0 && other < static_cast<int>(view.players.size()))
        {
            const auto& mate = view.players[static_cast<std::size_t>(other)];
            if (!mate.done)
            {
                return "等待队友操作…";
            }
        }
        return "等待结算…";
    }

    void BuildMateStatus(const cts::network::OnlineAdventureView& view, int localSeat,
                         const Vec2& pos)
    {
        const int other = 1 - localSeat;
        if (other >= 0 && other < static_cast<int>(view.players.size()))
        {
            const auto& mate = view.players[static_cast<std::size_t>(other)];
            AddLabel(mate.done ? "队友已完成" : "队友正在选择…", 16.0f, pos, theme::kTextDim);
        }
    }

    CardView* AddCardChoice(const cts::network::OnlineCardRef& card, int index, float x, float y,
                            bool selected)
    {
        auto* cardView = CardView::Create(ToViewData(card));
        const Vec2 home(x, y);
        cardView->setPosition(home);
        cardView->SetBasePosition(home, 0.0f, false);
        if (selected)
        {
            cardView->setPosition(Vec2(home.x, home.y + 22.0f));
            cardView->setScale(1.12f);
        }
        content_->addChild(cardView, 60);
        auto* listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);
        const auto hit = [this, cardView](Touch* touch) {
            return !ContentInputBlocked() &&
                   Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight)
                       .containsPoint(cardView->convertToNodeSpace(touch->getLocation()));
        };
        listener->onTouchBegan = [hit](Touch* touch, Event*) { return hit(touch); };
        listener->onTouchEnded = [this, hit, index](Touch* touch, Event*) {
            if (hit(touch))
            {
                selectedCard_ = index;
                dirty_ = true;
            }
        };
        cardView->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, cardView);
        return cardView;
    }

    void BuildRewardCards(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        const int group = me.rewardCardGroup;
        AddLabel(group > 0 && !me.done ? "狩猎奖励 · 选择一张牌" : "战斗奖励 · 选择一张牌",
                 24.0f, Vec2(640.0f, 606.0f), theme::kGold);
        if (me.done)
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            BuildMateStatus(view, localSeat, Vec2(640.0f, 320.0f));
            return;
        }
        const int count = static_cast<int>(me.cards.size());
        if (selectedCard_ < 0 || selectedCard_ >= count)
        {
            selectedCard_ = -1;
        }
        const float baseY = selectedCard_ >= 0 ? 352.0f : 370.0f;
        for (int i = 0; i < count; ++i)
        {
            const float x = 640.0f +
                            (static_cast<float>(i) - (count - 1) * 0.5f) * 210.0f;
            AddCardChoice(me.cards[static_cast<std::size_t>(i)], i, x, baseY,
                          selectedCard_ == i);
        }
        AddButton("加入牌组", Size(220, 56), Vec2(520.0f, 130.0f),
                  [this, index = selectedCard_, group]() { SubmitChooseCard(index, group); },
                  selectedCard_ >= 0, true, 19.0f);
        AddButton("跳过奖励", Size(220, 56), Vec2(760.0f, 130.0f),
                  [this, group]() { SubmitChooseCard(-1, group); }, true, false, 19.0f);
        if (selectedCard_ < 0)
        {
            AddLabel("点击卡牌查看并选中奖励，再点「加入牌组」", 15.0f, Vec2(640.0f, 200.0f),
                     theme::kTextDim);
        }
        BuildMateStatus(view, localSeat, Vec2(640.0f, 560.0f));
    }

    void BuildRelicChoice(const cts::network::OnlineAdventureView& view, int localSeat,
                          const std::string& title, const std::string& skipText)
    {
        BeginPanel(title, 780.0f, 560.0f);
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (me.done)
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            BuildMateStatus(view, localSeat, Vec2(640.0f, 330.0f));
            return;
        }
        const int count = static_cast<int>(me.relicChoices.size());
        for (int i = 0; i < count; ++i)
        {
            const auto& choice = me.relicChoices[static_cast<std::size_t>(i)];
            std::string name = RelicLabel(choice.id);
            std::string text = name;
            if (choice.price > 0)
            {
                text += "  " + std::to_string(choice.price) + " 金";
            }
            if (choice.taken)
            {
                text += "（已取）";
            }
            const int index = i;
            const float y = 500.0f - static_cast<float>(i) * 120.0f;
            AddButton(text, Size(460, 46), Vec2(640.0f, y),
                      [this, index]() { SubmitChooseRelic(index); }, !choice.taken, i == 0,
                      19.0f);
            AddLabel(RelicDesc(name), 14.0f, Vec2(640.0f, y - 40.0f), theme::kTextDim, 580.0f);
        }
        if (count == 0)
        {
            AddButton(skipText, Size(220, 50), Vec2(640.0f, 400.0f), [this]() { SubmitLeave(); });
        }
        AddButton(skipText, Size(200, 46), Vec2(640.0f, 145.0f), [this]() { SubmitLeave(); },
                  true, false, 18.0f);
        BuildMateStatus(view, localSeat, Vec2(640.0f, 90.0f));
    }

    void BuildBossStamp(const cts::network::OnlinePlayerAdventureView& me, int price)
    {
        std::string title = "仿制印章 · 选择要升级并复制的牌";
        if (price > 0)
        {
            title += "（" + std::to_string(price) + " 金）";
        }
        BeginPanel(title, 820.0f, 540.0f);
        constexpr std::size_t pageSize = 6;
        const auto& targets = me.bossStampTargets;
        const auto pages = (targets.size() + pageSize - 1) / pageSize;
        bossStampPage_ = std::min(bossStampPage_, pages - 1);
        const auto start = bossStampPage_ * pageSize;
        for (auto i = start; i < std::min(start + pageSize, targets.size()); ++i)
        {
            const auto index = targets[i];
            if (index >= me.deckCards.size())
            {
                continue;
            }
            const auto& card = me.deckCards[index];
            auto text = "#" + std::to_string(index + 1) + "  " + CardName(card);
            const auto result = cts::content::BossStampForm({cts::battle::CardDefinitionId{card.definition}, card.upgraded});
            if (result && (static_cast<std::uint32_t>(result->definition) != card.definition || result->upgraded != card.upgraded))
            {
                text += "  →  " + CardName({static_cast<std::uint32_t>(result->definition), result->upgraded});
            }
            AddButton(text, Size(500, 44), Vec2(640.0f, 522.0f - static_cast<float>(i - start) * 51.0f),
                [this, choice = bossStampChoice_, index]() { SubmitBossRelic(choice, static_cast<int>(index)); });
        }
        if (pages > 1)
        {
            AddButton("上一页", Size(145, 40), Vec2(500.0f, 204.0f), [this]() {
                if (bossStampPage_ > 0) --bossStampPage_;
                dirty_ = true;
            }, bossStampPage_ > 0);
            AddLabel(std::to_string(bossStampPage_ + 1) + " / " + std::to_string(pages), 15.0f,
                Vec2(640.0f, 204.0f), theme::kTextDim);
            AddButton("下一页", Size(145, 40), Vec2(780.0f, 204.0f), [this]() {
                ++bossStampPage_;
                dirty_ = true;
            }, bossStampPage_ + 1 < pages);
        }
        AddButton("返回", Size(150, 42), Vec2(640.0f, 143.0f), [this]() {
            bossStampChoice_ = -1;
            dirty_ = true;
        });
    }

    void BuildBossRelic(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (!me.done && bossStampChoice_ >= 0 && !me.bossStampTargets.empty() &&
            static_cast<std::size_t>(bossStampChoice_) < me.relicChoices.size() &&
            me.relicChoices[static_cast<std::size_t>(bossStampChoice_)].id == kBossStampId)
        {
            BuildBossStamp(me, me.relicChoices[static_cast<std::size_t>(bossStampChoice_)].price);
            return;
        }
        bossStampChoice_ = -1;
        BeginPanel("首领遗物 · 选择一件", 820.0f, 540.0f);
        if (me.done)
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            BuildMateStatus(view, localSeat, Vec2(640.0f, 330.0f));
            return;
        }
        const int count = static_cast<int>(me.relicChoices.size());
        for (int i = 0; i < count; ++i)
        {
            const auto& choice = me.relicChoices[static_cast<std::size_t>(i)];
            const bool stamp = choice.id == kBossStampId;
            const std::string name = RelicLabel(choice.id);
            const std::string label = choice.price > 0
                ? name + "  " + std::to_string(choice.price) + " 金" : name;
            const float y = 490.0f - static_cast<float>(i) * 125.0f;
            AddButton(label, Size(420, 48), Vec2(640.0f, y),
                      [this, i, stamp]() {
                          if (!stamp)
                          {
                              SubmitBossRelic(i);
                              return;
                          }
                          bossStampChoice_ = i;
                          bossStampPage_ = 0;
                          dirty_ = true;
                      }, !stamp || !me.bossStampTargets.empty(), i == 0, 19.0f);
            AddLabel(RelicDesc(name), 14.0f, Vec2(640.0f, y - 42.0f), theme::kTextDim, 580.0f);
        }
        BuildMateStatus(view, localSeat, Vec2(640.0f, 150.0f));
    }

    void BuildCampfire(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (campMode_ >= 0 && !me.done)
        {
            const bool upgrade = campMode_ == 1;
            BeginPanel(upgrade ? "选择要升级的卡牌" : "选择要删除的卡牌", 920.0f, 560.0f);
            const int count = static_cast<int>(me.deckCards.size());
            std::vector<std::pair<int, std::string>> entries;
            for (int i = 0; i < count; ++i)
            {
                const auto& ref = me.deckCards[static_cast<std::size_t>(i)];
                if (upgrade)
                {
                    const cts::battle::DeckEntry entry = ToDeckEntry(ref);
                    if (!cts::content::CanUpgradeEventCard(entry))
                    {
                        continue;
                    }
                    const auto next = cts::content::NextCardUpgrade(entry);
                    if (!next.has_value())
                    {
                        continue;
                    }
                    std::string text = CardName(ref) + "  →  " +
                                       CardName(cts::network::OnlineCardRef{
                                           static_cast<std::uint32_t>(next->definition),
                                           next->upgraded});
                    entries.emplace_back(i, text);
                }
                else
                {
                    entries.emplace_back(i, CardName(ref));
                }
            }
            if (entries.empty())
            {
                AddLabel(upgrade ? "没有可升级的卡牌" : "牌组为空", 20.0f, Vec2(640.0f, 380.0f),
                         theme::kTextDim);
            }
            const int shown = std::min(static_cast<int>(entries.size()), 20);
            for (int i = 0; i < shown; ++i)
            {
                const int row = i / 3;
                const int col = i % 3;
                const float x = 640.0f + (static_cast<float>(col) - 1.0f) * 270.0f;
                const float y = 470.0f - static_cast<float>(row) * 48.0f;
                const int deckIndex = entries[static_cast<std::size_t>(i)].first;
                AddButton(entries[static_cast<std::size_t>(i)].second, Size(250, 38),
                          Vec2(x, y),
                          [this, upgrade, deckIndex]() {
                              SubmitCamp(upgrade ? 1 : 2, deckIndex);
                          },
                          true, false, 14.0f);
            }
            AddButton("返回", Size(150, 44), Vec2(640.0f, 125.0f), [this]() {
                campMode_ = -1;
                dirty_ = true;
            });
            return;
        }
        BeginPanel("火堆 · 选择一种行动", 760.0f, 430.0f);
        if (me.done)
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            BuildMateStatus(view, localSeat, Vec2(640.0f, 330.0f));
            return;
        }
        AddButton("休息（恢复 25% 最大生命）", Size(420, 54), Vec2(640.0f, 450.0f),
                  [this]() { SubmitCamp(0, -1); }, true, true);
        AddButton("升级一张牌", Size(420, 54), Vec2(640.0f, 380.0f), [this]() {
            campMode_ = 1;
            dirty_ = true;
        });
        AddButton("从牌组删除一张牌", Size(420, 54), Vec2(640.0f, 310.0f), [this]() {
            campMode_ = 2;
            dirty_ = true;
        });
        BuildMateStatus(view, localSeat, Vec2(640.0f, 220.0f));
    }

    void BuildEventTrade(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        BeginPanel(view.eventName.empty() ? "旧物置换" : view.eventName, 900.0f, 520.0f);
        if (localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (me.done)
        {
            AddLabel(me.vote == 1 ? "你已确认离开，不交出遗物。" : "你已确认置换，尚未交出遗物。",
                     20.0f, Vec2(640.0f, 410.0f));
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 360.0f), theme::kTextDim);
            return;
        }
        if (!view.eventOptions.empty())
        {
            AddLabel(view.eventOptions.front(), 17.0f, Vec2(640.0f, 531.0f), theme::kText, 740.0f);
        }
        const auto& candidates = me.eventTradeCandidates;
        if (candidates.empty())
        {
            AddLabel("你目前无法置换，可以直接离开。", 20.0f, Vec2(640.0f, 400.0f), theme::kTextDim);
        }
        else
        {
            constexpr std::size_t perPage = 8;
            const std::size_t lastPage = (candidates.size() - 1) / perPage;
            eventTradePage_ = std::min(eventTradePage_, lastPage);
            const std::size_t first = eventTradePage_ * perPage;
            const std::size_t count = std::min(perPage, candidates.size() - first);
            for (std::size_t i = 0; i < count; ++i)
            {
                const auto id = candidates[first + i];
                const float x = i % 2 == 0 ? 425.0f : 855.0f;
                const float y = 476.0f - static_cast<float>(i / 2) * 53.0f;
                AddButton("交出「" + RelicLabel(static_cast<std::uint32_t>(id)) + "」",
                          Size(365, 44), Vec2(x, y),
                          [this, id]() { SubmitEventVote(0, static_cast<int>(id)); });
            }
            if (lastPage > 0)
            {
                const auto page = eventTradePage_;
                AddButton("上一页", Size(110, 36), Vec2(505.0f, 260.0f), [this, page]() {
                    eventTradePage_ = page > 0 ? page - 1 : 0;
                    dirty_ = true;
                }, page > 0, false, 15.0f);
                AddLabel(std::to_string(page + 1) + " / " + std::to_string(lastPage + 1),
                         15.0f, Vec2(640.0f, 260.0f), theme::kTextDim);
                AddButton("下一页", Size(110, 36), Vec2(775.0f, 260.0f), [this, page, lastPage]() {
                    eventTradePage_ = std::min(page + 1, lastPage);
                    dirty_ = true;
                }, page < lastPage, false, 15.0f);
            }
        }
        AddButton("离开，不置换", Size(220, 46), Vec2(640.0f, 205.0f),
                  [this]() { SubmitEventVote(1); });
        const auto other = static_cast<std::size_t>(1 - localSeat);
        if (other < view.players.size())
        {
            AddLabel(view.players[other].done ? "队友已确认，等你选择后结算。" : "双方各自选择，确认后一起结算。",
                     16.0f, Vec2(640.0f, 150.0f), theme::kTextDim);
        }
    }

    void BuildEvent(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (view.eventTrade)
        {
            BuildEventTrade(view, localSeat);
            return;
        }
        BeginPanel(view.eventName.empty() ? "事件" : view.eventName, 900.0f, 520.0f);
        const int count = static_cast<int>(view.eventOptions.size());
        const float top = 500.0f;
        for (int i = 0; i < count; ++i)
        {
            const float y = top - static_cast<float>(i) * 66.0f;
            Label* option = theme::MakeWrappedLabel(view.eventOptions[static_cast<std::size_t>(i)],
                                                    17.0f, 560.0f);
            option->setAnchorPoint(Vec2(0.0f, 0.5f));
            option->setPosition(Vec2(250.0f, y));
            content_->addChild(option, 60);
            std::string votes;
            for (std::size_t p = 0; p < view.players.size() && p < 2; ++p)
            {
                if (view.players[p].vote == i)
                {
                    votes += p == 0 ? "房主 " : "访客 ";
                }
            }
            if (!votes.empty())
            {
                AddLabel(votes, 14.0f, Vec2(850.0f, y), theme::kGold);
            }
            const int index = i;
            const bool localDone =
                localSeat >= 0 && localSeat < static_cast<int>(view.players.size()) &&
                view.players[static_cast<std::size_t>(localSeat)].vote >= 0;
            AddButton("选择", Size(110, 42), Vec2(1010.0f, y),
                      [this, index]() { SubmitEventVote(index); }, !localDone, i == 0, 16.0f);
        }
        if (view.eventChoice >= 0)
        {
            AddLabel("队伍已做出选择", 17.0f, Vec2(640.0f, 165.0f), theme::kGold);
        }
        else
        {
            AddLabel("提示：改变/投票类事件由双方共同决定，选不同意见时会随机采用其中一方。",
                     15.0f, Vec2(640.0f, 165.0f), theme::kTextDim);
        }
    }

    void BuildEventCards(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        AddLabel("事件 · 选择一张牌（第 " + std::to_string(view.eventGroup + 1) + " 组）",
                 24.0f, Vec2(640.0f, 606.0f), theme::kGold);
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (me.done)
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            BuildMateStatus(view, localSeat, Vec2(640.0f, 320.0f));
            return;
        }
        const int count = static_cast<int>(me.cards.size());
        if (selectedCard_ < 0 || selectedCard_ >= count)
        {
            selectedCard_ = -1;
        }
        const float baseY = selectedCard_ >= 0 ? 352.0f : 370.0f;
        for (int i = 0; i < count; ++i)
        {
            const float x = 640.0f +
                            (static_cast<float>(i) - (count - 1) * 0.5f) * 210.0f;
            AddCardChoice(me.cards[static_cast<std::size_t>(i)], i, x, baseY,
                          selectedCard_ == i);
        }
        AddButton("确认选择", Size(220, 56), Vec2(520.0f, 130.0f),
                  [this]() { SubmitEventCard(selectedCard_); },
                  selectedCard_ >= 0, true, 19.0f);
        AddButton("跳过", Size(220, 56), Vec2(760.0f, 130.0f),
                  [this]() { SubmitEventCard(-1); }, true, false, 19.0f);
        if (selectedCard_ < 0)
        {
            AddLabel("点击卡牌查看并选中，再点「确认选择」", 15.0f, Vec2(640.0f, 200.0f),
                     theme::kTextDim);
        }
        BuildMateStatus(view, localSeat, Vec2(640.0f, 560.0f));
    }

    void BuildShop(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (me.done)
        {
            BeginPanel("商店", 760.0f, 320.0f);
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 360.0f), theme::kTextDim);
            return;
        }
        if (shopRemoveMode_)
        {
            BeginPanel("选择要删除的卡牌（" + std::to_string(me.removalPrice) + " 金）",
                       900.0f, 540.0f);
            const int count = static_cast<int>(me.deckCards.size());
            const int shown = std::min(count, 24);
            for (int i = 0; i < shown; ++i)
            {
                const int row = i / 4;
                const int col = i % 4;
                const float x = 640.0f + (static_cast<float>(col) - 1.5f) * 205.0f;
                const float y = 500.0f - static_cast<float>(row) * 48.0f;
                AddButton(CardName(me.deckCards[static_cast<std::size_t>(i)]),
                          Size(190, 38), Vec2(x, y),
                          [this, i]() {
                              SubmitShop(
                                  cts::network::OnlineAdventureActionType::ShopRemoveCard,
                                  -1, i);
                          },
                          true, false, 15.0f);
            }
            AddButton("返回", Size(150, 44), Vec2(640.0f, 135.0f), [this]() {
                shopRemoveMode_ = false;
                dirty_ = true;
            });
            return;
        }
        BeginPanel("商店 · 金币 " + std::to_string(me.gold), 1060.0f, 540.0f);
        float leftY = 510.0f;
        for (int i = 0; i < static_cast<int>(me.relicChoices.size()) && i < 4; ++i)
        {
            const auto& slot = me.relicChoices[static_cast<std::size_t>(i)];
            const int index = i;
            AddButton(RelicLabel(slot.id) +
                          (slot.taken ? "（已售）" : "  " + std::to_string(slot.price) + " 金"),
                      Size(300, 40), Vec2(310.0f, leftY),
                      [this, index]() { SubmitShopRelic(index); }, !slot.taken, false, 14.0f);
            Label* desc = theme::MakeWrappedLabel(RelicDesc(RelicLabel(slot.id)), 11.0f, 290.0f,
                                                  theme::kTextDim);
            desc->setPosition(310.0f, leftY - 24.0f);
            content_->addChild(desc, 60);
            leftY -= 68.0f;
        }
        if (!me.relicChoices.empty())
        {
            AddButton("放弃余下遗物", Size(300, 40), Vec2(310.0f, leftY),
                      [this]() { SubmitShopRelic(-1); }, true, false, 15.0f);
            leftY -= 52.0f;
        }
        AddButton("删除一张牌  " + std::to_string(me.removalPrice) + " 金", Size(300, 44),
                  Vec2(310.0f, leftY), [this]() {
                      shopRemoveMode_ = true;
                      dirty_ = true;
                  }, me.removalPrice > 0, false, 15.0f);
        leftY -= 56.0f;
        AddButton("离开商店", Size(300, 44), Vec2(310.0f, leftY),
                  [this]() { SubmitLeave(); }, true, true, 16.0f);

        float cardY = 510.0f;
        for (int i = 0; i < static_cast<int>(me.shopCards.size()) && i < 8; ++i)
        {
            const auto& slot = me.shopCards[static_cast<std::size_t>(i)];
            const int index = i;
            AddButton(CardName(slot.card) +
                          (slot.sold ? "（已售）"
                                     : "  " + std::to_string(slot.price) + " 金"),
                      Size(310, 40), Vec2(640.0f, cardY),
                      [this, index]() {
                          SubmitShop(cts::network::OnlineAdventureActionType::ShopBuyCard,
                                     index);
                      },
                      !slot.sold, false, 15.0f);
            cardY -= 48.0f;
        }
        float potionY = 510.0f;
        for (int i = 0; i < static_cast<int>(me.shopPotions.size()) && i < 6; ++i)
        {
            const auto& slot = me.shopPotions[static_cast<std::size_t>(i)];
            const int index = i;
            AddButton(PotionLabel(slot.potion) +
                          (slot.sold ? "（已售）" : "  " + std::to_string(slot.price) + " 金"),
                      Size(300, 40), Vec2(970.0f, potionY),
                      [this, index]() {
                          SubmitShop(cts::network::OnlineAdventureActionType::ShopBuyPotion,
                                     index, -1);
                      },
                      !slot.sold, false, 15.0f);
            potionY -= 48.0f;
        }
    }

    void SubmitShopRelic(int index)
    {
        SubmitShop(cts::network::OnlineAdventureActionType::ShopBuyRelic, index);
    }

    void BuildResult(bool victory)
    {
        BeginPanel(victory ? "冒险胜利" : "冒险失败", 640.0f, 300.0f);
        AddLabel(victory ? "你与队友击败了最终首领！" : "队伍倒在了冒险途中。", 20.0f,
                 Vec2(640.0f, 390.0f), victory ? theme::kGold : theme::kHp);
        AddButton("返回主菜单", Size(220, 52), Vec2(640.0f, 310.0f), []() {
            OnlineGame::Get().lobby().CloseAll();
            OnlineGame::Get().Reset();
            SceneRouter::GoToMainMenu();
        }, true, true);
    }

    Node* content_ = nullptr;
    Node* activeReceipt_ = nullptr;
    std::optional<PendingCardAction> pendingCard_;
    std::deque<CardReceipt> cardReceipts_;
    std::uint64_t lastEventCardNotice_ = 0;
    Node* deckPanel_ = nullptr;
    Node* deckCards_ = nullptr;
    Label* deckTitle_ = nullptr;
    Label* deckPageLabel_ = nullptr;
    FlatButton* deckPrev_ = nullptr;
    FlatButton* deckNext_ = nullptr;
    FlatButton* deckSwitch_ = nullptr;
    Node* infoPanel_ = nullptr;
    int deckOwner_ = 0;
    int deckPage_ = 0;
    int deckPageCount_ = 1;
    bool built_ = false;
    bool dirty_ = false;
    bool leaving_ = false;
    bool disconnected_ = false;
    std::uint64_t shownRevision_ = 0;
    cts::network::OnlineAdventurePhase shownPhase_ = cts::network::OnlineAdventurePhase::Map;
    int campMode_ = -1;
    int shownBossStage_ = -1;
    int shownBossNode_ = -1;
    int bossStampChoice_ = -1;
    std::size_t bossStampPage_ = 0;
    bool shopRemoveMode_ = false;
    int shownTradeNode_ = -1;
    std::size_t eventTradePage_ = 0;
    int selectedCard_ = -1;
    std::string lastLocalKey_;
    std::uint64_t routeDrawRev_ = 0;
    std::chrono::steady_clock::time_point routeDrawStart_;
    int shownAnimStep_ = -1;
};

}  // namespace

Scene* CreateOnlineMapScene()
{
    auto* scene = Scene::create();
    if (auto* layer = OnlineMapLayer::Create())
    {
        scene->addChild(layer);
    }
    return scene;
}

}  // namespace cocosthespire
