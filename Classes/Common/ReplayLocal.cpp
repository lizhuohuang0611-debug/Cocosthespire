#include "Common/ReplayLocal.h"

#include <exception>
#include <filesystem>

#include "App/ProjectVersion.h"
#include "Common/AdventureSave.h"

namespace cocosthespire {
namespace {

std::filesystem::path ReplayDirectory() {
  const auto path = SaveFilePath();
  if (path.empty()) return {};
  return std::filesystem::u8path(path).parent_path() / "replays";
}

}  // namespace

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
