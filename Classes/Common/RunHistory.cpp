/***************************************************************************
  文件名称：RunHistory.cpp
  功    能：实现读取并归档整局战报，重试未写入的结果。
  调用关系：GameSession、OnlineGame、RunRecap 引用本文件的实现，
            主要使用 AdventureSave 中的声明。
  说    明：对应 RunHistory.h 的接口，文件内辅助逻辑服务于读取并归档整局战报，重试未写入的结果。
 ***************************************************************************/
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

/***************************************************************************
  类型名称：Record
  功    能：保存记录相关的统计、字节。
  说    明：包含 statistics、bytes 字段。
 ***************************************************************************/
struct Record {
  RunStatistics statistics;
  std::string bytes;
};
/***************************************************************************
  类型名称：History
  功    能：为历史定义类型别名。
  说    明：对应 std::vector<Record>，用于应用公共层中的历史。
 ***************************************************************************/
using History = std::vector<Record>;

/***************************************************************************
  类型名称：HistoryFile
  功    能：保存历史文件相关的已放弃、mutex、待处理。
  说    明：包含 abandoned、mutex、pending 字段。
 ***************************************************************************/
struct HistoryFile {
  const char* name;
  bool abandoned;
  std::mutex mutex{};
  History pending{};  // 先进先出，上限为 kMaxEntries，由 pendingMutex 保护。
};

// 旧版只要遇到未知记录就拒绝整个原文件。
HistoryFile completedHistory{"cts_run_history.dat", false};
HistoryFile abandonedHistory{"cts_abandoned_history.dat", true};

/***************************************************************************
  函数名称：FileFor
  功    能：取得文件对应。
  输入参数：statistics：本局统计信息。
  返 回 值：历史文件的引用。
  说    明：用于应用公共层中的读取并归档整局战报，重试未写入的结果。
 ***************************************************************************/
HistoryFile& FileFor(const RunStatistics& statistics) {
  return statistics.abandoned ? abandonedHistory : completedHistory;
}

// 锁定独立且稳定的锁文件，数据文件每次写入都会更换 inode。
// 其他进程可能已打开锁文件，因此始终保留它。
/***************************************************************************
  类型名称：HistoryWriteLock
  功    能：保护本机战报写入期间的文件访问。
  说    明：构造时申请锁，析构时释放平台句柄或文件描述符。
 ***************************************************************************/
class HistoryWriteLock {
 public:
  /***************************************************************************
    函数名称：HistoryWriteLock
    功    能：初始化 HistoryWriteLock 对象，接收历史。
    输入参数：history：历史。
    返 回 值：无。
    说    明：处理过程中调用 CreateFileW、GetFileInformationByHandle、CloseHandle。
   ***************************************************************************/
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

  /***************************************************************************
    函数名称：~HistoryWriteLock
    功    能：结束 HistoryWriteLock 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CloseHandle、close。
   ***************************************************************************/
  ~HistoryWriteLock() {
#if defined(_WIN32)
    if (*this) CloseHandle(handle_);
#else
    if (*this) close(fd_);
#endif
  }

  /***************************************************************************
    函数名称：operator bool
    功    能：检查是否已取得文件锁。
    输入参数：无。
    返 回 值：持有有效锁时为 true，否则为 false。
    说    明：Windows 检查句柄，其他平台检查文件描述符。
   ***************************************************************************/
  explicit operator bool() const {
#if defined(_WIN32)
    return handle_ != INVALID_HANDLE_VALUE;
#else
    return fd_ >= 0;
#endif
  }

