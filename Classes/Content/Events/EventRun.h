#ifndef COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTRUN_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTRUN_H_

#include <map>
#include <optional>
#include <utility>

#include "Content/Events/EventCatalog.h"
#include "Content/Maps/Encounters.h"

namespace cts::content {

enum class EventPhase {
  Choosing,
  Chosen,
  Battle,
  Rematch,
  Reward,
  Done,
  Defeat
};

struct EventRoom {
  EventId id;
  EventPhase phase = EventPhase::Choosing;
  std::map<battle::PlayerId, std::size_t> votes;
  std::optional<std::size_t> choice;
  bool rematch = false;
  std::optional<battle::BattleId> battle;
  std::uint32_t victoryRound = 0;
};

// 普通战斗使用地图抽到的组，指定战斗只提供有序怪物编号，不走普通战利品。
struct EventFight {
  std::optional<EncounterGroup> normal;
  std::vector<std::uint32_t> monsters;
};

// 由上层按事件编号、选项和席位兑现，不能视为已执行的核心行为。
enum class EventRequest {
  NextBattle,
  Potion,
  UncommonRelic,
  DragonPreparation,
  CommonRelic
};
struct EventChange {
  battle::PlayerId player;
  int hpDelta = 0, maxHpDelta = 0, goldDelta = 0;
  std::optional<std::vector<battle::DeckEntry>> changedDeck;
  std::optional<battle::RelicDefinitionId> eventRelic;
  std::vector<std::vector<battle::DeckEntry>>
      cardOffers;  // 每组独立至多选一张。
  std::optional<EventRequest> request;
  std::size_t option = 0;  // 个人交易按席位保存，离开也有明确的回执。
  std::optional<std::size_t> soldCard;
  std::optional<battle::RelicDefinitionId> tradedRelic;
};
struct EventResult {
  EventId id;
  std::optional<std::size_t> option;  // 个人交易没有全队共享选项。
  std::vector<EventChange> changes;
};

// 下标对应结算当下各自的永久牌组；T22 在正常战利品领取后才读取。
using EventTargets = std::map<battle::PlayerId, std::vector<std::size_t>>;
// T27 提交遗物定义 ID，不把物品编号当作牌组下标。
using EventRelicTargets = std::map<battle::PlayerId, battle::RelicDefinitionId>;

// 每张地图一份，换图时传入上一张图的 Seen()。值复制可同时保存随机流、投票和房间进度。
class EventRun {
 public:
  // 目录验证允许检查尚待核心支持的分支，正式冒险只开放能够兑现的结果。
  EventRun(StageMap map, std::uint64_t seed, std::set<EventId> seen = {},
           bool playableOnly = false);
  const StageEncounters& Rooms() const { return rooms_; }
  const std::set<EventId>& Seen() const { return seen_; }
  const EventRoom* Current() const;
  const EventRoom* Visited(MapNodeId node) const;
  // 已结算结果仅供重载显示；只有 Settle 成功返回时发放一次。
  const EventResult* Receipt(MapNodeId node) const;
  std::optional<RoomResult> Enter(MapNodeId node,
                                  const std::vector<EventPlayer>& players);

  // 选项均按目录下标。T23 首胜后重新共同决定：0 收手，1 加赛。
  bool CanChoose(std::size_t option,
                 const std::vector<EventPlayer>& players) const;
  // 双人独立交易只使用带席位的查询；各自的选择保存在 votes，不产生共同 choice。
  bool CanChoose(battle::PlayerId voter, std::size_t option,
                 const std::vector<EventPlayer>& players) const;
  bool Choose(battle::PlayerId voter, std::size_t option,
              const std::vector<EventPlayer>& players);
  const std::vector<battle::PlayerId>& Seats() const { return seats_; }

  // 仅房主调用。正式战斗使用 AdventureContent::StartEvent / CloseEvent 接入。
  std::optional<EventFight> BeginBattle(battle::BattleId id);
  bool RetryBattle(battle::BattleId id);
  bool EndBattle(battle::BattleId id, battle::BattleOutcome outcome,
                 std::uint32_t round);
  std::optional<EventResult> Settle(const std::vector<EventPlayer>& players,
                                    const EventTargets& targets = {},
                                    const EventRelicTargets& tradeIns = {});

 private:
  friend class AdventureRun;
  friend class AdventureResources;
  friend struct SaveLoadAccess;
  std::optional<RoomResult> Enter(
      MapNodeId node, const std::vector<EventPlayer>& players,
      std::optional<EncounterGroup> fixedEncounter,
      std::optional<EventId> fixedEvent = std::nullopt);
  static std::optional<EventResult> ResolveEventEffects(
      const EventRoom& room, const std::vector<EventPlayer>& players,
      const EventTargets& targets, const EventRelicTargets& tradeIns,
      map_detail::Random& random);
  bool SamePlayers(const std::vector<EventPlayer>& players) const;
  bool ValidOption(const EventRoom& room, std::size_t option,
                   const std::vector<EventPlayer>& players) const;
  StageEncounters rooms_;
  map_detail::Random random_;
  std::set<EventId> seen_;
  bool playableOnly_;
  std::vector<battle::PlayerId> seats_;
  std::map<MapNodeId, EventRoom> events_;
  std::map<MapNodeId, EventResult> receipts_;
  std::set<battle::BattleId> started_;
};

}  // namespace cts::content
#endif  // COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTRUN_H_
