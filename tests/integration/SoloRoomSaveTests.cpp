/***************************************************************************
  文件名称：SoloRoomSaveTests.cpp
  功    能：验证单人房间存档相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 AdventureSave、GameSession、RunHistory 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "Common/AdventureSave.h"
#include "Common/GameSession.h"
#include "Common/RunHistory.h"
#include "Content/AdventureSave.h"
#include "Content/Characters.h"
#include "Content/Events/EventCatalog.h"
#include "Content/Maps/StageMap.h"

#include <Windows.h>

namespace {
using cocosthespire::GameSession;
using cocosthespire::UiRandom;
using namespace cts::battle;
using namespace cts::content;
namespace fs = std::filesystem;

constexpr PlayerId kPlayer{1};

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  类型名称：PrivateSaveDirectory
  功    能：保存私有存档目录相关的路径。
  说    明：包含 path 字段。
 ***************************************************************************/
struct PrivateSaveDirectory {
  /***************************************************************************
    函数名称：PrivateSaveDirectory
    功    能：初始化 PrivateSaveDirectory 对象，接收基础值。
    输入参数：base：修正前的基础值。
    返 回 值：无。
    说    明：处理过程中调用 Check、path.is_absolute、fs::create_directory。
   ***************************************************************************/
  explicit PrivateSaveDirectory(const fs::path& base)
      : path(base /
             (L"solo-save-测试-" + std::to_wstring(GetCurrentProcessId()) +
              L"-" + std::to_wstring(GetTickCount64()))) {
    Check(path.is_absolute() && fs::create_directory(path),
          "private save directory unavailable");
    Check(SetEnvironmentVariableW(L"CTS_SAVE_DIR", path.c_str()) != 0,
          "CTS_SAVE_DIR failed");
  }

  /***************************************************************************
    函数名称：~PrivateSaveDirectory
    功    能：结束 PrivateSaveDirectory 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 fs::remove_all。
   ***************************************************************************/
  ~PrivateSaveDirectory() {
    std::error_code error;
    fs::remove_all(path, error);
  }

  fs::path path;
};

/***************************************************************************
  函数名称：ReadFile
  功    能：计算字符串中的读取文件。
  输入参数：path：目标文件路径。
  返 回 值：读取文件对应的文本。
  说    明：处理过程中调用 Check。
 ***************************************************************************/
std::string ReadFile(const std::string& path) {
  std::ifstream file(fs::u8path(path), std::ios::binary);
  Check(static_cast<bool>(file), "could not read private save");
  return {std::istreambuf_iterator<char>(file),
          std::istreambuf_iterator<char>()};
}

/***************************************************************************
  函数名称：Route
  功    能：获取路线信息。
  输入参数：types：允许的类型。
  返 回 值：本章地图及房间连接关系。
  说    明：供单人房间存档相关用例使用。
 ***************************************************************************/
StageMap Route(std::initializer_list<RoomType> types) {
  StageMap route;
  route.stage = 1;
  route.boss = StageBoss::Taotie;
  for (const auto type : types) {
    const auto index = route.nodes.size();
    if (index) route.nodes.back().next.push_back(index);
    route.nodes.push_back({1, static_cast<int>(index + 1), type, {}});
  }
  return route;
}

// 使用原始 CTSSAVE1 封装，v1 缺少房间恢复字节。
/***************************************************************************
  函数名称：WriteSaveEnvelope
  功    能：写入存档命令封装。
  输入参数：path：目标文件路径；run：所属的冒险会话；version：当前版本号；statistics：本局统计信息，
            默认为 std::nullopt。
  返 回 值：无。
  说    明：处理过程中调用 run.Checkpoint、Check、text。
 ***************************************************************************/
void WriteSaveEnvelope(const std::string& path, const AdventureRun& run,
                       unsigned version,
                       std::optional<RunStatistics> statistics = std::nullopt) {
  auto checkpoint = run.Checkpoint();
  Check(checkpoint.has_value(), "fixture requires a stable checkpoint");
  checkpoint->statistics = std::move(statistics);
  std::string bytes;
  const auto number = [&](std::uint64_t value, int width = 4) {
    for (int i = 0; i < width; ++i)
      bytes.push_back(static_cast<char>(value >> (8 * i)));
  };
  const auto text = [&](std::string_view value) {
    number(value.size());
    bytes.append(value);
  };
  text("CTSSAVE1");
  number(version);
  if (version >= 2) number(0, 1);
  number(static_cast<std::uint32_t>(kIroncladCharacter));
  number(checkpoint->seed);
  const auto node = run.Rooms().Rooms().Current();
  number(node ? static_cast<std::uint32_t>(*node) : UINT32_MAX);
  number(1, 8);
  number(0);
  number(0);
  text(UiRandom{42}.SaveState());
  text(EncodeAdventure(*checkpoint));
  std::ofstream file(fs::u8path(path), std::ios::binary | std::ios::trunc);
  file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  file.close();
  Check(static_cast<bool>(file), "could not write private legacy fixture");
}