  /***************************************************************************
    函数名称：HistoryWriteLock
    功    能：禁止复制构造 HistoryWriteLock 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  HistoryWriteLock(const HistoryWriteLock&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 HistoryWriteLock 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  HistoryWriteLock& operator=(const HistoryWriteLock&) = delete;

 private:
#if defined(_WIN32)
  HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
  int fd_ = -1;
#endif
};

/***************************************************************************
  函数名称：HistoryPath
  功    能：取得历史路径。
  输入参数：file：文件路径。
  返 回 值：fs路径。
  说    明：处理过程中调用 cocosthespire::SaveFilePath、fs::u8path。
 ***************************************************************************/
fs::path HistoryPath(const HistoryFile& file) {
  const auto save = cocosthespire::SaveFilePath();
  if (save.empty()) return {};
  return fs::u8path(save).replace_filename(file.name);
}

/***************************************************************************
  函数名称：IsEligible
  功    能：判断是否符合条件。
  输入参数：statistics：本局统计信息。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 IsTerminalRun。
 ***************************************************************************/
bool IsEligible(const RunStatistics& statistics) {
  return !statistics.id.empty() && !statistics.assisted && !statistics.active &&
         IsTerminalRun(statistics) &&
         (statistics.abandoned
              ? !statistics.outcome
              : statistics.outcome == BattleOutcome::Victory ||
                    statistics.outcome == BattleOutcome::Defeat);
}

/***************************************************************************
  函数名称：ReadU32
  功    能：读取U32。
  输入参数：in：中的。
  返 回 值：32 位无符号整数，未取得结果时为空。
  说    明：处理过程中调用 in.read。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：WriteU32
  功    能：写入U32。
  输入参数：out：接收ostream的输出位置，通过引用传入；number：池内编号。
  返 回 值：无。
  说    明：处理过程中调用 out.write。
 ***************************************************************************/
void WriteU32(std::ostream& out, std::uint32_t number) {
  char bytes[4];
  for (unsigned i = 0; i < sizeof(bytes); ++i) {
    bytes[i] = static_cast<char>((number >> (i * 8)) & 0xffu);
  }
  out.write(bytes, sizeof(bytes));
}

// 文件缺失视为空历史，其他读取错误均阻止替换。
/***************************************************************************
  函数名称：ReadHistory
  功    能：计算可选历史中的读取历史。
  输入参数：path：目标文件路径；file：文件路径。
  返 回 值：历史，未取得结果时为空。
  说    明：处理过程中调用 fs::symlink_status、status.type、fs::is_regular_file。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：WriteHistory
  功    能：计算标志中的写入历史。
  输入参数：path：目标文件路径；history：历史。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 random、fs::create_directory、out.write。
 ***************************************************************************/
bool WriteHistory(const fs::path& path, const History& history) {
  std::error_code error;
  std::random_device random;
  auto temporaryDirectory = path;
  temporaryDirectory +=
      ".tmp-" + std::to_string(random()) + "-" + std::to_string(random());
  const auto temp = temporaryDirectory / "history";
  if (!fs::create_directory(temporaryDirectory, error)) return false;
  /***************************************************************************
    类型名称：Cleanup
    功    能：标识清理这一分支。
    说    明：通过类型区分不同的处理路径。
   ***************************************************************************/
  struct Cleanup {
    const fs::path& directory;
    const fs::path& file;
    /***************************************************************************
      函数名称：~Cleanup
      功    能：结束 Cleanup 对象的生命周期。
      输入参数：无。
      返 回 值：无。
      说    明：处理过程中调用 fs::remove。
     ***************************************************************************/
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

/***************************************************************************
  函数名称：WithoutReplayReferences
  功    能：取得缺少回放引用。
  输入参数：statistics：本局统计信息。
  返 回 值：缺少回放引用对应的文本。
  说    明：处理过程中调用 EncodeRunStatistics。
 ***************************************************************************/
std::string WithoutReplayReferences(const RunStatistics& statistics) {
  /***************************************************************************
    类型名称：Encoding
    功    能：为编码定义类型别名。
    说    明：对应 cts::content::RunStatisticsEncoding，用于应用公共层中的编码。
   ***************************************************************************/
  using Encoding = cts::content::RunStatisticsEncoding;
  if (!statistics.abandoned)
    return EncodeRunStatistics(statistics, Encoding::OnlineProjection);

  // 放弃记录只保存在本地，比较前排除回放引用。空编码不足以证明两条记录相同。
  auto copy = statistics;
  for (auto& fight : copy.fights) fight.replayAttempt = 0;
  return EncodeRunStatistics(copy);
}

// 仅在统计完全一致时导入本地引用。文件内保留首次结果及每场战斗的首个非零引用。
/***************************************************************************
  函数名称：MergeReplayReferences
  功    能：合并回放引用。
  输入参数：existing：记录参数；incoming：入站；changed：是否变化。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 WithoutReplayReferences、merged.emplace、EncodeRunStatistics。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：PrepareRecord
  功    能：计算可选记录中的准备记录。
  输入参数：statistics：本局统计信息。
  返 回 值：记录，未取得结果时为空。
  说    明：处理过程中调用 IsEligible、EncodeRunStatistics。
 ***************************************************************************/
std::optional<Record> PrepareRecord(const RunStatistics& statistics) {
  if (!IsEligible(statistics)) return std::nullopt;
  auto bytes = EncodeRunStatistics(statistics);
  if (bytes.empty() || bytes.size() > kMaxStatisticsBytes) return std::nullopt;
  return Record{statistics, std::move(bytes)};
}

// 直接写入和重试共用读取、合并与替换流程。
/***************************************************************************
  函数名称：StoreRecords
  功    能：保存记录。
  输入参数：file：文件路径；first：首个条目；last：上一次。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 HistoryPath、path.parent_path、fs::create_directories。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：FlushPendingHistory
  功    能：刷新待处理历史。
  输入参数：file：文件路径。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 StoreRecords。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：FlushPendingHistory
  功    能：刷新待处理历史。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 FlushPendingHistory。
 ***************************************************************************/
bool FlushPendingHistory() noexcept {
  const bool completed = FlushPendingHistory(completedHistory);
  const bool abandoned = FlushPendingHistory(abandonedHistory);
  return completed && abandoned;
}

/***************************************************************************
  函数名称：LoadHistoryFile
  功    能：读取历史文件。
  输入参数：file：文件路径。
  返 回 值：历史。
  说    明：处理过程中调用 HistoryPath、ReadHistory。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：LoadRunHistory
  功    能：加载本机历史战报。
  输入参数：无。
  返 回 值：最多一百条归并后的记录。
  说    明：跳过不可读文件，同一局优先保留胜负记录。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：StoreRunHistory
  功    能：写入终局战报。
  输入参数：statistics：本局统计信息。
  返 回 值：写入成功时为 true，否则为 false。
  说    明：重复局号只补齐同一结果的回放引用，失败时不入队。
 ***************************************************************************/
bool StoreRunHistory(const RunStatistics& statistics) {
  try {
    const auto record = PrepareRecord(statistics);
    return record && StoreRecords(FileFor(statistics), &*record, &*record + 1);
  } catch (const std::exception&) {
    return false;
  }
}

/***************************************************************************
  函数名称：ArchiveTerminalRun
  功    能：归档完成或放弃的冒险。
  输入参数：statistics：本局统计信息。
  返 回 值：已记录、已存在或无需记录时为 true。
  说    明：写入失败时按文件保留待重试结果。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：RetryPendingRunHistory
  功    能：尝试写入所有待归档的战报。
  输入参数：无。
  返 回 值：全部待处理队列清空时为 true。
  说    明：仅处理进程内尚未完成的归档。
 ***************************************************************************/
bool RetryPendingRunHistory() noexcept {
  try {
    const std::lock_guard<std::mutex> lock(pendingMutex);
    return FlushPendingHistory();
  } catch (...) {
    return false;
  }
}

/***************************************************************************
  函数名称：HasPendingRunHistory
  功    能：检查是否存在待处理执行历史。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于应用公共层中的读取并归档整局战报，重试未写入的结果。
 ***************************************************************************/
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
