/***************************************************************************
  文件名称：EventRun.h
  功    能：管理事件房间的选择、战斗、重试及结算阶段。
  调用关系：AdventureContent、AdventureResources、AdventureSave 引用本文件的声明，
            主要使用 EventCatalog、Encounters 中的声明。
  说    明：具体实现位于 EventRun.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTRUN_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTRUN_H_

#include <map>
#include <optional>
#include <utility>

#include "Content/Events/EventCatalog.h"
#include "Content/Maps/Encounters.h"

namespace cts::content {

/***************************************************************************
  类型名称：EventPhase
  功    能：区分事件阶段的取值。
  说    明：取值包括 Choosing、Chosen、Battle、Rematch、Reward 等。
 ***************************************************************************/
enum class EventPhase {
  Choosing,
  Chosen,
  Battle,
  Rematch,
  Reward,
  Done,
  Defeat
};

/***************************************************************************
  类型名称：EventRoom
  功    能：保存当前事件的阶段、投票、选项和关联战斗。
  说    明：按玩家身份记录投票，重赛与胜利轮次单独跟踪。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：EventFight
  功    能：保存事件战斗相关的常规、怪物。
  说    明：包含 normal、monsters 字段。
 ***************************************************************************/
struct EventFight {
  std::optional<EncounterGroup> normal;
  std::vector<std::uint32_t> monsters;
};

// 由上层按事件编号、选项和席位兑现，不能视为已执行的核心行为。
/***************************************************************************
  类型名称：EventRequest
  功    能：区分事件请求的取值。
  说    明：取值包括 NextBattle、Potion、UncommonRelic、DragonPreparation、CommonRelic。
 ***************************************************************************/
enum class EventRequest {
  NextBattle,
  Potion,
  UncommonRelic,
  DragonPreparation,
  CommonRelic
};
/***************************************************************************
  类型名称：EventChange
  功    能：汇总单个玩家的资源、牌组和待领奖励变化。
  说    明：待处理请求交给上层兑现，个人交易保留相应选项。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：EventResult
  功    能：汇总一次事件决策及各玩家的变化。
  说    明：个人交易没有全队共享的选项编号。
 ***************************************************************************/
struct EventResult {
  EventId id;
  std::optional<std::size_t> option;  // 个人交易没有全队共享选项。
  std::vector<EventChange> changes;
};

// 下标对应结算当下各自的永久牌组；T22 在正常战利品领取后才读取。
/***************************************************************************
  类型名称：EventTargets
  功    能：为事件目标集合定义类型别名。
  说    明：对应 std::map<battle::PlayerId, std::vector<std::size_t>>，
            用于游戏内容中的事件目标集合。
 ***************************************************************************/
using EventTargets = std::map<battle::PlayerId, std::vector<std::size_t>>;
// T27 提交遗物定义 ID，不把物品编号当作牌组下标。
/***************************************************************************
  类型名称：EventRelicTargets
  功    能：为事件遗物目标集合定义类型别名。
  说    明：对应 std::map<battle::PlayerId, battle::RelicDefinitionId>，
            用于游戏内容中的事件遗物目标集合。
 ***************************************************************************/
using EventRelicTargets = std::map<battle::PlayerId, battle::RelicDefinitionId>;

// 每张地图一份，换图时传入上一张图的 Seen()。值复制可同时保存随机流、投票和房间进度。
/***************************************************************************
  类型名称：EventRun
  功    能：管理事件房间的选择、战斗、重试及结算阶段。
  说    明：通过 Rooms、Seen、Current 提供相关操作。
 ***************************************************************************/
class EventRun {
 public:
  // 目录验证允许检查尚待核心支持的分支，正式冒险只开放能够兑现的结果。
  /***************************************************************************
    函数名称：EventRun
    功    能：初始化 EventRun 对象，接收地图、种子、已见过。
    输入参数：map：当前章节地图；seed：用于复现随机序列的种子；seen：已见过的条目，默认为 {}；
              playableOnly：是否可执行仅，默认为 false。
    返 回 值：无。
    说    明：由 EventRun 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  EventRun(StageMap map, std::uint64_t seed, std::set<EventId> seen = {},
           bool playableOnly = false);
  /***************************************************************************
    函数名称：Rooms
    功    能：计算章节遭遇中的读取房间。
    输入参数：无。
    返 回 值：章节遭遇的引用。
    说    明：直接访问成员 rooms_。
   ***************************************************************************/
  const StageEncounters& Rooms() const { return rooms_; }
  /***************************************************************************
    函数名称：Seen
    功    能：读取已见过。
    输入参数：无。
    返 回 值：集合事件编号的引用。
    说    明：直接访问成员 seen_。
   ***************************************************************************/
  const std::set<EventId>& Seen() const { return seen_; }
  /***************************************************************************
    函数名称：Current
    功    能：获取事件房间。
    输入参数：无。
    返 回 值：事件房间指针。
    说    明：查询 EventRun 当前保存的数据。
   ***************************************************************************/
  const EventRoom* Current() const;
  /***************************************************************************
    函数名称：Visited
    功    能：取得已访问。
    输入参数：node：当前章节的房间编号。
    返 回 值：事件房间指针。
    说    明：查询 EventRun 当前保存的数据。
   ***************************************************************************/
  const EventRoom* Visited(MapNodeId node) const;
  // 已结算结果仅供重载显示；只有 Settle 成功返回时发放一次。
  /***************************************************************************
    函数名称：Receipt
    功    能：查询指定房间的事件结算记录。
    输入参数：node：当前章节的房间编号。
    返 回 值：对应的事件回执。
    说    明：通过地图节点编号关联房间和结果。
   ***************************************************************************/
  const EventResult* Receipt(MapNodeId node) const;
  /***************************************************************************
    函数名称：Enter
    功    能：按当前玩家和节点进入房间。
    输入参数：node：当前章节的房间编号；players：参与本局的玩家列表。
    返 回 值：房间结果，玩家或节点不符合要求时为空。
    说    明：重复请求当前房间时返回已有记录。
   ***************************************************************************/
  std::optional<RoomResult> Enter(MapNodeId node,
                                  const std::vector<EventPlayer>& players);