/***************************************************************************
  函数名称：Result
  功    能：检查测试结果。
  输入参数：id：待定位的字符串；start：开始，默认为 123。
  返 回 值：整局的统计信息。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
RunStatistics Result(std::string id, std::uint64_t start = 123) {
  RunStatistics statistics;
  statistics.id = std::move(id);
  statistics.startedAt = start;
  statistics.seed = 236;
  statistics.outcome = BattleOutcome::Victory;
  auto& seat = statistics.seats.emplace_back();
  seat.player = kPlayer;
  seat.character = kIroncladCharacter;
  seat.totals.damage = 73;
  return statistics;
}

/***************************************************************************
  函数名称：CheckCheckpointStatistics
  功    能：验证检查点统计的行为。
  输入参数：path：目标文件路径。
  返 回 值：无。
  说    明：处理过程中调用 Route、run.Checkpoint、EncodeAdventure。
 ***************************************************************************/
void CheckCheckpointStatistics(const std::string& path) {
  AdventureRun run({{kPlayer, kIroncladCharacter}}, Route({RoomType::Campfire}),
                   236);
  auto checkpoint = run.Checkpoint().value();
  checkpoint.statistics.reset();
  const auto legacy = EncodeAdventure(checkpoint);
  // 单席位样例尾部有 12 字节的携带数据和 5 字节的药水数据。
  for (const auto removed : {0u, 5u, 17u}) {
    Check(legacy.size() > removed, "missing legacy checkpoint bytes");
    const auto decoded =
        DecodeAdventure(legacy.substr(0, legacy.size() - removed));
    Check(
        decoded && !decoded->statistics && EncodeAdventure(*decoded) == legacy,
        "old inner checkpoint is no longer readable");
  }

  auto statistics = Result("checkpoint-fixture");
  statistics.outcome.reset();
  statistics.partial = true;
  statistics.assisted = true;
  checkpoint.statistics = statistics;
  const auto payload = EncodeRunStatistics(statistics);
  const auto encoded = EncodeAdventure(checkpoint);
  Check(!payload.empty() && encoded.compare(0, legacy.size(), legacy) == 0 &&
            encoded.compare(legacy.size(), 4, "RST1") == 0 &&
            encoded.substr(legacy.size() + 8) == payload,
        "statistics did not append to unchanged legacy checkpoint bytes");
  const auto decoded = DecodeAdventure(encoded);
  Check(decoded && decoded->statistics &&
            EncodeRunStatistics(*decoded->statistics) == payload,
        "checkpoint statistics round trip failed");
  Check(!DecodeAdventure(encoded.substr(0, encoded.size() - 1)) &&
            !DecodeAdventure(encoded + '!'),
        "accepted truncated or extra statistics bytes");
  std::string corrupt = encoded;
  corrupt[legacy.size()] = '!';
  Check(!DecodeAdventure(corrupt), "accepted an unknown checkpoint tag");
  corrupt = encoded;
  corrupt[legacy.size() + 8] = '!';
  Check(!DecodeAdventure(corrupt), "accepted an invalid statistics payload");
  corrupt = encoded;
  corrupt.replace(legacy.size() + 4, 4, 4, static_cast<char>(0xff));
  Check(!DecodeAdventure(corrupt), "accepted an oversized statistics length");

  auto active = statistics;
  active.active.emplace();
  active.active->id = BattleId{1};
  active.active->seats.resize(active.seats.size());
  const auto activePayload = EncodeRunStatistics(active);
  Check(!activePayload.empty(),
        "test requires a valid live statistics projection");
  checkpoint.statistics = active;
  Check(EncodeAdventure(checkpoint).empty(),
        "wrote live statistics to a stable checkpoint");
  std::string activeTail = legacy + "RST1";
  for (unsigned i = 0; i < 4; ++i)
    activeTail += static_cast<char>((activePayload.size() >> (8 * i)) & 0xffu);
  Check(!DecodeAdventure(activeTail + activePayload),
        "read live statistics from a stable checkpoint");
  checkpoint.statistics = statistics;
  checkpoint.statistics->fights.resize(kMaxStatisticsFights + 1);
  Check(EncodeAdventure(checkpoint).empty(),
        "wrote oversized statistics to a stable checkpoint");

  auto& session = GameSession::Get();
  WriteSaveEnvelope(path, run, 2, statistics);
  Check(session.LoadGame(path) && session.SaveGame(path) &&
            session.LoadGame(path),
        "v2 save statistics did not survive Continue and re-save");
  const auto restored = session.run()->Statistics();
  Check(restored.id == statistics.id && restored.partial && restored.assisted &&
            restored.seats.size() == 1 &&
            restored.seats.front().totals.damage == 73,
        "v2 save restored the wrong statistics");
}

/***************************************************************************
  函数名称：SharedTerminalResult
  功    能：取得共享终局结果。
  输入参数：无。
  返 回 值：整局的统计信息。
  说    明：处理过程中调用 Result、fight.seats.resize。
 ***************************************************************************/
