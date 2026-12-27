#ifndef COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURERUN_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURERUN_H_

#if defined(CTS_CONTENT_HAS_P5B)
#include <memory>
#include <tuple>

#include "Content/AdventureContent.h"
#include "Content/AdventureResources.h"
#include "Content/ReplayCapture.h"
#include "Content/RunStatistics.h"

namespace cts::content {

// 按阶段与席位派生独立随机流。未定稿的金币与药水参数仅用于试玩。
struct AdventureBalance {
  int normalGoldMin = 15, normalGoldMax = 25;
  int eliteGoldMin = 35, eliteGoldMax = 45;
  int potionChance = 30;
};

// 本机房主使用的值快照；不向访客暴露未来牌序或随机状态，也不是 v5 网络包。
struct AdventureCheckpoint {
  std::uint64_t seed;
  AdventureResources resources;
  EventRun rooms;
  AdventureBalance balance;
  std::set<battle::BattleId> usedBattles;
  bool battleCleared;
  bool won;
  std::optional<std::uint64_t> retrySeed;
  std::optional<RunStatistics> statistics = std::nullopt;
};

enum class AdventureMode { Campaign, BattleTest, Tutorial };

// 房主整局入口。房间外持有资源，战斗内只接受核心的命令回执及真实终局。
class AdventureRun {
 public:
  AdventureRun(const std::vector<AdventureSeat>& seats, StageMap map,
               std::uint64_t seed, std::set<EventId> seen = {},
               AdventureBalance balance = {},
               AdventureMode mode = AdventureMode::Campaign,
               std::optional<EncounterGroup> testEncounter = std::nullopt,
               bool enemyHitsAllPlayers = false);
  explicit AdventureRun(AdventureCheckpoint checkpoint);
  ~AdventureRun();
  // 下一场符合条件的战斗使用此记录器，替换时中止当前录制。
  void SetReplayCapture(std::unique_ptr<ReplayCapture> capture) noexcept;
  // 战斗中返回入场检查点；战后选牌尚未完成时不允许以旧战斗回滚永久收益。
  std::optional<AdventureCheckpoint> Checkpoint() const;
  // 包含当前永久牌组，仅计入一次尚未提交的尝试。
  RunStatistics Statistics() const;
  // 结束单机冒险，跳过当前战斗结算和待领奖励。
  bool CanAbandon() const;
  bool Abandon();
  bool Won() const { return won_; }
  /// 当前房间是否停在“尚未完成”的战斗房间，需要读档后重新进入。
  bool CurrentRoomNeedsResume() const;
  AdventureRun(const AdventureRun&) = delete;
  AdventureRun& operator=(const AdventureRun&) = delete;

  const AdventureResources& Resources() const { return resources_; }
  const EventRun& Rooms() const { return rooms_; }
  std::optional<RoomResult> Enter(MapNodeId node);
  // 只有教程可在指定节点预留符合条件的事件。
  std::optional<RoomResult> EnterTutorialEvent(MapNodeId node, EventId event);
  bool AdvanceStage(StageMap map);
  bool Vote(battle::PlayerId player, std::size_t option);
  bool SettleEvent(const EventTargets& targets = {},
                   const EventRelicTargets& tradeIns = {});
  bool ChooseEventCard(EventId event, battle::PlayerId player,
                       std::size_t group, std::optional<std::size_t> selected);
  bool Camp(battle::PlayerId player, CampAction action,
            std::optional<std::size_t> target = std::nullopt);

  // 上层先按本人待领奖励的品质确定药水，不能把客户端指定的品种当作抽取结果。
  bool OfferPotion(battle::PlayerId player, PotionId id);
  bool ResolvePotion(battle::PlayerId player, bool take,
                     std::optional<std::size_t> replacement = std::nullopt);

  // 仅开放当前商店、已打开的宝箱或胜利并完成选牌后的精英房。价格由房主确定。
  std::optional<RelicOffer> OpenRelics(battle::PlayerId player);
  // 必须携带展示时的房间身份。空下标表示放弃余下的奖励；商店允许多次购买不同栏。
  bool ChooseRelic(battle::PlayerId player, int stage, MapNodeId node,
                   std::optional<std::size_t> slot,
                   std::optional<std::size_t> copyTarget = std::nullopt);

  // 商品按个人、地图和节点锁定。查询返回当前折扣价，购买时由房主重新核算。
  std::optional<ShopStock> Stock(battle::PlayerId player) const;
  bool BuyCard(battle::PlayerId player, int stage, MapNodeId node,
               std::size_t slot);
  bool BuyPotion(battle::PlayerId player, int stage, MapNodeId node,
                 std::size_t slot,
                 std::optional<std::size_t> replace = std::nullopt);
  bool UsePotionOutsideBattle(battle::PlayerId player, std::size_t slot);
  bool DiscardPotion(battle::PlayerId player, std::size_t slot);
  // 阶段可指定奖励来源。未指定时沿用旧单机的请求优先和先进先出顺序。
  std::optional<PotionId> RevealPotion(
      battle::PlayerId player,
      std::optional<PotionRewardSource> source = std::nullopt);
  std::optional<BossRelicOffer> OpenBossRelics(battle::PlayerId player);
  // 印章选一张，星盘选三张，空鸟笼选两张；下标均按选择前永久牌组计算。
  bool ChooseBossRelic(battle::PlayerId player, StageBoss boss,
                       battle::RelicDefinitionId id,
                       const std::vector<std::size_t>& targets = {});

