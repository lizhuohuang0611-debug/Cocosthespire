#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Content/ReplayCapture.h"
#include "Protocol/WireTypes.h"

namespace cts::records {

struct ReplaySeat {
  protocol::PlayerId player{};
  std::uint32_t character = 0;
  std::string name;
};
struct ReplayEnemy {
  protocol::EntityId entity{};
  std::uint32_t definition = 0;
  std::string name;
};
enum class ReplayActionKind { Card, Potion };
struct ReplayAction {
  ReplayActionKind kind;
  protocol::PlayerId player;
  protocol::CardInstanceId card{}; // Only for the viewer's play.
  protocol::CardDefinitionId definition{};
  bool upgraded = false;
  protocol::PotionDefinitionId potion{};
  std::optional<std::uint32_t> slot; // Confirmed pre-action slot, only for the viewer.
};
struct ReplayStep {
  protocol::BattleFrame frame;
  std::string action;
  std::vector<std::uint32_t> handCounts;
  std::optional<ReplayAction> markedAction;
};
struct ReplayRecord {
  std::string runId;
  protocol::BattleId battle{};
  std::uint64_t attempt = 0;
  int stage = 0, floor = 0;
  content::RoomType room = content::RoomType::Monster;
  std::string gameVersion, contentVersion;
  protocol::PlayerId viewer{};
  std::vector<ReplaySeat> seats;
  std::vector<ReplayEnemy> enemies;
  std::vector<ReplayStep> steps;
  bool legacy = false;
  bool abandoned = false; // Local termination reason, not a battle outcome.
};

enum class ReplayStatus { Ready, Missing, Unsupported, Invalid, IoError };
struct ReplayLoad {
  ReplayStatus status = ReplayStatus::Missing;
  std::optional<ReplayRecord> record;
};

struct ReplayVersions {
  std::string game = "0.3.0";
  std::string content = "1";
};

// Per-capture/queue limits may be lowered; the file reader always enforces the
// format's hard ceilings. Disk quota is per dedicated root, with no eviction.
struct ReplayLimits {
  std::size_t battleBytes = 48u * 1024u * 1024u;
  std::size_t frameBytes = 1344u * 1024u;
  std::size_t frames = 16384;
  std::size_t eventsPerFrame = 8192;
  std::size_t events = 262144;
  std::size_t queuedBattles = 4; // Includes the write in progress.
  std::size_t queuedBytes = 128u * 1024u * 1024u;
  std::uint64_t diskBytes = 512u * 1024u * 1024u;
  std::size_t diskBattles = 4096;
};

// Root is a dedicated replay directory, not a run ID or a path from a record.
// A nonzero Complete or CompleteAbandoned result is a queue receipt; only
// LoadReplay(…).Ready means the queued recording was successfully published.
std::unique_ptr<content::ReplayCapture> MakeReplayRecorder(
    std::filesystem::path root, ReplayVersions versions = {}, ReplayLimits limits = {});
ReplayLoad LoadReplay(const std::filesystem::path& root, const std::string& runId,
                      battle::BattleId battle, std::uint64_t attempt);
void FlushReplayWrites(); // Application shutdown/tests only; never called during combat.

} // namespace cts::records
