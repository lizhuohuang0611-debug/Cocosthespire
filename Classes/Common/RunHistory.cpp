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
using cts::content::kMaxStatisticsBytes;
using cts::content::RunStatistics;

constexpr std::string_view kHistoryMagic = "CTSHIST1";
constexpr std::uint32_t kMaxEntries = 100;
std::mutex historyMutex;
std::mutex pendingMutex;

struct Record
{
    RunStatistics statistics;
    std::string bytes;
};
using History = std::vector<Record>;
History pendingHistory; // FIFO, bounded by kMaxEntries; protected by pendingMutex.

// Hold a stable sidecar, not the data file whose inode is replaced on each write.
// Never unlink the sidecar: another process may already have opened it.
class HistoryWriteLock
{
public:
    explicit HistoryWriteLock(const fs::path& history)
    {
        auto path = history;
        path += ".lock";
#if defined(_WIN32)
        handle_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle_ != INVALID_HANDLE_VALUE)
        {
            BY_HANDLE_FILE_INFORMATION info{};
            if (!GetFileInformationByHandle(handle_, &info) ||
                (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)))
            {
                CloseHandle(handle_);
                handle_ = INVALID_HANDLE_VALUE;
            }
        }
#else
        fd_ = open(path.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
        struct stat info{};
        if (fd_ >= 0 && (fstat(fd_, &info) != 0 || !S_ISREG(info.st_mode) || flock(fd_, LOCK_EX | LOCK_NB) != 0))
        {
            close(fd_);
            fd_ = -1;
        }
#endif
    }

    ~HistoryWriteLock()
    {
#if defined(_WIN32)
        if (*this) CloseHandle(handle_);
#else
        if (*this) close(fd_);
#endif
    }

    explicit operator bool() const
    {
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

fs::path HistoryPath()
{
    const auto save = cocosthespire::SaveFilePath();
    if (save.empty()) return {};
    return fs::u8path(save).replace_filename("cts_run_history.dat");
}

bool IsEligible(const RunStatistics& statistics)
{
    return !statistics.id.empty() && !statistics.assisted && !statistics.active &&
           (statistics.outcome == BattleOutcome::Victory || statistics.outcome == BattleOutcome::Defeat);
}

std::optional<std::uint32_t> ReadU32(std::istream& in)
{
    char bytes[4];
    if (!in.read(bytes, sizeof(bytes))) return std::nullopt;
    std::uint32_t number = 0;
    for (unsigned i = 0; i < sizeof(bytes); ++i)
    {
        number |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i])) << (8 * i);
    }
    return number;
}

void WriteU32(std::ostream& out, std::uint32_t number)
{
    char bytes[4];
    for (unsigned i = 0; i < sizeof(bytes); ++i)
    {
        bytes[i] = static_cast<char>((number >> (i * 8)) & 0xffu);
    }
    out.write(bytes, sizeof(bytes));
}

// An absent file is a valid empty history. Any other read failure prevents replacement.
std::optional<History> ReadHistory(const fs::path& path)
{
    std::error_code error;
    const auto status = fs::symlink_status(path, error);
    if (status.type() == fs::file_type::not_found &&
        (!error || error == std::errc::no_such_file_or_directory)) return History{};
    if (error || !fs::is_regular_file(status)) return std::nullopt;

    std::ifstream in(path, std::ios::binary);
    char header[kHistoryMagic.size()];
    if (!in.read(header, sizeof(header)) || std::string_view(header, sizeof(header)) != kHistoryMagic)
    {
        return std::nullopt;
    }
    const auto count = ReadU32(in);
    if (!count || *count > kMaxEntries) return std::nullopt;

    History history;
    history.reserve(*count);
    std::unordered_set<std::string> ids;
    for (std::uint32_t i = 0; i < *count; ++i)
    {
        const auto size = ReadU32(in);
        if (!size || *size == 0 || *size > kMaxStatisticsBytes) return std::nullopt;
        std::string bytes(*size, '\0');
        if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) return std::nullopt;
        auto statistics = DecodeRunStatistics(bytes);
        if (!statistics || !IsEligible(*statistics) || !ids.insert(statistics->id).second)
        {
            return std::nullopt;
        }
        history.push_back({std::move(*statistics), std::move(bytes)});
    }
    if (in.peek() != std::char_traits<char>::eof() || !in.eof() || in.bad()) return std::nullopt;
    return history;
}

bool WriteHistory(const fs::path& path, const History& history)
{
    std::error_code error;
    std::random_device random;
    auto temporaryDirectory = path;
    temporaryDirectory += ".tmp-" + std::to_string(random()) + "-" + std::to_string(random());
    const auto temp = temporaryDirectory / "history";
    if (!fs::create_directory(temporaryDirectory, error)) return false;
    struct Cleanup
    {
        const fs::path& directory;
        const fs::path& file;
        ~Cleanup()
        {
            std::error_code ignored;
            fs::remove(file, ignored);
            fs::remove(directory, ignored);
        }
    } cleanup{temporaryDirectory, temp};

    std::ofstream out(temp, std::ios::binary);
    if (!out) return false;
    out.write(kHistoryMagic.data(), static_cast<std::streamsize>(kHistoryMagic.size()));
    WriteU32(out, static_cast<std::uint32_t>(history.size()));
    for (const auto& record : history)
    {
        WriteU32(out, static_cast<std::uint32_t>(record.bytes.size()));
        out.write(record.bytes.data(), static_cast<std::streamsize>(record.bytes.size()));
    }
    out.close();
    if (!out) return false;
#if defined(_WIN32)
    return MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    fs::rename(temp, path, error);
    return !error;
#endif
}

