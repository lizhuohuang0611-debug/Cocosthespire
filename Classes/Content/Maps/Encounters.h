#ifndef COCOSTHESPIRE_CLASSES_CONTENT_MAPS_ENCOUNTERS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_MAPS_ENCOUNTERS_H_

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "Content/Maps/StageMap.h"

namespace cts::content {

struct SaveLoadAccess;

enum class EncounterPool { Weak, Strong, Elite };

struct EncounterGroup {
  EncounterPool pool;
  int stage;
  int group;  // 池内编号从 1 开始；由 FindMonsterEncounter 查找对应阵容。
};

enum class QuestionOutcome {
  General,
  Avoided,
  ForcedLoss,
  NormalBattle,
  SpecifiedBattle
};

struct RoomResult {
  RoomType type;  // 揭示后的类型；正文选项开战仍保留 Event，地图上的图标不变。
  std::optional<EncounterGroup>
      encounter;  // 仅普通战斗和精英；阶段 Boss 由地图指定。
  std::optional<QuestionOutcome> outcome{};  // 仅正文结算后记录。
};

// 仅负责按实际进入顺序揭示房间，不读取路线。独立于地图生成随机流。
class EncounterPools {
 public:
  EncounterPools(int stage, std::uint64_t seed);
  int NormalBattles() const { return normalBattles_; }
  int QuestionBattleChance() const { return questionBattleChance_; }
  std::optional<RoomResult> DrawRoom(RoomType type, int floor);

 private:
  friend class StageEncounters;
  friend struct SaveLoadAccess;
  static constexpr int kInitialQuestionChance = 20;
  void IncreaseQuestionChance();
  void ResetQuestionChance() { questionBattleChance_ = kInitialQuestionChance; }

  struct Pool {
    friend struct SaveLoadAccess;
    int remaining;
    std::array<int, 4> groups{1, 2, 3, 4};
    int Draw(map_detail::Random& random);
  };
  int stage_;
  map_detail::Random random_;
  int normalBattles_ = 0;
  int questionBattleChance_ = kInitialQuestionChance;
  Pool weak_{4}, strong_{4}, elite_{3};
};

// 每图一份。换图时新建，重载时恢复整份值（含随机流、剩余池和已揭示房间）。
class StageEncounters {
 public:
  StageEncounters(StageMap map, std::uint64_t seed);
  const StageMap& Map() const { return map_; }
  int NormalBattles() const { return pools_.NormalBattles(); }
  int QuestionBattleChance() const { return pools_.QuestionBattleChance(); }

  // 调用方在当前房间结算后调用。首选只能是第 1 层，此后只能选直连后继。
  // 重载当前位置只读已缓存结果；拒绝的操作不推进随机流。
  std::optional<RoomResult> Enter(MapNodeId id);
  // 只接受当前位置尚未结算的事件正文；选项引发的普通战斗也缓存到本房间。
  bool ResolveEvent(MapNodeId id, QuestionOutcome outcome);
  std::optional<MapNodeId> Current() const { return current_; }
  // 历史节点只供回看，不改变当前位置，也不允许从已走过的分叉重新选路。
  std::optional<RoomResult> Visited(MapNodeId id) const {
    return id < rooms_.size() ? rooms_[id] : std::nullopt;
  }

 private:
  friend class EventRun;
  friend struct SaveLoadAccess;
  // 独立测试可指定怪物组；教程可保留事件而不掷问号房的实际类型。
  std::optional<RoomResult> Enter(MapNodeId id,
                                  std::optional<EncounterGroup> fixedEncounter,
                                  bool fixedEvent = false);
  StageMap map_;
  EncounterPools pools_;
  std::vector<std::optional<RoomResult>> rooms_;
  std::optional<MapNodeId> current_{};
};

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_MAPS_ENCOUNTERS_H_
