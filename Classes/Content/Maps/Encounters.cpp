#include "Content/Maps/Encounters.h"

#include <algorithm>
#include <utility>

namespace cts::content {

StageEncounters::StageEncounters(StageMap map, std::uint64_t seed)
    : map_(std::move(map)), pools_(map_.stage, seed), rooms_(map_.nodes.size()) {}

EncounterPools::EncounterPools(int stage, std::uint64_t seed)
    : stage_(stage), random_(seed, stage, 0x454E4300u) {}

int EncounterPools::Pool::Draw(map_detail::Random& random) {
  // 抽中项换到剩余区末尾。普通池耗尽时，上轮最后一组必在下标 0，新一轮首抽跳过它。
  const int first = remaining == 0 ? 1 : 0;
  if (!remaining) remaining = static_cast<int>(groups.size());
  const int index = first + random.Below(remaining - first);
  std::swap(groups[index], groups[--remaining]);
  return groups[remaining];
}

std::optional<RoomResult> StageEncounters::Enter(MapNodeId id) {
  return Enter(id, std::nullopt);
}

std::optional<RoomResult> StageEncounters::Enter(MapNodeId id,
                                                std::optional<EncounterGroup> fixedEncounter,
                                                bool fixedEvent) {
  if (id >= rooms_.size()) return std::nullopt;
  if (current_ == id) return rooms_[id];
  const auto& node = map_.nodes[id];
  if (current_) {
    const auto& current = map_.nodes[*current_];
    if (node.floor != current.floor + 1 ||
        std::find(current.next.begin(), current.next.end(), id) == current.next.end()) {
      return std::nullopt;
    }
  } else if (node.floor != 1) {
    return std::nullopt;
  }
  if (fixedEvent && (fixedEncounter || node.type != RoomType::Event)) return std::nullopt;
  const auto result = (fixedEncounter || fixedEvent)
      ? std::optional<RoomResult>{RoomResult{node.type, fixedEncounter}}
      : pools_.DrawRoom(node.type, node.floor);
  if (!result) return std::nullopt;
  current_ = id;
  rooms_[id] = result;
  return result;
}

bool StageEncounters::ResolveEvent(MapNodeId id, QuestionOutcome outcome) {
  if (id >= rooms_.size() || current_ != id || map_.nodes[id].type != RoomType::Event) return false;
  auto& room = rooms_[id];
  if (!room || room->type != RoomType::Event || room->outcome) return false;
  if (map_.stage == 4 && outcome != QuestionOutcome::General) return false;

  switch (outcome) {
    case QuestionOutcome::General:
      if (map_.stage != 4) pools_.IncreaseQuestionChance();
      break;
    case QuestionOutcome::Avoided:
    case QuestionOutcome::ForcedLoss:
      break;
    case QuestionOutcome::NormalBattle: {
      const auto battle = pools_.DrawRoom(RoomType::Monster, map_.nodes[id].floor);
      if (!battle) return false;
      room->encounter = battle->encounter;
      [[fallthrough]];
    }
    case QuestionOutcome::SpecifiedBattle:
      pools_.ResetQuestionChance();
      break;
    default:
      return false;
  }
  room->outcome = outcome;
  return true;
}

void EncounterPools::IncreaseQuestionChance() {
  questionBattleChance_ = std::min(90, questionBattleChance_ + 10);
}

std::optional<RoomResult> EncounterPools::DrawRoom(RoomType type, int floor) {
  if (stage_ < 1 || stage_ > 4 || floor < 1 || floor > (stage_ == 4 ? 2 : 11)) return std::nullopt;
  if (type < RoomType::Monster || type > RoomType::Dragon) return std::nullopt;
  if (stage_ == 4 && (type == RoomType::Monster || type == RoomType::Elite)) return std::nullopt;
  RoomResult result{type, std::nullopt};
  if (type == RoomType::Event && stage_ != 4) {
    const int roll = random_.Below(100);
    if (roll >= 90) {
      result.type = RoomType::Shop;
      IncreaseQuestionChance();
    } else if (roll >= 90 - questionBattleChance_) {
      result.type = RoomType::Monster;
      ResetQuestionChance();
    }
  }
  if (result.type == RoomType::Monster) {
    // 直达与事件战斗共用两条独立保护，按进入前的场次判断。第 5、10 层为固定房。
    const bool strong = floor >= 6 && floor <= 9 && normalBattles_ >= 2 &&
                        random_.Below(100) < 50 + (floor - 6) * 10;
    result.encounter = EncounterGroup{strong ? EncounterPool::Strong : EncounterPool::Weak,
                                      stage_, (strong ? strong_ : weak_).Draw(random_)};
    ++normalBattles_;
  } else if (result.type == RoomType::Elite) {
    if (!elite_.remaining) return std::nullopt;
    result.encounter = EncounterGroup{EncounterPool::Elite, stage_, elite_.Draw(random_)};
  }
  return result;
}

}  // namespace cts::content
