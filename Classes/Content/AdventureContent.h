#ifndef COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURECONTENT_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURECONTENT_H_

#if defined(CTS_CONTENT_HAS_P5B)
#include <map>
#include <optional>
#include <variant>

#include "Content/BattleContent.h"
#include "Content/Events/EventRun.h"
#include "Content/Monsters.h"
#include "Content/Relics/BossRewards.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/GameState.h"

namespace cts::content {

// 接收地图已确定的遭遇，不负责抽取房间或决定路线。
struct DragonEncounter {};
using BattleEncounter =
    std::variant<EncounterGroup, StageBoss, DragonEncounter>;

struct BattleSettlement {
  battle::BattleOutcome outcome;
  // 仅报告战后应恢复的数值，不改写终局快照或假装已经恢复。
  std::map<battle::PlayerId, int> burningBloodHealing;
};

enum class RewardMode { RequireFull, AllowShortfallForTesting };
struct RewardOptions {
  // 普通/精英战由上层决定品质及是否升级。阶段 Boss 固定为未升级稀有牌。
  Rarity rarity = Rarity::Common;
  bool upgraded = false;
  RewardMode mode = RewardMode::RequireFull;
  const BossRewards* bossHistory =
      nullptr;                // 本席位已有的阶段奖励记录（如破碎金冠）。
  bool questionCard = false;  // 问号牌在破碎金冠调整后另加一个候选。
  bool brokenCrown = false;
};

struct AdventureCardOffer {
  std::vector<battle::DeckEntry> choices;
  std::size_t required = 3;
  bool resolved = false;
  std::optional<std::size_t> selected;
  bool HasShortfall() const { return choices.size() < required; }
};

// 房主每局持有一份。game 和 core 使用 BattleContent() 初始化，生命周期须覆盖本对象。
// 只缓存本场身份和候选；永久 HP、牌组及已提交席位由 GameState 校验和写回。
class AdventureContent {
 public:
  AdventureContent(battle::GameState& game, battle::BattleSystem& core,
                   bool enemyHitsAllPlayers = false)
      : game_(game), core_(core), enemyHitsAllPlayers_(enemyHitsAllPlayers) {}
  AdventureContent(const AdventureContent&) = delete;
  AdventureContent& operator=(const AdventureContent&) = delete;

  // started 只在首帧成功时返回交给核心的实际配置；开战失败时清空。
  battle::BattleStartResult Start(
      battle::BattleId id, std::uint64_t seed, BattleEncounter encounter,
      std::optional<battle::BattleSetup>* started = nullptr);
  // 选项战斗与普通战斗共用实际核心。先 Finish，领取正常战利品后再 CloseEvent。
  battle::BattleStartResult StartEvent(
      EventRun& events, battle::BattleId id, std::uint64_t seed,
      std::optional<battle::BattleSetup>* started = nullptr);
  std::optional<BattleSettlement> Finish();
  bool CloseEvent(EventRun& events);
  /***************************************************************************
    函数名称：Cancel / CancelEvent
    功    能：取消活跃场次及对应 GameState，事件战恢复待开战状态。
    输入参数：id、events（事件战）、update（可选停止更新输出）。
    返 回 值：是否成功。
    说    明：只在成功时输出 Core 实际返回的帧与回执；原调用兼容。
   ***************************************************************************/
  bool Cancel(battle::BattleId id, battle::BattleUpdate* update = nullptr);
  bool CancelEvent(EventRun& events, battle::BattleId id,
                   battle::BattleUpdate* update = nullptr);

  // 第 0 组为原战后选牌，其余为斩杀追加组。每席每组最多生成一次。
  // 严格模式候选不足返回空指针且不消耗随机数；已解决记录保留至下一场成功开战。
  std::optional<std::size_t> PendingCardRewardGroup(
      battle::PlayerId player) const;
  const AdventureCardOffer* OpenCards(battle::BattleId id,
                                      battle::PlayerId player,
                                      battle::DecisionRandom& random,
                                      RewardOptions options = {});
  const AdventureCardOffer* OpenCards(battle::BattleId id,
                                      battle::PlayerId player,
                                      std::size_t group,
                                      battle::DecisionRandom& random,
                                      RewardOptions options = {});
  // 严格模式检测到缺额后，该席位仍可显式传 nullopt 跳过，不自动消耗选择权。
  bool ChooseCard(battle::BattleId id, battle::PlayerId player,
                  std::optional<std::size_t> index);
  bool ChooseCard(battle::BattleId id, battle::PlayerId player,
                  std::size_t group, std::optional<std::size_t> index);

 private:
  struct RewardGroup {
    std::optional<AdventureCardOffer> offer;
    bool shortfall = false;
  };
  struct SeatReward {
    CardPool pool;
    std::vector<RewardGroup> groups;
  };
  struct EventBinding {
    battle::BattleId battle;
    EventId event;
    bool specified;
  };
  std::optional<EventBinding> event_;
  bool RewardsComplete() const;
  bool Matches(const EventRun& events) const;
  battle::BattleStartResult StartLineup(
      battle::BattleId id, std::uint64_t seed, const EnemyLineup& lineup,
      std::optional<StageBoss> boss, battle::EnemyScalingProfile scaling,
      std::optional<battle::BattleSetup>* started);
  battle::GameState& game_;
  battle::BattleSystem& core_;
  std::optional<battle::BattleId> active_;
  std::optional<battle::BattleId> victory_;
  std::optional<StageBoss> boss_;
  bool finalBattle_ = false;
  bool enemyHitsAllPlayers_ = false;
  std::map<battle::PlayerId, SeatReward> rewards_;
};

}  // namespace cts::content
#endif
#endif  // COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURECONTENT_H_