// The public projection must match exactly before importing any local references.
// The first result and the first nonzero reference for each fight always win.
bool MergeReplayReferences(Record& existing, const Record& incoming, bool& changed)
{
    if (existing.bytes == incoming.bytes) return true;
    using Encoding = cts::content::RunStatisticsEncoding;
    if (EncodeRunStatistics(existing.statistics, Encoding::OnlineProjection) !=
        EncodeRunStatistics(incoming.statistics, Encoding::OnlineProjection)) return true;

    std::optional<RunStatistics> merged;
    for (std::size_t i = 0; i < existing.statistics.fights.size(); ++i)
    {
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

std::optional<Record> PrepareRecord(const RunStatistics& statistics)
{
    if (!IsEligible(statistics)) return std::nullopt;
    auto bytes = EncodeRunStatistics(statistics);
    if (bytes.empty() || bytes.size() > kMaxStatisticsBytes) return std::nullopt;
    return Record{statistics, std::move(bytes)};
}

// Both direct writes and pending retries use the same read/merge/replace transaction.
bool StoreRecords(const Record* first, const Record* last)
{
    const auto path = HistoryPath();
    if (path.empty()) return false;
    const std::unique_lock<std::mutex> lock(historyMutex, std::try_to_lock);
    if (!lock) return false;
    std::error_code error;
    if (const auto parent = path.parent_path(); !parent.empty())
    {
        fs::create_directories(parent, error);
        if (error) return false;
    }
    const HistoryWriteLock writeLock(path);
    if (!writeLock) return false;

    auto history = ReadHistory(path);
    if (!history) return false;
    bool changed = false;
    for (auto incoming = first; incoming != last; ++incoming)
    {
        const auto existing = std::find_if(history->begin(), history->end(), [&](const Record& record) {
            return record.statistics.id == incoming->statistics.id;
        });
        if (existing != history->end())
        {
            if (!MergeReplayReferences(*existing, *incoming, changed)) return false;
        }
        else
        {
            history->insert(history->begin(), *incoming);
            changed = true;
        }
    }
    // Compare all incoming ids with existing history before evicting older results.
    if (history->size() > kMaxEntries) history->resize(kMaxEntries);
    return !changed || WriteHistory(path, *history);
}

// Called with pendingMutex held. On any failure leave the entire batch intact.
bool FlushPendingHistory()
{
    if (pendingHistory.empty()) return true;
    if (!StoreRecords(pendingHistory.data(), pendingHistory.data() + pendingHistory.size())) return false;
    pendingHistory.clear();
    return true;
}

} // namespace

namespace cocosthespire {

std::vector<RunStatistics> LoadRunHistory()
{
    try
    {
        const auto path = HistoryPath();
        if (path.empty()) return {};
        const std::lock_guard<std::mutex> lock(historyMutex);
        auto history = ReadHistory(path);
        if (!history) return {};
        std::vector<RunStatistics> results;
        results.reserve(history->size());
        for (auto& record : *history) results.push_back(std::move(record.statistics));
        return results;
    }
    catch (const std::exception&)
    {
        return {};
    }
}

bool StoreRunHistory(const RunStatistics& statistics)
{
    try
    {
        const auto record = PrepareRecord(statistics);
        return record && StoreRecords(&*record, &*record + 1);
    }
    catch (const std::exception&)
    {
        return false;
    }
}

bool ArchiveTerminalRun(const RunStatistics& statistics) noexcept
{
    try
    {
        auto record = PrepareRecord(statistics);
        if (!record) return true;

        const std::lock_guard<std::mutex> lock(pendingMutex);
        const auto existing = std::find_if(pendingHistory.begin(), pendingHistory.end(), [&](const Record& entry) {
            return entry.statistics.id == statistics.id;
        });
        if (existing != pendingHistory.end())
        {
            bool changed = false;
            if (!MergeReplayReferences(*existing, *record, changed)) return false;
        }
        else
        {
            pendingHistory.push_back(std::move(*record));
            if (pendingHistory.size() > kMaxEntries) pendingHistory.erase(pendingHistory.begin());
        }
        // Queue before I/O so read, lock, and replacement failures all leave the result retryable.
        return FlushPendingHistory();
    }
    catch (...)
    {
        return false;
    }
}

bool RetryPendingRunHistory() noexcept
{
    try
    {
        const std::lock_guard<std::mutex> lock(pendingMutex);
        return FlushPendingHistory();
    }
    catch (...)
    {
        return false;
    }
}

bool HasPendingRunHistory() noexcept
{
    try
    {
        const std::lock_guard<std::mutex> lock(pendingMutex);
        return !pendingHistory.empty();
    }
    catch (...)
    {
        return true;
    }
}

} // namespace cocosthespire
