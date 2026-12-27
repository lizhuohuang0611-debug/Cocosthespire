#include "Common/RunHistory.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>

#if defined(_WIN32)
#include <Windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "Common/AdventureSave.h"

namespace {

namespace fs = std::filesystem;
using cts::battle::BattleOutcome;
using cts::content::DecodeRunStatistics;
using cts::content::EncodeRunStatistics;
using cts::content::IsTerminalRun;
using cts::content::kMaxStatisticsBytes;
using cts::content::RunStatistics;

constexpr std::string_view kHistoryMagic = "CTSHIST1";
constexpr std::uint32_t kMaxEntries = 100;
std::mutex pendingMutex;

struct Record {
  RunStatistics statistics;
  std::string bytes;
};
using History = std::vector<Record>;

struct HistoryFile {
  const char* name;
  bool abandoned;
  std::mutex mutex{};
  History pending{};  // 先进先出，上限为 kMaxEntries，由 pendingMutex 保护。
};

// 旧版只要遇到未知记录就拒绝整个原文件。
HistoryFile completedHistory{"cts_run_history.dat", false};
HistoryFile abandonedHistory{"cts_abandoned_history.dat", true};

HistoryFile& FileFor(const RunStatistics& statistics) {
  return statistics.abandoned ? abandonedHistory : completedHistory;
}

// 锁定独立且稳定的锁文件，数据文件每次写入都会更换 inode。
// 其他进程可能已打开锁文件，因此始终保留它。
class HistoryWriteLock {
 public:
  explicit HistoryWriteLock(const fs::path& history) {
    auto path = history;
    path += ".lock";
#if defined(_WIN32)
    handle_ = CreateFileW(
        path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle_ != INVALID_HANDLE_VALUE) {
      BY_HANDLE_FILE_INFORMATION info{};
      if (!GetFileInformationByHandle(handle_, &info) ||
          (info.dwFileAttributes &
           (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
        CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
      }
    }
#else
    fd_ = open(path.c_str(),
               O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
    struct stat info{};
    if (fd_ >= 0 && (fstat(fd_, &info) != 0 || !S_ISREG(info.st_mode) ||
                     flock(fd_, LOCK_EX | LOCK_NB) != 0)) {
      close(fd_);
      fd_ = -1;
    }
#endif
  }

  ~HistoryWriteLock() {
#if defined(_WIN32)
    if (*this) CloseHandle(handle_);
#else
    if (*this) close(fd_);
#endif
  }

  explicit operator bool() const {
#if defined(_WIN32)
    return handle_ != INVALID_HANDLE_VALUE;
#else
    return fd_ >= 0;
#endif
  }

  HistoryWriteLock(const HistoryWriteLock&) = delete;
  HistoryWriteLock& operator=(const HistoryWriteLock&) = delete;

 private:
#if defined(_WIN32)
  HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
  int fd_ = -1;
#endif
};

fs::path HistoryPath(const HistoryFile& file) {
  const auto save = cocosthespire::SaveFilePath();
  if (save.empty()) return {};
  return fs::u8path(save).replace_filename(file.name);
}

bool IsEligible(const RunStatistics& statistics) {
  return !statistics.id.empty() && !statistics.assisted && !statistics.active &&
         IsTerminalRun(statistics) &&
         (statistics.abandoned
              ? !statistics.outcome
              : statistics.outcome == BattleOutcome::Victory ||
                    statistics.outcome == BattleOutcome::Defeat);
}

std::optional<std::uint32_t> ReadU32(std::istream& in) {
  char bytes[4];
  if (!in.read(bytes, sizeof(bytes))) return std::nullopt;
  std::uint32_t number = 0;
  for (unsigned i = 0; i < sizeof(bytes); ++i) {
    number |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i]))
              << (8 * i);
  }
  return number;
}

void WriteU32(std::ostream& out, std::uint32_t number) {
  char bytes[4];
  for (unsigned i = 0; i < sizeof(bytes); ++i) {
    bytes[i] = static_cast<char>((number >> (i * 8)) & 0xffu);
  }
  out.write(bytes, sizeof(bytes));
}

// 文件缺失视为空历史，其他读取错误均阻止替换。
std::optional<History> ReadHistory(const fs::path& path,
                                   const HistoryFile& file) {
  std::error_code error;
  const auto status = fs::symlink_status(path, error);
  if (status.type() == fs::file_type::not_found &&
      (!error || error == std::errc::no_such_file_or_directory))
    return History{};
  if (error || !fs::is_regular_file(status)) return std::nullopt;

  std::ifstream in(path, std::ios::binary);
  char header[kHistoryMagic.size()];
  if (!in.read(header, sizeof(header)) ||
      std::string_view(header, sizeof(header)) != kHistoryMagic) {
    return std::nullopt;
  }
  const auto count = ReadU32(in);
  if (!count || *count > kMaxEntries) return std::nullopt;

  History history;
  history.reserve(*count);
  std::unordered_set<std::string> ids;
  for (std::uint32_t i = 0; i < *count; ++i) {
    const auto size = ReadU32(in);
    if (!size || *size == 0 || *size > kMaxStatisticsBytes) return std::nullopt;
    std::string bytes(*size, '\0');
    if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
      return std::nullopt;
    auto statistics = DecodeRunStatistics(bytes);
    if (!statistics || !IsEligible(*statistics) ||
        statistics->abandoned != file.abandoned ||
        !ids.insert(statistics->id).second) {
      return std::nullopt;
    }
    history.push_back({std::move(*statistics), std::move(bytes)});
  }
  if (in.peek() != std::char_traits<char>::eof() || !in.eof() || in.bad())
    return std::nullopt;
  return history;
}

bool WriteHistory(const fs::path& path, const History& history) {
  std::error_code error;
  std::random_device random;
  auto temporaryDirectory = path;
  temporaryDirectory +=
      ".tmp-" + std::to_string(random()) + "-" + std::to_string(random());
  const auto temp = temporaryDirectory / "history";
  if (!fs::create_directory(temporaryDirectory, error)) return false;
  struct Cleanup {
    const fs::path& directory;
    const fs::path& file;
    ~Cleanup() {
      std::error_code ignored;
      fs::remove(file, ignored);
      fs::remove(directory, ignored);
    }
  } cleanup{temporaryDirectory, temp};

  std::ofstream out(temp, std::ios::binary);
  if (!out) return false;
  out.write(kHistoryMagic.data(),
            static_cast<std::streamsize>(kHistoryMagic.size()));
  WriteU32(out, static_cast<std::uint32_t>(history.size()));
  for (const auto& record : history) {
    WriteU32(out, static_cast<std::uint32_t>(record.bytes.size()));
    out.write(record.bytes.data(),
              static_cast<std::streamsize>(record.bytes.size()));
  }
  out.close();
  if (!out) return false;
#if defined(_WIN32)
  return MoveFileExW(temp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
  fs::rename(temp, path, error);
  return !error;
#endif
}

std::string WithoutReplayReferences(const RunStatistics& statistics) {
  using Encoding = cts::content::RunStatisticsEncoding;
  if (!statistics.abandoned)
    return EncodeRunStatistics(statistics, Encoding::OnlineProjection);

  // 放弃记录只保存在本地，比较前排除回放引用。空编码不足以证明两条记录相同。
  auto copy = statistics;
  for (auto& fight : copy.fights) fight.replayAttempt = 0;
  return EncodeRunStatistics(copy);
}

// 仅在统计完全一致时导入本地引用。文件内保留首次结果及每场战斗的首个非零引用。
bool MergeReplayReferences(Record& existing, const Record& incoming,
                           bool& changed) {
  if (existing.bytes == incoming.bytes) return true;
  if (existing.statistics.abandoned != incoming.statistics.abandoned ||
      existing.statistics.fights.size() != incoming.statistics.fights.size())
    return true;
  const auto signature = WithoutReplayReferences(existing.statistics);
  if (signature.empty() ||
      signature != WithoutReplayReferences(incoming.statistics))
    return true;

  std::optional<RunStatistics> merged;
  for (std::size_t i = 0; i < existing.statistics.fights.size(); ++i) {
    const auto local = incoming.statistics.fights[i].replayAttempt;
    if (existing.statistics.fights[i].replayAttempt || !local) continue;
    if (!merged) merged.emplace(existing.statistics);
    merged->fights[i].replayAttempt = local;
  }
  if (!merged) return true;
  auto bytes = EncodeRunStatistics(*merged);
  if (bytes.empty()) return false;
  existing = {std::move(*merged), std::move(bytes)};
  changed = true;
  return true;
}

std::optional<Record> PrepareRecord(const RunStatistics& statistics) {
  if (!IsEligible(statistics)) return std::nullopt;
  auto bytes = EncodeRunStatistics(statistics);
  if (bytes.empty() || bytes.size() > kMaxStatisticsBytes) return std::nullopt;
  return Record{statistics, std::move(bytes)};
}

// 直接写入和重试共用读取、合并与替换流程。
bool StoreRecords(HistoryFile& file, const Record* first, const Record* last) {
  const auto path = HistoryPath(file);
  if (path.empty()) return false;
  const std::unique_lock<std::mutex> lock(file.mutex, std::try_to_lock);
  if (!lock) return false;
  std::error_code error;
  if (const auto parent = path.parent_path(); !parent.empty()) {
    fs::create_directories(parent, error);
    if (error) return false;
  }
  const HistoryWriteLock writeLock(path);
  if (!writeLock) return false;

  auto history = ReadHistory(path, file);
  if (!history) return false;
  bool changed = false;
  for (auto incoming = first; incoming != last; ++incoming) {
    const auto existing = std::find_if(
        history->begin(), history->end(), [&](const Record& record) {
          return record.statistics.id == incoming->statistics.id;
        });
    if (existing != history->end()) {
      if (!MergeReplayReferences(*existing, *incoming, changed)) return false;
    } else {
      history->insert(history->begin(), *incoming);
      changed = true;
    }
  }
  // 淘汰旧结果前，先将所有传入编号与已有历史比对。
  if (history->size() > kMaxEntries) history->resize(kMaxEntries);
  return !changed || WriteHistory(path, *history);
}

// 调用时持有 pendingMutex。失败后只保留对应文件的待写批次。
bool FlushPendingHistory(HistoryFile& file) noexcept {
  auto& pending = file.pending;
  if (pending.empty()) return true;
  try {
    if (!StoreRecords(file, pending.data(), pending.data() + pending.size()))
      return false;
    pending.clear();
    return true;
  } catch (...) {
    return false;
  }
}

bool FlushPendingHistory() noexcept {
  const bool completed = FlushPendingHistory(completedHistory);
  const bool abandoned = FlushPendingHistory(abandonedHistory);
  return completed && abandoned;
}

History LoadHistoryFile(HistoryFile& file) {
  try {
    const auto path = HistoryPath(file);
    if (path.empty()) return {};
    const std::lock_guard<std::mutex> lock(file.mutex);
    // 文件采用原子替换，读取方无需持有写入方的锁。
    auto history = ReadHistory(path, file);
    if (history) return std::move(*history);
  } catch (const std::exception&) {
  }
  return {};
}

}  // namespace

namespace cocosthespire {

std::vector<RunStatistics> LoadRunHistory() {
  try {
    auto completed = LoadHistoryFile(completedHistory);
    auto abandoned = LoadHistoryFile(abandonedHistory);
    std::unordered_set<std::string> completedIds;
    if (!abandoned.empty()) {
      for (const auto& record : completed)
        completedIds.insert(record.statistics.id);
    }

    std::vector<RunStatistics> results;
    results.reserve((std::min)(static_cast<std::size_t>(kMaxEntries),
                               completed.size() + abandoned.size()));
    auto outcome = completed.begin();
    auto quit = abandoned.begin();
    while (results.size() < kMaxEntries) {
      // 两个文件出现相同局号时优先保留实际胜负。
      while (quit != abandoned.end() && completedIds.count(quit->statistics.id))
        ++quit;
      if (outcome == completed.end() && quit == abandoned.end()) break;
      // 各文件内部保留记录顺序。旧记录只有开始时间，跨文件合并时用它比较下一条结果。
      if (quit == abandoned.end() ||
          (outcome != completed.end() &&
           outcome->statistics.startedAt >= quit->statistics.startedAt)) {
        results.push_back(std::move((outcome++)->statistics));
      } else {
        results.push_back(std::move((quit++)->statistics));
      }
    }
    return results;
  } catch (const std::exception&) {
    return {};
  }
}

bool StoreRunHistory(const RunStatistics& statistics) {
  try {
    const auto record = PrepareRecord(statistics);
    return record && StoreRecords(FileFor(statistics), &*record, &*record + 1);
  } catch (const std::exception&) {
    return false;
  }
}

bool ArchiveTerminalRun(const RunStatistics& statistics) noexcept {
  try {
    auto record = PrepareRecord(statistics);
    if (!record) return true;

    const std::lock_guard<std::mutex> lock(pendingMutex);
    auto& file = FileFor(statistics);
    auto& pending = file.pending;
    const auto existing =
        std::find_if(pending.begin(), pending.end(), [&](const Record& entry) {
          return entry.statistics.id == statistics.id;
        });
    if (existing != pending.end()) {
      bool changed = false;
      if (!MergeReplayReferences(*existing, *record, changed)) return false;
    } else {
      pending.push_back(std::move(*record));
      if (pending.size() > kMaxEntries) pending.erase(pending.begin());
    }
    // 先入队再读写，读取、加锁或替换失败后均可重试。
    // 两个文件都重试，本次请求只取目标文件的状态。
    const bool saved = FlushPendingHistory(file);
    (void)FlushPendingHistory(file.abandoned ? completedHistory
                                             : abandonedHistory);
    return saved;
  } catch (...) {
    return false;
  }
}

bool RetryPendingRunHistory() noexcept {
  try {
    const std::lock_guard<std::mutex> lock(pendingMutex);
    return FlushPendingHistory();
  } catch (...) {
    return false;
  }
}

bool HasPendingRunHistory() noexcept {
  try {
    const std::lock_guard<std::mutex> lock(pendingMutex);
    return !completedHistory.pending.empty() ||
           !abandonedHistory.pending.empty();
  } catch (...) {
    return true;
  }
}

}  // namespace cocosthespire
