/***************************************************************************
  文件名称：EventRun.cpp
  功    能：实现管理事件房间的选择、战斗、重试及结算阶段。
  调用关系：AdventureContent、AdventureResources、AdventureSave 引用本文件的实现，
            主要使用 Monsters 中的声明。
  说    明：对应 EventRun.h 的接口，文件内辅助逻辑服务于管理事件房间的选择、战斗、重试及结算阶段。
 ***************************************************************************/
#include "Content/Events/EventRun.h"

#include <algorithm>

#include "Content/Monsters.h"

namespace cts::content {
namespace {
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 EventId，用于游戏内容中的编号。
 ***************************************************************************/
using Id = EventId;

/***************************************************************************
  函数名称：NormalFight
  功    能：常规战斗。
  输入参数：id：待定位的编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于游戏内容中的管理事件房间的选择、战斗、重试及结算阶段。
 ***************************************************************************/
bool NormalFight(Id id) {
  return id == Id::T06 || id == Id::T22 || id == Id::Y05 || id == Id::Z06 ||
         id == Id::D05;
}

// 即便组表缺失也必须等到胜利，不能把开战失败的选项当成普通事件直接领奖。
/***************************************************************************
  函数名称：SpecifiedFight
  功    能：指定战斗。
  输入参数：id：待定位的编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于游戏内容中的管理事件房间的选择、战斗、重试及结算阶段。
 ***************************************************************************/
bool SpecifiedFight(Id id) {
  return id == Id::T23 || id == Id::Y02 || id == Id::Z02 || id == Id::D02;
}
}  // namespace

/***************************************************************************
  函数名称：EventRun::EventRun
  功    能：初始化 EventRun 对象，接收地图、种子、已见过。
  输入参数：map：当前章节地图；seed：用于复现随机序列的种子；seen：已见过的条目；
            playableOnly：是否可执行仅。
  返 回 值：无。
  说    明：由 EventRun 提供，使用当前实例的状态。
 ***************************************************************************/
EventRun::EventRun(StageMap map, std::uint64_t seed, std::set<EventId> seen,
                   bool playableOnly)
    : rooms_(std::move(map), seed),
      random_(seed, rooms_.Map().stage, 0x45565400u),
      seen_(std::move(seen)),
      playableOnly_(playableOnly) {}

/***************************************************************************
  函数名称：EventRun::Visited
  功    能：取得已访问。
  输入参数：node：当前章节的房间编号。
  返 回 值：事件房间指针。
  说    明：由 EventRun 提供，使用当前实例的状态。
 ***************************************************************************/
const EventRoom* EventRun::Visited(MapNodeId node) const {
  const auto it = events_.find(node);
  return it == events_.end() ? nullptr : &it->second;
}

/***************************************************************************
  函数名称：EventRun::Receipt
  功    能：查询指定房间的事件结算记录。
  输入参数：node：当前章节的房间编号。
  返 回 值：对应的事件回执。
  说    明：通过地图节点编号关联房间和结果。
 ***************************************************************************/
const EventResult* EventRun::Receipt(MapNodeId node) const {
  const auto it = receipts_.find(node);
  return it == receipts_.end() ? nullptr : &it->second;
}

/***************************************************************************
  函数名称：EventRun::Current
  功    能：获取事件房间。
  输入参数：无。
  返 回 值：事件房间指针。
  说    明：处理过程中调用 rooms_.Current、Visited。
 ***************************************************************************/
const EventRoom* EventRun::Current() const {
  return rooms_.Current() ? Visited(*rooms_.Current()) : nullptr;
}

/***************************************************************************
  函数名称：EventRun::SamePlayers
  功    能：比较两个玩家是否一致。
  输入参数：players：参与本局的玩家列表。
  返 回 值：匹配时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool EventRun::SamePlayers(const std::vector<EventPlayer>& players) const {
  if (players.empty() || players.size() > 2 ||
      (players.size() == 2 && players[0].player == players[1].player))
    return false;
  if (!seats_.empty() && seats_.size() != players.size()) return false;
  for (std::size_t i = 0; i < players.size(); ++i) {
    const auto& p = players[i];
    if ((!seats_.empty() && seats_[i] != p.player) || p.hp <= 0 ||
        p.hp > p.maxHp || p.gold < 0) {
      return false;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：EventRun::Enter
  功    能：按当前玩家和节点进入房间。
  输入参数：node：当前章节的房间编号；players：参与本局的玩家列表。
  返 回 值：房间结果，玩家或节点不符合要求时为空。
  说    明：重复请求当前房间时返回已有记录。
 ***************************************************************************/
std::optional<RoomResult> EventRun::Enter(
    MapNodeId node, const std::vector<EventPlayer>& players) {
  return Enter(node, players, std::nullopt);
}

/***************************************************************************
  函数名称：EventRun::Enter
  功    能：按当前玩家和节点进入房间。
  输入参数：node：当前章节的房间编号；players：参与本局的玩家列表；fixedEncounter：固定遭遇；
            fixedEvent：预先指定的事件。
  返 回 值：房间结果，玩家或节点不符合要求时为空。
  说    明：重复请求当前房间时返回已有记录。
 ***************************************************************************/
std::optional<RoomResult> EventRun::Enter(
    MapNodeId node, const std::vector<EventPlayer>& players,
    std::optional<EncounterGroup> fixedEncounter,
    std::optional<EventId> fixedEvent) {
  if (!SamePlayers(players)) return std::nullopt;
  if (rooms_.Current() == node) return rooms_.Visited(node);
  if (const auto* current = Current();
      current && current->phase != EventPhase::Done)
    return std::nullopt;

  // 房间揭示和正文抽取同时提交，空池不推进怪物随机流、当前节点或已见记录。
  auto next = rooms_;
  const auto result = next.Enter(node, fixedEncounter, fixedEvent.has_value());
  if (!result) return std::nullopt;
  if (result->type == RoomType::Event) {
    const auto& map = next.Map();
    auto pool =
        EventCandidates(map.stage, map.nodes[node].floor, players, seen_);
    // 目录门槛不依赖实装进度。实机还要排除无合法分支的正文，例如满牌组遇到书摊。
    pool.erase(std::remove_if(pool.begin(), pool.end(),
                              [&](EventId id) {
                                const auto& event = *FindEvent(id);
                                // 个人交易入池时已确认至少一人可成交，不能再按全队共用分支过滤。
                                if (event.decision == EventDecision::Individual)
                                  return false;
                                const auto count = event.options.size();
                                for (std::size_t i = 0; i < count; ++i) {
                                  if (ValidOption(EventRoom{id}, i, players))
                                    return false;
                                }
                                return true;
                              }),
               pool.end());
    if (pool.empty()) return std::nullopt;
    if (fixedEvent &&
        std::find(pool.begin(), pool.end(), *fixedEvent) == pool.end())
      return std::nullopt;
    const auto id = fixedEvent
                        ? *fixedEvent
                        : pool[random_.Below(static_cast<int>(pool.size()))];
    events_.emplace(node, EventRoom{id});
    seen_.insert(id);
  }
  if (seats_.empty())
    for (const auto& p : players) seats_.push_back(p.player);
  rooms_ = std::move(next);
  return result;
}

/***************************************************************************
  函数名称：EventRun::CanChoose
  功    能：判断能否选择。
  输入参数：voter：玩家身份参数；option：选项下标；players：参与本局的玩家列表。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 Current、SamePlayers、FindEvent。
 ***************************************************************************/
bool EventRun::CanChoose(battle::PlayerId voter, std::size_t option,
                         const std::vector<EventPlayer>& players) const {
  const auto* room = Current();
  if (!room || !SamePlayers(players)) return false;
  const auto it =
      std::find_if(players.begin(), players.end(),
                   [&](const auto& p) { return p.player == voter; });
  if (it == players.end()) return false;
  if (FindEvent(room->id)->decision == EventDecision::Individual) {
    // 交易尚未提交前允许本人修改选择（包括目标校验失败后选择离开）。
    return (room->phase == EventPhase::Choosing ||
            room->phase == EventPhase::Chosen) &&
           CanTrade(room->id, option, *it, players.size() == 2);
  }
  // 已选但尚未付款时资源可能改变；仅原分支失效才可重新决定，已开战不得改选。
  const bool stale = room->phase == EventPhase::Chosen && room->choice &&
                     !rooms_.Visited(*rooms_.Current())->outcome &&
                     !ValidOption(*room, *room->choice, players);
  if (room->phase != EventPhase::Choosing &&
      room->phase != EventPhase::Rematch && !stale)
    return false;
  return ValidOption(*room, option, players);
}

/***************************************************************************
  函数名称：EventRun::CanChoose
  功    能：判断能否选择。
  输入参数：option：选项下标；players：参与本局的玩家列表。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 Current、FindEvent、CanChoose。
 ***************************************************************************/
bool EventRun::CanChoose(std::size_t option,
                         const std::vector<EventPlayer>& players) const {
  const auto* room = Current();
  if (!room || players.empty()) return false;
  if (players.size() > 1 &&
      FindEvent(room->id)->decision == EventDecision::Individual)
    return false;
  return CanChoose(players.front().player, option, players);
}

/***************************************************************************
  函数名称：EventRun::Choose
  功    能：选择。
  输入参数：voter：玩家身份参数；option：选项下标；players：参与本局的玩家列表。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 CanChoose、rooms_.Current、FindEvent。
 ***************************************************************************/
bool EventRun::Choose(battle::PlayerId voter, std::size_t option,
                      const std::vector<EventPlayer>& players) {
  if (!CanChoose(voter, option, players)) return false;
  auto& room = events_.at(*rooms_.Current());
  if (FindEvent(room.id)->decision == EventDecision::Individual) {
    room.votes[voter] = option;
    for (const auto& p : players) {
      const auto it = room.votes.find(p.player);
      if (it != room.votes.end() &&
          !CanTrade(room.id, it->second, p, players.size() == 2)) {
        room.votes.erase(it);
      }
    }
    room.phase = room.votes.size() == seats_.size() ? EventPhase::Chosen
                                                    : EventPhase::Choosing;
    return true;
  }
  if (room.phase == EventPhase::Chosen) {
    room.phase = EventPhase::Choosing;
    room.choice.reset();
    room.votes.clear();
  }
  room.votes[voter] = option;
  // 等待期间资源可能变化；过期选择不能被另一人的确认带入结算。
  for (auto it = room.votes.begin(); it != room.votes.end();) {
    if (!ValidOption(room, it->second, players))
      it = room.votes.erase(it);
    else
      ++it;
  }
  if (room.votes.size() < seats_.size()) return true;
  const auto first = room.votes.at(seats_.front());
  const auto last = room.votes.at(seats_.back());
  if (first != last && FindEvent(room.id)->decision != EventDecision::Vote)
    return true;
  const auto selected = first == last || random_.Below(2) == 0 ? first : last;
  if (room.phase == EventPhase::Rematch) {
    room.rematch = selected == 1;
    room.phase = room.rematch ? EventPhase::Chosen : EventPhase::Reward;
    return true;
  }
  room.choice = selected;
  room.phase = EventPhase::Chosen;
  return true;
}

/***************************************************************************
  函数名称：EventRun::BeginBattle
  功    能：计算可选事件战斗中的开始战斗。
  输入参数：id：本次战斗的场次编号。
  返 回 值：事件战斗，未取得结果时为空。
  说    明：处理过程中调用 Current、NormalFight、FindEventEncounter。
 ***************************************************************************/
std::optional<EventFight> EventRun::BeginBattle(battle::BattleId id) {
  const auto* current = Current();
  if (!current || current->phase != EventPhase::Chosen ||
      current->choice != 0 || started_.count(id))
    return std::nullopt;
  const bool normal = NormalFight(current->id);
  EventFight fight;
  if (!normal) {
    const auto* encounter =
        FindEventEncounter(current->id, rooms_.Map().stage, current->rematch);
    if (!encounter || encounter->lineup.empty()) return std::nullopt;
    fight.monsters = encounter->lineup;
  }
  const auto node = *rooms_.Current();
  // 重试、擂台加赛沿用该问号的首次结算，不再次扣普通保护或改变 p。
  const auto outcome =
      normal ? QuestionOutcome::NormalBattle : QuestionOutcome::SpecifiedBattle;
  if (!rooms_.Visited(node)->outcome && !rooms_.ResolveEvent(node, outcome))
    return std::nullopt;
  auto& room = events_.at(node);
  if (normal) fight.normal = rooms_.Visited(node)->encounter;
  room.battle = id;
  room.phase = EventPhase::Battle;
  started_.insert(id);
  return fight;
}

/***************************************************************************
  函数名称：EventRun::RetryBattle
  功    能：重试战斗。
  输入参数：id：本次战斗的场次编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 Current、rooms_.Current。
 ***************************************************************************/
bool EventRun::RetryBattle(battle::BattleId id) {
  if (!Current() || Current()->phase != EventPhase::Battle ||
      Current()->battle != id)
    return false;
  auto& room = events_.at(*rooms_.Current());
  room.battle.reset();
  room.phase = EventPhase::Chosen;
  return true;
}

/***************************************************************************
  函数名称：EventRun::EndBattle
  功    能：结束战斗。
  输入参数：id：本次战斗的场次编号；outcome：战斗胜负；round：当前轮次。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 Current、rooms_.Current。
 ***************************************************************************/
bool EventRun::EndBattle(battle::BattleId id, battle::BattleOutcome outcome,
                         std::uint32_t round) {
  if (!Current() || Current()->phase != EventPhase::Battle ||
      Current()->battle != id || !round ||
      (outcome != battle::BattleOutcome::Victory &&
       outcome != battle::BattleOutcome::Defeat))
    return false;
  auto& room = events_.at(*rooms_.Current());
  if (outcome == battle::BattleOutcome::Defeat) {
    room.phase = EventPhase::Defeat;
    return true;
  }
  room.victoryRound = round;
  if (room.id == Id::T23 && !room.rematch) {
    room.votes.clear();
    room.phase = EventPhase::Rematch;
  } else {
    room.phase = EventPhase::Reward;
  }
  return true;
}

/***************************************************************************
  函数名称：EventRun::Settle
  功    能：结算事件选项并生成各玩家的变化。
  输入参数：players：参与本局的玩家列表；targets：按选择顺序提供的目标集合；tradeIns：本次交易交出的遗物。
  返 回 值：事件结算结果，无有效房间或条件不符时为空。
  说    明：校验玩家身份，区分个人交易和共享选择。
 ***************************************************************************/
std::optional<EventResult> EventRun::Settle(
    const std::vector<EventPlayer>& players, const EventTargets& targets,
    const EventRelicTargets& tradeIns) {
  const auto* room = Current();
  if (!room || !SamePlayers(players)) return std::nullopt;
  const bool individual =
      FindEvent(room->id)->decision == EventDecision::Individual;
  const bool combat = NormalFight(room->id) || SpecifiedFight(room->id);
  const bool fighting = combat && room->choice == 0;
  if (room->phase != (fighting ? EventPhase::Reward : EventPhase::Chosen))
    return std::nullopt;
  if (individual) {
    for (const auto& p : players) {
      const auto it = room->votes.find(p.player);
      if (it == room->votes.end() ||
          !CanTrade(room->id, it->second, p, players.size() == 2))
        return std::nullopt;
    }
  } else if (!room->choice ||
             (!fighting && !ValidOption(*room, *room->choice, players))) {
    return std::nullopt;
  }
  const auto unknownSeat = [&](const auto& target) {
    return std::find(seats_.begin(), seats_.end(), target.first) ==
           seats_.end();
  };
  if (std::any_of(targets.begin(), targets.end(), unknownSeat) ||
      std::any_of(tradeIns.begin(), tradeIns.end(), unknownSeat))
    return std::nullopt;
  auto rng = random_;
  auto result = ResolveEventEffects(*room, players, targets, tradeIns, rng);
  if (!result) return std::nullopt;
  const auto node = *rooms_.Current();
  if (!fighting) {
    const bool forced =
        room->id == Id::T15 || room->id == Id::T20 || room->id == Id::Y08;
    const auto outcome = combat   ? QuestionOutcome::Avoided
                         : forced ? QuestionOutcome::ForcedLoss
                                  : QuestionOutcome::General;
    if (!rooms_.ResolveEvent(node, outcome)) return std::nullopt;
  }
  random_ = std::move(rng);
  receipts_.emplace(node, *result);
  events_.at(node).phase = EventPhase::Done;
  return result;
}

}  // namespace cts::content
