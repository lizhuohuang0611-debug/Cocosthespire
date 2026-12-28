/***************************************************************************
  文件名称：OnlineSessionSave.cpp
  功    能：实现保存和恢复多人会话及访客重连信息。
  调用关系：OnlineLobby、OnlineSessionSaveTests 引用本文件的实现，
            主要使用 ReconnectCredential、Codec 中的声明。
  说    明：对应 OnlineSessionSave.h 的接口，文件内辅助逻辑服务于保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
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

namespace cts::network {

namespace {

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

/***************************************************************************
  类型名称：SaveWriter
  功    能：保存存档写入器相关的字节。
  说    明：通过 U8、U16、U32 提供相关操作。
 ***************************************************************************/
class SaveWriter {
 public:
  /***************************************************************************
    函数名称：U8
    功    能：写入单字节整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：由 SaveWriter 提供，使用当前实例的状态。
   ***************************************************************************/
  void U8(std::uint8_t value) { bytes_.push_back(value); }

  /***************************************************************************
    函数名称：U16
    功    能：写入16 位无符号整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  void U16(std::uint16_t value) {
    for (int i = 0; i < 2; ++i) {
      bytes_.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
    }
  }

  /***************************************************************************
    函数名称：U32
    功    能：写入32 位无符号整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  void U32(std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
      bytes_.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
    }
  }

  /***************************************************************************
    函数名称：U64
    功    能：写入64 位无符号整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  void U64(std::uint64_t value) {
    for (int i = 0; i < 8; ++i) {
      bytes_.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
    }
  }

  /***************************************************************************
    函数名称：Bool
    功    能：写入布尔标记。
    输入参数：value：是否待编码的布尔值。
    返 回 值：无。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  void Bool(bool value) { U8(value ? 1 : 0); }

  /***************************************************************************
    函数名称：Text
    功    能：写入文本。
    输入参数：text：待处理的文本。
    返 回 值：无。
    说    明：处理过程中调用 U32、Raw。
   ***************************************************************************/
  void Text(const std::string& text) {
    U32(static_cast<std::uint32_t>(text.size()));
    Raw(reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
  }

  /***************************************************************************
    函数名称：Raw
    功    能：写入原始字节。
    输入参数：data：输入字节缓冲区的起始地址；size：输入数据的字节数。
    返 回 值：无。
    说    明：由 SaveWriter 提供，使用当前实例的状态。
   ***************************************************************************/
  void Raw(const std::uint8_t* data, std::size_t size) {
    bytes_.insert(bytes_.end(), data, data + size);
  }

  /***************************************************************************
    函数名称：Bytes
    功    能：写入字节序列。
    输入参数：data：输入字节缓冲区的起始地址。
    返 回 值：无。
    说    明：处理过程中调用 U32、Raw。
   ***************************************************************************/
  void Bytes(const std::vector<std::uint8_t>& data) {
    U32(static_cast<std::uint32_t>(data.size()));
    Raw(data.data(), data.size());
  }

  /***************************************************************************
    函数名称：Take
    功    能：移交已写入的存档数据。
    输入参数：无。
    返 回 值：字节列表。
    说    明：以 std::move(bytes_) 为依据。
   ***************************************************************************/
  std::vector<std::uint8_t> Take() { return std::move(bytes_); }

 private:
  std::vector<std::uint8_t> bytes_;
};

/***************************************************************************
  类型名称：SaveReader
  功    能：保存存档读取器相关的尺寸、pos、成功。
  说    明：通过 Ok、Remaining、U8 提供相关操作。
 ***************************************************************************/
class SaveReader {
 public:
  /***************************************************************************
    函数名称：SaveReader
    功    能：初始化 SaveReader 对象，接收数据、尺寸。
    输入参数：data：输入字节缓冲区的起始地址；size：输入数据的字节数。
    返 回 值：无。
    说    明：由 SaveReader 提供，使用当前实例的状态。
   ***************************************************************************/
  SaveReader(const std::uint8_t* data, std::size_t size)
      : data_(data), size_(size) {}

  /***************************************************************************
    函数名称：Ok
    功    能：计算标志中的读取成功。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 ok_。
   ***************************************************************************/
  bool Ok() const { return ok_; }

