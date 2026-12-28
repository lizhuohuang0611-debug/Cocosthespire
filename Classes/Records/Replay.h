/***************************************************************************
  文件名称：Replay.h
  功    能：记录、存储和读取战斗回放。
  调用关系：AdventureRun 通过 ReplayCapture 录制战斗，回放界面读取已发布的记录。
  说    明：完成录制时只确认入队，读取状态为 Ready 才表示文件已发布。
 ***************************************************************************/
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

/***************************************************************************
  类型名称：ReplaySeat
  功    能：保存回放席位相关的玩家、角色、名称。
  说    明：包含 player、character、name 字段。
 ***************************************************************************/
struct ReplaySeat {
  protocol::PlayerId player{};
  std::uint32_t character = 0;
  std::string name;
};
/***************************************************************************
  类型名称：ReplayEnemy
  功    能：保存回放敌人相关的实体、定义、名称。
  说    明：包含 entity、definition、name 字段。
 ***************************************************************************/
struct ReplayEnemy {
  protocol::EntityId entity{};
  std::uint32_t definition = 0;
  std::string name;
};
/***************************************************************************
  类型名称：ReplayActionKind
  功    能：区分回放行为类别的取值。
  说    明：取值包括 Card、Potion。
 ***************************************************************************/
enum class ReplayActionKind { Card, Potion };
/***************************************************************************
  类型名称：ReplayAction
  功    能：封装回放的执行步骤。
  说    明：包含 kind、player、card、definition、upgraded 等字段。
 ***************************************************************************/
struct ReplayAction {
  ReplayActionKind kind;
  protocol::PlayerId player;
  protocol::CardInstanceId card{};  // 仅用于观看者自己的出牌。
  protocol::CardDefinitionId definition{};
  bool upgraded = false;
  protocol::PotionDefinitionId potion{};
  std::optional<std::uint32_t> slot;  // 只为观看者记录操作前已确认的位置。
};
/***************************************************************************
  类型名称：ReplayStep
  功    能：保存一个状态帧及对应操作、手牌数量和标记。
  说    明：回放播放器按记录顺序读取。
 ***************************************************************************/
struct ReplayStep {
  protocol::BattleFrame frame;
  std::string action;
  std::vector<std::uint32_t> handCounts;
  std::optional<ReplayAction> markedAction;
};
/***************************************************************************
  类型名称：ReplayRecord
  功    能：保存单次战斗回放的身份、版本、参战者及帧序列。
  说    明：按观看者视角记录，放弃标记独立于战斗胜负。
 ***************************************************************************/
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

/***************************************************************************
  类型名称：ReplayStatus
  功    能：区分回放状态的取值。
  说    明：取值包括 Ready、Missing、Unsupported、Invalid、IoError。
 ***************************************************************************/
enum class ReplayStatus { Ready, Missing, Unsupported, Invalid, IoError };
/***************************************************************************
  类型名称：ReplayLoad
  功    能：表示读取回放的状态及可选记录。
  说    明：调用方应先检查 status 再使用 record。
 ***************************************************************************/
struct ReplayLoad {
  ReplayStatus status = ReplayStatus::Missing;
  std::optional<ReplayRecord> record;
};

/***************************************************************************
  类型名称：ReplayVersions
  功    能：保存回放版本相关的游戏、内容。
  说    明：包含 game、content 字段。
 ***************************************************************************/
struct ReplayVersions {
  std::string game = "0.3.0";
  std::string content = "1";
};

// 录制和队列上限可调低，读取时始终遵守格式硬上限。磁盘配额按专用目录计算，不淘汰旧文件。
/***************************************************************************
  类型名称：ReplayLimits
  功    能：约束回放录制、写入队列及专用目录的容量。
  说    明：读档仍受格式硬上限约束，达到磁盘配额时不淘汰旧记录。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：MakeReplayRecorder
  功    能：创建战斗回放录制器。
  输入参数：root：本轮执行的根行为；versions：游戏和内容版本，默认为 {}；limits：数据大小及数量限制，
            默认为 {}。
  返 回 值：由调用方独占的 ReplayCapture 实现。
  说    明：专用目录和限制配置用于后续录制及写入。
 ***************************************************************************/
std::unique_ptr<content::ReplayCapture> MakeReplayRecorder(
    std::filesystem::path root, ReplayVersions versions = {},
    ReplayLimits limits = {});
/***************************************************************************
  函数名称：LoadReplay
  功    能：按冒险、战斗和尝试编号读取回放。
  输入参数：root：本轮执行的根行为；runId：本局冒险编号；battle：战斗场次；attempt：本场战斗的尝试编号。
  返 回 值：读取状态及可用的回放记录。
  说    明：只有 Ready 状态表示记录已成功发布。
 ***************************************************************************/
ReplayLoad LoadReplay(const std::filesystem::path& root,
                      const std::string& runId, battle::BattleId battle,
                      std::uint64_t attempt);
/***************************************************************************
  函数名称：FlushReplayWrites
  功    能：等待后台回放写入完成。
  输入参数：无。
  返 回 值：无。
  说    明：只用于退出或测试，战斗中调用会阻塞当前流程。
 ***************************************************************************/
void FlushReplayWrites();  // 仅用于应用退出或测试，战斗中禁止调用。

}  // namespace cts::records
