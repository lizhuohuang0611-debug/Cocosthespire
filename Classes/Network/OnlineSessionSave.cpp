#include "Network/OnlineSessionSave.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#include "Network/ReconnectCredential.h"
#include "Protocol/Codec.h"

#if defined(_WIN32)
#include <windows.h>
#endif

namespace cts::network
{

namespace
{

constexpr char kHostMagic[8] = {'C', 'T', 'S', 'M', 'H', 'S', 'T', '1'};
constexpr char kGuestMagic[8] = {'C', 'T', 'S', 'M', 'G', 'S', 'T', '1'};
constexpr std::size_t kFileHeaderBytes = 8 + 4 + 4 + 4 + 4;
constexpr std::size_t kMaxSaveFileBytes = 8u * 1024u * 1024u;
constexpr std::uint32_t kMaxSaveStringBytes = 512;
constexpr std::uint32_t kMaxSeats = 8;
constexpr std::uint32_t kMaxVisitedNodes = 4096;
constexpr std::size_t kMaxCheckpointBytes = 4u * 1024u * 1024u;
constexpr const char* kHostFileName = "cts_multi_host.dat";
constexpr const char* kGuestFileName = "cts_multi_guest.dat";

class SaveWriter
{
public:
    void U8(std::uint8_t value)
    {
        bytes_.push_back(value);
    }

    void U16(std::uint16_t value)
    {
        for (int i = 0; i < 2; ++i)
        {
            bytes_.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
        }
    }

    void U32(std::uint32_t value)
    {
        for (int i = 0; i < 4; ++i)
        {
            bytes_.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
        }
    }

    void U64(std::uint64_t value)
    {
        for (int i = 0; i < 8; ++i)
        {
            bytes_.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
        }
    }

    void Bool(bool value)
    {
        U8(value ? 1 : 0);
    }

    void Text(const std::string& text)
    {
        U32(static_cast<std::uint32_t>(text.size()));
        Raw(reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    }

    void Raw(const std::uint8_t* data, std::size_t size)
    {
        bytes_.insert(bytes_.end(), data, data + size);
    }

    void Bytes(const std::vector<std::uint8_t>& data)
    {
        U32(static_cast<std::uint32_t>(data.size()));
        Raw(data.data(), data.size());
    }

    std::vector<std::uint8_t> Take()
    {
        return std::move(bytes_);
    }

private:
    std::vector<std::uint8_t> bytes_;
};

class SaveReader
{
public:
    SaveReader(const std::uint8_t* data, std::size_t size)
        : data_(data), size_(size)
    {
    }

    bool Ok() const
    {
        return ok_;
    }

    std::size_t Remaining() const
    {
        return ok_ ? size_ - pos_ : 0;
    }

    std::uint8_t U8()
    {
        if (!Require(1))
        {
            return 0;
        }
        return data_[pos_++];
    }

    std::uint16_t U16()
    {
        if (!Require(2))
        {
            return 0;
        }
        const std::uint16_t low = data_[pos_];
        const std::uint16_t high = data_[pos_ + 1];
        pos_ += 2;
        return static_cast<std::uint16_t>(low | (high << 8));
    }

    std::uint32_t U32()
    {
        if (!Require(4))
        {
            return 0;
        }
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i)
        {
            value |= static_cast<std::uint32_t>(data_[pos_ + static_cast<std::size_t>(i)]) << (8 * i);
        }
        pos_ += 4;
        return value;
    }

    std::uint64_t U64()
    {
        if (!Require(8))
        {
            return 0;
        }
        std::uint64_t value = 0;
        for (int i = 0; i < 8; ++i)
        {
            value |= static_cast<std::uint64_t>(data_[pos_ + static_cast<std::size_t>(i)]) << (8 * i);
        }
        pos_ += 8;
        return value;
    }

    bool Bool()
    {
        const std::uint8_t raw = U8();
        if (raw > 1)
        {
            ok_ = false;
        }
        return raw == 1;
    }