  // 删牌服务按本人的成功交易次数定价，每家商店只能使用一次。
  std::optional<int> RemovalPrice(battle::PlayerId player) const;
  bool RemoveAtShop(battle::PlayerId player, int stage, MapNodeId node,
                    std::size_t deckIndex);

  battle::BattleStartResult StartBattle(battle::BattleId id,
                                        std::uint64_t seed);
  // 最近一次成功开战时房主实际装配的入场配置；网络层只将 v5 支持的字段下发给访客。
  const std::optional<battle::BattleSetup>& StartedSetup() const {
    return startedSetup_;
  }
  battle::BattleUpdate Submit(battle::PlayerId player,
                              const battle::CommandEnvelope& command);
  battle::BattleSnapshot Snapshot() const { return core_.snapshot(); }
  std::vector<battle::CardView> PileCards(battle::PlayerId player,
                                          battle::CardZone zone) const;
  // 本地调试入口：直接胜利、直接加金币；不参与联机命令。
  battle::BattleUpdate DebugWin(battle::BattleId id);
  bool DebugAddGold(int amount);
  /***************************************************************************
    函数名称：Cancel
    功    能：取消当前战斗并释放冒险会话，可取得真实停止更新。
    输入参数：id：场次；update：可选输出，成功时写入。
    返 回 值：是否取消成功。
    说    明：已技术停止时输出可能为空；不伪造游戏终局。
   ***************************************************************************/
  bool Cancel(battle::BattleId id, battle::BattleUpdate* update = nullptr);
  std::optional<BattleSettlement> Finish();
  // 第 0 组保持旧战后选牌入口，其余组需携带明确组号才能核销。
  std::optional<std::size_t> PendingCardRewardGroup(
      battle::PlayerId player) const;
  std::optional<AdventureCardOffer> OpenCards(battle::BattleId id,
                                              battle::PlayerId player,
                                              battle::DecisionRandom& random,
                                              RewardOptions options = {});
  std::optional<AdventureCardOffer> OpenCards(battle::BattleId id,
                                              battle::PlayerId player,
                                              std::size_t group,
                                              battle::DecisionRandom& random,
                                              RewardOptions options = {});
  bool ChooseCard(battle::BattleId id, battle::PlayerId player,
                  std::optional<std::size_t> selected);
  bool ChooseCard(battle::BattleId id, battle::PlayerId player,
                  std::size_t group, std::optional<std::size_t> selected);

 private:
  struct AttemptStatistics {
    FightStatistics fight{};
    std::vector<std::vector<CardUsage>> cards;
    battle::EventSequence lastEvent = 0;
    void AddTo(RunStatistics& run) const;
  };
  // GameState 不提供通用局外编辑接口。每次从本局确认过的永久记录构造，
  // 只在本场结束、经核心验证后将生命、已逃失窃款和已领取的卡牌带出。
  struct Session {
    battle::GameState game;
    AdventureContent content;
    battle::BattleId id;
    RoomType type;
    bool finished = false;
    std::optional<AttemptStatistics> statistics;
    std::set<battle::PlayerId> awaitingCards;
    Session(std::vector<battle::PlayerSetup> players,
            battle::BattleSystem& core, battle::BattleId battle, RoomType room,
            bool enemyHitsAllPlayers = false);
  };
  bool CanLeave() const;
  std::optional<RoomResult> EnterRoom(MapNodeId node,
                                      std::optional<EventId> fixedEvent);
  bool CurrentShop(battle::PlayerId player, int stage, MapNodeId node) const;
  bool PrepareShop(AdventureResources& resources, int stage,
                   MapNodeId node) const;
  bool IssueBossOffer(const EventPlayer& player, SeatAssets& assets,
                      StageBoss boss) const;
  bool ApplyCallingBell(EventPlayer& player, SeatAssets& assets) const;
  bool RequiresBossChoice() const;
  void PayCombatLoot(EventPlayer& player, RoomType type);
  void ConsumeBenefits(EventPlayer& player, bool dragon, bool victory);
  void CompleteBattle();
  // 战斗胜利后、选牌尚未完成时，卡牌/遗物/药水应按任意顺序领取。
  bool InVictoryRewardPhase() const;
  void RecordBattleUpdate(const battle::BattleUpdate& update);
  void AbortReplay() noexcept;
  void MarkAssisted();
  RunStatistics StableStatistics() const;
  std::uint64_t seed_;
  AdventureResources resources_;
  EventRun rooms_;
  battle::BattleSystem core_{BattleContent()};
  std::optional<Session> session_;
  bool battleCleared_ = false;
  bool won_ = false;
  AdventureBalance balance_;
  AdventureMode mode_ = AdventureMode::Campaign;
  std::optional<EncounterGroup> testEncounter_;
  bool enemyHitsAllPlayers_ = false;
  std::set<battle::BattleId> usedBattles_;
  std::optional<std::uint64_t> retrySeed_;
  std::optional<AdventureCheckpoint> entrance_;
  std::optional<battle::BattleSetup> startedSetup_;
  RunStatistics statistics_;
  std::unique_ptr<ReplayCapture> replayCapture_;
  bool replayActive_ = false;
};

}  // namespace cts::content
#endif
#endif  // COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURERUN_H_
