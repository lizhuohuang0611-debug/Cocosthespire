#include "Content/Events/EventRun.h"

#include <algorithm>

#include "Content/Monsters.h"

namespace cts::content {
namespace {
using Id = EventId;

bool NormalFight(Id id) {
  return id == Id::T06 || id == Id::T22 || id == Id::Y05 || id == Id::Z06 || id == Id::D05;
}

// 即便组表缺失也必须等到胜利，不能把开战失败的选项当成普通事件直接领奖。
bool SpecifiedFight(Id id) {
  return id == Id::T23 || id == Id::Y02 || id == Id::Z02 || id == Id::D02;
}
}  // namespace

EventRun::EventRun(StageMap map, std::uint64_t seed, std::set<EventId> seen, bool playableOnly)
    : rooms_(std::move(map), seed), random_(seed, rooms_.Map().stage, 0x45565400u),
      seen_(std::move(seen)), playableOnly_(playableOnly) {}

const EventRoom* EventRun::Visited(MapNodeId node) const {
  const auto it = events_.find(node);
  return it == events_.end() ? nullptr : &it->second;
}

const EventResult* EventRun::Receipt(MapNodeId node) const {
  const auto it = receipts_.find(node);
  return it == receipts_.end() ? nullptr : &it->second;
}

const EventRoom* EventRun::Current() const {
  return rooms_.Current() ? Visited(*rooms_.Current()) : nullptr;
}

bool EventRun::SamePlayers(const std::vector<EventPlayer>& players) const {
  if (players.empty() || players.size() > 4) return false;
  for (std::size_t i = 0; i < players.size(); ++i) {
    for (std::size_t j = 0; j < i; ++j) {
      if (players[i].player == players[j].player) return false;
    }
  }
  if (!seats_.empty() && seats_.size() != players.size()) return false;
  for (std::size_t i = 0; i < players.size(); ++i) {
    const auto& p = players[i];
    if ((!seats_.empty() && seats_[i] != p.player) || p.hp <= 0 || p.hp > p.maxHp || p.gold < 0) {
      return false;
    }
  }
  return true;
}

std::optional<RoomResult> EventRun::Enter(MapNodeId node, const std::vector<EventPlayer>& players) {
  return Enter(node, players, std::nullopt);
}

std::optional<RoomResult> EventRun::Enter(MapNodeId node, const std::vector<EventPlayer>& players,
                                        std::optional<EncounterGroup> fixedEncounter,
                                        std::optional<EventId> fixedEvent) {
  if (!SamePlayers(players)) return std::nullopt;
  if (rooms_.Current() == node) return rooms_.Visited(node);
  if (const auto* current = Current(); current && current->phase != EventPhase::Done) return std::nullopt;

  // 房间揭示和正文抽取同时提交，空池不推进怪物随机流、当前节点或已见记录。
  auto next = rooms_;
  const auto result = next.Enter(node, fixedEncounter, fixedEvent.has_value());
  if (!result) return std::nullopt;
  if (result->type == RoomType::Event) {
    const auto& map = next.Map();
    auto pool = EventCandidates(map.stage, map.nodes[node].floor, players, seen_);
    // 目录门槛不依赖实装进度。实机还要排除无合法分支的正文，例如满牌组遇到书摊。
    pool.erase(std::remove_if(pool.begin(), pool.end(), [&](EventId id) {
      const auto& event = *FindEvent(id);
      // 个人交易入池时已确认至少一人可成交，不能再按全队共用分支过滤。
      if (event.decision == EventDecision::Individual) return false;
      const auto count = event.options.size();
      for (std::size_t i = 0; i < count; ++i) {
        if (ValidOption(EventRoom{id}, i, players)) return false;
      }
      return true;
    }), pool.end());
    if (pool.empty()) return std::nullopt;
    if (fixedEvent && std::find(pool.begin(), pool.end(), *fixedEvent) == pool.end()) return std::nullopt;
    const auto id = fixedEvent ? *fixedEvent : pool[random_.Below(static_cast<int>(pool.size()))];
    events_.emplace(node, EventRoom{id});
    seen_.insert(id);
  }
  if (seats_.empty()) for (const auto& p : players) seats_.push_back(p.player);
  rooms_ = std::move(next);
  return result;
}

bool EventRun::CanChoose(battle::PlayerId voter, std::size_t option,
                         const std::vector<EventPlayer>& players) const {
  const auto* room = Current();
  if (!room || !SamePlayers(players)) return false;
  const auto it = std::find_if(players.begin(), players.end(), [&](const auto& p) { return p.player == voter; });
  if (it == players.end()) return false;
  if (FindEvent(room->id)->decision == EventDecision::Individual) {
    // 交易尚未提交前允许本人修改选择（包括目标校验失败后选择离开）。
    return (room->phase == EventPhase::Choosing || room->phase == EventPhase::Chosen) &&
           CanTrade(room->id, option, *it, players.size() > 1);
  }
  // 已选但尚未付款时资源可能改变；仅原分支失效才可重新决定，已开战不得改选。
  const bool stale = room->phase == EventPhase::Chosen && room->choice &&
      !rooms_.Visited(*rooms_.Current())->outcome && !ValidOption(*room, *room->choice, players);
  if (room->phase != EventPhase::Choosing && room->phase != EventPhase::Rematch && !stale) return false;
  return ValidOption(*room, option, players);
}

bool EventRun::CanChoose(std::size_t option, const std::vector<EventPlayer>& players) const {
  const auto* room = Current();
  if (!room || players.empty()) return false;
  if (players.size() > 1 && FindEvent(room->id)->decision == EventDecision::Individual) return false;
  return CanChoose(players.front().player, option, players);
}

bool EventRun::Choose(battle::PlayerId voter, std::size_t option,
                      const std::vector<EventPlayer>& players) {
  if (!CanChoose(voter, option, players)) return false;
  auto& room = events_.at(*rooms_.Current());
  if (FindEvent(room.id)->decision == EventDecision::Individual) {
    room.votes[voter] = option;
    for (const auto& p : players) {
      const auto it = room.votes.find(p.player);
      if (it != room.votes.end() && !CanTrade(room.id, it->second, p, players.size() > 1)) {
        room.votes.erase(it);
      }
    }
    room.phase = room.votes.size() == seats_.size() ? EventPhase::Chosen : EventPhase::Choosing;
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
    if (!ValidOption(room, it->second, players)) it = room.votes.erase(it);
    else ++it;
  }
  if (room.votes.size() < seats_.size()) return true;
  std::size_t selected = 0;
  if (seats_.size() == 2) {
    // Preserve the original two-player RNG order for deterministic seeds.
    const auto first = room.votes.at(seats_.front());
    const auto last = room.votes.at(seats_.back());
    if (first != last && FindEvent(room.id)->decision != EventDecision::Vote) return true;
    selected = first == last || random_.Below(2) == 0 ? first : last;
  } else {
    // 共同决定要求所有人一致；投票决定按多数，平票时在最高票选项之间随机。
    std::map<std::size_t, int> tally;
    for (const auto seat : seats_) ++tally[room.votes.at(seat)];
    if (tally.size() == 1) {
      selected = tally.begin()->first;
    } else if (FindEvent(room.id)->decision != EventDecision::Vote) {
      return true;
    } else {
      int best = 0;
      std::vector<std::size_t> tied;
      for (const auto& [option, count] : tally) {
        if (count > best) {
          best = count;
          tied.assign(1, option);
        } else if (count == best) {
          tied.push_back(option);
        }
      }
      selected = tied.size() == 1 ? tied.front()
                                  : tied[static_cast<std::size_t>(random_.Below(static_cast<int>(tied.size())))];
    }
  }
  if (room.phase == EventPhase::Rematch) {
    room.rematch = selected == 1;
    room.phase = room.rematch ? EventPhase::Chosen : EventPhase::Reward;
    return true;
  }
  room.choice = selected;
  room.phase = EventPhase::Chosen;
  return true;
}

std::optional<EventFight> EventRun::BeginBattle(battle::BattleId id) {
  const auto* current = Current();
  if (!current || current->phase != EventPhase::Chosen || current->choice != 0 ||
      started_.count(id)) return std::nullopt;
  const bool normal = NormalFight(current->id);
  EventFight fight;
  if (!normal) {
    const auto* encounter = FindEventEncounter(current->id, rooms_.Map().stage, current->rematch);
    if (!encounter || encounter->lineup.empty()) return std::nullopt;
    fight.monsters = encounter->lineup;
  }
  const auto node = *rooms_.Current();
  // 重试、擂台加赛沿用该问号的首次结算，不再次扣普通保护或改变 p。
  const auto outcome = normal ? QuestionOutcome::NormalBattle : QuestionOutcome::SpecifiedBattle;
  if (!rooms_.Visited(node)->outcome && !rooms_.ResolveEvent(node, outcome)) return std::nullopt;
  auto& room = events_.at(node);
  if (normal) fight.normal = rooms_.Visited(node)->encounter;
  room.battle = id;
  room.phase = EventPhase::Battle;
  started_.insert(id);
  return fight;
}

bool EventRun::RetryBattle(battle::BattleId id) {
  if (!Current() || Current()->phase != EventPhase::Battle || Current()->battle != id) return false;
  auto& room = events_.at(*rooms_.Current());
  room.battle.reset();
  room.phase = EventPhase::Chosen;
  return true;
}

bool EventRun::EndBattle(battle::BattleId id, battle::BattleOutcome outcome, std::uint32_t round) {
  if (!Current() || Current()->phase != EventPhase::Battle || Current()->battle != id || !round ||
      (outcome != battle::BattleOutcome::Victory && outcome != battle::BattleOutcome::Defeat)) return false;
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

std::optional<EventResult> EventRun::Settle(const std::vector<EventPlayer>& players,
                                             const EventTargets& targets,
                                             const EventRelicTargets& tradeIns) {
  const auto* room = Current();
  if (!room || !SamePlayers(players)) return std::nullopt;
  const bool individual = FindEvent(room->id)->decision == EventDecision::Individual;
  const bool combat = NormalFight(room->id) || SpecifiedFight(room->id);
  const bool fighting = combat && room->choice == 0;
  if (room->phase != (fighting ? EventPhase::Reward : EventPhase::Chosen)) return std::nullopt;
  if (individual) {
    for (const auto& p : players) {
      const auto it = room->votes.find(p.player);
      if (it == room->votes.end() || !CanTrade(room->id, it->second, p, players.size() > 1)) return std::nullopt;
    }
  } else if (!room->choice || (!fighting && !ValidOption(*room, *room->choice, players))) {
    return std::nullopt;
  }
  const auto unknownSeat = [&](const auto& target) {
    return std::find(seats_.begin(), seats_.end(), target.first) == seats_.end();
  };
  if (std::any_of(targets.begin(), targets.end(), unknownSeat) ||
      std::any_of(tradeIns.begin(), tradeIns.end(), unknownSeat)) return std::nullopt;
  auto rng = random_;
  auto result = ResolveEventEffects(*room, players, targets, tradeIns, rng);
  if (!result) return std::nullopt;
  const auto node = *rooms_.Current();
  if (!fighting) {
    const bool forced = room->id == Id::T15 || room->id == Id::T20 || room->id == Id::Y08;
    const auto outcome = combat ? QuestionOutcome::Avoided :
                        forced ? QuestionOutcome::ForcedLoss : QuestionOutcome::General;
    if (!rooms_.ResolveEvent(node, outcome)) return std::nullopt;
  }
  random_ = std::move(rng);
  receipts_.emplace(node, *result);
  events_.at(node).phase = EventPhase::Done;
  return result;
}

}  // namespace cts::content
