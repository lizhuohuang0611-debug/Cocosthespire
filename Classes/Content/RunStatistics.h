#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RUNSTATISTICS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RUNSTATISTICS_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Content/Maps/StageMap.h"
#include "Core/Contracts/BattleProtocol.h"

namespace cts::content {

struct Contribution {
  std::uint64_t damage = 0;       // 对敌实际扣血，不含破盾。
  std::uint64_t enemyBlock = 0;   // 本席伤害吸收的敌方格挡，不含自然清盾。
  std::uint64_t block = 0;        // 由本席格挡实际吸收的伤害。
  std::uint64_t taken = 0;        // 实际损失的生命（包含自身效果）。
  std::uint64_t healing = 0;     // 战斗事件记录的实收治疗，不含复活。
  std::uint64_t plays = 0;       // 实际执行次数，含自动出牌与重放。
  std::uint64_t downs = 0;
  std::uint64_t allyPrevented = 0; // 施加给敌人的虚弱/降力为另一席减少的格挡前伤害。
  std::uint64_t allyBonus = 0;     // 为另一席提供力量增加的格挡前伤害。
};

struct CardUsage {
  battle::DeckEntry card{};
  std::uint64_t plays = 0;
};

struct SeatStatistics {
  battle::PlayerId player{};
  battle::CharacterDefinitionId character{};
  Contribution totals{};
  std::vector<CardUsage> cards;
  std::vector<battle::DeckEntry> deck;
};

struct FightStatistics {
  battle::BattleId id{};
  int stage = 0;
  int floor = 0;
  RoomType room = RoomType::Monster;
  std::uint32_t rounds = 0;
  std::optional<battle::BattleOutcome> outcome;
  std::uint64_t unattributed = 0;
  std::vector<Contribution> seats; // 与 RunStatistics::seats 顺序对应。
  std::uint64_t replayAttempt = 0;  // 本地录像的尝试键；0 表示无录像引用。
  bool abandoned = false;          // 战斗未出现胜负，本局已主动放弃。
};

struct RunStatistics {
  std::string id;                 // 独立于地图种子；用于本地去重。
  std::uint64_t startedAt = 0;    // Unix 秒。
  std::uint64_t seed = 0;
  bool partial = false;           // 旧档恢复，无更早明细。
  bool allyPartial = false;        // 早于协助统计的存档或历史记录。
  bool assisted = false;          // 使用了调试修改；不进入正式历史。
  std::optional<battle::BattleOutcome> outcome;
  std::uint64_t unattributed = 0;
  std::vector<SeatStatistics> seats;
  std::vector<FightStatistics> fights;
  std::optional<FightStatistics> active; // 只读实时投影，不能写进稳定检查点。
  bool abandoned = false;            // 主动放弃，不是胜利或战败。
};

inline bool IsTerminalRun(const RunStatistics& run) noexcept {
  return run.outcome.has_value() || run.abandoned;
}

inline bool IsArchivedFight(const FightStatistics& fight) noexcept {
  return fight.outcome.has_value() || fight.abandoned;
}

inline constexpr std::size_t kMaxStatisticsFights = 128;
inline constexpr std::size_t kMaxStatisticsCards = 1024;
inline constexpr std::size_t kMaxStatisticsDeck = 4096;
inline constexpr std::size_t kMaxStatisticsBytes = 256 * 1024;

enum class RunStatisticsEncoding { Local, OnlineProjection };
// OnlineProjection emits CTSREC2, omits replay references, and rejects abandoned records.
std::string EncodeRunStatistics(const RunStatistics& value,
    RunStatisticsEncoding encoding = RunStatisticsEncoding::Local);
std::optional<RunStatistics> DecodeRunStatistics(const std::string& bytes,
    RunStatisticsEncoding encoding = RunStatisticsEncoding::Local);

}  // namespace cts::content

#endif