  // 选项均按目录下标。T23 首胜后重新共同决定：0 收手，1 加赛。
  /***************************************************************************
    函数名称：CanChoose
    功    能：判断能否选择。
    输入参数：option：选项下标；players：参与本局的玩家列表。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 EventRun 当前保存的数据。
   ***************************************************************************/
  bool CanChoose(std::size_t option,
                 const std::vector<EventPlayer>& players) const;
  // 双人独立交易只使用带席位的查询；各自的选择保存在 votes，不产生共同 choice。
  /***************************************************************************
    函数名称：CanChoose
    功    能：判断能否选择。
    输入参数：voter：玩家身份参数；option：选项下标；players：参与本局的玩家列表。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 EventRun 当前保存的数据。
   ***************************************************************************/
  bool CanChoose(battle::PlayerId voter, std::size_t option,
                 const std::vector<EventPlayer>& players) const;
  /***************************************************************************
    函数名称：Choose
    功    能：选择。
    输入参数：voter：玩家身份参数；option：选项下标；players：参与本局的玩家列表。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 EventRun 当前保存的数据。
   ***************************************************************************/
  bool Choose(battle::PlayerId voter, std::size_t option,
              const std::vector<EventPlayer>& players);
  /***************************************************************************
    函数名称：Seats
    功    能：计算玩家身份列表中的读取席位。
    输入参数：无。
    返 回 值：玩家身份列表的引用。
    说    明：直接访问成员 seats_。
   ***************************************************************************/
  const std::vector<battle::PlayerId>& Seats() const { return seats_; }

  // 仅房主调用。正式战斗使用 AdventureContent::StartEvent / CloseEvent 接入。
  /***************************************************************************
    函数名称：BeginBattle
    功    能：计算可选事件战斗中的开始战斗。
    输入参数：id：本次战斗的场次编号。
    返 回 值：事件战斗，未取得结果时为空。
    说    明：由 EventRun 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  std::optional<EventFight> BeginBattle(battle::BattleId id);
  /***************************************************************************
    函数名称：RetryBattle
    功    能：重试战斗。
    输入参数：id：本次战斗的场次编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 EventRun 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool RetryBattle(battle::BattleId id);
  /***************************************************************************
    函数名称：EndBattle
    功    能：结束战斗。
    输入参数：id：本次战斗的场次编号；outcome：战斗胜负；round：当前轮次。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 EventRun 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool EndBattle(battle::BattleId id, battle::BattleOutcome outcome,
                 std::uint32_t round);
  /***************************************************************************
    函数名称：Settle
    功    能：结算事件选项并生成各玩家的变化。
    输入参数：players：参与本局的玩家列表；targets：按选择顺序提供的目标集合，默认为 {}；
              tradeIns：本次交易交出的遗物，默认为 {}。
    返 回 值：事件结算结果，无有效房间或条件不符时为空。
    说    明：校验玩家身份，区分个人交易和共享选择。
   ***************************************************************************/
  std::optional<EventResult> Settle(const std::vector<EventPlayer>& players,
                                    const EventTargets& targets = {},
                                    const EventRelicTargets& tradeIns = {});

 private:
  friend class AdventureRun;
  friend class AdventureResources;
  friend struct SaveLoadAccess;
  /***************************************************************************
    函数名称：Enter
    功    能：按当前玩家和节点进入房间。
    输入参数：node：当前章节的房间编号；players：参与本局的玩家列表；fixedEncounter：固定遭遇；
              fixedEvent：预先指定的事件，默认为 std::nullopt。
    返 回 值：房间结果，玩家或节点不符合要求时为空。
    说    明：重复请求当前房间时返回已有记录。
   ***************************************************************************/
  std::optional<RoomResult> Enter(
      MapNodeId node, const std::vector<EventPlayer>& players,
      std::optional<EncounterGroup> fixedEncounter,
      std::optional<EventId> fixedEvent = std::nullopt);
  /***************************************************************************
    函数名称：ResolveEventEffects
    功    能：结算事件效果。
    输入参数：room：房间标识；players：参与本局的玩家列表；targets：按选择顺序提供的目标集合；
              tradeIns：本次交易交出的遗物；random：用于候选抽取的随机源。
    返 回 值：事件结果，未取得结果时为空。
    说    明：查询 EventRun 当前保存的数据。
   ***************************************************************************/
  static std::optional<EventResult> ResolveEventEffects(
      const EventRoom& room, const std::vector<EventPlayer>& players,
      const EventTargets& targets, const EventRelicTargets& tradeIns,
      map_detail::Random& random);
  /***************************************************************************
    函数名称：SamePlayers
    功    能：比较两个玩家是否一致。
    输入参数：players：参与本局的玩家列表。
    返 回 值：匹配时为 true，否则为 false。
    说    明：查询 EventRun 当前保存的数据。
   ***************************************************************************/
  bool SamePlayers(const std::vector<EventPlayer>& players) const;
  /***************************************************************************
    函数名称：ValidOption
    功    能：检查选项是否合法。
    输入参数：room：房间标识；option：选项下标；players：参与本局的玩家列表。
    返 回 值：检查通过时为 true，否则为 false。
    说    明：查询 EventRun 当前保存的数据。
   ***************************************************************************/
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