RunStatistics SharedTerminalResult() {
  auto result = Result("shared-terminal");
  auto& fight = result.fights.emplace_back();
  fight.id = BattleId{1};
  fight.stage = 1;
  fight.floor = 1;
  fight.outcome = BattleOutcome::Victory;
  fight.seats.resize(result.seats.size());
  return result;
}

/***************************************************************************
  函数名称：WriteGuestHistoryInChild
  功    能：写入访客历史中的子项。
  输入参数：directory：存档目录；expectContention：是否预期Contention，默认为 false。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 GetModuleFileNameW、Check、module.resize。
 ***************************************************************************/
bool WriteGuestHistoryInChild(const fs::path& directory,
                              bool expectContention = false) {
  std::wstring module(32768, L'\0');
  const auto length = GetModuleFileNameW(nullptr, module.data(),
                                         static_cast<DWORD>(module.size()));
  Check(length != 0 && length < module.size(),
        "could not locate the test executable");
  module.resize(length);
  auto command = L"\"" + module +
                 (expectContention ? L"\" --history-guest-blocked \""
                                   : L"\" --history-guest \"") +
                 directory.native() + L"\"";
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION child{};
  Check(CreateProcessW(module.c_str(), command.data(), nullptr, nullptr, FALSE,
                       0, nullptr, nullptr, &startup, &child) != 0,
        "could not start private guest writer");
  CloseHandle(child.hThread);
  const auto wait = WaitForSingleObject(child.hProcess, 10000);
  DWORD code = 1;
  const bool success = wait == WAIT_OBJECT_0 &&
                       GetExitCodeProcess(child.hProcess, &code) && code == 0;
  if (wait != WAIT_OBJECT_0) TerminateProcess(child.hProcess, 1);
  CloseHandle(child.hProcess);
  return success;
}

/***************************************************************************
  函数名称：CheckTerminalArchive
  功    能：验证终局归档的行为。
  输入参数：savePath：存档路径。
  返 回 值：无。
  说    明：处理过程中调用 fs::u8path、ReadFile、Check。
 ***************************************************************************/
