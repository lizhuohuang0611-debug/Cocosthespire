/***************************************************************************
  文件名称：ReplayLocal.cpp
  功    能：实现组织本机回放路径和录制入口。
  调用关系：AdventureSave、GameSession、OnlineGame 引用本文件的实现，
            主要使用 ProjectVersion、AdventureSave 中的声明。
  说    明：对应 ReplayLocal.h 的接口，文件内辅助逻辑服务于组织本机回放路径和录制入口。
 ***************************************************************************/
#include "Common/ReplayLocal.h"

#include <exception>
#include <filesystem>

#include "App/ProjectVersion.h"
#include "Common/AdventureSave.h"

namespace cocosthespire {
namespace {

/***************************************************************************
  函数名称：ReplayDirectory
  功    能：取得回放目录。
  输入参数：无。
  返 回 值：filesystem路径。
  说    明：处理过程中调用 SaveFilePath。
 ***************************************************************************/
std::filesystem::path ReplayDirectory() {
  const auto path = SaveFilePath();
  if (path.empty()) return {};
  return std::filesystem::u8path(path).parent_path() / "replays";
}

}  // namespace

/***************************************************************************
  函数名称：OpenLocalReplayRecorder
  功    能：打开本地回放录制器。
  输入参数：无。
  返 回 值：由调用方独占的回放录制器对象，无法构造时返回 nullptr。
  说    明：处理过程中调用 ReplayDirectory、cts::records::MakeReplayRecorder。
 ***************************************************************************/
std::unique_ptr<cts::content::ReplayCapture> OpenLocalReplayRecorder() {
  try {
    auto directory = ReplayDirectory();
    if (directory.empty()) return nullptr;
    return cts::records::MakeReplayRecorder(std::move(directory),
                                            {kProjectVersionLabel, "1"}, {});
  } catch (const std::exception&) {
    return nullptr;
  }
}

/***************************************************************************
  函数名称：LoadLocalReplay
  功    能：读取本地回放。
  输入参数：runId：本局冒险编号；battle：战斗场次；attempt：本场战斗的尝试编号。
  返 回 值：记录回放读取。
  说    明：处理过程中调用 ReplayDirectory、cts::records::LoadReplay。
 ***************************************************************************/
cts::records::ReplayLoad LoadLocalReplay(const std::string& runId,
                                         cts::battle::BattleId battle,
                                         std::uint64_t attempt) {
  try {
    const auto directory = ReplayDirectory();
    if (directory.empty()) return {cts::records::ReplayStatus::IoError, {}};
    return cts::records::LoadReplay(directory, runId, battle, attempt);
  } catch (const std::exception&) {
    return {cts::records::ReplayStatus::IoError, {}};
  }
}

}  // namespace cocosthespire
