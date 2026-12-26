#include "Common/RunHistory.h"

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

struct Record
{
    RunStatistics statistics;
    std::string bytes;
};
using History = std::vector<Record>;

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
    if (const auto parent = path.parent_path(); !parent.empty())
    {
        fs::create_directories(parent, error);
        if (error) return false;
    }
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
    if (!IsEligible(statistics)) return false;
    try
    {
        const auto path = HistoryPath();
        if (path.empty()) return false;
        auto bytes = EncodeRunStatistics(statistics);
        if (bytes.empty() || bytes.size() > kMaxStatisticsBytes) return false;

        const std::lock_guard<std::mutex> lock(historyMutex);
        auto history = ReadHistory(path);
        if (!history) return false;
        for (auto& record : *history)
        {
            if (record.statistics.id != statistics.id) continue;
            // A same-machine guest can save the public record before the host. Add only
            // missing local references if both histories describe the exact same result.
            using Encoding = cts::content::RunStatisticsEncoding;
            if (EncodeRunStatistics(record.statistics, Encoding::OnlineProjection) !=
                EncodeRunStatistics(statistics, Encoding::OnlineProjection)) return true;
            bool changed = false;
            for (std::size_t i = 0; i < record.statistics.fights.size(); ++i)
            {
                auto& key = record.statistics.fights[i].replayAttempt;
                const auto local = statistics.fights[i].replayAttempt;
                if (!key && local)
                {
                    key = local;
                    changed = true;
                }
            }
            if (!changed) return true;
            record.bytes = EncodeRunStatistics(record.statistics);
            return !record.bytes.empty() && WriteHistory(path, *history);
        }
        if (history->size() == kMaxEntries) history->pop_back();
        history->insert(history->begin(), {statistics, std::move(bytes)});
        return WriteHistory(path, *history);
    }
    catch (const std::exception&)
    {
        return false;
    }
}

} // namespace cocosthespire