  /***************************************************************************
    函数名称：Remaining
    功    能：查询存档中尚未读取的字节数。
    输入参数：无。
    返 回 值：剩余。
    说    明：由 SaveReader 提供，使用当前实例的状态。
   ***************************************************************************/
  std::size_t Remaining() const { return ok_ ? size_ - pos_ : 0; }

  /***************************************************************************
    函数名称：U8
    功    能：读取单字节整数。
    输入参数：无。
    返 回 值：本次读取的单字节整数。
    说    明：处理过程中调用 Require。
   ***************************************************************************/
  std::uint8_t U8() {
    if (!Require(1)) {
      return 0;
    }
    return data_[pos_++];
  }

  /***************************************************************************
    函数名称：U16
    功    能：读取16 位无符号整数。
    输入参数：无。
    返 回 值：本次读取的16 位无符号整数。
    说    明：处理过程中调用 Require。
   ***************************************************************************/
  std::uint16_t U16() {
    if (!Require(2)) {
      return 0;
    }
    const std::uint16_t low = data_[pos_];
    const std::uint16_t high = data_[pos_ + 1];
    pos_ += 2;
    return static_cast<std::uint16_t>(low | (high << 8));
  }

  /***************************************************************************
    函数名称：U32
    功    能：读取32 位无符号整数。
    输入参数：无。
    返 回 值：本次读取的32 位无符号整数。
    说    明：处理过程中调用 Require。
   ***************************************************************************/
  std::uint32_t U32() {
    if (!Require(4)) {
      return 0;
    }
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
      value |=
          static_cast<std::uint32_t>(data_[pos_ + static_cast<std::size_t>(i)])
          << (8 * i);
    }
    pos_ += 4;
    return value;
  }

