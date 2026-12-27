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
  protocol::CardInstanceId card{};  // 仅用于观看者自己的出牌。
  protocol::CardDefinitionId definition{};
  bool upgraded = false;
  protocol::PotionDefinitionId potion{};
  std::optional<std::uint32_t> slot;  // 只为观看者记录操作前已确认的位置。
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
  bool abandoned = false;  // 本地终止原因与战斗胜负分开记录。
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

// 录制和队列上限可调低，读取时始终遵守格式硬上限。磁盘配额按专用目录计算，不淘汰旧文件。
struct ReplayLimits {
  std::size_t battleBytes = 48u * 1024u * 1024u;
  std::size_t frameBytes = 1344u * 1024u;
  std::size_t frames = 16384;
  std::size_t eventsPerFrame = 8192;
  std::size_t events = 262144;
  std::size_t queuedBattles = 4;  // 包含正在写入的任务。
  std::size_t queuedBytes = 128u * 1024u * 1024u;
  std::uint64_t diskBytes = 512u * 1024u * 1024u;
  std::size_t diskBattles = 4096;
};

// 使用专用回放目录，禁止将局号或记录内容用作路径。
// Complete 或 CompleteAbandoned 返回非零值只表示入队，LoadReplay 返回 Ready 才表示录像已成功发布。
std::unique_ptr<content::ReplayCapture> MakeReplayRecorder(
    std::filesystem::path root, ReplayVersions versions = {},
    ReplayLimits limits = {});
ReplayLoad LoadReplay(const std::filesystem::path& root,
                      const std::string& runId, battle::BattleId battle,
                      std::uint64_t attempt);
void FlushReplayWrites();  // 仅用于应用退出或测试，战斗中禁止调用。

}  // namespace cts::records