    std::string Text()
    {
        const std::uint32_t length = U32();
        if (!ok_ || length > kMaxSaveStringBytes || length > Remaining())
        {
            ok_ = false;
            return {};
        }
        std::string text(reinterpret_cast<const char*>(data_ + pos_), length);
        pos_ += length;
        return text;
    }

    std::vector<std::uint8_t> Bytes(std::size_t maxBytes)
    {
        const std::uint32_t length = U32();
        if (!ok_ || length > maxBytes || length > Remaining())
        {
            ok_ = false;
            return {};
        }
        std::vector<std::uint8_t> data(data_ + pos_, data_ + pos_ + length);
        pos_ += length;
        return data;
    }

private:
    bool Require(std::size_t count)
    {
        if (!ok_ || count > size_ - pos_)
        {
            ok_ = false;
            return false;
        }
        return true;
    }

    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

std::uint32_t Crc32(const std::uint8_t* data, std::size_t size)
{
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i)
    {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
        {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

void SetError(std::string* error, const std::string& message)
{
    if (error != nullptr)
    {
        *error = message;
    }
}

// This field identifies the saved payload layout, which is unchanged by the v26 lobby handshake.
constexpr std::uint32_t kOnlineSavePayloadVersion = 25;

std::vector<std::uint8_t> WrapFile(const char magic[8], const std::vector<std::uint8_t>& payload)
{
    SaveWriter writer;
    writer.Raw(reinterpret_cast<const std::uint8_t*>(magic), 8);
    writer.U32(kOnlineSaveFormatVersion);
    writer.U32(kOnlineSavePayloadVersion);
    writer.U32(static_cast<std::uint32_t>(payload.size()));
    writer.U32(Crc32(payload.data(), payload.size()));
    writer.Raw(payload.data(), payload.size());
    return writer.Take();
}

bool UnwrapFile(const std::vector<std::uint8_t>& bytes, const char magic[8],
                std::vector<std::uint8_t>& payload, std::string* error)
{
    if (bytes.size() < kFileHeaderBytes || bytes.size() > kMaxSaveFileBytes)
    {
        SetError(error, "存档长度无效");
        return false;
    }
    if (!std::equal(bytes.begin(), bytes.begin() + 8, magic))
    {
        SetError(error, "存档魔数不匹配");
        return false;
    }
    SaveReader reader(bytes.data() + 8, bytes.size() - 8);
    const std::uint32_t format = reader.U32();
    const std::uint32_t protocolVersion = reader.U32();
    const std::uint32_t length = reader.U32();
    const std::uint32_t checksum = reader.U32();
    if (!reader.Ok() || format != kOnlineSaveFormatVersion)
    {
        SetError(error, "存档格式版本不受支持");
        return false;
    }
    if (protocolVersion != kOnlineSavePayloadVersion)
    {
        SetError(error, "存档负载版本不匹配");
        return false;
    }
    if (length != reader.Remaining())
    {
        SetError(error, "存档长度不匹配");
        return false;
    }
    const std::uint8_t* body = bytes.data() + kFileHeaderBytes;
    if (Crc32(body, length) != checksum)
    {
        SetError(error, "存档校验和错误");
        return false;
    }
    payload.assign(body, body + length);
    return true;
}

bool ReadFileBytes(const std::string& path, std::vector<std::uint8_t>& bytes)
{
    const std::filesystem::path fsPath = std::filesystem::u8path(path);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(fsPath, ec))
    {
        return false;
    }
    std::ifstream stream(fsPath, std::ios::binary);
    if (!stream)
    {
        return false;
    }
    bytes.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    return !stream.bad();
}

bool WriteFileBytesDurable(const std::filesystem::path& path,
                           const std::vector<std::uint8_t>& bytes)
{
#if defined(_WIN32)
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    std::size_t written = 0;
    bool ok = true;
    while (written < bytes.size())
    {
        const std::size_t remaining = bytes.size() - written;
        const std::size_t chunk = remaining > 0x10000u ? 0x10000u : remaining;
        DWORD count = 0;
        if (!WriteFile(handle, bytes.data() + written, static_cast<DWORD>(chunk), &count, nullptr) ||
            count == 0)
        {
            ok = false;
            break;
        }
        written += count;
    }
    if (ok && !FlushFileBuffers(handle))
    {
        ok = false;
    }
    CloseHandle(handle);
    return ok;
#else
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream)
    {
        return false;
    }
    stream.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    stream.flush();
    return static_cast<bool>(stream);
#endif
}

bool ReplaceFileAtomically(const std::filesystem::path& from, const std::filesystem::path& to)
{
#if defined(_WIN32)
    return MoveFileExW(from.c_str(), to.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code ec;
    std::filesystem::rename(from, to, ec);
    return !ec;
#endif
}

bool CopyFileBytes(const std::filesystem::path& from, const std::filesystem::path& to)
{
    std::vector<std::uint8_t> bytes;
    if (!ReadFileBytes(from.u8string(), bytes))
    {
        return false;
    }
    return WriteFileBytesDurable(to, bytes);
}

bool HostBytesValid(const std::vector<std::uint8_t>& bytes)
{
    OnlineHostSave decoded;
    return DecodeHostSaveFile(bytes, decoded, nullptr);
}

bool GuestBytesValid(const std::vector<std::uint8_t>& bytes)
{
    OnlineGuestSave decoded;
    return DecodeGuestSaveFile(bytes, decoded, nullptr);
}

bool HostFileValid(const std::string& path)
{
    std::vector<std::uint8_t> bytes;
    return ReadFileBytes(path, bytes) && HostBytesValid(bytes);
}

bool GuestFileValid(const std::string& path)
{
    std::vector<std::uint8_t> bytes;
    return ReadFileBytes(path, bytes) && GuestBytesValid(bytes);
}

bool WriteAtomic(const std::string& path, const std::vector<std::uint8_t>& bytes,
                 bool (*fileValid)(const std::string&), std::string* error)
{
    if (path.empty())
    {
        SetError(error, "存档路径为空");
        return false;
    }
    const std::filesystem::path target = std::filesystem::u8path(path);
    std::error_code ec;
    if (target.has_parent_path())
    {
        std::filesystem::create_directories(target.parent_path(), ec);
        if (ec)
        {
            SetError(error, "无法创建存档目录");
            return false;
        }
    }
    const std::filesystem::path temp = std::filesystem::u8path(path + ".tmp");
    const std::filesystem::path backup = std::filesystem::u8path(path + ".bak");
    if (!WriteFileBytesDurable(temp, bytes))
    {
        SetError(error, "写入临时存档失败");
        return false;
    }
    if (!fileValid(temp.u8string()))
    {
        std::filesystem::remove(temp, ec);
        SetError(error, "临时存档校验失败");
        return false;
    }
    // 只有当前主档仍然有效时才滚动备份，损坏的主档不能挤掉有效旧档。
    if (std::filesystem::exists(target, ec) && fileValid(target.u8string()))
    {
        CopyFileBytes(target, backup);
    }
    if (!ReplaceFileAtomically(temp, target))
    {
        std::filesystem::remove(temp, ec);
        SetError(error, "替换存档失败");
        return false;
    }
    return true;
}

bool RemoveSaveFiles(const std::string& path)
{
    if (path.empty())
    {
        return false;
    }
    std::error_code ec;
    std::filesystem::remove(std::filesystem::u8path(path), ec);
    std::error_code backupEc;
    std::filesystem::remove(std::filesystem::u8path(path + ".bak"), backupEc);
    std::error_code tempEc;
    std::filesystem::remove(std::filesystem::u8path(path + ".tmp"), tempEc);
    return true;
}

} // namespace

std::string MultiplayerSaveDirectory()
{
#if defined(__ANDROID__)
    // 未取得应用私有目录时，沿用空路径的存档错误处理。
    return {};
#elif defined(_WIN32)
    for (const wchar_t* name : {L"CTS_MULTI_SAVE_DIR", L"CTS_SAVE_DIR"})
    {
        const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
        if (size == 0)
        {
            continue;
        }
        std::wstring value(size, L'\0');
        const DWORD length = GetEnvironmentVariableW(name, value.data(), size);
        if (length == 0 || length >= size)
        {
            return {};
        }
        value.resize(length);
        const std::filesystem::path path(value);
        return path.is_absolute() ? path.u8string() : std::string{};
    }
    std::error_code ec;
    const std::filesystem::path current = std::filesystem::current_path(ec);
    return ec ? std::string{} : current.u8string();
#else
    for (const char* name : {"CTS_MULTI_SAVE_DIR", "CTS_SAVE_DIR"})
    {
        const char* value = std::getenv(name);
        if (value == nullptr || *value == '\0')
        {
            continue;
        }
        const std::filesystem::path path(value);
        return path.is_absolute() ? path.u8string() : std::string{};
    }
    std::error_code ec;
    const std::filesystem::path current = std::filesystem::current_path(ec);
    return ec ? std::string{} : current.u8string();
#endif
}

std::string HostSavePath(const std::string& directory)
{
    const std::string base = directory.empty() ? MultiplayerSaveDirectory() : directory;
    if (base.empty())
    {
        return {};
    }
    return (std::filesystem::u8path(base) / kHostFileName).u8string();
}

std::string GuestSavePath(const std::string& directory)
{
    const std::string base = directory.empty() ? MultiplayerSaveDirectory() : directory;
    if (base.empty())
    {
        return {};
    }
    return (std::filesystem::u8path(base) / kGuestFileName).u8string();
}

bool EncodeHostSaveFile(const OnlineHostSave& save, std::vector<std::uint8_t>& out,
                        std::string* error)
{
    out.clear();
    if (save.room == 0 || static_cast<std::uint64_t>(save.runId) == 0)
    {
        SetError(error, "房主存档缺少房间号或对局号");
        return false;
    }
    if (save.seats.empty() || save.seats.size() > kMaxSeats)
    {
        SetError(error, "房主存档席位数无效");
        return false;
    }
    if (save.nextBattleId == 0 || save.savePhase > 14 || save.roomType > 7 ||
        save.stage < 1 || save.stage > 4 || save.current < -1 ||
        save.visited.size() > kMaxVisitedNodes)
    {
        SetError(error, "房主存档进度字段无效");
        return false;
    }
    if (!save.completed && !save.atRoomEntry && save.checkpointBytes.empty())
    {
        SetError(error, "房主存档缺少冒险进度");
        return false;
    }
    SaveWriter writer;
    writer.U64(static_cast<std::uint64_t>(save.room));
    writer.U64(static_cast<std::uint64_t>(save.runId));
    writer.U64(save.seed);
    writer.Text(save.roomName);
    writer.Text(save.hostName);
    writer.U16(save.preferredTcpPort);
    writer.Bool(save.completed);
    writer.Bool(save.atRoomEntry);
    writer.U8(save.savePhase);
    writer.U8(save.roomType);
    writer.U64(save.battleSeed);
    writer.U64(save.nextBattleId);
    writer.U32(save.randomDraws);
    writer.U32(static_cast<std::uint32_t>(save.stage));
    writer.U32(static_cast<std::uint32_t>(save.current));
    writer.U32(static_cast<std::uint32_t>(save.visited.size()));
    for (const int node : save.visited)
    {
        writer.U32(static_cast<std::uint32_t>(node));
    }
    writer.Bytes(save.checkpointBytes);
    writer.U32(static_cast<std::uint32_t>(save.seats.size()));
    for (const OnlineSeatSave& seat : save.seats)
    {
        writer.U32(static_cast<std::uint32_t>(seat.player));
        writer.Bool(seat.isHost);
        writer.Text(seat.displayName);
        writer.Text(seat.credential);
        writer.U32(seat.character);
    }
    out = WrapFile(kHostMagic, writer.Take());
    return true;
}

bool DecodeHostSaveFile(const std::vector<std::uint8_t>& bytes, OnlineHostSave& out,
                        std::string* error)
{
    std::vector<std::uint8_t> payload;
    if (!UnwrapFile(bytes, kHostMagic, payload, error))
    {
        return false;
    }
    SaveReader reader(payload.data(), payload.size());
    OnlineHostSave save;
    save.room = static_cast<protocol::RoomId>(reader.U64());
    save.runId = static_cast<protocol::RunId>(reader.U64());
    save.seed = reader.U64();
    save.roomName = reader.Text();
    save.hostName = reader.Text();
    save.preferredTcpPort = reader.U16();
    save.completed = reader.Bool();
    save.atRoomEntry = reader.Bool();
    save.savePhase = reader.U8();
    save.roomType = reader.U8();
    save.battleSeed = reader.U64();
    save.nextBattleId = reader.U64();
    save.randomDraws = reader.U32();
    save.stage = static_cast<int>(reader.U32());
    save.current = static_cast<int>(reader.U32());
    const std::uint32_t visitedCount = reader.U32();
    if (!reader.Ok() || visitedCount > kMaxVisitedNodes)
    {
        SetError(error, "房主存档已访问节点表无效");
        return false;
    }
    for (std::uint32_t i = 0; i < visitedCount; ++i)
    {
        const std::int32_t node = static_cast<std::int32_t>(reader.U32());
        if (node < 0)
        {
            SetError(error, "房主存档已访问节点无效");
            return false;
        }
        save.visited.push_back(static_cast<int>(node));
    }
    save.checkpointBytes = reader.Bytes(kMaxCheckpointBytes);
    const std::uint32_t seatCount = reader.U32();
    if (!reader.Ok() || seatCount == 0 || seatCount > kMaxSeats)
    {
        SetError(error, "房主存档席位表无效");
        return false;
    }
    bool hasHost = false;
    for (std::uint32_t i = 0; i < seatCount; ++i)
    {
        OnlineSeatSave seat;
        seat.player = static_cast<protocol::PlayerId>(reader.U32());
        seat.isHost = reader.Bool();
        seat.displayName = reader.Text();
        seat.credential = reader.Text();
        seat.character = reader.U32();
        if (!seat.isHost && !IsValidReconnectCredential(seat.credential))
        {
            SetError(error, "房主存档访客凭证无效");
            return false;
        }
        hasHost = hasHost || seat.isHost;
        save.seats.push_back(std::move(seat));
    }
    if (!reader.Ok() || reader.Remaining() != 0)
    {
        SetError(error, "房主存档尾部有多余数据");
        return false;
    }
    if (save.room == 0 || static_cast<std::uint64_t>(save.runId) == 0 || !hasHost || save.nextBattleId == 0 ||
        save.savePhase > 14 || save.roomType > 7 || save.stage < 1 || save.stage > 4 ||
        save.current < -1 || save.visited.size() > kMaxVisitedNodes ||
        (!save.completed && !save.atRoomEntry && save.checkpointBytes.empty()))
    {
        SetError(error, "房主存档字段无效");
        return false;
    }
    out = std::move(save);
    return true;
}

bool EncodeGuestSaveFile(const OnlineGuestSave& save, std::vector<std::uint8_t>& out,
                         std::string* error)
{
    out.clear();
    if (save.room == 0 || static_cast<std::uint64_t>(save.runId) == 0 || !IsValidReconnectCredential(save.credential))
    {
        SetError(error, "访客存档缺少房间信息或凭证无效");
        return false;
    }
    if (static_cast<std::uint64_t>(save.player) == 0)
    {
        SetError(error, "访客存档席位无效");
        return false;
    }
    SaveWriter writer;
    writer.U64(static_cast<std::uint64_t>(save.room));
    writer.U64(static_cast<std::uint64_t>(save.runId));
    writer.Text(save.roomName);
    writer.Text(save.hostName);
    writer.Text(save.displayName);
    writer.U32(static_cast<std::uint32_t>(save.player));
    writer.Text(save.credential);
    writer.Text(save.lastHostAddress);
    writer.U16(save.lastTcpPort);
    out = WrapFile(kGuestMagic, writer.Take());
    return true;
}

bool DecodeGuestSaveFile(const std::vector<std::uint8_t>& bytes, OnlineGuestSave& out,
                         std::string* error)
{
    std::vector<std::uint8_t> payload;
    if (!UnwrapFile(bytes, kGuestMagic, payload, error))
    {
        return false;
    }
    SaveReader reader(payload.data(), payload.size());
    OnlineGuestSave save;
    save.room = static_cast<protocol::RoomId>(reader.U64());
    save.runId = static_cast<protocol::RunId>(reader.U64());
    save.roomName = reader.Text();
    save.hostName = reader.Text();
    save.displayName = reader.Text();
    save.player = static_cast<protocol::PlayerId>(reader.U32());
    save.credential = reader.Text();
    save.lastHostAddress = reader.Text();
    save.lastTcpPort = reader.U16();
    if (!reader.Ok() || reader.Remaining() != 0)
    {
        SetError(error, "访客存档尾部有多余数据");
        return false;
    }
    if (save.room == 0 || static_cast<std::uint64_t>(save.runId) == 0 || static_cast<std::uint64_t>(save.player) == 0 ||
        !IsValidReconnectCredential(save.credential))
    {
        SetError(error, "访客存档字段无效");
        return false;
    }
    out = std::move(save);
    return true;
}

bool WriteHostSave(const OnlineHostSave& save, const std::string& path, std::string* error)
{
    std::vector<std::uint8_t> bytes;
    if (!EncodeHostSaveFile(save, bytes, error))
    {
        return false;
    }
    return WriteAtomic(path, bytes, &HostFileValid, error);
}

bool WriteGuestSave(const OnlineGuestSave& save, const std::string& path, std::string* error)
{
    std::vector<std::uint8_t> bytes;
    if (!EncodeGuestSaveFile(save, bytes, error))
    {
        return false;
    }
    return WriteAtomic(path, bytes, &GuestFileValid, error);
}

bool ReadHostSave(OnlineHostSave& out, const std::string& path, std::string* error)
{
    if (path.empty())
    {
        SetError(error, "存档路径为空");
        return false;
    }
    std::vector<std::uint8_t> bytes;
    std::string mainError;
    if (ReadFileBytes(path, bytes))
    {
        if (DecodeHostSaveFile(bytes, out, &mainError))
        {
            return true;
        }
    }
    else
    {
        mainError = "存档不存在";
    }
    if (ReadFileBytes(path + ".bak", bytes) && DecodeHostSaveFile(bytes, out, nullptr))
    {
        return true;
    }
    SetError(error, mainError);
    return false;
}

bool ReadGuestSave(OnlineGuestSave& out, const std::string& path, std::string* error)
{
    if (path.empty())
    {
        SetError(error, "存档路径为空");
        return false;
    }
    std::vector<std::uint8_t> bytes;
    std::string mainError;
    if (ReadFileBytes(path, bytes))
    {
        if (DecodeGuestSaveFile(bytes, out, &mainError))
        {
            return true;
        }
    }
    else
    {
        mainError = "存档不存在";
    }
    if (ReadFileBytes(path + ".bak", bytes) && DecodeGuestSaveFile(bytes, out, nullptr))
    {
        return true;
    }
    SetError(error, mainError);
    return false;
}

bool DeleteHostSave(const std::string& path)
{
    return RemoveSaveFiles(path);
}

bool DeleteGuestSave(const std::string& path)
{
    return RemoveSaveFiles(path);
}

} // namespace cts::network