  /***************************************************************************
    函数名称：U64
    功    能：读取64 位无符号整数。
    输入参数：无。
    返 回 值：本次读取的64 位无符号整数。
    说    明：处理过程中调用 Require。
   ***************************************************************************/
  std::uint64_t U64() {
    if (!Require(8)) {
      return 0;
    }
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i) {
      value |=
          static_cast<std::uint64_t>(data_[pos_ + static_cast<std::size_t>(i)])
          << (8 * i);
    }
    pos_ += 8;
    return value;
  }

  /***************************************************************************
    函数名称：Bool
    功    能：读取布尔标记。
    输入参数：无。
    返 回 值：本次读取的布尔标记。
    说    明：以 raw == 1 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool Bool() {
    const std::uint8_t raw = U8();
    if (raw > 1) {
      ok_ = false;
    }
    return raw == 1;
  }

  /***************************************************************************
    函数名称：Text
    功    能：计算字符串中的读取文本。
    输入参数：无。
    返 回 值：本次读取的文本。
    说    明：处理过程中调用 U32、Remaining。
   ***************************************************************************/
  std::string Text() {
    const std::uint32_t length = U32();
    if (!ok_ || length > kMaxSaveStringBytes || length > Remaining()) {
      ok_ = false;
      return {};
    }
    std::string text(reinterpret_cast<const char*>(data_ + pos_), length);
    pos_ += length;
    return text;
  }

  /***************************************************************************
    函数名称：Bytes
    功    能：读取字节序列。
    输入参数：maxBytes：最大字节。
    返 回 值：本次读取的字节序列。
    说    明：处理过程中调用 U32、Remaining。
   ***************************************************************************/
  std::vector<std::uint8_t> Bytes(std::size_t maxBytes) {
    const std::uint32_t length = U32();
    if (!ok_ || length > maxBytes || length > Remaining()) {
      ok_ = false;
      return {};
    }
    std::vector<std::uint8_t> data(data_ + pos_, data_ + pos_ + length);
    pos_ += length;
    return data;
  }

 private:
  /***************************************************************************
    函数名称：Require
    功    能：要求。
    输入参数：count：本次处理的数量。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：遇到不满足条件的输入时提前返回 false。
   ***************************************************************************/
  bool Require(std::size_t count) {
    if (!ok_ || count > size_ - pos_) {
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

/***************************************************************************
  函数名称：Crc32
  功    能：取得校验值32。
  输入参数：data：输入字节缓冲区的起始地址；size：输入数据的字节数。
  返 回 值：校验值32。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
std::uint32_t Crc32(const std::uint8_t* data, std::size_t size) {
  std::uint32_t crc = 0xFFFFFFFFu;
  for (std::size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return ~crc;
}

/***************************************************************************
  函数名称：SetError
  功    能：设置错误。
  输入参数：error：错误信息的输出位置；message：错误提示或待处理的消息。
  返 回 值：无。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
void SetError(std::string* error, const std::string& message) {
  if (error != nullptr) {
    *error = message;
  }
}

// 此字段标识存档负载布局，v26 大厅握手不改变该布局。
constexpr std::uint32_t kOnlineSavePayloadVersion = 25;

/***************************************************************************
  函数名称：WrapFile
  功    能：取得封装文件。
  输入参数：magic：文本参数；payload：待传输的消息内容。
  返 回 值：字节列表。
  说    明：处理过程中调用 writer.Raw、writer.U32、Crc32。
 ***************************************************************************/
std::vector<std::uint8_t> WrapFile(const char magic[8],
                                   const std::vector<std::uint8_t>& payload) {
  SaveWriter writer;
  writer.Raw(reinterpret_cast<const std::uint8_t*>(magic), 8);
  writer.U32(kOnlineSaveFormatVersion);
  writer.U32(kOnlineSavePayloadVersion);
  writer.U32(static_cast<std::uint32_t>(payload.size()));
  writer.U32(Crc32(payload.data(), payload.size()));
  writer.Raw(payload.data(), payload.size());
  return writer.Take();
}

/***************************************************************************
  函数名称：UnwrapFile
  功    能：提取文件。
  输入参数：bytes：待处理的字节序列；magic：文本参数；payload：待传输的消息内容；
            error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 SetError、reader.U32、reader.Ok。
 ***************************************************************************/
bool UnwrapFile(const std::vector<std::uint8_t>& bytes, const char magic[8],
                std::vector<std::uint8_t>& payload, std::string* error) {
  if (bytes.size() < kFileHeaderBytes || bytes.size() > kMaxSaveFileBytes) {
    SetError(error, "存档长度无效");
    return false;
  }
  if (!std::equal(bytes.begin(), bytes.begin() + 8, magic)) {
    SetError(error, "存档魔数不匹配");
    return false;
  }
  SaveReader reader(bytes.data() + 8, bytes.size() - 8);
  const std::uint32_t format = reader.U32();
  const std::uint32_t protocolVersion = reader.U32();
  const std::uint32_t length = reader.U32();
  const std::uint32_t checksum = reader.U32();
  if (!reader.Ok() || format != kOnlineSaveFormatVersion) {
    SetError(error, "存档格式版本不受支持");
    return false;
  }
  if (protocolVersion != kOnlineSavePayloadVersion) {
    SetError(error, "存档负载版本不匹配");
    return false;
  }
  if (length != reader.Remaining()) {
    SetError(error, "存档长度不匹配");
    return false;
  }
  const std::uint8_t* body = bytes.data() + kFileHeaderBytes;
  if (Crc32(body, length) != checksum) {
    SetError(error, "存档校验和错误");
    return false;
  }
  payload.assign(body, body + length);
  return true;
}

/***************************************************************************
  函数名称：ReadFileBytes
  功    能：读取文件字节。
  输入参数：path：目标文件路径；bytes：待处理的字节序列。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 bytes.assign、stream.bad。
 ***************************************************************************/
bool ReadFileBytes(const std::string& path, std::vector<std::uint8_t>& bytes) {
  const std::filesystem::path fsPath = std::filesystem::u8path(path);
  std::error_code ec;
  if (!std::filesystem::is_regular_file(fsPath, ec)) {
    return false;
  }
  std::ifstream stream(fsPath, std::ios::binary);
  if (!stream) {
    return false;
  }
  bytes.assign(std::istreambuf_iterator<char>(stream),
               std::istreambuf_iterator<char>());
  return !stream.bad();
}

/***************************************************************************
  函数名称：WriteFileBytesDurable
  功    能：写入文件字节持久化。
  输入参数：path：目标文件路径；bytes：待处理的字节序列。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 CreateFileW、WriteFile、FlushFileBuffers。
 ***************************************************************************/
bool WriteFileBytesDurable(const std::filesystem::path& path,
                           const std::vector<std::uint8_t>& bytes) {
#if defined(_WIN32)
  HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return false;
  }
  std::size_t written = 0;
  bool ok = true;
  while (written < bytes.size()) {
    const std::size_t remaining = bytes.size() - written;
    const std::size_t chunk = remaining > 0x10000u ? 0x10000u : remaining;
    DWORD count = 0;
    if (!WriteFile(handle, bytes.data() + written, static_cast<DWORD>(chunk),
                   &count, nullptr) ||
        count == 0) {
      ok = false;
      break;
    }
    written += count;
  }
  if (ok && !FlushFileBuffers(handle)) {
    ok = false;
  }
  CloseHandle(handle);
  return ok;
#else
  std::ofstream stream(path, std::ios::binary | std::ios::trunc);
  if (!stream) {
    return false;
  }
  stream.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
  stream.flush();
  return static_cast<bool>(stream);
#endif
}

/***************************************************************************
  函数名称：ReplaceFileAtomically
  功    能：替换文件原子写入。
  输入参数：from：起始位置；to：目标位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 MoveFileExW。
 ***************************************************************************/
bool ReplaceFileAtomically(const std::filesystem::path& from,
                           const std::filesystem::path& to) {
#if defined(_WIN32)
  return MoveFileExW(from.c_str(), to.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
  std::error_code ec;
  std::filesystem::rename(from, to, ec);
  return !ec;
#endif
}

/***************************************************************************
  函数名称：CopyFileBytes
  功    能：复制文件字节。
  输入参数：from：起始位置；to：目标位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ReadFileBytes、from.u8string、WriteFileBytesDurable。
 ***************************************************************************/
bool CopyFileBytes(const std::filesystem::path& from,
                   const std::filesystem::path& to) {
  std::vector<std::uint8_t> bytes;
  if (!ReadFileBytes(from.u8string(), bytes)) {
    return false;
  }
  return WriteFileBytesDurable(to, bytes);
}

/***************************************************************************
  函数名称：HostBytesValid
  功    能：房主字节有效。
  输入参数：bytes：待处理的字节序列。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 DecodeHostSaveFile。
 ***************************************************************************/
bool HostBytesValid(const std::vector<std::uint8_t>& bytes) {
  OnlineHostSave decoded;
  return DecodeHostSaveFile(bytes, decoded, nullptr);
}

/***************************************************************************
  函数名称：GuestBytesValid
  功    能：访客字节有效。
  输入参数：bytes：待处理的字节序列。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 DecodeGuestSaveFile。
 ***************************************************************************/
bool GuestBytesValid(const std::vector<std::uint8_t>& bytes) {
  OnlineGuestSave decoded;
  return DecodeGuestSaveFile(bytes, decoded, nullptr);
}

/***************************************************************************
  函数名称：HostFileValid
  功    能：房主文件有效。
  输入参数：path：目标文件路径。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ReadFileBytes、HostBytesValid。
 ***************************************************************************/
bool HostFileValid(const std::string& path) {
  std::vector<std::uint8_t> bytes;
  return ReadFileBytes(path, bytes) && HostBytesValid(bytes);
}

/***************************************************************************
  函数名称：GuestFileValid
  功    能：访客文件有效。
  输入参数：path：目标文件路径。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ReadFileBytes、GuestBytesValid。
 ***************************************************************************/
bool GuestFileValid(const std::string& path) {
  std::vector<std::uint8_t> bytes;
  return ReadFileBytes(path, bytes) && GuestBytesValid(bytes);
}

/***************************************************************************
  函数名称：WriteAtomic
  功    能：计算标志中的写入原子。
  输入参数：path：目标文件路径；bytes：待处理的字节序列；fileValid：是否文件有效；
            error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 SetError、target.has_parent_path、target.parent_path。
 ***************************************************************************/
bool WriteAtomic(const std::string& path,
                 const std::vector<std::uint8_t>& bytes,
                 bool (*fileValid)(const std::string&), std::string* error) {
  if (path.empty()) {
    SetError(error, "存档路径为空");
    return false;
  }
  const std::filesystem::path target = std::filesystem::u8path(path);
  std::error_code ec;
  if (target.has_parent_path()) {
    std::filesystem::create_directories(target.parent_path(), ec);
    if (ec) {
      SetError(error, "无法创建存档目录");
      return false;
    }
  }
  const std::filesystem::path temp = std::filesystem::u8path(path + ".tmp");
  const std::filesystem::path backup = std::filesystem::u8path(path + ".bak");
  if (!WriteFileBytesDurable(temp, bytes)) {
    SetError(error, "写入临时存档失败");
    return false;
  }
  if (!fileValid(temp.u8string())) {
    std::filesystem::remove(temp, ec);
    SetError(error, "临时存档校验失败");
    return false;
  }
  // 只有当前主档仍然有效时才滚动备份，损坏的主档不能挤掉有效旧档。
  if (std::filesystem::exists(target, ec) && fileValid(target.u8string())) {
    CopyFileBytes(target, backup);
  }
  if (!ReplaceFileAtomically(temp, target)) {
    std::filesystem::remove(temp, ec);
    SetError(error, "替换存档失败");
    return false;
  }
  return true;
}

/***************************************************************************
  函数名称：RemoveSaveFiles
  功    能：移除存档文件。
  输入参数：path：目标文件路径。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool RemoveSaveFiles(const std::string& path) {
  if (path.empty()) {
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

}  // namespace

/***************************************************************************
  函数名称：MultiplayerSaveDirectory
  功    能：取得联机存档目录。
  输入参数：无。
  返 回 值：联机存档目录对应的文本。
  说    明：处理过程中调用 GetEnvironmentVariableW、value.resize、path.is_absolute。
 ***************************************************************************/
std::string MultiplayerSaveDirectory() {
#if defined(__ANDROID__)
  // 未取得应用私有目录时，沿用空路径的存档错误处理。
  return {};
#elif defined(_WIN32)
  for (const wchar_t* name : {L"CTS_MULTI_SAVE_DIR", L"CTS_SAVE_DIR"}) {
    const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
    if (size == 0) {
      continue;
    }
    std::wstring value(size, L'\0');
    const DWORD length = GetEnvironmentVariableW(name, value.data(), size);
    if (length == 0 || length >= size) {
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
  for (const char* name : {"CTS_MULTI_SAVE_DIR", "CTS_SAVE_DIR"}) {
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') {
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

/***************************************************************************
  函数名称：HostSavePath
  功    能：取得房主存档路径。
  输入参数：directory：存档目录。
  返 回 值：房主存档路径对应的文本。
  说    明：处理过程中调用 MultiplayerSaveDirectory。
 ***************************************************************************/
std::string HostSavePath(const std::string& directory) {
  const std::string base =
      directory.empty() ? MultiplayerSaveDirectory() : directory;
  if (base.empty()) {
    return {};
  }
  return (std::filesystem::u8path(base) / kHostFileName).u8string();
}

/***************************************************************************
  函数名称：GuestSavePath
  功    能：取得访客存档路径。
  输入参数：directory：存档目录。
  返 回 值：访客存档路径对应的文本。
  说    明：处理过程中调用 MultiplayerSaveDirectory。
 ***************************************************************************/
std::string GuestSavePath(const std::string& directory) {
  const std::string base =
      directory.empty() ? MultiplayerSaveDirectory() : directory;
  if (base.empty()) {
    return {};
  }
  return (std::filesystem::u8path(base) / kGuestFileName).u8string();
}

/***************************************************************************
  函数名称：EncodeHostSaveFile
  功    能：编码房主存档文件。
  输入参数：save：待保存或读取的存档；out：接收字节列表的输出位置，通过引用传入；error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 SetError、writer.U64、writer.Text。
 ***************************************************************************/
bool EncodeHostSaveFile(const OnlineHostSave& save,
                        std::vector<std::uint8_t>& out, std::string* error) {
  out.clear();
  if (save.room == 0 || static_cast<std::uint64_t>(save.runId) == 0) {
    SetError(error, "房主存档缺少房间号或对局号");
    return false;
  }
  if (save.seats.empty() || save.seats.size() > kMaxSeats) {
    SetError(error, "房主存档席位数无效");
    return false;
  }
  if (save.nextBattleId == 0 || save.savePhase > 14 || save.roomType > 7 ||
      save.stage < 1 || save.stage > 4 || save.current < -1 ||
      save.visited.size() > kMaxVisitedNodes) {
    SetError(error, "房主存档进度字段无效");
    return false;
  }
  if (!save.completed && !save.atRoomEntry && save.checkpointBytes.empty()) {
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
  for (const int node : save.visited) {
    writer.U32(static_cast<std::uint32_t>(node));
  }
  writer.Bytes(save.checkpointBytes);
  writer.U32(static_cast<std::uint32_t>(save.seats.size()));
  for (const OnlineSeatSave& seat : save.seats) {
    writer.U32(static_cast<std::uint32_t>(seat.player));
    writer.Bool(seat.isHost);
    writer.Text(seat.displayName);
    writer.Text(seat.credential);
    writer.U32(seat.character);
  }
  out = WrapFile(kHostMagic, writer.Take());
  return true;
}

/***************************************************************************
  函数名称：DecodeHostSaveFile
  功    能：解码房主存档文件。
  输入参数：bytes：待处理的字节序列；out：接收联机房主存档的输出位置，通过引用传入；error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 UnwrapFile、reader.U64、reader.Text。
 ***************************************************************************/
bool DecodeHostSaveFile(const std::vector<std::uint8_t>& bytes,
                        OnlineHostSave& out, std::string* error) {
  std::vector<std::uint8_t> payload;
  if (!UnwrapFile(bytes, kHostMagic, payload, error)) {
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
  if (!reader.Ok() || visitedCount > kMaxVisitedNodes) {
    SetError(error, "房主存档已访问节点表无效");
    return false;
  }
  for (std::uint32_t i = 0; i < visitedCount; ++i) {
    const std::int32_t node = static_cast<std::int32_t>(reader.U32());
    if (node < 0) {
      SetError(error, "房主存档已访问节点无效");
      return false;
    }
    save.visited.push_back(static_cast<int>(node));
  }
  save.checkpointBytes = reader.Bytes(kMaxCheckpointBytes);
  const std::uint32_t seatCount = reader.U32();
  if (!reader.Ok() || seatCount == 0 || seatCount > kMaxSeats) {
    SetError(error, "房主存档席位表无效");
    return false;
  }
  bool hasHost = false;
  for (std::uint32_t i = 0; i < seatCount; ++i) {
    OnlineSeatSave seat;
    seat.player = static_cast<protocol::PlayerId>(reader.U32());
    seat.isHost = reader.Bool();
    seat.displayName = reader.Text();
    seat.credential = reader.Text();
    seat.character = reader.U32();
    if (!seat.isHost && !IsValidReconnectCredential(seat.credential)) {
      SetError(error, "房主存档访客凭证无效");
      return false;
    }
    hasHost = hasHost || seat.isHost;
    save.seats.push_back(std::move(seat));
  }
  if (!reader.Ok() || reader.Remaining() != 0) {
    SetError(error, "房主存档尾部有多余数据");
    return false;
  }
  if (save.room == 0 || static_cast<std::uint64_t>(save.runId) == 0 ||
      !hasHost || save.nextBattleId == 0 || save.savePhase > 14 ||
      save.roomType > 7 || save.stage < 1 || save.stage > 4 ||
      save.current < -1 || save.visited.size() > kMaxVisitedNodes ||
      (!save.completed && !save.atRoomEntry && save.checkpointBytes.empty())) {
    SetError(error, "房主存档字段无效");
    return false;
  }
  out = std::move(save);
  return true;
}

/***************************************************************************
  函数名称：EncodeGuestSaveFile
  功    能：编码访客存档文件。
  输入参数：save：待保存或读取的存档；out：接收字节列表的输出位置，通过引用传入；error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsValidReconnectCredential、SetError、writer.U64。
 ***************************************************************************/
bool EncodeGuestSaveFile(const OnlineGuestSave& save,
                         std::vector<std::uint8_t>& out, std::string* error) {
  out.clear();
  if (save.room == 0 || static_cast<std::uint64_t>(save.runId) == 0 ||
      !IsValidReconnectCredential(save.credential)) {
    SetError(error, "访客存档缺少房间信息或凭证无效");
    return false;
  }
  if (static_cast<std::uint64_t>(save.player) == 0) {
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

/***************************************************************************
  函数名称：DecodeGuestSaveFile
  功    能：解码访客存档文件。
  输入参数：bytes：待处理的字节序列；out：接收联机访客存档的输出位置，通过引用传入；error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 UnwrapFile、reader.U64、reader.Text。
 ***************************************************************************/
bool DecodeGuestSaveFile(const std::vector<std::uint8_t>& bytes,
                         OnlineGuestSave& out, std::string* error) {
  std::vector<std::uint8_t> payload;
  if (!UnwrapFile(bytes, kGuestMagic, payload, error)) {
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
  if (!reader.Ok() || reader.Remaining() != 0) {
    SetError(error, "访客存档尾部有多余数据");
    return false;
  }
  if (save.room == 0 || static_cast<std::uint64_t>(save.runId) == 0 ||
      static_cast<std::uint64_t>(save.player) == 0 ||
      !IsValidReconnectCredential(save.credential)) {
    SetError(error, "访客存档字段无效");
    return false;
  }
  out = std::move(save);
  return true;
}

/***************************************************************************
  函数名称：WriteHostSave
  功    能：写入房主存档。
  输入参数：save：待保存或读取的存档；path：目标文件路径；error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 EncodeHostSaveFile、WriteAtomic。
 ***************************************************************************/
bool WriteHostSave(const OnlineHostSave& save, const std::string& path,
                   std::string* error) {
  std::vector<std::uint8_t> bytes;
  if (!EncodeHostSaveFile(save, bytes, error)) {
    return false;
  }
  return WriteAtomic(path, bytes, &HostFileValid, error);
}

/***************************************************************************
  函数名称：WriteGuestSave
  功    能：写入访客存档。
  输入参数：save：待保存或读取的存档；path：目标文件路径；error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 EncodeGuestSaveFile、WriteAtomic。
 ***************************************************************************/
bool WriteGuestSave(const OnlineGuestSave& save, const std::string& path,
                    std::string* error) {
  std::vector<std::uint8_t> bytes;
  if (!EncodeGuestSaveFile(save, bytes, error)) {
    return false;
  }
  return WriteAtomic(path, bytes, &GuestFileValid, error);
}

/***************************************************************************
  函数名称：ReadHostSave
  功    能：读取房主存档。
  输入参数：out：接收联机房主存档的输出位置，通过引用传入；path：目标文件路径；error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 SetError、ReadFileBytes、DecodeHostSaveFile。
 ***************************************************************************/
bool ReadHostSave(OnlineHostSave& out, const std::string& path,
                  std::string* error) {
  if (path.empty()) {
    SetError(error, "存档路径为空");
    return false;
  }
  std::vector<std::uint8_t> bytes;
  std::string mainError;
  if (ReadFileBytes(path, bytes)) {
    if (DecodeHostSaveFile(bytes, out, &mainError)) {
      return true;
    }
  } else {
    mainError = "存档不存在";
  }
  if (ReadFileBytes(path + ".bak", bytes) &&
      DecodeHostSaveFile(bytes, out, nullptr)) {
    return true;
  }
  SetError(error, mainError);
  return false;
}

/***************************************************************************
  函数名称：ReadGuestSave
  功    能：读取访客存档。
  输入参数：out：接收联机访客存档的输出位置，通过引用传入；path：目标文件路径；error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 SetError、ReadFileBytes、DecodeGuestSaveFile。
 ***************************************************************************/
bool ReadGuestSave(OnlineGuestSave& out, const std::string& path,
                   std::string* error) {
  if (path.empty()) {
    SetError(error, "存档路径为空");
    return false;
  }
  std::vector<std::uint8_t> bytes;
  std::string mainError;
  if (ReadFileBytes(path, bytes)) {
    if (DecodeGuestSaveFile(bytes, out, &mainError)) {
      return true;
    }
  } else {
    mainError = "存档不存在";
  }
  if (ReadFileBytes(path + ".bak", bytes) &&
      DecodeGuestSaveFile(bytes, out, nullptr)) {
    return true;
  }
  SetError(error, mainError);
  return false;
}

/***************************************************************************
  函数名称：DeleteHostSave
  功    能：删除房主存档。
  输入参数：path：目标文件路径。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 RemoveSaveFiles(path) 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool DeleteHostSave(const std::string& path) { return RemoveSaveFiles(path); }

/***************************************************************************
  函数名称：DeleteGuestSave
  功    能：删除访客存档。
  输入参数：path：目标文件路径。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 RemoveSaveFiles(path) 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool DeleteGuestSave(const std::string& path) { return RemoveSaveFiles(path); }

}  // namespace cts::network
