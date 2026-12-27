/***************************************************************************
  文件名称：OnlineAdventure.h
  功    能：联机整局冒险的房主权威状态机、只读视图和网络负载编解码。
  调用关系：OnlineLobby 持有 OnlineAdventureFlow 并在收到动作/广播状态时调用。
  说    明：所有永久资源、地图、投票和奖励都由房主持有的 AdventureRun 决定，
            访客只提交动作并显示房主广播的只读视图。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_ADVENTURE_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_ADVENTURE_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "Content/AdventureRun.h"
#include "Content/RunStatistics.h"
#include "Protocol/WireTypes.h"

namespace cts::network
{

enum class OnlineAdventurePhase : std::uint8_t
{
    Map = 0,
    Battle,
    RewardCards,
    RewardRelic,
    RewardBossRelic,
    Campfire,
    Event,
    EventCards,
    Chest,
    Shop,
    Finished,
    Defeat,
    CharacterSelect,
    AncientSelect,
    RouteDraw,
    RewardPotion
};

enum class OnlineAdventureActionType : std::uint8_t
{
    MapVote = 0,
    ChooseCard,
    ChooseRelic,
    ChooseBossRelic,
    Camp,
    EventVote,
    EventCard,
    ShopBuyRelic,
    ShopBuyCard,
    ShopBuyPotion,
    ShopRemoveCard,
    LeaveRoom,
    ChooseCharacter,
    ConfirmCharacter,
    ChooseAncient,
    ConfirmAncient,
    SelectAncientStarter,
    SelectAncientCard,
    ConfirmEventTargets,
    ConfirmBossRelicTargets,
    ChoosePotionReward,
    UseAdventurePotion,
    DiscardAdventurePotion
};

struct OnlineAdventureAction
{
    OnlineAdventureActionType type = OnlineAdventureActionType::MapVote;
    int arg = -1;
    // ChooseBossRelic: B04-3 takes an owner deck index; other boss relics use -1.
    // T23's second EventVote ballot: echo view.eventGroup (1); opening ballot uses -1.
    // T27 EventVote: arg 0 takes a relic definition ID; arg 1 leaves with -1.
    // ShopBuyRelic: arg is the offer slot; only SH04 takes an owner deck index in arg2.
    int arg2 = -1;
    std::uint64_t requestId = 0;
    std::vector<std::size_t> targets{};
    // Seat/room-bound inventory token. Use/discard: arg = slot, arg2 = expected ID.
    // Reward: arg = -2 skip, -1 take, or the slot to replace; arg2 = -1.
    std::uint64_t potionToken = 0;
};

struct OnlineCardRef
{
    std::uint32_t definition = 0;
    bool upgraded = false;
};

struct OnlineRelicChoiceView
{
    std::uint64_t id = 0;
    int price = 0;
    bool taken = false;
};

struct OnlineShopCardView
{
    OnlineCardRef card;
    int price = 0;
    bool sold = false;
};

struct OnlineShopPotionView
{
    std::uint32_t potion = 0;
    int price = 0;
    bool sold = false;
};

struct OnlineAncientChoiceView
{
    std::uint64_t id = 0;
    std::string name;
    std::string effect;
    int hpCost = 0;
    int maxHpCost = 0;
    int starterCount = 0;
};

enum class OnlineCardNoticeSource : std::uint8_t
{
    Event,
    Ancient,
    BossRelic,
    ShopRelic
};

struct OnlineEventCardNotice
{
    OnlineCardRef card;
    std::optional<OnlineCardRef> previous;
    OnlineCardNoticeSource source = OnlineCardNoticeSource::Event;
};

using OnlineCardNoticeHistory = std::array<std::vector<OnlineEventCardNotice>, 4>;

struct OnlinePlayerAdventureView
{
    std::uint64_t player = 0;
    int hp = 0;
    int maxHp = 0;
    int gold = 0;
    int deckSize = 0;
    int vote = -1;
    bool done = false;
    std::uint32_t character = 0;
    bool characterConfirmed = false;
    std::uint64_t ancientId = 0;
    bool ancientConfirmed = false;
    int ancientSelection = -1;
    std::vector<OnlineAncientChoiceView> ancientChoices;
    std::vector<std::size_t> ancientStarterTargets;
    std::vector<std::size_t> ancientSelectedStarters;
    std::vector<std::vector<OnlineCardRef>> ancientCardGroups;
    std::vector<int> ancientCardPicks;  // -2 未选，-1 跳过。
    bool ancientCanSkipCardGroups = false;
    bool ancientReady = false;
    std::vector<OnlineCardRef> ancientGifts;
    std::uint64_t ancientShownRelic = 0;
    std::vector<std::uint64_t> relics;
    std::vector<std::uint32_t> potions;
    int potionCapacity = 0;
    bool canGainPotion = false;
    std::uint64_t potionToken = 0;
    std::uint32_t potionReward = 0; // 0 = no offer for this seat.
    std::optional<cts::content::PotionRewardSource> potionRewardSource;
    std::vector<OnlineCardRef> cards;
    std::vector<OnlineCardRef> deckCards;
    std::vector<OnlineRelicChoiceView> relicChoices;
    std::vector<OnlineShopCardView> shopCards;
    std::vector<OnlineShopPotionView> shopPotions;
    int removalPrice = 0;
    // Exact positions in this player's permanent deck for the unsold SH04 offer.
    std::vector<int> shopRelicCopyTargets;
    std::vector<cts::battle::RelicDefinitionId> eventTradeCandidates;
    int rewardCardGroup = 0;
    // Append-only for this run, so a skipped snapshot or a recreated scene cannot lose a receipt.
    std::vector<OnlineEventCardNotice> cardNotices;
    std::vector<std::size_t> bossStampTargets;
    // Exact positions in this player's permanent deck, sent by the authority.
    int eventTargetOption = -1; // -1 means no deck-target prompt for this seat.
    std::size_t eventTargetMin = 0;
    std::size_t eventTargetMax = 0;
    std::vector<std::size_t> eventTargetSlots;
    std::vector<std::size_t> bossEditableTargets;
};

struct OnlineMapNodeView
{
    int id = 0;
    int floor = 0;
    int column = 0;
    cts::content::RoomType type = cts::content::RoomType::Monster;
    std::vector<int> next;
    bool visited = false;
};

struct OnlineAdventureView
{
    std::uint64_t revision = 0;
    OnlineAdventurePhase phase = OnlineAdventurePhase::Map;
    int stage = 1;
    int floor = 0;
    int current = -1;
    bool finalMap = false;
    bool won = false;
    bool defeated = false;
    std::string message;
    std::vector<OnlineMapNodeView> nodes;
    std::vector<int> available;
    std::vector<OnlinePlayerAdventureView> players;
    std::string eventName;
    std::vector<std::string> eventOptions;
    int eventDecision = 0;
    int eventChoice = -1;
    int eventGroup = 0; // EventCards reward group, or 1 for the T23 rematch ballot in Event.
    int drawChosen = -1;
    bool eventTrade = false;
    std::optional<cts::content::RunStatistics> statistics;
};

std::vector<std::uint8_t> EncodeOnlineAdventureAction(const OnlineAdventureAction& action);
bool DecodeOnlineAdventureAction(const std::vector<std::uint8_t>& bytes,
                                 OnlineAdventureAction& action);
std::vector<std::uint8_t> EncodeOnlineAdventureView(const OnlineAdventureView& view);
bool DecodeOnlineAdventureView(const std::vector<std::uint8_t>& bytes,
                               OnlineAdventureView& view);

// 房主多人存档所需的冒险进度快照；checkpoint 为 Content/AdventureSave 的字节输出。
struct OnlineAdventureSavePoint
{
    bool atRoomEntry = false;
    bool completed = false;
    std::uint8_t savePhase = 0;
    std::uint8_t roomType = 0;
    std::uint64_t battleSeed = 0;
    std::uint64_t nextBattleId = 1;
    std::uint32_t randomDraws = 0;
    std::vector<int> visited;
    int current = -1;
    int stage = 1;
    std::vector<std::uint8_t> checkpoint;
};

class OnlineAdventureFlow
{
public:
    OnlineAdventureFlow(cts::content::AdventureRun& run, std::uint64_t seed);

    void Initialize(OnlineCardNoticeHistory startingNotices = {});
    bool Apply(cts::battle::PlayerId player, const OnlineAdventureAction& action);
    bool CompleteRouteDraw();
    protocol::BattleId RestartBattle();
    // HostSession can relaunch a reserved-seat recovery with an ID that is newer
    // than the flow's current attempt. Adopt that authoritative attempt ID so a
    // later save cannot reuse a BattleId that the restored run already consumed.
    void AdoptActiveBattle(protocol::BattleId battle);
    bool OnBattleFinished(std::optional<cts::content::BattleSettlement> settlement);
    bool OnBattleStartFailed();

    // 保存并退出时抓取进度；选牌等不可安全中断的阶段返回 false。
    bool CaptureSavePoint(OnlineAdventureSavePoint& out) const;
    // 当前房间入口快照，用于访客离席后回滚到房间入口。
    bool TakeRoomEntrySnapshot(OnlineAdventureSavePoint& out) const;
    // 在读档重建的 flow 上恢复；atRoomEntry 的战斗会请求新的 BattleId。
    void RestoreSavePoint(const OnlineAdventureSavePoint& point);

    void ObserveBattleFrame(std::optional<cts::battle::BattleViewStamp> stamp);
    OnlineAdventureView View() const;
    OnlineAdventureAction ParseAction(const std::vector<std::uint8_t>& bytes,
                                      std::uint64_t requestId);
    std::optional<protocol::BattleId> TakePendingBattle();
    std::uint64_t BattleSeed(protocol::BattleId battle) const;
    std::uint64_t Revision() const
    {
        return revision_;
    }
    OnlineAdventurePhase Phase() const
    {
        return phase_;
    }

private:
    struct FlowRandom final : cts::battle::DecisionRandom
    {
        explicit FlowRandom(std::uint64_t seed)
            : engine_(seed)
        {
        }
        std::uint32_t uniformIndex(std::uint32_t count) override;

    private:
        std::mt19937_64 engine_;
    };

    int SeatCount() const;
    int SeatIndex(cts::battle::PlayerId player) const;
    cts::battle::PlayerId SeatPlayer(int index) const;
    bool AnySeatFlag(const bool (&flags)[4]) const;
    bool AllSeatsDone(const bool (&flags)[4]) const;
    std::vector<int> AvailableNodes() const;
    void SetMessage(const std::string& message);
    void Touch();
    void ResetRoomState();
    void EnterRoom(cts::content::RoomType type);
    void RefreshRelicChoices();
    void RefreshShopView();
    void RefreshCardOffers(std::optional<cts::battle::BattleId> battle);
    bool TrySettleEvent();
    void AfterEventSettled();
    void LoadEventGroup(std::size_t fromGroup);
    void AfterCardsComplete();
    void ContinueAfterBattleRewards();
    void BeginPotionRewards(cts::content::PotionRewardSource source);
    void FinishPotionRewards(cts::content::PotionRewardSource source);
    bool ApplyPotionReward(int seat, int selection);
    bool ApplyInventoryPotion(int seat, const OnlineAdventureAction& action);
    bool CanManagePotions(int seat) const;
    void RotatePotionToken(int seat);
    void AdvanceToNextStage();
    void BeginRewardCards();
    void BeginBossRelics();
    void OpenNextBattleCardGroup(int seat);
    bool ApplyMapVote(int seat, int node);
    bool EnterChosenRoute(int chosen);
    bool ApplyChooseCard(int seat, int group, std::optional<std::size_t> selected);
    bool ApplyChooseRelic(int seat, std::optional<std::size_t> slot);
    bool ApplyChooseBossRelic(int seat, int index, const std::vector<std::size_t>& targets,
                             bool explicitTargets);
    bool ApplyCamp(int seat, cts::content::CampAction action, std::optional<std::size_t> target);
    bool ApplyEventVote(int seat, int option, int target);
    bool ApplyConfirmEventTargets(int seat, int option, const std::vector<std::size_t>& targets);
    bool ApplyEventTrade(int seat, int option, int target);
    std::vector<cts::battle::RelicDefinitionId> EventTradeCandidates(int seat) const;
    bool ApplyEventCard(int seat, std::optional<std::size_t> selected);
    bool ApplyShopBuyRelic(int seat, int slot, int copyTarget);
    bool ApplyShopBuyCard(int seat, int slot);
    bool ApplyShopBuyPotion(int seat, int slot);
    bool ApplyShopRemoveCard(int seat, int deckIndex);
    bool ApplyLeaveRoom(int seat);
    void RequestBattle();
    int NextRandomBit();
    void RememberRoomEntry(cts::content::RoomType type);

    cts::content::AdventureRun& run_;
    std::uint64_t seed_ = 0;
    std::uint64_t revision_ = 0;
    std::optional<cts::battle::BattleViewStamp> battleFrame_;
    std::uint64_t nextBattleId_ = 1;
    OnlineAdventurePhase phase_ = OnlineAdventurePhase::Map;
    std::string message_;
    std::mt19937_64 routeRandom_;
    std::uint32_t randomDraws_ = 0;
    std::optional<OnlineAdventureSavePoint> roomEntry_;
    std::set<int> visited_;
    int current_ = -1;
    int stage_ = 1;
    std::optional<protocol::BattleId> pendingBattle_;
    std::map<std::uint64_t, std::uint64_t> battleSeeds_;
    std::optional<cts::battle::BattleId> activeBattle_;
    cts::content::RoomType roomType_ = cts::content::RoomType::Monster;
    int mapVotes_[4] = {-1, -1, -1, -1};
    int drawChosen_ = -1;
    std::vector<OnlineCardRef> cardOffers_[4];
    int rewardCardGroup_[4] = {0, 0, 0, 0};
    bool rewardPending_[4] = {false, false, false, false};
    bool rewardDone_[4] = {false, false, false, false};
    std::uint64_t nextPotionToken_ = 1;
    std::uint64_t potionTokens_[4] = {0, 0, 0, 0};
    std::optional<cts::content::PotionId> potionRewards_[4];
    cts::content::PotionRewardSource potionRewardSource_ = cts::content::PotionRewardSource::Battle;
    std::vector<OnlineRelicChoiceView> relicChoices_[4];
    bool relicDone_[4] = {false, false, false, false};
    std::vector<OnlineRelicChoiceView> bossChoices_[4];
    bool bossDone_[4] = {false, false, false, false};
    cts::content::StageBoss bossChoiceStage_ = cts::content::StageBoss::Taotie;
    bool campDone_[4] = {false, false, false, false};
    bool shopLeft_[4] = {false, false, false, false};
    bool shopDirty_ = false;
    std::vector<OnlineShopCardView> shopCards_[4];
    std::vector<OnlineShopPotionView> shopPotions_[4];
    int removalPrice_[4] = {0, 0, 0, 0};
    std::optional<cts::content::EventId> eventId_;
    // Unset = not confirmed; -1 = leave; positive = exact relic definition ID.
    std::optional<int> eventTradeSelections_[4];
    // An engaged empty selection is a confirmed optional skip, not a pending choice.
    std::optional<std::vector<std::size_t>> eventTargetSelections_[4];
    OnlineCardNoticeHistory cardNotices_;
    std::size_t eventGroup_ = 0;
    std::vector<OnlineCardRef> eventCards_[4];
    bool eventHasOffer_[4] = {false, false, false, false};
    bool eventCardDone_[4] = {false, false, false, false};
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_ADVENTURE_H_