void CheckTerminalArchive(const std::string& savePath) {
  using cocosthespire::ArchiveTerminalRun;
  using cocosthespire::HasPendingRunHistory;
  using cocosthespire::LoadRunHistory;
  using cocosthespire::RetryPendingRunHistory;
  const auto historyPath =
      fs::u8path(savePath).replace_filename("cts_run_history.dat");
  auto sidecar = historyPath;
  sidecar += ".lock";
  const auto saveBytes = ReadFile(savePath);
  Check(RetryPendingRunHistory() && !HasPendingRunHistory(),
        "empty pending history did not succeed");

  auto ignored = Result("not-terminal");
  ignored.outcome.reset();
  Check(ArchiveTerminalRun(ignored), "unfinished result was not skipped");
  ignored.outcome = static_cast<BattleOutcome>(127);
  Check(ArchiveTerminalRun(ignored), "unknown outcome was not skipped");
  ignored.outcome = BattleOutcome::Defeat;
  ignored.assisted = true;
  Check(ArchiveTerminalRun(ignored), "assisted defeat was not skipped");
  ignored.assisted = false;
  ignored.active.emplace();
  Check(ArchiveTerminalRun(ignored), "live statistics were not skipped");
  ignored.active.reset();
  ignored.seats.clear();
  Check(ArchiveTerminalRun(ignored) && !HasPendingRunHistory() &&
            !fs::exists(historyPath),
        "malformed statistics queued or created history");

  auto defeat = Result("actual-defeat");
  defeat.outcome = BattleOutcome::Defeat;
  Check(ArchiveTerminalRun(defeat) && !HasPendingRunHistory(),
        "defeat was not archived immediately");
  const auto before = ReadFile(historyPath.u8string());
  Check(
      ArchiveTerminalRun(defeat) && ReadFile(historyPath.u8string()) == before,
      "archiving the same result twice changed the file");

  // 禁止替换数据文件，仍允许读取和合并。
  const auto dataLock =
      CreateFileW(historyPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  Check(dataLock != INVALID_HANDLE_VALUE, "cannot lock private history data");
  const bool deferred = !ArchiveTerminalRun(Result("deferred-victory")) &&
                        HasPendingRunHistory() && !RetryPendingRunHistory();
  CloseHandle(dataLock);
  Check(deferred && ReadFile(historyPath.u8string()) == before,
        "replacement failure lost pending work or changed history");

  // 模拟另一进程持有同一文件锁。重试应快速失败，保留旧待写结果并去重、补全新报告。
  const auto sidecarLock =
      CreateFileW(sidecar.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  Check(sidecarLock != INVALID_HANDLE_VALUE,
        "cannot lock private history sidecar");
  auto host = SharedTerminalResult();
  const bool firstDeferred = !ArchiveTerminalRun(host);
  host.fights.front().replayAttempt = 42;
  const bool richerDeferred = !ArchiveTerminalRun(host);
  host.outcome = BattleOutcome::Defeat;
  host.fights.front().replayAttempt = 99;
  const bool mismatchDeferred =
      !ArchiveTerminalRun(host) && !RetryPendingRunHistory();
  const bool guestDeferred =
      WriteGuestHistoryInChild(historyPath.parent_path(), true);
  CloseHandle(sidecarLock);
  Check(firstDeferred && richerDeferred && mismatchDeferred && guestDeferred &&
            HasPendingRunHistory() &&
            ReadFile(historyPath.u8string()) == before,
        "sidecar contention did not defer and preserve terminal results");

  // 房主等待重试时，访客也可以发布公开记录。
  Check(WriteGuestHistoryInChild(historyPath.parent_path()),
        "guest could not publish after releasing the sidecar");
  Check(RetryPendingRunHistory() && RetryPendingRunHistory() &&
            !HasPendingRunHistory(),
        "pending history did not clear on successful retry");
  const auto history = LoadRunHistory();
  Check(
      history.size() == 4 && history[0].id == "deferred-victory" &&
          history[1].id == "guest-only" && history[2].id == "shared-terminal" &&
          history[2].outcome == BattleOutcome::Victory &&
          history[2].fights.at(0).replayAttempt == 42 &&
          history[3].id == "actual-defeat",
      "retry lost an independent guest result, duplicated a run, or attached the wrong replay");

  const auto overflowLock =
      CreateFileW(sidecar.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  Check(overflowLock != INVALID_HANDLE_VALUE,
        "cannot relock private history sidecar");
  bool allDeferred = true;
  for (int i = 0; i <= 101; ++i)
    if (ArchiveTerminalRun(Result("pending-" + std::to_string(i))))
      allDeferred = false;
  CloseHandle(overflowLock);
  Check(allDeferred && HasPendingRunHistory() && RetryPendingRunHistory() &&
            !HasPendingRunHistory(),
        "bounded pending history did not retry");
  const auto bounded = LoadRunHistory();
  Check(
      bounded.size() == 100 && bounded.front().id == "pending-101" &&
          bounded.back().id == "pending-2" && ReadFile(savePath) == saveBytes,
      "pending history did not retain the newest results or changed the private solo save");
  Check(fs::remove(historyPath), "could not reset private history fixture");
}

/***************************************************************************
  函数名称：CheckRunHistory
  功    能：验证执行历史的行为。
  输入参数：savePath：存档路径。
  返 回 值：无。
  说    明：处理过程中调用 fs::u8path、ReadFile、Check。
 ***************************************************************************/
void CheckRunHistory(const std::string& savePath) {
  using cocosthespire::LoadRunHistory;
  using cocosthespire::StoreRunHistory;
  const auto historyPath =
      fs::u8path(savePath).replace_filename("cts_run_history.dat");
  const auto saveBytes = ReadFile(savePath);
  Check(LoadRunHistory().empty(), "new history was not empty");
  auto ineligible = Result("ignored");
  ineligible.assisted = true;
  Check(!StoreRunHistory(ineligible), "history accepted an assisted run");
  ineligible.assisted = false;
  ineligible.outcome.reset();
  Check(!StoreRunHistory(ineligible) && !fs::exists(historyPath),
        "history accepted an unfinished run");
  ineligible.outcome = BattleOutcome::Victory;
  ineligible.seats.clear();
  Check(!StoreRunHistory(ineligible) && !fs::exists(historyPath),
        "history accepted malformed statistics");

  Check(StoreRunHistory(Result("result-0")), "could not create local history");
  const auto before = ReadFile(historyPath.u8string());
  auto duplicate = Result("result-0");
  duplicate.outcome = BattleOutcome::Defeat;
  Check(
      StoreRunHistory(duplicate) && ReadFile(historyPath.u8string()) == before,
      "duplicate run rewrote the original result");

  const HANDLE locked =
      CreateFileW(historyPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  Check(locked != INVALID_HANDLE_VALUE,
        "cannot lock private history for failure test");
  const auto second = Result("result-1");
  const bool savedWhileLocked = StoreRunHistory(second);
  CloseHandle(locked);
  Check(!savedWhileLocked && ReadFile(historyPath.u8string()) == before,
        "failed atomic replacement changed the existing history");
  Check(StoreRunHistory(second), "retry after releasing history lock failed");
  for (int i = 2; i <= 100; ++i) {
    // 结束时间更晚的记录排在前面，即使它开始得更早。
    auto entry = Result("result-" + std::to_string(i), 123 - i);
    if (i == 100) entry.outcome = BattleOutcome::Defeat;
    Check(StoreRunHistory(entry), "could not append a history entry");
  }
  const auto history = LoadRunHistory();
  Check(history.size() == 100 &&
            history.front().outcome == BattleOutcome::Defeat &&
            history.front().seats.at(0).totals.damage == 73,
        "history did not retain exactly 100 valid terminal results");
  for (std::size_t i = 0; i < history.size(); ++i)
    Check(history[i].id == "result-" + std::to_string(100 - i),
          "history order or eviction was wrong");

  const auto intact = ReadFile(historyPath.u8string());
  auto corrupt = intact;
  corrupt.pop_back();
  std::ofstream file(historyPath, std::ios::binary | std::ios::trunc);
  file.write(corrupt.data(), static_cast<std::streamsize>(corrupt.size()));
  file.close();
  Check(static_cast<bool>(file), "could not corrupt private history fixture");
  Check(
      LoadRunHistory().empty() && !StoreRunHistory(Result("new-result")) &&
          !cocosthespire::ArchiveTerminalRun(Result("new-result")) &&
          cocosthespire::HasPendingRunHistory() && LoadRunHistory().empty() &&
          !cocosthespire::RetryPendingRunHistory() &&
          ReadFile(historyPath.u8string()) == corrupt &&
          ReadFile(savePath) == saveBytes,
      "decode failure exposed partial history, erased history, or lost the pending result");

  file.open(historyPath, std::ios::binary | std::ios::trunc);
  file.write(intact.data(), static_cast<std::streamsize>(intact.size()));
  file.close();
  Check(static_cast<bool>(file) && cocosthespire::RetryPendingRunHistory() &&
            !cocosthespire::HasPendingRunHistory(),
        "repair did not let the pending result clear");
  const auto recovered = LoadRunHistory();
  Check(!recovered.empty() && recovered.front().id == "new-result",
        "the pending result did not persist");
}

/***************************************************************************
  函数名称：CheckAbandonedHistory
  功    能：验证已放弃历史的行为。
  输入参数：savePath：存档路径。
  返 回 值：无。
  说    明：处理过程中调用 fs::u8path、Check、fs::remove。
 ***************************************************************************/
void CheckAbandonedHistory(const std::string& savePath) {
  using cocosthespire::ArchiveTerminalRun;
  using cocosthespire::HasPendingRunHistory;
  using cocosthespire::LoadRunHistory;
  using cocosthespire::RetryPendingRunHistory;
  using cocosthespire::StoreRunHistory;
  const auto completedPath =
      fs::u8path(savePath).replace_filename("cts_run_history.dat");
  const auto abandonedPath =
      fs::u8path(savePath).replace_filename("cts_abandoned_history.dat");
  Check(fs::remove(completedPath), "could not reset completed history fixture");
  Check(StoreRunHistory(Result("legacy-win", 10)),
        "could not create completed history");
  const auto legacyBytes = ReadFile(completedPath.u8string());
  Check(legacyBytes.compare(0, 8, "CTSHIST1") == 0 &&
            legacyBytes.compare(16, 7, "CTSREC2") == 0,
        "completed history format changed");

  auto quit = SharedTerminalResult();
  quit.id = "surrendered";
  quit.startedAt = 20;
  quit.outcome.reset();
  quit.abandoned = true;
  quit.fights.front().outcome.reset();
  quit.fights.front().abandoned = true;
  Check(
      ArchiveTerminalRun(quit) && !HasPendingRunHistory() &&
          ReadFile(completedPath.u8string()) == legacyBytes &&
          ReadFile(abandonedPath.u8string()).compare(16, 7, "CTSREC4") == 0,
      "archiving abandonment changed completed history or did not write a local-only record");

  auto mismatch = quit;
  mismatch.fights.front().rounds = 1;
  mismatch.fights.front().replayAttempt = 99;
  Check(StoreRunHistory(mismatch), "conflicting abandonment should be a no-op");
  auto history = LoadRunHistory();
  Check(history.size() == 2 && history[0].id == quit.id &&
            history[0].fights.at(0).replayAttempt == 0 &&
            history[1].id == "legacy-win",
        "combined history attached a mismatched replay or sorted incorrectly");
  quit.fights.front().replayAttempt = 42;
  Check(StoreRunHistory(quit),
        "could not enrich matching abandonment with a replay reference");
  history = LoadRunHistory();
  Check(history.size() == 2 && history[0].abandoned &&
            history[0].fights.at(0).abandoned &&
            history[0].fights.at(0).replayAttempt == 42,
        "local abandonment lost its fight or replay reference");

  auto sidecar = abandonedPath;
  sidecar += ".lock";
  const auto lock =
      CreateFileW(sidecar.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  Check(lock != INVALID_HANDLE_VALUE, "cannot lock abandoned history sidecar");
  auto deferred = quit;
  deferred.id = "shared-outcome";
  deferred.startedAt = 40;
  const bool queued = !ArchiveTerminalRun(deferred) && HasPendingRunHistory();
  auto actual = Result(deferred.id, 30);
  actual.outcome = BattleOutcome::Defeat;
  const bool completed = ArchiveTerminalRun(actual) &&
                         !RetryPendingRunHistory() && HasPendingRunHistory();
  CloseHandle(lock);
  Check(
      queued && completed && RetryPendingRunHistory() &&
          !HasPendingRunHistory() &&
          ReadFile(abandonedPath.u8string()).find(deferred.id) !=
              std::string::npos,
      "blocked abandoned history prevented a completed run from archiving or lost the retry");
  history = LoadRunHistory();
  Check(history.size() == 3 && history[0].id == actual.id &&
            history[0].outcome == BattleOutcome::Defeat &&
            !history[0].abandoned && history[0].fights.empty() &&
            history[1].id == quit.id && history[2].id == "legacy-win",
        "an abandoned duplicate hid or altered a real result");

  std::ofstream corrupt(abandonedPath, std::ios::binary | std::ios::trunc);
  corrupt.put('!');
  corrupt.close();
  history = LoadRunHistory();
  Check(
      static_cast<bool>(corrupt) && history.size() == 2 &&
          history[0].id == actual.id && history[1].id == "legacy-win" &&
          !StoreRunHistory(quit) && ReadFile(abandonedPath.u8string()) == "!",
      "corrupt abandoned history affected completed history or was overwritten");
}

/***************************************************************************
  函数名称：CheckShop
  功    能：验证商店的行为。
  输入参数：path：目标文件路径。
  返 回 值：无。
  说    明：处理过程中调用 GameSession::Get、Route、WriteSaveEnvelope。
 ***************************************************************************/
void CheckShop(const std::string& path) {
  auto& session = GameSession::Get();
  AdventureRun start({{kPlayer, kIroncladCharacter}},
                     Route({RoomType::Shop, RoomType::Shop}), 236);
  WriteSaveEnvelope(path, start, 1);
  Check(session.LoadGame(path) && !session.ShouldResumeRoom(),
        "legacy v1 map load");
  Check(session.DebugAddGold(999) && session.EnterNode(0) &&
            session.HasOpenRoomTransaction() && session.SaveRoomEntry(path),
        "shop entrance checkpoint");
  const int gold = session.gold();
  const auto deck = session.deck().size();
  const auto stock = session.OpenShopStock().value();
  const auto removal = session.ShopRemovalPrice().value();
  const std::string entry = ReadFile(path);
  const auto entryTime = fs::last_write_time(fs::u8path(path));
  Check(session.BuyShopCard(0) && session.BuyShopPotion(0) &&
            session.RemoveShopCard(0),
        "shop transactions");
  Check(session.EnterNode(0) && session.SaveRoomEntry(path) &&
            !session.SaveGame(path) && !session.EnterNode(1) &&
            ReadFile(path) == entry &&
            fs::last_write_time(fs::u8path(path)) == entryTime,
        "transactions or reopening changed the fixed checkpoint");
  session.Reset();
  Check(session.LoadGame(path) && session.ShouldResumeRoom() &&
            session.EnterNode(0) && session.gold() == gold &&
            session.deck().size() == deck && session.held_potions().empty() &&
            session.ShopRemovalPrice() == removal,
        "shop rollback did not restore resources");
  const auto reopened = session.OpenShopStock().value();
  Check(reopened.cards.at(0).card.definition ==
                stock.cards.at(0).card.definition &&
            reopened.cards.at(0).price == stock.cards.at(0).price &&
            !reopened.cards.at(0).sold &&
            reopened.potions.at(0).potion == stock.potions.at(0).potion &&
            !reopened.potions.at(0).sold,
        "rollback rerolled or depleted the shelf");
  Check(session.BuyShopCard(0) && session.BuyShopPotion(0),
        "purchase after continuing");
  const int spent = session.gold();
  const HANDLE locked =
      CreateFileW(fs::u8path(path).c_str(), GENERIC_READ, FILE_SHARE_READ,
                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  Check(locked != INVALID_HANDLE_VALUE,
        "cannot lock private save for failure test");
  const bool completionWhileLocked = session.SaveCompletedRoom(path);
  CloseHandle(locked);
  Check(!completionWhileLocked && session.HasOpenRoomTransaction() &&
            ReadFile(path) == entry,
        "failed commit did not preserve old checkpoint and room state");
  Check(session.SaveCompletedRoom(path) && !session.HasRoomEntryCheckpoint() &&
            !session.SaveRoomEntry(path),
        "return to map did not invalidate obsolete entrance");
  Check(session.LoadGame(path) && !session.ShouldResumeRoom() &&
            !session.HasOpenRoomTransaction() && session.gold() == spent &&
            session.deck().size() == deck + 1 &&
            session.held_potions().size() == 1 &&
            session.OpenShopStock()->cards.at(0).sold && session.EnterNode(1),
        "completed purchase or route did not survive Continue");
  Check(
      !session.SaveRoomEntry(path + "/invalid") && session.SaveRoomEntry(path),
      "second shop entrance could not be retried after a failed write");
  const auto previous = ReadFile(path);
  Check(session.BuyShopCard(0) &&
            !session.SaveCompletedRoom(path + "/invalid") &&
            session.HasOpenRoomTransaction() &&
            session.LeaveCompletedRoomWithoutSaving() &&
            !session.HasRoomEntryCheckpoint() &&
            !session.HasOpenRoomTransaction() &&
            !session.LeaveCompletedRoomWithoutSaving() &&
            ReadFile(path) == previous,
        "failed shop save blocked safe exit or damaged the prior checkpoint");
  Check(session.SaveGame(path) && session.LoadGame(path) &&
            !session.ShouldResumeRoom() && session.deck().size() == deck + 2,
        "later save lost the pending shop purchase");
}

/***************************************************************************
  函数名称：StartEvent
  功    能：开始事件。
  输入参数：path：目标文件路径；id：事件编号。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void StartEvent(const std::string& path, EventId id) {
  auto& session = GameSession::Get();
  const auto route =
      Route({RoomType::Campfire, RoomType::Campfire, RoomType::Campfire,
             RoomType::Campfire, RoomType::Campfire, RoomType::Event,
             RoomType::Shop});
  std::set<EventId> seen;
  for (const auto& info : EventCatalog())
    if (info.id != id) seen.insert(info.id);
  for (unsigned seed = 0; seed < 64; ++seed) {
    AdventureRun run({{kPlayer, kIroncladCharacter}}, route, seed, seen);
    for (int i = 0; i < 5; ++i) {
      Check(run.Enter(i).has_value() && run.Camp(kPlayer, CampAction::Rest),
            "event approach");
    }
    AdventureRun preview(*run.Checkpoint());
    if (!preview.Enter(5) || !preview.Rooms().Current()) continue;
    WriteSaveEnvelope(path, run, 2);
    Check(session.LoadGame(path) && session.EnterNode(5) &&
              session.current_event()->id == id && session.SaveRoomEntry(path),
          "event entrance checkpoint");
    return;
  }
  throw std::runtime_error("could not find deterministic event fixture");
}

/***************************************************************************
  函数名称：CheckEventChoices
  功    能：验证事件选择的行为。
  输入参数：path：目标文件路径。
  返 回 值：无。
  说    明：处理过程中调用 GameSession::Get、StartEvent、ReadFile。
 ***************************************************************************/
void CheckEventChoices(const std::string& path) {
  auto& session = GameSession::Get();
  StartEvent(path, EventId::T07);
  const auto entry = ReadFile(path);
  const auto deck = session.deck().size();
  Check(session.Vote(1) && session.SettleEvent() &&
            session.NextEventCardGroup() == 0 &&
            !session.SaveCompletedRoom(path) &&
            !session.LeaveCompletedRoomWithoutSaving(),
        "event commit allowed with open reward groups");
  Check(session.ChooseEventCard(0, 0) && session.NextEventCardGroup() == 1 &&
            session.ChooseEventCard(1, std::nullopt) &&
            session.deck().size() == deck + 1 && !session.SaveGame(path) &&
            ReadFile(path) == entry,
        "option, reward, or receipt saved ahead of Return Map");
  Check(session.LoadGame(path) && session.ShouldResumeRoom() &&
            session.current_event()->id == EventId::T07 &&
            session.current_event()->phase == EventPhase::Choosing &&
            session.deck().size() == deck,
        "event rollback did not restore the original choice");
  Check(session.Vote(0) && session.SettleEvent() &&
            session.ChooseEventCard(0, 0) && session.SaveCompletedRoom(path) &&
            session.LoadGame(path) && !session.ShouldResumeRoom() &&
            !session.HasOpenRoomTransaction() &&
            session.deck().size() == deck + 1 &&
            session.current_event()->phase == EventPhase::Done &&
            !session.SettleEvent(),
        "event completion did not persist or could reward twice");
}

/***************************************************************************
  函数名称：CheckEventWinPath
  功    能：验证事件胜利路径的行为。
  输入参数：path：目标文件路径；id：事件编号；skipSave：是否跳过存档。
  返 回 值：无。
  说    明：处理过程中调用 GameSession::Get、StartEvent、ReadFile。
 ***************************************************************************/
void CheckEventWinPath(const std::string& path, EventId id, bool skipSave) {
  auto& session = GameSession::Get();
  const bool arena = id == EventId::T23;
  const auto nextPhase = arena ? EventPhase::Rematch : EventPhase::Reward;
  StartEvent(path, id);
  const auto entry = ReadFile(path);
  Check(
      session.Vote(0) && session.BeginBattle() && session.SaveRoomEntry(path) &&
          ReadFile(path) == entry && session.DebugWinBattle() &&
          session.FinishBattle() && session.HasUnsavedEventVictory() &&
          !session.HasRoomEntryCheckpoint() && !session.SaveRoomEntry(path) &&
          !session.SettleEvent() && !session.Vote(0),
      "winning event combat retained an obsolete checkpoint or allowed pre-save rewards");
  if (!arena) {
    Check(session.PendingCardRewardGroup().has_value() &&
              !session.SaveWonEvent(path) &&
              !session.ContinueWonEventWithoutSaving() &&
              ReadFile(path) == entry,
          "normal-fight victory checkpoint bypassed unresolved card rewards");
    while (const auto group = session.PendingCardRewardGroup()) {
      Check(session.OpenCardRewards(*group).has_value() &&
                session.ChooseCard(std::nullopt, *group),
            "could not skip normal-fight card reward");
    }
  }
  if (skipSave) {
    Check(
        !session.SaveWonEvent(path + "/invalid") &&
            !session.LeaveCompletedRoomWithoutSaving() &&
            session.ContinueWonEventWithoutSaving() &&
            !session.ContinueWonEventWithoutSaving() &&
            !session.LeaveCompletedRoomWithoutSaving() &&
            session.HasOpenRoomTransaction() && (!arena || session.Vote(0)) &&
            session.SettleEvent() && ReadFile(path) == entry,
        "victory retry fallback should preserve the checkpoint and require event settlement");
    return;
  }
  Check(
      session.current_event()->phase == nextPhase && session.SaveWonEvent(path),
      "won event could not checkpoint its continuing phase");
  const auto win = ReadFile(path);
  const int gold = session.gold();
  Check(win != entry && !session.ShouldResumeRoom() && !session.SaveGame(path),
        "win did not replace entry");
  if (arena) {
    // 首次胜利结算前，尝试再战不得覆盖该结果。
    Check(session.Vote(1) && session.BeginBattle() &&
              session.SaveRoomEntry(path) && ReadFile(path) == win &&
              session.LoadGame(path) &&
              session.current_event()->phase == nextPhase,
          "rematch pause rewound the first win");
    Check(session.Vote(0), "could not take arena payout after Continue");
  }
  Check(session.SettleEvent() && session.gold() == gold + (arena ? 45 : 20) &&
            ReadFile(path) == win,
        "event payout was not rollbackable until Return Map");
  Check(
      session.LoadGame(path) && session.HasOpenRoomTransaction() &&
          !session.ShouldResumeRoom() &&
          session.current_event()->phase == nextPhase && session.gold() == gold,
      "Continue did not preserve victory while rolling back post-win choices");
  Check((!arena || session.Vote(0)) && session.SettleEvent(),
        "restored win could not be claimed");
  while (session.HasEventPotionReward()) {
    Check(session.run()->RevealPotion(kPlayer).has_value() &&
              session.run()->ResolvePotion(kPlayer, false),
          "could not resolve normal-fight potion");
  }
  Check(session.SaveCompletedRoom(path) && session.LoadGame(path) &&
            !session.HasOpenRoomTransaction() &&
            session.gold() == gold + (arena ? 45 : 20) &&
            !session.SettleEvent(),
        "won event could not complete exactly once");
}

/***************************************************************************
  函数名称：CheckEventWin
  功    能：验证事件胜利的行为。
  输入参数：path：目标文件路径；id：事件编号。
  返 回 值：无。
  说    明：处理过程中调用 CheckEventWinPath。
 ***************************************************************************/
void CheckEventWin(const std::string& path, EventId id) {
  CheckEventWinPath(path, id, true);
  CheckEventWinPath(path, id, false);
}
}  // namespace

/***************************************************************************
  函数名称：wmain
  功    能：获取入口信息。
  输入参数：argc：命令行参数个数；argv：命令行参数列表。
  返 回 值：入口。
  说    明：处理过程中调用 Check、directory.is_absolute、directory.filename。
 ***************************************************************************/
int wmain(int argc, wchar_t** argv) {
  try {
    const std::wstring_view mode = argc == 3 ? argv[1] : L"";
    if (mode == L"--history-guest" || mode == L"--history-guest-blocked") {
      const fs::path directory(argv[2]);
      Check(directory.is_absolute() &&
                directory.filename().native().find(L"solo-save-测试-") == 0 &&
                fs::is_directory(directory),
            "guest path was not a private fixture");
      Check(SetEnvironmentVariableW(L"CTS_SAVE_DIR", directory.c_str()) != 0,
            "guest CTS_SAVE_DIR failed");
      Check(
          fs::u8path(cocosthespire::SaveFilePath()).parent_path() == directory,
          "guest save escaped its fixture");
      if (mode == L"--history-guest-blocked") {
        Check(!cocosthespire::StoreRunHistory(SharedTerminalResult()) &&
                  !cocosthespire::HasPendingRunHistory(),
              "direct guest store bypassed the sidecar or queued work");
      } else {
        Check(cocosthespire::StoreRunHistory(SharedTerminalResult()) &&
                  cocosthespire::StoreRunHistory(Result("guest-only")),
              "guest could not write private history");
      }
      return 0;
    }
    Check(argc == 2, "provide an absolute private test build directory");
    PrivateSaveDirectory directory{argv[1]};
    const auto path = cocosthespire::SaveFilePath();
    Check(fs::u8path(path).parent_path() == directory.path,
          "save would escape CTS_SAVE_DIR");
    CheckShop(path);
    CheckEventChoices(path);
    CheckEventWin(path, EventId::T23);
    CheckEventWin(path, EventId::T06);
    CheckCheckpointStatistics(path);
    CheckTerminalArchive(path);
    CheckRunHistory(path);
    CheckAbandonedHistory(path);
    std::cout
        << "[PASS] solo shop/event rollback, legacy/stable saves, and local run history\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
