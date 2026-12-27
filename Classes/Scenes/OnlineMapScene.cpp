#include "UI/ArtCatalog.h"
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
#include "Content/Relics/AncientRelics.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Relics/RelicCatalog.h"
#include "Network/OnlineLobby.h"
#include "Scenes/Scenes.h"
#include "UI/CardReceipt.h"
#include "UI/CardView.h"
#include "UI/RunRecap.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

// Keep event selection consistent with AdventureResources' deck cap; the host revalidates it.
constexpr std::size_t kEventDeckLimit = 4096;

constexpr auto kBossStampId = static_cast<std::uint64_t>(
    cts::content::BossRelicId(cts::content::StageBoss::Mirror, 3));

NodeType RoomArt(cts::content::RoomType type)
{
    switch (type)
    {
        case cts::content::RoomType::Monster:
            return NodeType::kBattle;
        case cts::content::RoomType::Elite:
            return NodeType::kElite;
        case cts::content::RoomType::Campfire:
            return NodeType::kRest;
        case cts::content::RoomType::Chest:
            return NodeType::kTreasure;
        case cts::content::RoomType::Boss:
            return NodeType::kBoss;
        case cts::content::RoomType::Shop:
            return NodeType::kShop;
        case cts::content::RoomType::Event:
            return NodeType::kEvent;
        case cts::content::RoomType::Dragon:
            return NodeType::kDragon;
    }
    return NodeType::kEvent;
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
        art::Background(this, "map", 215);
        content_ = Node::create();
        addChild(content_);
        auto* keyboard = EventListenerKeyboard::create();
        keyboard->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
            if (code == EventKeyboard::KeyCode::KEY_F8) ShowCurrentRecap();
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);
        auto* wheel = EventListenerMouse::create();
        wheel->onMouseScroll = [this](Event* event) {
            auto* mouse = dynamic_cast<EventMouse*>(event);
            if (mouse != nullptr && pickerScrollContent_ != nullptr &&
                !ContentInputBlocked())
            {
                ScrollPicker(mouse->getScrollY());
            }
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(wheel, this);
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
        std::size_t noticeCount;
        CardRef offer;
        Clock::time_point deadline;
    };

    struct PendingSetupAction
    {
        Phase phase;
        std::string localState;
        Clock::time_point deadline;
        int advanceGroup = -1;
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

    int LocalSeatIndex(const cts::network::OnlineAdventureView& view) const
    {
        auto& lobby = OnlineGame::Get().lobby();
        std::uint64_t local = static_cast<std::uint64_t>(cts::battle::PlayerId{2});
        if (lobby.Hosting())
        {
            local = 1;
        }
        else if (lobby.GuestClient())
        {
            local = static_cast<std::uint64_t>(lobby.GuestClient()->Self());
        }
        for (std::size_t i = 0; i < view.players.size(); ++i)
        {
            if (view.players[i].player == local) return static_cast<int>(i);
        }
        return -1;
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
        const bool settledRecap = HasSettledRecap(view);
        const bool wantDisconnected = !host && lobby.GuestAdventureStarted() &&
            (lobby.GuestDisconnected() || !lobby.GuestConnected());
        if (wantDisconnected)
        {
            if (!disconnected_)
            {
                if (recap_ != nullptr) recap_->Close();
                pendingCard_.reset();
                pendingSetup_.reset();
                cardReceipts_.clear();
                hasUnreadNotices_ = false;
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

        const int localSeatIndex = LocalSeatIndex(view);
        const auto* me = localSeatIndex >= 0 && static_cast<std::size_t>(localSeatIndex) < view.players.size()
            ? &view.players[static_cast<std::size_t>(localSeatIndex)] : nullptr;
        if (me != nullptr)
        {
            ReadCardConfirmations(view, *me);
            ReadSetupConfirmation(view, *me);
        }
        if (cardPickerLocked_ && !CardActionPending())
        {
            cardPickerLocked_ = false;
            dirty_ = true;
        }
        if (recap_ != nullptr && (!cardReceipts_.empty() ||
            (me != nullptr && lobby.PresentedCardNoticeCount() < me->cardNotices.size())))
        {
            recap_->Close();
        }
        ShowNextCardReceipt(lobby, me);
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
        if (settledRecap && !recapAutoShown_ && OpenRecap(*view.statistics))
        {
            recapAutoShown_ = true;
        }
    }

    void ReadCardConfirmations(const cts::network::OnlineAdventureView& view,
                               const cts::network::OnlinePlayerAdventureView& me)
    {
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
                const auto firstNew = std::min(pending.noticeCount, me.cardNotices.size());
                const auto extra = static_cast<std::size_t>(std::count_if(
                    me.cardNotices.begin() + firstNew, me.cardNotices.end(), [](const auto& notice) {
                        return notice.source == cts::network::OnlineCardNoticeSource::Event && !notice.previous;
                    }));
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

    }

    void ShowReceipt(const CardReceipt& receipt)
    {
        const auto before = receipt.previous ? std::optional<CardData>{
            GameSession::BuildCardData(Entry(*receipt.previous))} : std::nullopt;
        activeReceipt_ = ShowCardReceipt(this, GameSession::BuildCardData(Entry(receipt.card)),
            receipt.title, [this]() { activeReceipt_ = nullptr; }, before ? &*before : nullptr);
    }

    void ShowNextCardReceipt(cts::network::OnlineLobby& lobby,
                             const cts::network::OnlinePlayerAdventureView* me)
    {
        const auto next = lobby.PresentedCardNoticeCount();
        hasUnreadNotices_ = me != nullptr && next < me->cardNotices.size();
        while (activeReceipt_ == nullptr && !cardReceipts_.empty())
        {
            ShowReceipt(cardReceipts_.front());
            cardReceipts_.pop_front();
        }
        if (activeReceipt_ != nullptr || !hasUnreadNotices_) return;

        const auto& notice = me->cardNotices[next];
        using Source = cts::network::OnlineCardNoticeSource;
        const char* title = notice.previous ? "事件所得 · 卡牌已转换" : "事件所得 · 已加入牌组";
        switch (notice.source)
        {
            case Source::Ancient:
                title = notice.previous ? "先古遗物 · 卡牌已转换" : "先古馈赠 · 已加入牌组";
                break;
            case Source::BossRelic:
                title = notice.previous ? "首领遗物 · 卡牌已转换" : "首领遗物 · 已加入牌组";
                break;
            case Source::ShopRelic:
                title = "商店遗物 · 已加入牌组";
                break;
            case Source::Event:
                break;
        }
        ShowReceipt({notice.card, notice.previous, title});
        if (activeReceipt_ != nullptr)
        {
            lobby.MarkCardNoticePresented(next);
            hasUnreadNotices_ = next + 1 < me->cardNotices.size();
        }
    }

    bool HasCardReceipt() const
    {
        return activeReceipt_ != nullptr || hasUnreadNotices_ || !cardReceipts_.empty();
    }

    static bool HasSettledRecap(const cts::network::OnlineAdventureView& view)
    {
        if (!view.statistics || !view.statistics->outcome) return false;
        const auto outcome = *view.statistics->outcome;
        return (view.phase == Phase::Finished && outcome == battle::BattleOutcome::Victory) ||
               (view.phase == Phase::Defeat && outcome == battle::BattleOutcome::Defeat);
    }

    bool OpenRecap(const cts::content::RunStatistics& statistics)
    {
        if (ContentInputBlocked() || disconnected_ || shopMirrorPicker_) return false;
        recap_ = RunRecap::Open(this, statistics, [this]() { recap_ = nullptr; });
        return recap_ != nullptr;
    }

    void ShowCurrentRecap()
    {
        if (ContentInputBlocked() || disconnected_ || shopMirrorPicker_) return;
        const auto view = OnlineGame::Get().lobby().AdventureView();
        if (view.statistics && ((view.phase != Phase::Finished && view.phase != Phase::Defeat) ||
                                HasSettledRecap(view)))
        {
            if (OpenRecap(*view.statistics) && HasSettledRecap(view)) recapAutoShown_ = true;
        }
        else
        {
            Toast::Show(this, "房主尚未同步复盘数据");
        }
    }

    bool ContentInputBlocked() const
    {
        return leaving_ || recap_ != nullptr || HasCardReceipt() ||
               deckPanel_ != nullptr || infoPanel_ != nullptr || potionPanel_ != nullptr ||
               menu_overlay_ != nullptr;
    }

    void CloseMenuOverlay()
    {
        if (menu_overlay_ == nullptr)
        {
            return;
        }
        menu_overlay_->setVisible(false);
        menu_overlay_->runAction(RemoveSelf::create());
        menu_overlay_ = nullptr;
    }

    void LeaveOnlineWithoutSaving()
    {
        CloseMenuOverlay();
        leaving_ = true;
        unschedule("online_map_poll");
        OnlineGame::Get().Reset();
        SceneRouter::GoToMainMenu();
    }

    void SaveAndQuitOnline()
    {
        auto& lobby = OnlineGame::Get().lobby();
        const bool saved = lobby.Hosting() ? lobby.SaveHostAndQuit() : lobby.SaveGuestAndQuit();
        if (!saved)
        {
            Toast::Show(this, lobby.LastError());
            return;
        }
        LeaveOnlineWithoutSaving();
    }

    void ShowMenuOverlay()
    {
        if (menu_overlay_ != nullptr || leaving_ || ContentInputBlocked())
        {
            return;
        }
        menu_overlay_ = Node::create();
        menu_overlay_->setLocalZOrder(1000);
        addChild(menu_overlay_);

        auto* veil = DrawNode::create();
        veil->drawSolidRect(Vec2::ZERO, Vec2(kDesignWidth, kDesignHeight),
                            Color4F(0.0f, 0.0f, 0.0f, 0.68f));
        menu_overlay_->addChild(veil);
        auto* swallow = EventListenerTouchOneByOne::create();
        swallow->setSwallowTouches(true);
        swallow->onTouchBegan = [this](Touch*, Event*) { return menu_overlay_ != nullptr; };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

        const Rect panel(kDesignWidth * 0.5f - 220.0f, kDesignHeight * 0.5f - 180.0f,
                         440.0f, 360.0f);
        auto* background = DrawNode::create();
        theme::DrawPanel(background, panel, 12.0f, theme::kPanelFill,
                         theme::ToColor4F(theme::kGold, 0.6f));
        menu_overlay_->addChild(background);
        auto* title = theme::MakeLabel("联机菜单", 28.0f, theme::kGold);
        title->setPosition(panel.getMidX(), panel.getMaxY() - 44.0f);
        menu_overlay_->addChild(title);

        const auto add = [this, &panel](const std::string& text, float y,
                                        const std::function<void()>& action, bool accent) {
            auto* button = FlatButton::Create(text, Size(260.0f, 54.0f), action);
            button->SetAccent(accent);
            button->setPosition(panel.getMidX(), y);
            menu_overlay_->addChild(button);
        };
        add("继续游戏", panel.getMidY() + 88.0f, [this]() { CloseMenuOverlay(); }, true);
        add("保存并退出", panel.getMidY() + 18.0f, [this]() { SaveAndQuitOnline(); }, false);
        add("放弃并返回主菜单", panel.getMidY() - 70.0f,
            [this]() { LeaveOnlineWithoutSaving(); }, false);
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
            const int localSeatIndex = LocalSeatIndex(view);
        const std::size_t seat = localSeatIndex >= 0 ? static_cast<std::size_t>(localSeatIndex) : view.players.size();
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
            if (me.done || (!shop && (group != action.arg2 || action.arg < -1 || me.cards.empty())) ||
                (shop && (index >= me.shopCards.size() || me.shopCards[index].sold)) ||
                (!shop && action.arg >= 0 && (index >= me.cards.size() ||
                    (phase == Phase::EventCards && me.deckCards.size() >= kEventDeckLimit))))
            {
                return;
            }
            // Track skips to suppress a double click, but never attach a card to them.
            const auto offer = shop ? me.shopCards[index].card : action.arg >= 0 ? me.cards[index] : CardRef{};
            pending = PendingCardAction{phase, view.revision, view.stage, view.current, me.player,
                action.arg, group, me.deckCards.size(), me.cardNotices.size(),
                offer, Clock::now() + std::chrono::seconds(2)};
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

    void SubmitBossRelic(int index)
    {
        cts::network::OnlineAdventureAction action;
        action.type = ActionType::ChooseBossRelic;
        action.arg = index;
        Submit(action);
    }

    void SubmitDeckTargets(ActionType type, std::uint64_t revision, int option, int token,
                           const std::vector<std::size_t>& targets)
    {
        auto& lobby = OnlineGame::Get().lobby();
        const auto view = lobby.AdventureView();
        if (view.revision != revision || revision != shownRevision_) return;
        cts::network::OnlineAdventureAction action;
        action.type = type;
        action.arg = option;
        action.arg2 = token;
        action.targets = targets;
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

    void SubmitEventCard(int index, int group)
    {
        cts::network::OnlineAdventureAction action;
        action.type = ActionType::EventCard;
        action.arg = index;
        action.arg2 = group;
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

    void SubmitPotion(ActionType type, int arg, std::uint64_t token, int expected = -1)
    {
        if (disconnected_ || ContentInputBlocked()) return;
        auto& lobby = OnlineGame::Get().lobby();
        const auto view = lobby.AdventureView();
        const int localSeatIndex = LocalSeatIndex(view);
        const std::size_t seat = localSeatIndex >= 0 ? static_cast<std::size_t>(localSeatIndex) : view.players.size();
        if (seat >= view.players.size() || view.players[seat].potionToken != token || !token) return;
        auto action = cts::network::OnlineAdventureAction{type, arg, expected};
        action.potionToken = token;
        if (!lobby.SubmitAdventureAction(action)) Toast::Show(this, "无法执行药水操作");
        dirty_ = true;
    }

    void SubmitLeave()
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::LeaveRoom;
        Submit(action);
    }

    bool CardActionPending() const
    {
        return pendingCard_ && Clock::now() < pendingCard_->deadline;
    }

    static std::string SetupStateKey(const cts::network::OnlinePlayerAdventureView& me)
    {
        // Watch only this seat: a teammate update must never unlock a local in-flight action.
        std::string key = std::to_string(me.player) + ":" + std::to_string(me.character) +
            ":" + std::to_string(me.characterConfirmed) + ":" + std::to_string(me.ancientSelection) +
            ":" + std::to_string(me.ancientId) + ":" + std::to_string(me.ancientConfirmed);
        key += "|";
        for (const auto starter : me.ancientSelectedStarters)
        {
            key += std::to_string(starter) + ",";
        }
        key += "|";
        for (const auto pick : me.ancientCardPicks)
        {
            key += std::to_string(pick) + ",";
        }
        return key;
    }

    void ReadSetupConfirmation(const cts::network::OnlineAdventureView& view,
                               const cts::network::OnlinePlayerAdventureView& me)
    {
        if (!pendingSetup_) return;
        const bool changed = view.phase != pendingSetup_->phase || SetupStateKey(me) != pendingSetup_->localState;
        if (!changed && Clock::now() < pendingSetup_->deadline) return;
        const auto group = static_cast<std::size_t>(pendingSetup_->advanceGroup);
        if (changed && view.phase == Phase::AncientSelect && group < me.ancientCardPicks.size() &&
            me.ancientCardPicks[group] >= -1)
        {
            const auto next = std::find(me.ancientCardPicks.begin(), me.ancientCardPicks.end(), -2);
            if (next != me.ancientCardPicks.end())
            {
                ancientGroup_ = static_cast<std::size_t>(next - me.ancientCardPicks.begin());
            }
        }
        pendingSetup_.reset();
        dirty_ = true;
    }

    void SubmitSetup(ActionType type, int arg = -1, int arg2 = -1)
    {
        if (disconnected_ || ContentInputBlocked() || pendingSetup_)
        {
            return;
        }
        auto& lobby = OnlineGame::Get().lobby();
        const auto view = lobby.AdventureView();
        const int localSeatIndex = LocalSeatIndex(view);
        const std::size_t seat = localSeatIndex >= 0 ? static_cast<std::size_t>(localSeatIndex) : view.players.size();
        const bool characterAction = type == ActionType::ChooseCharacter || type == ActionType::ConfirmCharacter;
        const auto phase = characterAction ? Phase::CharacterSelect : Phase::AncientSelect;
        if (view.revision != shownRevision_ || view.phase != phase || seat >= view.players.size())
        {
            return;
        }
        const auto& me = view.players[seat];
        if (characterAction ? me.characterConfirmed : me.ancientConfirmed)
        {
            return;
        }
        if (lobby.SubmitAdventureAction({type, arg, arg2}))
        {
            const auto group = static_cast<std::size_t>(arg);
            const bool firstPick = type == ActionType::SelectAncientCard && arg2 >= -1 &&
                group < me.ancientCardPicks.size() && me.ancientCardPicks[group] == -2;
            pendingSetup_ = PendingSetupAction{phase, SetupStateKey(me),
                Clock::now() + std::chrono::seconds(2), firstPick ? arg : -1};
        }
        else if (!lobby.LastError().empty())
        {
            Toast::Show(this, lobby.LastError());
        }
        dirty_ = true;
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

    void UpdatePickerScroll()
    {
        if (pickerScrollContent_ != nullptr && pickerScroll_ != nullptr)
        {
            pickerScrollContent_->setPosition(0.0f, pickerScrollViewportH_ + *pickerScroll_);
        }
        if (pickerScrollbar_ == nullptr)
        {
            return;
        }
        pickerScrollbar_->clear();
        const float track_height = pickerScrollViewportH_;
        if (track_height <= 0.0f)
        {
            return;
        }
        pickerScrollbar_->drawSolidRect(Vec2(0.0f, 0.0f), Vec2(6.0f, track_height),
                                        theme::ToColor4F(Color3B(48, 52, 68)));
        if (pickerScrollMax_ <= 0.0f)
        {
            return;
        }
        const float content_height = track_height + pickerScrollMax_;
        const float thumb_height =
            std::max(30.0f, track_height * track_height / content_height);
        const float thumb_top = track_height -
            (*pickerScroll_ / pickerScrollMax_) * (track_height - thumb_height);
        pickerScrollbar_->drawSolidRect(Vec2(0.0f, thumb_top - thumb_height),
                                        Vec2(6.0f, thumb_top),
                                        theme::ToColor4F(theme::kGold));
    }

    void ScrollPicker(float wheel_delta)
    {
        if (pickerScrollContent_ == nullptr || pickerScroll_ == nullptr ||
            pickerScrollMax_ <= 0.0f)
        {
            return;
        }
        *pickerScroll_ = std::clamp(*pickerScroll_ - wheel_delta * 40.0f, 0.0f,
                                    pickerScrollMax_);
        UpdatePickerScroll();
    }

    void BuildCardPicker(const std::vector<CardRef>& cards,
                         const std::vector<int>& slots, bool upgrade, int selection,
                         float& scroll, const Rect& area, const Rect& preview_rect,
                         const std::function<void(int)>& on_select)
    {
        constexpr float card_scale = 0.75f;
        const float card_width = kCardWidth * card_scale;
        const float card_height = kCardHeight * card_scale;
        constexpr float gap_x = 12.0f;
        constexpr float gap_y = 12.0f;
        constexpr float top_padding = 8.0f;
        constexpr float bottom_padding = 8.0f;
        constexpr int columns = 4;
        const int count = static_cast<int>(slots.size());
        const int rows = (count + columns - 1) / columns;
        const float content_width = columns * card_width + (columns - 1) * gap_x;
        const float left = (area.size.width - content_width) * 0.5f;
        const float content_height =
            top_padding + rows * card_height + (rows - 1) * gap_y + bottom_padding;
        const float max_scroll = std::max(0.0f, content_height - area.size.height);
        scroll = std::clamp(scroll, 0.0f, max_scroll);
        pickerScroll_ = &scroll;
        pickerScrollMax_ = max_scroll;
        pickerScrollViewportH_ = area.size.height;

        auto* scroll_background = DrawNode::create();
        theme::DrawPanel(scroll_background,
                         Rect(area.origin.x, area.origin.y, area.size.width, area.size.height),
                         10.0f, theme::kPanelFill, theme::kPanelBorder);
        content_->addChild(scroll_background, 50);

        auto* stencil = DrawNode::create();
        stencil->drawSolidRect(Vec2(0.0f, 0.0f), Vec2(area.size.width, area.size.height),
                               Color4F(1, 1, 1, 1));
        auto* clip = ClippingNode::create(stencil);
        clip->setAlphaThreshold(0.05f);
        clip->setPosition(area.origin);
        content_->addChild(clip, 60);
        pickerScrollContent_ = Node::create();
        clip->addChild(pickerScrollContent_);

        std::vector<CardView*> card_views;
        std::vector<int> view_slots;
        card_views.reserve(slots.size());
        view_slots.reserve(slots.size());
        for (int i = 0; i < count; ++i)
        {
            const int slot = slots[static_cast<std::size_t>(i)];
            if (slot < 0 || slot >= static_cast<int>(cards.size()))
            {
                continue;
            }
            const int row = i / columns;
            const int column = i % columns;
            const float x = left + column * (card_width + gap_x) + card_width * 0.5f;
            const float y =
                -(top_padding + row * (card_height + gap_y) + card_height * 0.5f);
            if (selection == slot)
            {
                auto* highlight = DrawNode::create();
                theme::DrawPanel(highlight,
                                 Rect(-card_width * 0.5f - 5.0f, -card_height * 0.5f - 5.0f,
                                      card_width + 10.0f, card_height + 10.0f),
                                 8.0f, theme::ToColor4F(theme::kGold, 0.18f),
                                 theme::ToColor4F(theme::kGold, 0.95f));
                highlight->setPosition(x, y);
                pickerScrollContent_->addChild(highlight, 0);
            }
            auto* card_view =
                CardView::Create(ToViewData(cards[static_cast<std::size_t>(slot)]));
            card_view->setScale(card_scale);
            card_view->setPosition(x, y);
            pickerScrollContent_->addChild(card_view, 1);
            card_views.push_back(card_view);
            view_slots.push_back(slot);
        }

        auto* preview = Node::create();
        preview->setPosition(preview_rect.origin);
        content_->addChild(preview, 60);
        auto* preview_background = DrawNode::create();
        theme::DrawPanel(preview_background,
                         Rect(0.0f, 0.0f, preview_rect.size.width, preview_rect.size.height),
                         10.0f, theme::kPanelFill, theme::kPanelBorder);
        preview->addChild(preview_background);
        auto* preview_title =
            theme::MakeLabel(upgrade ? "升级预览" : "删除预览", 18.0f, theme::kGold);
        preview_title->setPosition(preview_rect.size.width * 0.5f,
                                   preview_rect.size.height - 30.0f);
        preview->addChild(preview_title);
        const bool has_selection =
            selection >= 0 &&
            std::find(slots.begin(), slots.end(), selection) != slots.end();
        if (!has_selection)
        {
            auto* hint = theme::MakeLabel(
                slots.empty() ? "没有符合条件的牌"
                              : (upgrade ? "选择一张牌查看升级后的效果" : "选择一张牌查看"),
                15.0f, theme::kTextDim);
            hint->setPosition(preview_rect.size.width * 0.5f,
                              preview_rect.size.height * 0.5f);
            preview->addChild(hint);
        }
        else
        {
            const auto& card = cards[static_cast<std::size_t>(selection)];
            const float mid_x = preview_rect.size.width * 0.5f;
            if (upgrade)
            {
                const auto next = cts::content::NextCardUpgrade(ToDeckEntry(card));
                const float card_y = preview_rect.size.height * 0.5f - 10.0f;
                auto* original = CardView::Create(ToViewData(card));
                original->setScale(0.85f);
                original->setPosition(mid_x - 80.0f, card_y);
                preview->addChild(original, 2);
                auto* current_label = theme::MakeLabel("当前", 13.0f, theme::kTextDim);
                current_label->setPosition(mid_x - 80.0f, card_y + 110.0f);
                preview->addChild(current_label);
                if (next)
                {
                    const CardRef upgraded{
                        static_cast<std::uint32_t>(next->definition), next->upgraded};
                    auto* result = CardView::Create(ToViewData(upgraded));
                    result->setScale(0.85f);
                    result->setPosition(mid_x + 80.0f, card_y);
                    preview->addChild(result, 2);
                    auto* upgraded_label = theme::MakeLabel("升级后", 13.0f, theme::kGold);
                    upgraded_label->setPosition(mid_x + 80.0f, card_y + 110.0f);
                    preview->addChild(upgraded_label);
                    auto* arrow = theme::MakeLabel("→", 24.0f, theme::kGold);
                    arrow->setPosition(mid_x, card_y);
                    preview->addChild(arrow);
                    const std::string effect = ToViewData(upgraded).description;
                    auto* effect_label = theme::MakeWrappedLabel(
                        effect.empty() ? "升级后暂无说明" : "升级后：" + effect, 12.0f,
                        preview_rect.size.width - 24.0f, Color3B(180, 225, 180));
                    effect_label->setPosition(mid_x, 72.0f);
                    preview->addChild(effect_label);
                }
            }
            else
            {
                auto* original = CardView::Create(ToViewData(card));
                original->setScale(preview_rect.size.width < 360.0f ? 0.9f : 0.95f);
                original->setPosition(mid_x, preview_rect.size.height * 0.5f - 10.0f);
                preview->addChild(original, 2);
                auto* hint = theme::MakeLabel("确认后从牌组中移除", 14.0f, theme::kTextDim);
                hint->setPosition(mid_x, 55.0f);
                preview->addChild(hint);
            }
        }

        pickerScrollbar_ = DrawNode::create();
        pickerScrollbar_->setPosition(area.origin.x + area.size.width + 6.0f, area.origin.y);
        content_->addChild(pickerScrollbar_, 65);
        auto* scroll_hint = theme::MakeLabel(
#if defined(__ANDROID__)
            "上下滑动查看 · 共 " + std::to_string(slots.size()) + " 张", 13.0f,
#else
            "滚轮或拖动上下滚动 · 共 " + std::to_string(slots.size()) + " 张", 13.0f,
#endif
            theme::kTextDim);
        scroll_hint->setPosition(area.origin.x + area.size.width * 0.5f,
                                 area.origin.y - 32.0f);
        content_->addChild(scroll_hint, 60);

        auto* hit = Node::create();
        hit->setPosition(area.origin);
        hit->setContentSize(area.size);
        hit->setAnchorPoint(Vec2::ZERO);
        content_->addChild(hit, 70);
        auto* touch = EventListenerTouchOneByOne::create();
        touch->setSwallowTouches(true);
        touch->onTouchBegan = [this, hit, area, card_views, view_slots, on_select](
                                  Touch* t, Event*) {
            if (pickerScrollContent_ == nullptr || ContentInputBlocked() ||
                hit->getParent() == nullptr)
            {
                return false;
            }
            const Vec2 p = hit->convertToNodeSpace(t->getLocation());
            if (!Rect(0.0f, 0.0f, area.size.width, area.size.height).containsPoint(p))
            {
                return false;
            }
            pickerDragging_ = true;
            pickerMoved_ = false;
            pickerDragStartY_ = t->getLocation().y;
            pickerDragStartScroll_ = pickerScroll_ != nullptr ? *pickerScroll_ : 0.0f;
            return true;
        };
        touch->onTouchMoved = [this, hit](Touch* t, Event*) {
            if (!pickerDragging_ || pickerScroll_ == nullptr || hit->getParent() == nullptr)
            {
                return;
            }
            const float delta = t->getLocation().y - pickerDragStartY_;
            if (std::fabs(delta) > 6.0f)
            {
                pickerMoved_ = true;
            }
            *pickerScroll_ = std::clamp(pickerDragStartScroll_ + delta, 0.0f,
                                        pickerScrollMax_);
            UpdatePickerScroll();
        };
        touch->onTouchEnded = [this, hit, area, card_views, view_slots, on_select](
                                  Touch* t, Event*) {
            if (!pickerDragging_ || hit->getParent() == nullptr)
            {
                return;
            }
            pickerDragging_ = false;
            if (pickerMoved_ || ContentInputBlocked())
            {
                return;
            }
            const Vec2 p = hit->convertToNodeSpace(t->getLocation());
            if (!Rect(0.0f, 0.0f, area.size.width, area.size.height).containsPoint(p))
            {
                return;
            }
            for (std::size_t i = 0; i < card_views.size() && i < view_slots.size(); ++i)
            {
                CardView* card = card_views[i];
                if (card == nullptr)
                {
                    continue;
                }
                const Vec2 local = card->convertToNodeSpace(t->getLocation());
                if (Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight)
                        .containsPoint(local))
                {
                    on_select(view_slots[i]);
                    break;
                }
            }
        };
        touch->onTouchCancelled = [this](Touch*, Event*) { pickerDragging_ = false; };
        hit->getEventDispatcher()->addEventListenerWithSceneGraphPriority(touch, hit);
        UpdatePickerScroll();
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
        // New rooms and Hunt groups may repeat the same offers.
        if (view.phase == Phase::RewardCards || view.phase == Phase::EventCards)
        {
            key += "|room" + std::to_string(view.stage) + ":" + std::to_string(view.current);
        }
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
            const int localSeat = LocalSeatIndex(view);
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

    void OpenPotionInventory()
    {
        auto& lobby = OnlineGame::Get().lobby();
        const auto view = lobby.AdventureView();
        const int localSeatIndex = LocalSeatIndex(view);
        const std::size_t seat = localSeatIndex >= 0 ? static_cast<std::size_t>(localSeatIndex) : view.players.size();
        if (seat >= view.players.size() || (view.phase != Phase::Map && view.phase != Phase::Shop)) return;
        const auto& me = view.players[seat];
        if (!me.potionToken) return;
        DismissModal(potionPanel_);
        potionPanelToken_ = me.potionToken;
        potionPanel_ = MakeModalRoot(Rect(210.0f, 92.0f, 860.0f, 536.0f));
        auto label = [this](const std::string& text, float size, float x, float y,
                            const Color3B& color = theme::kText) {
            auto* node = theme::MakeLabel(text, size, color);
            node->setPosition(x, y);
            potionPanel_->addChild(node);
        };
        auto button = [this](const std::string& text, float x, float y, const std::function<void()>& click,
                             bool enabled = true) {
            auto* node = FlatButton::Create(text, Size(126, 38), click);
            node->SetEnabled(enabled);
            node->SetFontSize(16.0f);
            node->setPosition(x, y);
            potionPanel_->addChild(node);
        };
        label("我的药水 · " + std::to_string(me.potions.size()) + "/" +
              std::to_string(me.potionCapacity), 24.0f, 640.0f, 588.0f, theme::kGold);
        if (me.potions.empty()) label("没有可管理的药水", 20.0f, 640.0f, 372.0f, theme::kTextDim);
        for (std::size_t slot = 0; slot < me.potions.size(); ++slot)
        {
            const auto id = me.potions[slot];
            const auto* info = cts::content::FindPotionInfo(static_cast<cts::content::PotionId>(id));
            const float y = 520.0f - 58.0f * static_cast<float>(slot);
            if (auto* image = art::Flask(potionPanel_, PotionLabel(id), 43))
                image->setPosition(225, y);
            label(PotionLabel(id), 18.0f, 310.0f, y);
            auto* desc = theme::MakeWrappedLabel(PotionDesc(id), 14.0f, 344.0f, theme::kTextDim);
            desc->setPosition(560.0f, y);
            potionPanel_->addChild(desc);
            const bool canUse = info && info->CanUseOutsideBattle() &&
                (info->outsideBattleRefill ? me.canGainPotion : info->outsideBattleMaxHp > 0 || me.hp < me.maxHp);
            const auto submit = [this, slot, id, token = me.potionToken](ActionType type) {
                DismissModal(potionPanel_);
                SubmitPotion(type, static_cast<int>(slot), token, static_cast<int>(id));
            };
            button("使用", 815.0f, y, [submit]() { submit(ActionType::UseAdventurePotion); }, canUse);
            button("丢弃", 961.0f, y, [submit]() { submit(ActionType::DiscardAdventurePotion); });
        }
        button("关闭", 640.0f, 133.0f, [this]() { DismissModal(potionPanel_); });
    }

    void BuildPotionReward(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat < 0 || static_cast<std::size_t>(localSeat) >= view.players.size()) return;
        const auto& me = view.players[localSeat];
        std::string title = "药水奖励";
        using Source = cts::content::PotionRewardSource;
        if (me.potionRewardSource)
        {
            switch (*me.potionRewardSource)
            {
                case Source::Battle: title = "战斗掉落 · 药水"; break;
                case Source::Event: title = "事件奖励 · 药水"; break;
                case Source::Relic: title = "遗物奖励 · 药水"; break;
                case Source::Starting: title = "先古奖励 · 药水"; break;
                case Source::Map: title = "地图补给 · 药水"; break;
            }
        }
        BeginPanel(title, 820.0f, 504.0f);
        if (me.done || !me.potionReward)
        {
            AddLabel("等待队友结算药水…", 20.0f, Vec2(640.0f, 360.0f), theme::kTextDim);
            return;
        }
        AddLabel(PotionLabel(me.potionReward), 23.0f, Vec2(640.0f, 515.0f), theme::kGold);
        AddLabel(PotionDesc(me.potionReward), 16.0f, Vec2(640.0f, 474.0f), theme::kTextDim, 690.0f);
        auto submit = [this, token = me.potionToken](int slot) {
            SubmitPotion(ActionType::ChoosePotionReward, slot, token);
        };
        if (me.potions.size() >= static_cast<std::size_t>(me.potionCapacity))
        {
            AddLabel("药水栏已满。选择要替换的药水，或跳过本瓶。", 17.0f, Vec2(640.0f, 424.0f));
            for (std::size_t slot = 0; slot < me.potions.size(); ++slot)
            {
                const float x = 460.0f + 360.0f * static_cast<float>(slot % 2);
                const float y = 375.0f - 53.0f * static_cast<float>(slot / 2);
                AddButton("替换 " + std::to_string(slot + 1) + " · " + PotionLabel(me.potions[slot]),
                          Size(334, 43), Vec2(x, y), [submit, slot]() { submit(static_cast<int>(slot)); });
            }
        }
        else
        {
            AddLabel("药水栏：" + std::to_string(me.potions.size()) + "/" + std::to_string(me.potionCapacity),
                     17.0f, Vec2(640.0f, 412.0f));
            AddButton("领取药水", Size(210, 52), Vec2(640.0f, 337.0f), [submit]() { submit(-1); }, true, true);
        }
        AddButton("跳过这瓶", Size(190, 46), Vec2(640.0f, 158.0f), [submit]() { submit(-2); });
    }

    void OpenInfoPanel()
    {
        CloseInfoPanel();
        const Rect rect(160.0f, 10.0f, 960.0f, 700.0f);
        infoPanel_ = MakeModalRoot(rect);
        const cts::network::OnlineAdventureView view = OnlineGame::Get().lobby().AdventureView();
        const int localSeat = LocalSeatIndex(view);

        auto* title = theme::MakeLabel("遗物与药水", 22.0f);
        title->setPosition(rect.getMidX(), rect.getMaxY() - 32.0f);
        infoPanel_->addChild(title);

        const int shownPlayers = std::min<int>(4, static_cast<int>(view.players.size()));
        const float gap = shownPlayers <= 2 ? 40.0f : 12.0f;
        const float columnWidth = (rect.size.width - 60.0f - gap * static_cast<float>(shownPlayers - 1)) /
                                  static_cast<float>(shownPlayers);
        for (int p = 0; p < shownPlayers; ++p)
        {
            const auto& player = view.players[static_cast<std::size_t>(p)];
            const float colX = rect.origin.x + 30.0f + static_cast<float>(p) * (columnWidth + gap);
            const float colWidth = columnWidth;
            float y = rect.getMaxY() - 86.0f;
            const std::string seatName = player.player == 1 ? "房主"
                : "访客" + std::to_string(player.player > 1 ? player.player - 1 : 1);

            std::string head = std::string(p == localSeat ? "你" : "队友") + "（" + seatName + "）";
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
        const bool can_manage = !disconnected_ && (view.phase == Phase::Map || view.phase == Phase::Shop) &&
            static_cast<std::size_t>(localSeat) < view.players.size() && view.players[localSeat].potionToken;
        if (can_manage)
        {
            auto* manage = FlatButton::Create("管理药水", Size(168, 46), [this]() {
                CloseInfoPanel();
                OpenPotionInventory();
            });
            manage->SetAccent(true);
            manage->setPosition(rect.getMidX() - 94, rect.origin.y + 42);
            infoPanel_->addChild(manage);
        }
        close->setPosition(rect.getMidX() + (can_manage ? 94 : 0), rect.origin.y + 42);
        infoPanel_->addChild(close);
    }

    void addInfoLine(const std::string& text, float size, float x, float y, float width,
                     const Color3B& color, float gap)
    {
        (void)gap;
        auto* label = theme::MakeLabel(text, size, color);
        label->setAnchorPoint(Vec2(0.0f, 0.5f));
        label->setPosition(x, y);
        theme::FitLabelToBox(label, width, 30.0f);
        infoPanel_->addChild(label);
    }

    void BuildHeader(const cts::network::OnlineAdventureView& view, int localSeat,
                     const std::string& title)
    {
        auto* heading = AddLabel(title, 22, Vec2(24, 690), theme::kGold);
        heading->setAnchorPoint(Vec2(0, 0.5f));
        theme::FitLabelToBox(heading, 610, 32);

        AddButton("菜单", Size(150, 44), Vec2(1175.0f, 690.0f), [this]() {
            ShowMenuOverlay();
        });
        AddButton("查看牌组", Size(130, 44), Vec2(1020.0f, 690.0f), [this, localSeat]() {
            OpenDeckPanel(localSeat);
        }, !disconnected_);
        AddButton("遗物/药水", Size(130, 44), Vec2(870.0f, 690.0f), [this]() {
            OpenInfoPanel();
        }, !disconnected_);
        const bool terminal = view.phase == Phase::Finished || view.phase == Phase::Defeat;
        AddButton("复盘", Size(130, 44), Vec2(720.0f, 690.0f), [this]() {
            ShowCurrentRecap();
        }, !disconnected_ && (terminal ? HasSettledRecap(view) : view.statistics.has_value()));
        if ((view.phase == Phase::Map || view.phase == Phase::Shop) && localSeat >= 0 &&
            static_cast<std::size_t>(localSeat) < view.players.size() && view.players[localSeat].potionToken)
        {
            AddButton("管理药水", Size(126, 37), Vec2(600.0f, 690.0f), [this]() {
                OpenPotionInventory();
            }, !disconnected_, false, 16.0f);
        }

        const int playerCount = std::min<int>(4, static_cast<int>(view.players.size()));
        const float stride = playerCount <= 2 ? 628.0f : 308.0f;
        const float infoWidth = playerCount <= 2 ? 550.0f : 296.0f;
        for (int i = 0; i < playerCount; ++i)
        {
            const auto& p = view.players[static_cast<std::size_t>(i)];
            const float x = 24.0f + static_cast<float>(i) * stride;
            const bool self = i == localSeat;
            const auto playerId = p.player;
            std::string name = playerId == 1 ? "房主"
                : (playerCount <= 2 ? "访客" : "访客" + std::to_string(playerId - 1));
            if (self) name += "（你）";
            if (const auto* info = p.character ? cts::content::FindCharacterInfo(
                    static_cast<cts::battle::CharacterDefinitionId>(p.character)) : nullptr)
                name += " " + std::string(info->name);
            const std::string status = view.phase == Phase::Map ? (p.vote >= 0 ? "已投票" : "未投票")
                                                               : (p.done ? "已完成" : "");
            if (playerCount > 2)
            {
                const std::string summary = name + "  HP " + std::to_string(p.hp) + "/" +
                    std::to_string(p.maxHp) + "  金 " + std::to_string(p.gold) +
                    "  牌组 " + std::to_string(p.deckSize) +
                    (status.empty() ? "" : "  " + status);
                auto* label = AddLabel(summary, 14, Vec2(x, 650), self ? theme::kGold : theme::kText);
                label->setAnchorPoint(Vec2(0, 0.5f));
                theme::FitLabelToBox(label, infoWidth, 22);
                continue;
            }
            auto* role = AddLabel(name, 16, Vec2(x, 650), self ? theme::kGold : theme::kText);
            role->setAnchorPoint(Vec2(0, 0.5f));
            theme::FitLabelToBox(role, 145, 22);
            if (!p.character) continue;
            if (auto* heart = art::Icon(content_, 12, 21, 60)) heart->setPosition(x + 166, 650);
            if (auto* coin = art::Icon(content_, 13, 21, 60)) coin->setPosition(x + 299, 650);
            auto* hp = AddLabel(std::to_string(p.hp) + "/" + std::to_string(p.maxHp), 16,
                                Vec2(x + 228, 650));
            theme::FitLabelToBox(hp, 98, 22);
            auto* gold = AddLabel(std::to_string(p.gold), 16, Vec2(x + 350, 650), theme::kGold);
            theme::FitLabelToBox(gold, 72, 22);
            AddLabel("牌组 " + std::to_string(p.deckSize), 15, Vec2(x + 448, 650));
            AddLabel(status, 15, Vec2(x + 550, 650), theme::kTextDim);
        }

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
        auto* relics = AddLabel(line, 14, Vec2(24, 625), theme::kTextDim);
        relics->setAnchorPoint(Vec2(0, 0.5f));
        theme::FitLabelToBox(relics, 1200, 20);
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
        const int localSeat = LocalSeatIndex(view);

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
            shopCardPreview_ = -1;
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
            bossTargetChoice_ = -1;
            bossTargets_ = {};
        }
        shownBossStage_ = view.stage;
        shownBossNode_ = view.current;
        if (view.phase != Phase::Event || view.stage != shownEventTargetStage_ ||
            view.current != shownEventTargetNode_)
        {
            eventTargets_ = {};
            eventTargetPickerOpen_ = true;
        }
        shownEventTargetStage_ = view.stage;
        shownEventTargetNode_ = view.current;
        if (potionPanel_ && (phaseChanged || disconnected_ || localSeat < 0 ||
            static_cast<std::size_t>(localSeat) >= view.players.size() ||
            view.players[localSeat].potionToken != potionPanelToken_))
        {
            DismissModal(potionPanel_);
        }
        if (phaseChanged)
        {
            if (recap_ != nullptr) recap_->Close();
            if (view.phase != Phase::Shop) shopMirrorPicker_.reset();
            CloseDeckPanel();
            CloseInfoPanel();
        }

        content_->removeAllChildren();
        pickerScrollContent_ = nullptr;
        pickerScrollbar_ = nullptr;
        pickerScroll_ = nullptr;
        pickerScrollMax_ = 0.0f;
        pickerScrollViewportH_ = 0.0f;
        pickerDragging_ = false;
        pickerMoved_ = false;

        std::string title = "联机合作 · " +
                            (view.finalMap ? std::string("最终地图")
                                           : ("第 " + std::to_string(view.stage) + " 阶段"));
        if (view.phase != cts::network::OnlineAdventurePhase::CharacterSelect &&
            view.phase != cts::network::OnlineAdventurePhase::AncientSelect && view.floor > 0)
        {
            int max_floor = 0;
            for (const auto& node : view.nodes)
            {
                max_floor = std::max(max_floor, node.floor);
            }
            title += " · 第 " + std::to_string(view.floor) + " 层";
            if (max_floor > 0)
            {
                title += " / 共 " + std::to_string(max_floor) + " 层";
            }
        }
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
            AddLabel(view.message, 15.0f, Vec2(640.0f, view.phase == Phase::CharacterSelect ? 47.0f : 78.0f), theme::kHp);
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
                    AddLabel("队伍正在战斗中…", 26.0f, Vec2(640.0f, 360.0f));
                }
                break;
            case cts::network::OnlineAdventurePhase::RewardCards:
                BuildRewardCards(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::RewardPotion:
                BuildPotionReward(view, localSeat);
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
        const auto& error = OnlineGame::Get().lobby().LastError();
        auto* status = AddLabel(error.empty() ? "与房主的连接已断开" : error,
                                22.0f, Vec2(640.0f, 430.0f), theme::kHp);
        theme::FitLabelToBox(status, 590, 34);
        AddLabel("若地址变化，请返回大厅搜索原房间并重新加入。", 15.0f,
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

    using PreviewCards = std::vector<std::pair<CardRef, int>>;

    static PreviewCards SummarizeCards(const std::vector<CardRef>& cards)
    {
        PreviewCards counts;
        for (const auto& card : cards)
        {
            const auto it = std::find_if(counts.begin(), counts.end(), [&](const auto& item) {
                return SameCard(item.first, card);
            });
            if (it == counts.end()) counts.emplace_back(card, 1);
            else ++it->second;
        }
        return counts;
    }

    static std::string PreviewNames(const PreviewCards& cards)
    {
        std::string text;
        for (const auto& [card, count] : cards)
        {
            if (!text.empty()) text += "、";
            text += CardName(card);
            if (count > 1) text += " ×" + std::to_string(count);
        }
        return text;
    }

    void BuildCardPreview(const PreviewCards& cards, float y, float scale)
    {
        if (cards.empty()) return;
        const float count = static_cast<float>(cards.size());
        const float spacing = std::min(190.0f, 1120.0f / count);
        scale = std::min(scale, spacing / (kCardWidth + 8.0f));
        for (std::size_t i = 0; i < cards.size(); ++i)
        {
            const auto& [card, copies] = cards[i];
            const float x = 640.0f + (static_cast<float>(i) - (count - 1.0f) * 0.5f) * spacing;
            AddPickerCard(card, Vec2(x, y), false, scale);
            if (copies > 1)
            {
                AddLabel("×" + std::to_string(copies), 16.0f,
                         Vec2(x, y - kCardHeight * scale * 0.5f - 11.0f), theme::kGold);
            }
        }
    }

    void BuildCharacterSelect(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        AddLabel("每名玩家各自选择并确定角色，可以选择同一角色。", 17.0f, Vec2(640.0f, 620.0f),
                 theme::kTextDim);
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size())) return;
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        const auto& all = cts::content::Characters();
        bool canConfirm = false;
        float detailBottom = 534.0f;
        PreviewCards selectedDeck;
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            const auto& info = all[i];
            const auto id = static_cast<std::uint32_t>(info.id);
            const bool selected = me.character == id;
            const bool playable = info.definition && info.startingGold;
            const float x = 640.0f + (static_cast<float>(i) -
                (static_cast<float>(all.size()) - 1.0f) * 0.5f) * 374.0f;
            AddButton(std::string(info.name) + (selected ? "（已选）" : ""), Size(340, 50), Vec2(x, 566.0f),
                      [this, id]() { SubmitSetup(ActionType::ChooseCharacter, static_cast<int>(id)); },
                      playable && !selected && !me.characterConfirmed && !pendingSetup_, selected, 23.0f);
            if (!playable)
            {
                AddLabel("角色资料不可用", 16.0f, Vec2(x, 502.0f), theme::kTextDim);
                continue;
            }
            const auto data = GameSession::BuildCharacterData(id);
            const auto& def = *info.definition;
            float detailY = 534.0f;
            const auto addDetail = [&](const std::string& text, float size, const Color3B& color, float gap) {
                auto* label = AddLabel(text, size, Vec2(x, detailY), color, 335.0f);
                label->setAnchorPoint(Vec2(0.5f, 1.0f));
                detailY -= label->getContentSize().height + gap;
            };
            addDetail("生命上限 " + std::to_string(def.baseMaxHp) + "  ·  金币 " + std::to_string(*info.startingGold) +
                      "  ·  能量 " + std::to_string(def.baseEnergy) + "  ·  抽牌 " + std::to_string(def.drawPerTurn),
                      15.0f, theme::kHp, 12.0f);
            addDetail("角色特色：" + data.mechanic, 15.0f, theme::kTextDim, 12.0f);
            addDetail("初始遗物：" + data.starting_relic, 15.0f, theme::kGold, 5.0f);
            addDetail(RelicDesc(data.starting_relic), 14.0f, theme::kTextDim, 12.0f);
            std::vector<CardRef> starterCards;
            for (const auto& card : data.starting_deck) starterCards.push_back({card.definition_id, card.upgraded});
            auto deck = SummarizeCards(starterCards);
            addDetail("初始牌组（" + std::to_string(starterCards.size()) + " 张）：" + PreviewNames(deck),
                      14.0f, theme::kTextDim, 0.0f);
            detailBottom = std::min(detailBottom, detailY);
            if (selected)
            {
                canConfirm = true;
                selectedDeck = std::move(deck);
            }
        }

        // Reserve the footer and copy counts; size previews to the actual tallest detail column.
        constexpr float kPreviewBottom = 151.0f;
        const float previewTop = detailBottom - 17.0f;
        if (previewTop > kPreviewBottom)
        {
            const float scale = std::min(0.83f, (previewTop - kPreviewBottom) / kCardHeight);
            BuildCardPreview(selectedDeck, (previewTop + kPreviewBottom) * 0.5f, scale);
        }
        AddLabel(me.characterConfirmed ? "你已确定角色" : pendingSetup_ ? "等待房主同步…" :
                 canConfirm ? "已选择角色，确认后不可更改" : "点击角色查看初始牌组", 16.0f,
                 Vec2(298.0f, 108.0f), theme::kGold);
        AddButton(me.characterConfirmed ? "已确定" : "确定角色", Size(230, 50), Vec2(640.0f, 98.0f),
                  [this]() { SubmitSetup(ActionType::ConfirmCharacter); },
                  canConfirm && !me.characterConfirmed && !pendingSetup_, true, 19.0f);
        int waiting = 0;
        int others = 0;
        for (std::size_t i = 0; i < view.players.size(); ++i)
        {
            if (static_cast<int>(i) == localSeat) continue;
            ++others;
            if (!view.players[i].characterConfirmed) ++waiting;
        }
        if (others > 0)
        {
            AddLabel(waiting > 0 ? "还有 " + std::to_string(waiting) + " 名玩家正在选择角色…"
                                 : "其他玩家已确定角色",
                     16.0f, Vec2(982.0f, 108.0f), theme::kTextDim);
        }
    }

    static std::string AncientCost(const cts::network::OnlineAncientChoiceView& choice)
    {
        std::string cost;
        if (choice.hpCost > 0) cost = "生命 −" + std::to_string(choice.hpCost);
        if (choice.maxHpCost > 0)
        {
            if (!cost.empty()) cost += "  ·  ";
            cost += "最大生命 −" + std::to_string(choice.maxHpCost);
        }
        return cost;
    }

    void BuildAncientStarters(const cts::network::OnlinePlayerAdventureView& me,
                              const cts::network::OnlineAncientChoiceView& choice)
    {
        const bool ordered = choice.id == static_cast<std::uint64_t>(cts::content::ancient::B05);
        const auto required = static_cast<std::size_t>(choice.starterCount);
        const auto& selected = me.ancientSelectedStarters;
        const auto& targets = me.ancientStarterTargets;
        std::string prompt = "点击牌选择或取消　已选 " + std::to_string(selected.size()) + " / " +
            std::to_string(required) + " 张";
        if (ordered)
        {
            if (selected.empty())
            {
                prompt = "第 1 步：选择要删除的初始牌";
            }
            else if (selected.size() == 1)
            {
                const auto index = selected.front();
                prompt = "第 2 步：选择要变化的初始牌（删除：" +
                    (index < me.deckCards.size() ? CardName(me.deckCards[index]) : std::string("已选牌")) +
                    "）";
            }
            else
            {
                const auto removed = selected.front();
                const auto changed = selected[1];
                prompt = "已选 2 / 2：删除 " +
                    (removed < me.deckCards.size() ? CardName(me.deckCards[removed]) : std::string("已选牌")) +
                    "，变化 " +
                    (changed < me.deckCards.size() ? CardName(me.deckCards[changed]) : std::string("已选牌"));
            }
        }
        AddLabel(prompt, 17.0f, Vec2(640.0f, 505.0f), theme::kGold);
        constexpr int kColumns = 6;
        const float scale = 0.75f;
        const float spacing = 122.0f;
        const int count = static_cast<int>(targets.size());
        const int rows = std::max(1, (count + kColumns - 1) / kColumns);
        const float card_y = rows == 1 ? 330.0f : 390.0f;
        for (int slot = 0; slot < count; ++slot)
        {
            const auto target = targets[static_cast<std::size_t>(slot)];
            if (target >= me.deckCards.size()) continue;
            const auto selectedIt = std::find(selected.begin(), selected.end(), target);
            const bool picked = selectedIt != selected.end();
            const int row = slot / kColumns;
            const int rowStart = row * kColumns;
            const int rowCount = std::min(kColumns, count - rowStart);
            const int column = slot % kColumns;
            const float x = 640.0f +
                (static_cast<float>(column) - (rowCount - 1) * 0.5f) * spacing;
            const float y = card_y - static_cast<float>(row) * 170.0f;
            std::function<void()> onPick;
            if (!pendingSetup_)
            {
                onPick = [this, target, option = me.ancientSelection]() {
                    SubmitSetup(ActionType::SelectAncientStarter, static_cast<int>(target), option);
                };
            }
            AddPickerCard(me.deckCards[target], Vec2(x, y), picked, scale, onPick);
        }
        if (targets.size() < required)
        {
            AddLabel("可选的初始牌不足，请返回选择其他遗物。", 16.0f, Vec2(640.0f, 205.0f), theme::kHp);
        }
    }

    void BuildAncientCardGroups(const cts::network::OnlinePlayerAdventureView& me)
    {
        const auto& groups = me.ancientCardGroups;
        const auto& picks = me.ancientCardPicks;
        if (groups.empty()) return;
        ancientGroup_ = std::min(ancientGroup_, groups.size() - 1);
        for (std::size_t i = 0; i < groups.size(); ++i)
        {
            const int pick = i < picks.size() ? picks[i] : -2;
            const auto status = pick >= 0 ? "已选" : pick == -1 ? "已跳过" : "未选";
            const float x = 640.0f + (static_cast<float>(i) - (groups.size() - 1) * 0.5f) * 200.0f;
            AddButton("第 " + std::to_string(i + 1) + " 组 · " + status, Size(185, 37), Vec2(x, 484.0f),
                      [this, i]() { ancientGroup_ = i; dirty_ = true; },
                      !pendingSetup_ && i != ancientGroup_, i == ancientGroup_, 15.0f);
        }
        const auto& cards = groups[ancientGroup_];
        const int picked = ancientGroup_ < picks.size() ? picks[ancientGroup_] : -2;
        for (std::size_t i = 0; i < cards.size(); ++i)
        {
            const float x = 640.0f + (static_cast<float>(i) - (cards.size() - 1) * 0.5f) * 220.0f;
            const bool selected = picked == static_cast<int>(i);
            std::function<void()> onPick;
            if (!pendingSetup_)
            {
                onPick = [this, group = ancientGroup_, i, selected]() {
                    if (group == ancientGroup_)
                        SubmitSetup(ActionType::SelectAncientCard, static_cast<int>(group), selected ? -2 : static_cast<int>(i));
                };
            }
            AddPickerCard(cards[i], Vec2(x, 337.0f), selected, 1.08f, onPick);
        }
        if (me.ancientCanSkipCardGroups)
        {
            AddButton(picked == -1 ? "本组已跳过" : "跳过本组", Size(184, 38), Vec2(640.0f, 188.0f),
                      [this, group = ancientGroup_]() {
                          if (group == ancientGroup_)
                              SubmitSetup(ActionType::SelectAncientCard, static_cast<int>(group), -1);
                      }, !pendingSetup_ && picked != -1, false, 16.0f);
        }
        else
        {
            AddLabel("本组必须选择一张牌", 16.0f, Vec2(640.0f, 188.0f), theme::kTextDim);
        }
    }

    void BuildAncientSelect(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size())) return;
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        int waiting = 0;
        int others = 0;
        for (std::size_t i = 0; i < view.players.size(); ++i)
        {
            if (static_cast<int>(i) == localSeat) continue;
            ++others;
            if (!view.players[i].ancientConfirmed) ++waiting;
        }
        if (others > 0)
        {
            AddLabel(waiting > 0 ? "还有 " + std::to_string(waiting) + " 名玩家正在选择先古遗物…"
                                 : "其他玩家已确定先古遗物",
                     16.0f, Vec2(1045.0f, 115.0f), theme::kTextDim);
        }
        if (me.ancientConfirmed)
        {
            const auto chosen = std::find_if(me.ancientChoices.begin(), me.ancientChoices.end(),
                [&](const auto& option) { return option.id == me.ancientId; });
            AddLabel(chosen == me.ancientChoices.end() ? "你已确定先古遗物" : "你已确定：" + chosen->name,
                     24.0f, Vec2(640.0f, 390.0f), theme::kGold);
            AddLabel("等待其他玩家确定后进入地图…", 18.0f, Vec2(640.0f, 330.0f), theme::kTextDim);
            return;
        }
        if (me.ancientChoices.empty())
        {
            AddLabel("先古遗物暂不可用，等待房主同步…", 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            return;
        }

        const auto index = static_cast<std::size_t>(me.ancientSelection);
        if (index >= me.ancientChoices.size())
        {
            ancientGroup_ = 0;
            AddLabel("各自选择一件先古遗物。点击选项查看详情，确认前可返回。", 17.0f, Vec2(640.0f, 590.0f), theme::kTextDim);
            for (std::size_t i = 0; i < me.ancientChoices.size(); ++i)
            {
                const auto& choice = me.ancientChoices[i];
                const float x = 640.0f + (static_cast<float>(i) - (me.ancientChoices.size() - 1) * 0.5f) * 370.0f;
                AddButton(choice.name, Size(324, 60), Vec2(x, 457.0f), [this, i]() {
                    SubmitSetup(ActionType::ChooseAncient, static_cast<int>(i));
                }, !pendingSetup_, false, 21.0f);
                AddLabel(choice.effect, 17.0f, Vec2(x, 386.0f), theme::kTextDim, 308.0f);
                const auto cost = AncientCost(choice);
                if (!cost.empty()) AddLabel("代价：" + cost, 16.0f, Vec2(x, 325.0f), theme::kHp);
                if (choice.starterCount > 0)
                {
                    AddLabel("需选择 " + std::to_string(choice.starterCount) + " 张初始牌", 16.0f,
                             Vec2(x, 284.0f), theme::kGold);
                }
            }
            if (pendingSetup_) AddLabel("等待房主同步…", 16.0f, Vec2(640.0f, 120.0f), theme::kGold);
            return;
        }

        const auto& choice = me.ancientChoices[index];
        AddLabel(choice.name, 27.0f, Vec2(640.0f, 606.0f), theme::kGold);
        AddLabel(choice.effect, 18.0f, Vec2(640.0f, 569.0f), theme::kTextDim, 900.0f);
        const auto cost = AncientCost(choice);
        if (!cost.empty()) AddLabel("代价：" + cost, 16.0f, Vec2(640.0f, 531.0f), theme::kHp);
        if (choice.starterCount > 0)
        {
            BuildAncientStarters(me, choice);
        }
        else if (index == 0)
        {
            if (!me.ancientCardGroups.empty())
            {
                BuildAncientCardGroups(me);
            }
            else if (me.ancientShownRelic != 0)
            {
                const auto name = RelicLabel(me.ancientShownRelic);
                AddLabel("可获得遗物：" + name, 22.0f, Vec2(640.0f, 395.0f), theme::kGold);
                AddLabel(RelicDesc(name), 17.0f, Vec2(640.0f, 348.0f), theme::kTextDim, 660.0f);
            }
            else if (!me.ancientGifts.empty())
            {
                AddLabel("可获得 " + std::to_string(me.ancientGifts.size()) + " 张牌", 18.0f,
                         Vec2(640.0f, 484.0f), theme::kGold);
                BuildCardPreview(SummarizeCards(me.ancientGifts), 337.0f, 1.05f);
            }
        }
        if (pendingSetup_ || (!me.ancientReady && choice.starterCount == 0))
        {
            AddLabel(pendingSetup_ ? "等待房主同步…" : !me.ancientCardGroups.empty() ?
                     "请先选完各组卡牌" : "此选项暂不能确定", 15.0f, Vec2(640.0f, 155.0f), theme::kGold);
        }
        AddButton("返回遗物选项", Size(218, 46), Vec2(515.0f, 114.0f), [this]() {
            SubmitSetup(ActionType::ChooseAncient, -1);
        }, !pendingSetup_, false, 17.0f);
        AddButton("确定先古遗物", Size(218, 46), Vec2(765.0f, 114.0f), [this]() {
            SubmitSetup(ActionType::ConfirmAncient);
        }, me.ancientReady && !pendingSetup_, true, 17.0f);
    }

    Vec2 NodePosition(const cts::network::OnlineAdventureView& view,
                      const cts::network::OnlineMapNodeView& node) const
    {
        // Network snapshots retain StageMap columns 1..5. Only the solo view converts to 0..4.
        const float x = kDesignWidth * 0.5f + (node.column - 3) * 150.0f;
        const float y = view.finalMap
                            ? 265.0f + static_cast<float>(node.floor - 1) * 160.0f
                            : 125.0f + static_cast<float>(node.floor - 1) * 44.0f;
        return Vec2(x, y);
    }

    void BuildMap(const cts::network::OnlineAdventureView& view, int animStep)
    {
        const bool routeDraw = view.phase == cts::network::OnlineAdventurePhase::RouteDraw;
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
            hint = "不同颜色代表不同玩家；路线不同时随机抽取。";
        }
        else if (highlightNode == view.drawChosen && animStep >= 99)
        {
            std::string who = "队伍";
            for (std::size_t p = 0; p < view.players.size() && p < 4; ++p)
            {
                if (view.players[p].vote == view.drawChosen)
                {
                    const auto id = view.players[p].player;
                    who = id == 1 ? "房主" : "访客" + std::to_string(id - 1);
                }
            }
            hint = "随机抽取结果：抽中了" + who + "的选择";
        }
        else
        {
            hint = "玩家路线不一致，正在随机抽取…";
        }
        AddLabel(hint, 16.0f, Vec2(kDesignWidth * 0.5f, 40.0f),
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
            art::Room(root, RoomArt(node.type), 37, node.visited);

            for (std::size_t p = 0; p < view.players.size() && p < 4; ++p)
            {
                if (view.players[p].vote == node.id)
                {
                    static const Vec2 offsets[4] = {{-13.0f, 17.0f}, {13.0f, 17.0f},
                                                    {-13.0f, -17.0f}, {13.0f, -17.0f}};
                    static const Color3B colors[4] = {Color3B(255, 208, 96), Color3B(96, 210, 220),
                                                      Color3B(196, 156, 255), Color3B(128, 230, 150)};
                    const auto id = static_cast<std::size_t>(view.players[p].player);
                    const Vec2 offset = offsets[p % 4];
                    const Color3B color = id >= 1 && id <= 4 ? colors[id - 1]
                        : Color3B(210, 216, 230);
                    auto* marker = DrawNode::create();
                    marker->drawSolidCircle(offset, 7.5f, 0, 16, theme::ToColor4F(color));
                    root->addChild(marker, 4);
                    auto* tag = theme::MakeLabel(id == 1 ? "房" : std::to_string(id > 1 ? id - 1 : 1), 10.0f);
                    tag->setPosition(offset);
                    root->addChild(tag, 5);
                }
            }
            if (isHighlight)
            {
                auto* tag = theme::MakeLabel("抽取中", 12.0f, Color3B(255, 235, 150));
                tag->setPosition(Vec2(66.0f, 0.0f));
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
        for (std::size_t i = 0; i < view.players.size(); ++i)
        {
            if (static_cast<int>(i) != localSeat && !view.players[i].done)
                return "等待其他玩家操作…";
        }
        return "等待结算…";
    }

    void BuildMateStatus(const cts::network::OnlineAdventureView& view, int localSeat,
                         const Vec2& pos)
    {
        int waiting = 0;
        int others = 0;
        for (std::size_t i = 0; i < view.players.size(); ++i)
        {
            if (static_cast<int>(i) == localSeat) continue;
            ++others;
            if (!view.players[i].done) ++waiting;
        }
        if (others == 0) return;
        AddLabel(waiting > 0 ? "还有 " + std::to_string(waiting) + " 名玩家正在选择…"
                             : "其他玩家已完成", 16.0f, pos, theme::kTextDim);
    }

    void AddPickerCard(const CardRef& card, const Vec2& position, bool selected, float scale,
                       const std::function<void()>& onPick = {})
    {
        auto* cardView = CardView::Create(ToViewData(card));
        if (cardView == nullptr) return;
        const Vec2 center = selected ? position + Vec2(0.0f, 12.0f) : position;
        cardView->SetBasePosition(center, 0.0f, false);
        cardView->setScale(scale);
        if (selected)
        {
            const float width = kCardWidth * scale + 12.0f;
            const float height = kCardHeight * scale + 12.0f;
            auto* highlight = DrawNode::create();
            theme::DrawPanel(highlight, Rect(center.x - width * 0.5f, center.y - height * 0.5f,
                                           width, height), 10.0f,
                             theme::ToColor4F(theme::kGold, 0.25f), theme::ToColor4F(theme::kGold));
            content_->addChild(highlight, 59);
        }
        content_->addChild(cardView, 60);
        if (!onPick) return;
        auto* listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);
        const auto hit = [this, cardView](Touch* touch) {
            return !ContentInputBlocked() &&
                   Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight)
                       .containsPoint(cardView->convertToNodeSpace(touch->getLocation()));
        };
        listener->onTouchBegan = [hit](Touch* touch, Event*) { return hit(touch); };
        listener->onTouchEnded = [hit, onPick](Touch* touch, Event*) {
            if (hit(touch)) onPick();
        };
        cardView->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, cardView);
    }

    void BuildRoomCardPicker(const cts::network::OnlineAdventureView& view, int localSeat,
                             bool event)
    {
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size())) return;
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        const int group = event ? view.eventGroup : me.rewardCardGroup;
        const auto title = event ? "事件奖励 · 第 " + std::to_string(group + 1) + " 组" :
            group > 0 ? "狩猎奖励 · 第 " + std::to_string(group) + " 组" : "战斗奖励 · 选择一张牌";
        AddLabel(title, 24.0f, Vec2(640.0f, 606.0f), theme::kGold);
        if (me.done || me.cards.empty())
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            BuildMateStatus(view, localSeat, Vec2(640.0f, 320.0f));
            return;
        }
        const int count = static_cast<int>(me.cards.size());
        const bool canTake = !event || me.deckCards.size() < kEventDeckLimit;
        if (!canTake || selectedCard_ < 0 || selectedCard_ >= count) selectedCard_ = -1;
        cardPickerLocked_ = CardActionPending();
        const float spacing = std::min(210.0f, 1130.0f / static_cast<float>(count));
        const float scale = std::min(1.1f, spacing / (kCardWidth + 16.0f));
        for (int i = 0; i < count; ++i)
        {
            const float x = 640.0f + (static_cast<float>(i) - (count - 1) * 0.5f) * spacing;
            std::function<void()> onPick;
            if (canTake && !cardPickerLocked_)
            {
                onPick = [this, i]() {
                    if (CardActionPending()) return;
                    selectedCard_ = selectedCard_ == i ? -1 : i;
                    dirty_ = true;
                };
            }
            AddPickerCard(me.cards[static_cast<std::size_t>(i)], Vec2(x, 360.0f),
                          selectedCard_ == i, scale, onPick);
        }
        const auto submit = [this, event, group](int index) {
            if (event) SubmitEventCard(index, group);
            else SubmitChooseCard(index, group);
        };
        const char* hint = cardPickerLocked_ ? "等待房主确认…" : !canTake ? "牌组已满，只能跳过本组。" : selectedCard_ < 0 ?
            "点击一张卡牌选中，再确认加入牌组。" : "最多获得一张牌；再次点击可取消选中。";
        AddLabel(hint, 16.0f, Vec2(640.0f, 193.0f), theme::kTextDim);
        AddButton("加入牌组", Size(220, 54), Vec2(520.0f, 130.0f),
                  [this, submit, index = selectedCard_]() { if (index == selectedCard_) submit(index); },
                  canTake && selectedCard_ >= 0 && !cardPickerLocked_, true, 19.0f);
        AddButton("跳过本组", Size(220, 54), Vec2(760.0f, 130.0f),
                  [submit]() { submit(-1); }, !cardPickerLocked_, false, 19.0f);
        BuildMateStatus(view, localSeat, Vec2(640.0f, 560.0f));
    }

    void BuildRewardCards(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        BuildRoomCardPicker(view, localSeat, false);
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

    struct DeckTargetPicker
    {
        std::size_t page = 0;
        std::vector<std::size_t> selected;
    };

    static std::size_t BossTargetCount(std::uint64_t id)
    {
        if (id == kBossStampId) return 1;
        if (id == static_cast<std::uint64_t>(cts::content::GeneralBossRelicId(12))) return 3;
        if (id == static_cast<std::uint64_t>(cts::content::GeneralBossRelicId(14))) return 2;
        return 0;
    }

    static const std::vector<std::size_t>& BossTargetSlots(
        const cts::network::OnlinePlayerAdventureView& me, std::uint64_t id)
    {
        return id == kBossStampId ? me.bossStampTargets : me.bossEditableTargets;
    }

    void BuildDeckTargetPicker(const std::string& title, const cts::network::OnlinePlayerAdventureView& me,
                               const std::vector<std::size_t>& legal, std::size_t minimum,
                               std::size_t maximum, bool stamp, DeckTargetPicker& picker,
                               ActionType action, std::uint64_t revision, int option, int token,
                               const std::function<void()>& cancel)
    {
        auto* state = &picker;
        auto& selected = state->selected;
        selected.erase(std::remove_if(selected.begin(), selected.end(), [&](std::size_t index) {
            return !std::binary_search(legal.begin(), legal.end(), index);
        }), selected.end());
        if (selected.size() > maximum) selected.clear();
        BeginPanel(title, 1040.0f, 660.0f);
        constexpr std::size_t pageSize = 6;
        const auto pages = std::max<std::size_t>(1, (legal.size() + pageSize - 1) / pageSize);
        state->page = std::min(state->page, pages - 1);
        const auto start = state->page * pageSize;
        constexpr int kColumns = 3;
        const float card_scale = 0.95f;
        const float spacing = 200.0f;
        for (auto i = start; i < std::min(start + pageSize, legal.size()); ++i)
        {
            const auto index = legal[i];
            if (index >= me.deckCards.size()) continue;
            const auto& card = me.deckCards[index];
            const bool chosen = std::binary_search(selected.begin(), selected.end(), index);
            const int column = static_cast<int>((i - start) % kColumns);
            const int row = static_cast<int>((i - start) / kColumns);
            const float x = 640.0f + (static_cast<float>(column) - 1.0f) * spacing;
            const float y = 450.0f - static_cast<float>(row) * 200.0f;
            AddPickerCard(card, Vec2(x, y), chosen, card_scale, [this, state, index, maximum]() {
                auto& picks = state->selected;
                const auto it = std::lower_bound(picks.begin(), picks.end(), index);
                if (it != picks.end() && *it == index) picks.erase(it);
                else if (picks.size() < maximum) picks.insert(it, index);
                dirty_ = true;
            });
        }
        if (legal.empty()) AddLabel("没有可选的卡牌", 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
        const auto page = state->page;
        std::string summary = "已选 " + std::to_string(selected.size()) + " / " +
            std::to_string(maximum) + (pages > 1 ? "　第 " + std::to_string(page + 1) + "/" +
                                      std::to_string(pages) + " 页" : "");
        if (stamp && !selected.empty() && selected.front() < me.deckCards.size())
        {
            const auto& card = me.deckCards[selected.front()];
            const auto result = cts::content::BossStampForm(
                {cts::battle::CardDefinitionId{card.definition}, card.upgraded});
            if (result && (static_cast<std::uint32_t>(result->definition) != card.definition ||
                           result->upgraded != card.upgraded))
            {
                summary += "　复制并升级为 " + CardName(
                    {static_cast<std::uint32_t>(result->definition), result->upgraded});
            }
        }
        AddLabel(summary, 15.0f, Vec2(640.0f, 125.0f), theme::kTextDim);
        if (pages > 1)
        {
            AddButton("上一页", Size(132, 38), Vec2(300.0f, 125.0f), [this, state, page]() {
                if (page > 0) state->page = page - 1;
                dirty_ = true;
            }, page > 0);
            AddButton("下一页", Size(132, 38), Vec2(980.0f, 125.0f), [this, state, page, pages]() {
                if (page + 1 < pages) state->page = page + 1;
                dirty_ = true;
            }, page + 1 < pages);
        }
        AddButton("取消", Size(150, 42), Vec2(520.0f, 75.0f), cancel);
        AddButton(minimum == 0 && selected.empty() ? "不选牌，确认继续" : "确认选择", Size(214, 42),
                  Vec2(750.0f, 75.0f), [this, state, action, revision, option, token]() {
                      SubmitDeckTargets(action, revision, option, token, state->selected);
                  }, selected.size() >= minimum && selected.size() <= maximum, true);
    }

    void BuildBossRelic(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (!me.done && bossTargetChoice_ >= 0 && static_cast<std::size_t>(bossTargetChoice_) < me.relicChoices.size())
        {
            const auto id = me.relicChoices[static_cast<std::size_t>(bossTargetChoice_)].id;
            const auto need = BossTargetCount(id);
            const auto& legal = BossTargetSlots(me, id);
            if (need > 0 && legal.size() >= need)
            {
                const bool stamp = id == kBossStampId;
                const auto title = stamp ? std::string("仿制印章 · 选择要升级并复制的牌") :
                    RelicLabel(id) + " · 选择 " + std::to_string(need) + " 张牌";
                BuildDeckTargetPicker(title, me, legal, need, need, stamp, bossTargets_,
                    ActionType::ConfirmBossRelicTargets, view.revision, bossTargetChoice_, view.stage, [this]() {
                        bossTargetChoice_ = -1;
                        bossTargets_ = {};
                        dirty_ = true;
                    });
                return;
            }
        }
        bossTargetChoice_ = -1;
        bossTargets_ = {};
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
            const auto need = BossTargetCount(choice.id);
            const bool available = need == 0 || BossTargetSlots(me, choice.id).size() >= need;
            const std::string name = RelicLabel(choice.id);
            const std::string label = choice.price > 0
                ? name + "  " + std::to_string(choice.price) + " 金" : name;
            const float y = 490.0f - static_cast<float>(i) * 125.0f;
            AddButton(label, Size(420, 48), Vec2(640.0f, y),
                      [this, i, need]() {
                          if (need == 0)
                          {
                              SubmitBossRelic(i);
                              return;
                          }
                          bossTargetChoice_ = i;
                          bossTargets_ = {};
                          dirty_ = true;
                      }, available, i == 0, 19.0f);
            AddLabel(RelicDesc(name), 14.0f, Vec2(640.0f, y - 42.0f), theme::kTextDim, 580.0f);
        }
        BuildMateStatus(view, localSeat, Vec2(640.0f, 150.0f));
    }

    void BuildCampfire(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size())) return;
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        const auto owns = [&](cts::battle::RelicDefinitionId id) {
            return std::find(me.relics.begin(), me.relics.end(), static_cast<std::uint64_t>(id)) != me.relics.end();
        };
        const bool canUpgrade = !owns(cts::content::GeneralBossRelicId(5));
        std::vector<int> upgrades, removals;
        for (std::size_t i = 0; i < me.deckCards.size(); ++i)
        {
            const auto card = ToDeckEntry(me.deckCards[i]);
            if (canUpgrade && cts::content::CanUpgradeEventCard(card) && cts::content::NextCardUpgrade(card))
                upgrades.push_back(static_cast<int>(i));
            if (cts::content::CanRemoveEventCard(card)) removals.push_back(static_cast<int>(i));
        }
        if (campMode_ >= 0 && !me.done)
        {
            const bool upgrade = campMode_ == 1;
            const auto& entries = upgrade ? upgrades : removals;
            BeginPanel(upgrade ? "火堆 · 选择要升级的牌" : "火堆 · 选择要删除的牌", 1100.0f, 560.0f);
            if (std::find(entries.begin(), entries.end(), campSelection_) == entries.end()) campSelection_ = -1;
            BuildCardPicker(me.deckCards, entries, upgrade, campSelection_, campScroll_,
                            Rect(120.0f, 230.0f, 600.0f, 340.0f),
                            Rect(750.0f, 230.0f, 410.0f, 340.0f),
                            [this](int slot) {
                                campSelection_ = slot;
                                dirty_ = true;
                            });
            AddButton("返回", Size(150, 44), Vec2(480.0f, 125.0f), [this]() {
                campMode_ = -1;
                campSelection_ = -1;
                dirty_ = true;
            });
            AddButton(upgrade ? "确认升级" : "确认删除", Size(175, 44), Vec2(800.0f, 125.0f),
                      [this, upgrade]() { SubmitCamp(upgrade ? 1 : 2, campSelection_); }, campSelection_ >= 0, true);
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
                  [this]() { SubmitCamp(0, -1); }, !owns(cts::content::GeneralBossRelicId(2)), true);
        AddButton("升级一张牌", Size(420, 54), Vec2(640.0f, 380.0f), [this]() {
            campMode_ = 1;
            campScroll_ = 0.0f;
            campSelection_ = -1;
            dirty_ = true;
        }, !upgrades.empty());
        AddButton("从牌组删除一张牌", Size(420, 54), Vec2(640.0f, 310.0f), [this]() {
            campMode_ = 2;
            campScroll_ = 0.0f;
            campSelection_ = -1;
            dirty_ = true;
        }, !removals.empty());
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
        int waiting = 0;
        int others = 0;
        for (std::size_t i = 0; i < view.players.size(); ++i)
        {
            if (static_cast<int>(i) == localSeat) continue;
            ++others;
            if (!view.players[i].done) ++waiting;
        }
        if (others > 0)
        {
            AddLabel(waiting > 0 ? "还有 " + std::to_string(waiting) + " 名玩家未确认，全部确认后一起结算。"
                                 : "其他玩家已确认，等你选择后结算。",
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
        if (localSeat >= 0 && static_cast<std::size_t>(localSeat) < view.players.size() &&
            std::any_of(view.players.begin(), view.players.end(), [](const auto& p) { return p.eventTargetOption >= 0; }))
        {
            const auto& me = view.players[static_cast<std::size_t>(localSeat)];
            if (me.eventTargetOption >= 0 && !me.done && eventTargetPickerOpen_)
            {
                BuildDeckTargetPicker(view.eventName + " · 选择牌组目标", me, me.eventTargetSlots,
                    me.eventTargetMin, me.eventTargetMax, false, eventTargets_, ActionType::ConfirmEventTargets,
                    view.revision, me.eventTargetOption, view.current, [this]() {
                        eventTargetPickerOpen_ = false;
                        eventTargets_ = {};
                        dirty_ = true;
                    });
            }
            else
            {
                eventTargets_ = {};
                BeginPanel(view.eventName, 820.0f, 500.0f);
                if (me.eventTargetOption >= 0 && !me.done)
                {
                    const auto option = static_cast<std::size_t>(me.eventTargetOption);
                    if (option < view.eventOptions.size())
                        AddLabel(view.eventOptions[option], 19.0f, Vec2(640.0f, 415.0f), theme::kText, 680.0f);
                    AddButton("选择牌组目标", Size(240, 48), Vec2(640.0f, 320.0f), [this]() {
                        eventTargetPickerOpen_ = true;
                        dirty_ = true;
                    });
                    if (view.eventDecision == static_cast<int>(cts::content::EventDecision::Individual) &&
                        view.eventOptions.size() > 1 && me.eventTargetOption == 0)
                    {
                        AddButton("离开，不交易", Size(240, 48), Vec2(640.0f, 260.0f),
                                  [this]() { SubmitEventVote(1); });
                    }
                }
                else
                {
                    AddLabel("等待队友确认牌组目标", 20.0f, Vec2(640.0f, 370.0f), theme::kTextDim);
                }
            }
            return;
        }
        const bool arenaRematch = view.eventGroup == 1;
        const int decisionRound = arenaRematch ? 1 : -1;
        BeginPanel(arenaRematch ? view.eventName + " · 首战获胜" :
                   view.eventName.empty() ? "事件" : view.eventName, 900.0f, 520.0f);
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
            for (std::size_t p = 0; p < view.players.size() && p < 4; ++p)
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
                      [this, index, decisionRound]() { SubmitEventVote(index, decisionRound); },
                      !localDone, i == 0, 16.0f);
        }
        if (view.eventChoice >= 0)
        {
            AddLabel("队伍已做出选择", 17.0f, Vec2(640.0f, 165.0f), theme::kGold);
        }
        else
        {
            const bool voted = localSeat >= 0 && localSeat < static_cast<int>(view.players.size()) &&
                               view.players[static_cast<std::size_t>(localSeat)].vote >= 0;
            AddLabel(voted ? "已选择，等待其他玩家。" : "所有玩家各选一项；意见不一致时按投票规则决定。",
                     15.0f, Vec2(640.0f, 165.0f), theme::kTextDim);
        }
    }

    void BuildEventCards(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        BuildRoomCardPicker(view, localSeat, true);
    }

    void BuildShop(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat < 0 || localSeat >= static_cast<int>(view.players.size()))
        {
            shopMirrorPicker_.reset();
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (ShopMirrorStillCurrent(view, me))
        {
            BuildShopMirror(me);
            return;
        }
        shopMirrorPicker_.reset();
        if (me.done)
        {
            BeginPanel("商店", 760.0f, 320.0f);
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 360.0f), theme::kTextDim);
            return;
        }
        if (shopRemoveMode_ && me.removalPrice > 0)
        {
            BeginPanel("购买删牌服务 · " + std::to_string(me.removalPrice) + " 金", 940.0f, 540.0f);
            std::vector<int> slots;
            for (std::size_t i = 0; i < me.deckCards.size(); ++i)
                if (cts::content::CanRemoveEventCard(ToDeckEntry(me.deckCards[i]))) slots.push_back(static_cast<int>(i));
            if (std::find(slots.begin(), slots.end(), shopRemoveSelection_) == slots.end()) shopRemoveSelection_ = -1;
            BuildCardPicker(me.deckCards, slots, false, shopRemoveSelection_, shopRemoveScroll_,
                            Rect(200.0f, 230.0f, 520.0f, 340.0f),
                            Rect(750.0f, 230.0f, 330.0f, 340.0f),
                            [this](int slot) {
                                shopRemoveSelection_ = slot;
                                dirty_ = true;
                            });
            AddButton("返回", Size(150, 44), Vec2(480, 135), [this]() { shopRemoveMode_ = false; dirty_ = true; });
            AddButton("确认删除", Size(175, 44), Vec2(800, 135), [this]() {
                SubmitShop(cts::network::OnlineAdventureActionType::ShopRemoveCard, -1, shopRemoveSelection_);
            }, shopRemoveSelection_ >= 0 && me.gold >= me.removalPrice, true);
            return;
        }
        shopRemoveMode_ = false;
        if (shopCardPreview_ >= 0 && static_cast<std::size_t>(shopCardPreview_) < me.shopCards.size() &&
            !me.shopCards[static_cast<std::size_t>(shopCardPreview_)].sold)
        {
            const auto& slot = me.shopCards[static_cast<std::size_t>(shopCardPreview_)];
            BeginPanel("商店 · 查看卡牌", 760.0f, 500.0f);
            auto* preview = CardView::Create(ToViewData(slot.card));
            preview->setPosition(640.0f, 385.0f);
            preview->setScale(1.15f);
            content_->addChild(preview, 60);
            AddLabel("价格 " + std::to_string(slot.price) + " 金 · 持有 " + std::to_string(me.gold) + " 金",
                     19.0f, Vec2(640, 209), theme::kGold);
            AddButton("返回", Size(152, 44), Vec2(475, 150), [this]() { shopCardPreview_ = -1; dirty_ = true; });
            AddButton("确认购买", Size(165, 44), Vec2(805, 150), [this]() {
                SubmitShop(cts::network::OnlineAdventureActionType::ShopBuyCard, shopCardPreview_);
            }, me.gold >= slot.price, true);
            return;
        }
        shopCardPreview_ = -1;
        BeginPanel("商店 · 金币 " + std::to_string(me.gold), 1060.0f, 540.0f);
        float leftY = 510.0f;
        for (int i = 0; i < static_cast<int>(me.relicChoices.size()) && i < 4; ++i)
        {
            const auto& slot = me.relicChoices[static_cast<std::size_t>(i)];
            const bool mirror = IsShopMirror(slot);
            AddButton(RelicLabel(slot.id) +
                          (slot.taken ? "（已售）" : "  " + std::to_string(slot.price) + " 金"),
                      Size(300, 40), Vec2(310.0f, leftY),
                      [this, i, mirror, stage = view.stage, node = view.current]() {
                          if (mirror) OpenShopMirror(stage, node, i);
                          else SubmitShopRelic(i);
                      }, !slot.taken, false, 14.0f);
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
                      shopRemoveScroll_ = 0.0f;
                      shopRemoveSelection_ = -1;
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
                          shopCardPreview_ = index;
                          dirty_ = true;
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
                      [this, index, token = me.potionToken]() {
                          SubmitPotion(ActionType::ShopBuyPotion, index, token);
                      }, !slot.sold && me.canGainPotion && me.potionToken && me.gold >= slot.price &&
                         me.potions.size() < static_cast<std::size_t>(me.potionCapacity), false, 15.0f);
            potionY -= 48.0f;
        }
        if (me.potions.size() >= static_cast<std::size_t>(me.potionCapacity) && me.potionCapacity > 0)
        {
            AddLabel("药水栏已满，请在「遗物/药水」中管理", 15.0f, Vec2(970.0f, potionY), theme::kTextDim);
        }
    }

    void SubmitShopRelic(int index, int target = -1)
    {
        SubmitShop(cts::network::OnlineAdventureActionType::ShopBuyRelic, index, target);
    }

    struct ShopMirrorPicker
    {
        int stage;
        int node;
        std::uint64_t player;
        int slot;
        int price;
        std::vector<CardRef> deck;
        std::size_t page = 0;
        int selected = -1;
    };

    static bool IsShopMirror(const cts::network::OnlineRelicChoiceView& slot)
    {
        return slot.id == static_cast<std::uint64_t>(cts::content::ShopRelic(4));
    }

    static bool ShopMirrorAvailable(const cts::network::OnlinePlayerAdventureView& me, int slot)
    {
        if (me.done || slot < 0 || static_cast<std::size_t>(slot) >= me.relicChoices.size())
        {
            return false;
        }
        const auto& relic = me.relicChoices[static_cast<std::size_t>(slot)];
        return IsShopMirror(relic) && !relic.taken && me.gold >= relic.price &&
               !me.shopRelicCopyTargets.empty();
    }

    bool ShopMirrorStillCurrent(const cts::network::OnlineAdventureView& view,
                                const cts::network::OnlinePlayerAdventureView& me) const
    {
        if (!shopMirrorPicker_ || view.phase != Phase::Shop)
        {
            return false;
        }
        const auto& picker = *shopMirrorPicker_;
        return view.stage == picker.stage && view.current == picker.node && me.player == picker.player &&
               ShopMirrorAvailable(me, picker.slot) &&
               me.relicChoices[static_cast<std::size_t>(picker.slot)].price == picker.price &&
               std::equal(me.deckCards.begin(), me.deckCards.end(), picker.deck.begin(), picker.deck.end(), SameCard);
    }

    void OpenShopMirror(int stage, int node, int slot)
    {
        auto& lobby = OnlineGame::Get().lobby();
        const auto view = lobby.AdventureView();
        const int localSeatIndex = LocalSeatIndex(view);
        const std::size_t localSeat = localSeatIndex >= 0 ? static_cast<std::size_t>(localSeatIndex) : view.players.size();
        if (view.phase != Phase::Shop || view.stage != stage || view.current != node ||
            localSeat >= view.players.size())
        {
            return;
        }
        const auto& me = view.players[localSeat];
        if (!ShopMirrorAvailable(me, slot))
        {
            const auto index = static_cast<std::size_t>(slot);
            Toast::Show(this, index < me.relicChoices.size() && me.gold < me.relicChoices[index].price
                ? "金币不足" : "没有可复制的牌或遗物不可购买");
            return;
        }
        shopMirrorPicker_ = ShopMirrorPicker{stage, node, me.player, slot,
            me.relicChoices[static_cast<std::size_t>(slot)].price, me.deckCards};
        dirty_ = true;
    }

    void ConfirmShopMirror()
    {
        auto& lobby = OnlineGame::Get().lobby();
        const auto view = lobby.AdventureView();
        const int localSeatIndex = LocalSeatIndex(view);
        const std::size_t localSeat = localSeatIndex >= 0 ? static_cast<std::size_t>(localSeatIndex) : view.players.size();
        if (localSeat < view.players.size() && ShopMirrorStillCurrent(view, view.players[localSeat]))
        {
            const auto& targets = view.players[localSeat].shopRelicCopyTargets;
            const int target = shopMirrorPicker_->selected;
            if (std::binary_search(targets.begin(), targets.end(), target))
            {
                const int slot = shopMirrorPicker_->slot;
                shopMirrorPicker_.reset();
                SubmitShopRelic(slot, target);
                return;
            }
        }
        shopMirrorPicker_.reset();
        dirty_ = true;
        Toast::Show(this, "选择已失效，请重新选择");
    }

    void BuildShopMirror(const cts::network::OnlinePlayerAdventureView& me)
    {
        auto& picker = *shopMirrorPicker_;
        const auto& targets = me.shopRelicCopyTargets;
        if (!std::binary_search(targets.begin(), targets.end(), picker.selected))
        {
            picker.selected = -1;
        }
        constexpr std::size_t kPageSize = 6;
        const auto pages = std::max<std::size_t>(1, (targets.size() + kPageSize - 1) / kPageSize);
        picker.page = std::min(picker.page, pages - 1);
        BeginPanel("多利之镜 · 选择要复制的牌（" + std::to_string(picker.price) + " 金）", 1000.0f, 660.0f);
        const auto start = picker.page * kPageSize;
        const auto end = std::min(targets.size(), start + kPageSize);
        constexpr int kColumns = 3;
        const float card_scale = 0.95f;
        const float spacing = 200.0f;
        for (auto i = start; i < end; ++i)
        {
            const int index = targets[i];
            if (index < 0 || static_cast<std::size_t>(index) >= me.deckCards.size()) continue;
            const auto& card = me.deckCards[static_cast<std::size_t>(index)];
            const bool selected = picker.selected == index;
            const int column = static_cast<int>((i - start) % kColumns);
            const int row = static_cast<int>((i - start) / kColumns);
            const float x = 640.0f + (static_cast<float>(column) - 1.0f) * spacing;
            const float y = 450.0f - static_cast<float>(row) * 200.0f;
            AddPickerCard(card, Vec2(x, y), selected, card_scale, [this, index]() {
                if (shopMirrorPicker_) shopMirrorPicker_->selected = index;
                dirty_ = true;
            });
        }
        const bool valid_selected = picker.selected >= 0 &&
            static_cast<std::size_t>(picker.selected) < me.deckCards.size();
        const std::string summary = !valid_selected ? "请选择一张牌"
            : "已选：#" + std::to_string(picker.selected + 1) + " " +
                CardName(me.deckCards[static_cast<std::size_t>(picker.selected)]);
        AddLabel(summary + "  ·  " + std::to_string(picker.page + 1) + " / " + std::to_string(pages),
                 15.0f, Vec2(640.0f, 125.0f), theme::kTextDim);
        if (pages > 1)
        {
            AddButton("上一页", Size(145, 40), Vec2(300.0f, 125.0f), [this]() {
                if (shopMirrorPicker_ && shopMirrorPicker_->page > 0) --shopMirrorPicker_->page;
                dirty_ = true;
            }, picker.page > 0);
            AddButton("下一页", Size(145, 40), Vec2(980.0f, 125.0f), [this]() {
                if (shopMirrorPicker_) ++shopMirrorPicker_->page;
                dirty_ = true;
            }, picker.page + 1 < pages);
        }
        AddButton("取消", Size(160, 46), Vec2(530.0f, 75.0f), [this]() {
            shopMirrorPicker_.reset();
            dirty_ = true;
        });
        AddButton("确认购买", Size(160, 46), Vec2(750.0f, 75.0f),
                  [this]() { ConfirmShopMirror(); }, valid_selected, true);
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
    Node* menu_overlay_ = nullptr;
    Node* pickerScrollContent_ = nullptr;
    DrawNode* pickerScrollbar_ = nullptr;
    float* pickerScroll_ = nullptr;
    float pickerScrollMax_ = 0.0f;
    float pickerScrollViewportH_ = 0.0f;
    float pickerDragStartY_ = 0.0f;
    float pickerDragStartScroll_ = 0.0f;
    bool pickerDragging_ = false;
    bool pickerMoved_ = false;
    RunRecap* recap_ = nullptr;
    bool recapAutoShown_ = false;
    Node* activeReceipt_ = nullptr;
    std::optional<PendingCardAction> pendingCard_;
    std::optional<PendingSetupAction> pendingSetup_;
    bool cardPickerLocked_ = false;
    std::size_t ancientGroup_ = 0;
    std::deque<CardReceipt> cardReceipts_;
    bool hasUnreadNotices_ = false;
    Node* deckPanel_ = nullptr;
    Node* deckCards_ = nullptr;
    Label* deckTitle_ = nullptr;
    Label* deckPageLabel_ = nullptr;
    FlatButton* deckPrev_ = nullptr;
    FlatButton* deckNext_ = nullptr;
    FlatButton* deckSwitch_ = nullptr;
    Node* infoPanel_ = nullptr;
    Node* potionPanel_ = nullptr;
    std::uint64_t potionPanelToken_ = 0;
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
    float campScroll_ = 0.0f;
    int campSelection_ = -1;
    int shownBossStage_ = -1;
    int shownBossNode_ = -1;
    int bossTargetChoice_ = -1;
    DeckTargetPicker bossTargets_;
    int shownEventTargetStage_ = -1;
    int shownEventTargetNode_ = -1;
    bool eventTargetPickerOpen_ = true;
    DeckTargetPicker eventTargets_;
    bool shopRemoveMode_ = false;
    float shopRemoveScroll_ = 0.0f;
    int shopRemoveSelection_ = -1;
    int shopCardPreview_ = -1;
    std::optional<ShopMirrorPicker> shopMirrorPicker_;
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
