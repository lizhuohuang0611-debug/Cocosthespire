/***************************************************************************
  文件名称：AdventureSave.cpp
  功    能：实现处理单机存档路径、房间检查点和文件替换。
  调用关系：GameSession 调用内容层的 EncodeAdventure 和 DecodeAdventure 读写检查点。
  说    明：Windows 可通过 CTS_SAVE_DIR 指定绝对路径，路径无效时不回退到正式存档。
 ***************************************************************************/
#include "Common/AdventureSave.h"

#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <random>
#include <regex>
#include <string>
#include <system_error>
#include <utility>

#include "cocos2d.h"

#if defined(_WIN32)
#include <Windows.h>
#include <ShlObj.h>
#endif

#include "Common/GameSession.h"
#include "Common/ReplayLocal.h"
#include "Content/AdventureSave.h"

namespace {

/***************************************************************************
  函数名称：SaveDirectory
  功    能：计算filesystem路径中的存档目录。
  输入参数：无。
  返 回 值：filesystem路径。
  说    明：处理过程中调用 GetEnvironmentVariableW、override_dir.resize、path.is_absolute。
 ***************************************************************************/
std::filesystem::path SaveDirectory() {
#if defined(_WIN32)
  if (const auto size = GetEnvironmentVariableW(L"CTS_SAVE_DIR", nullptr, 0);
      size != 0) {
    std::wstring override_dir(size, L'\0');
    const auto length =
        GetEnvironmentVariableW(L"CTS_SAVE_DIR", override_dir.data(), size);
    if (length == 0 || length >= size) {
      return {};
    }
    override_dir.resize(length);
    std::filesystem::path path(override_dir);
    // 自定义路径无效时禁止回退到玩家正式存档。
    return path.is_absolute() ? path : std::filesystem::path{};
  }

  // 正式版本共用原存档路径，版本号变化不影响读档。
  std::wstring executable(32768, L'\0');
  const auto capacity = static_cast<DWORD>(executable.size());
  const auto length = GetModuleFileNameW(nullptr, executable.data(), capacity);
  if (length == 0 || length >= capacity) {
    return {};
  }
  executable.resize(length);
  static const std::wregex official_name(
      LR"(CocosTheSpire(-v[0-9]+\.[0-9]+\.[0-9]+)?\.exe)",
      std::regex_constants::icase);
  if (std::regex_match(std::filesystem::path(executable).filename().native(),
                       official_name)) {
    wchar_t local_app_data[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr,
                                   SHGFP_TYPE_CURRENT, local_app_data))) {
      return std::filesystem::path(local_app_data) / L"CocosTheSpire";
    }
    return {};
  }
#endif
  // 开发副本沿用引擎按可执行文件区分的可写目录。
  return std::filesystem::u8path(
      cocos2d::FileUtils::getInstance()->getWritablePath());
}

/***************************************************************************
  函数名称：ActiveSavePath
  功    能：取得活跃存档路径。
  输入参数：无。
  返 回 值：filesystem路径的引用。
  说    明：用于应用公共层中的处理单机存档路径、房间检查点和文件替换。
 ***************************************************************************/
const std::filesystem::path& ActiveSavePath() {
  static const auto path = [] {
    const auto directory = SaveDirectory();
    return directory.empty() ? std::filesystem::path{}
                             : directory / "cts_save.dat";
  }();
  return path;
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
  std::error_code error;
  std::filesystem::rename(from, to, error);
  return !error;
#endif
}

/***************************************************************************
  类型名称：BinWriter
  功    能：保存二进制写入器相关的数据。
  说    明：通过 U8、Bool、U32 提供相关操作。
 ***************************************************************************/
class BinWriter {
 public:
  std::string data;

  /***************************************************************************
    函数名称：U8
    功    能：写入单字节整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：由 BinWriter 提供，使用当前实例的状态。
   ***************************************************************************/
  void U8(std::uint8_t value) { data.push_back(static_cast<char>(value)); }
  /***************************************************************************
    函数名称：Bool
    功    能：写入布尔标记。
    输入参数：value：是否待编码的布尔值。
    返 回 值：无。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  void Bool(bool value) { U8(value ? 1u : 0u); }
  /***************************************************************************
    函数名称：U32
    功    能：写入32 位无符号整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  void U32(std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
      U8(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
    }
  }
  /***************************************************************************
    函数名称：I32
    功    能：写入32 位有符号整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：处理过程中调用 U32。
   ***************************************************************************/
  void I32(std::int32_t value) { U32(static_cast<std::uint32_t>(value)); }
  /***************************************************************************
    函数名称：U64
    功    能：写入64 位无符号整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  void U64(std::uint64_t value) {
    for (int i = 0; i < 8; ++i) {
      U8(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
    }
  }
  /***************************************************************************
    函数名称：Str
    功    能：写入字符串。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：处理过程中调用 U32、data.append。
   ***************************************************************************/
  void Str(const std::string& value) {
    U32(static_cast<std::uint32_t>(value.size()));
    data.append(value);
  }
};

/***************************************************************************
  类型名称：BinReader
  功    能：保存二进制读取器相关的pos、成功。
  说    明：通过 U8、Bool、U32 提供相关操作。
 ***************************************************************************/
class BinReader {
 public:
  /***************************************************************************
    函数名称：BinReader
    功    能：初始化 BinReader 对象，接收数据。
    输入参数：data：待处理的数据。
    返 回 值：无。
    说    明：由 BinReader 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit BinReader(const std::string& data) : data_(data) {}

  /***************************************************************************
    函数名称：U8
    功    能：读取单字节整数。
    输入参数：无。
    返 回 值：本次读取的单字节整数。
    说    明：由 BinReader 提供，使用当前实例的状态。
   ***************************************************************************/
  std::uint8_t U8() {
    if (!ok_ || pos_ + 1 > data_.size()) {
      ok_ = false;
      return 0;
    }
    return static_cast<std::uint8_t>(data_[pos_++]);
  }
  /***************************************************************************
    函数名称：Bool
    功    能：读取布尔标记。
    输入参数：无。
    返 回 值：本次读取的布尔标记。
    说    明：以 U8() != 0 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool Bool() { return U8() != 0; }
  /***************************************************************************
    函数名称：U32
    功    能：读取32 位无符号整数。
    输入参数：无。
    返 回 值：本次读取的32 位无符号整数。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  std::uint32_t U32() {
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
      value |= static_cast<std::uint32_t>(U8()) << (8 * i);
    }
    return value;
  }
  /***************************************************************************
    函数名称：I32
    功    能：读取32 位有符号整数。
    输入参数：无。
    返 回 值：本次读取的32 位有符号整数。
    说    明：以 static_cast<std::int32_t>(U32()) 为依据。
   ***************************************************************************/
  std::int32_t I32() { return static_cast<std::int32_t>(U32()); }
  /***************************************************************************
    函数名称：U64
    功    能：读取64 位无符号整数。
    输入参数：无。
    返 回 值：本次读取的64 位无符号整数。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  std::uint64_t U64() {
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i) {
      value |= static_cast<std::uint64_t>(U8()) << (8 * i);
    }
    return value;
  }
  /***************************************************************************
    函数名称：Str
    功    能：读取字符串。
    输入参数：无。
    返 回 值：本次读取的字符串。
    说    明：以 Bytes(size) 为依据。
   ***************************************************************************/
  std::string Str() {
    const std::uint32_t size = U32();
    return Bytes(size);
  }
  /***************************************************************************
    函数名称：Bytes
    功    能：读取字节序列。
    输入参数：size：本次处理的大小。
    返 回 值：本次读取的字节序列。
    说    明：处理过程中调用 data_.substr。
   ***************************************************************************/
  std::string Bytes(std::size_t size) {
    if (!ok_ || pos_ + size > data_.size()) {
      ok_ = false;
      return {};
    }
    std::string value = data_.substr(pos_, size);
    pos_ += size;
    return value;
  }
  /***************************************************************************
    函数名称：ok
    功    能：计算标志中的读取成功。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 ok_。
   ***************************************************************************/
  bool ok() const { return ok_; }
  /***************************************************************************
    函数名称：Done
    功    能：完成。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 ok_ && pos_ == data_.size() 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool Done() const { return ok_ && pos_ == data_.size(); }

 private:
  const std::string& data_;
  std::size_t pos_ = 0;
  bool ok_ = true;
};

}  // namespace

namespace cocosthespire {

/***************************************************************************
  函数名称：SaveFilePath
  功    能：存档文件路径。
  输入参数：无。
  返 回 值：存档文件路径对应的文本。
  说    明：以 ActiveSavePath().u8string() 为依据。
 ***************************************************************************/
std::string SaveFilePath() { return ActiveSavePath().u8string(); }

/***************************************************************************
  函数名称：HasSaveFile
  功    能：检查是否存在存档文件。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 ActiveSavePath。
 ***************************************************************************/
bool HasSaveFile() {
  std::error_code error;
  return std::filesystem::is_regular_file(ActiveSavePath(), error);
}

/***************************************************************************
  函数名称：DeleteSaveFile
  功    能：删除存档文件。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 HasSaveFile、ActiveSavePath。
 ***************************************************************************/
bool DeleteSaveFile() {
  if (!HasSaveFile()) {
    return true;
  }
  std::error_code error;
  std::filesystem::remove(ActiveSavePath(), error);
  return !error;
}

/***************************************************************************
  函数名称：GameSession::AbandonGame
  功    能：放弃游戏。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsTutorial、run_->CanAbandon、ActiveSavePath。
 ***************************************************************************/
bool GameSession::AbandonGame() {
  if (!run_ || IsTutorial() || !run_->CanAbandon()) return false;
  const auto path = ActiveSavePath();
  if (path.empty()) return false;

  std::pair<int, int> hp_at_exit{hp(), max_hp()};
  if (active_battle_ && battle_client_) {
    if (const auto snapshot = battle_client_->latestSnapshot();
        snapshot && snapshot->stamp.battle == active_battle_ &&
        !snapshot->players.empty()) {
      const auto& player = snapshot->players.front().combatant;
      hp_at_exit = {player.hp, player.maxHp};
    }
  }

  std::error_code error;
  const auto status = std::filesystem::symlink_status(path, error);
  const bool absent = status.type() == std::filesystem::file_type::not_found &&
                      (!error || error == std::errc::no_such_file_or_directory);
  if (!absent && (error || !std::filesystem::is_regular_file(status)))
    return false;

  // 提交前暂时隐藏旧存档，权威端拒绝请求时保留旧档。
  std::filesystem::path retired_dir, retired_file;
  if (!absent) {
    std::random_device random;
    retired_dir = path;
    retired_dir += ".abandoned-" + std::to_string(random()) + "-" +
                   std::to_string(random());
    retired_file = retired_dir / path.filename();
    if (!std::filesystem::create_directory(retired_dir, error)) return false;
    std::filesystem::rename(path, retired_file, error);
    if (error) {
      std::filesystem::remove(retired_dir, error);
      return false;
    }
  }

  bool abandoned = false;
  try {
    abandoned = run_->Abandon();
  } catch (const std::exception&) {
  }
  if (!retired_file.empty()) {
    if (abandoned)
      std::filesystem::remove(retired_file, error);
    else
      std::filesystem::rename(retired_file, path, error);
    if (!error) std::filesystem::remove(retired_dir, error);
  }
  if (!abandoned) return false;

  abandoned_hp_ = hp_at_exit;
  active_battle_.reset();
  finished_battle_.reset();
  card_reward_rarity_.reset();
  resume_room_ = false;
  event_victory_unsaved_ = false;
  room_transaction_open_ = false;
  ClearRoomEntry();
  ArchiveTerminalStatistics();
  return true;
}

/***************************************************************************
  函数名称：GameSession::SaveSnapshot
  功    能：存档快照。
  输入参数：path：目标文件路径；checkpoint：用于恢复进度的检查点；resume_room：是否恢复当前房间；
            next_battle_id：下一场战斗编号；cards_played：已打出的卡牌数；
            damage_dealt：已造成的伤害；random_state：随机引擎状态。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsTutorial、writer.Str、writer.U32。
 ***************************************************************************/
bool GameSession::SaveSnapshot(
    const std::string& path,
    const cts::content::AdventureCheckpoint& checkpoint, bool resume_room,
    std::uint64_t next_battle_id, int cards_played, int damage_dealt,
    const std::string& random_state) const {
  if (IsTutorial() || path.empty() || run_ == nullptr || random_ == nullptr) {
    return false;
  }
  BinWriter writer;
  writer.Str("CTSSAVE1");
  writer.U32(2);
  writer.Bool(resume_room);
  writer.U32(character_.definition_id);
  writer.U32(seed_);
  writer.I32(current_node_);
  writer.U64(next_battle_id);
  writer.I32(cards_played);
  writer.I32(damage_dealt);
  writer.Str(random_state);
  const std::string blob = cts::content::EncodeAdventure(checkpoint);
  if (blob.empty()) return false;
  writer.U32(static_cast<std::uint32_t>(blob.size()));
  writer.data.append(blob);

  try {
    const auto destination = std::filesystem::u8path(path);
    std::error_code error;
    if (const auto directory = destination.parent_path(); !directory.empty()) {
      std::filesystem::create_directories(directory, error);
      if (error) return false;
    }
    std::random_device random;
    auto temp = destination;
    temp += ".tmp-" + std::to_string(random()) + "-" + std::to_string(random());
    if (std::filesystem::exists(temp, error) || error) return false;
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(writer.data.data(),
              static_cast<std::streamsize>(writer.data.size()));
    out.flush();
    if (!out) {
      out.close();
      std::filesystem::remove(temp, error);
      return false;
    }
    out.close();
    if (!out || !ReplaceFileAtomically(temp, destination)) {
      std::filesystem::remove(temp, error);
      return false;
    }
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

/***************************************************************************
  函数名称：GameSession::WriteLiveCheckpoint
  功    能：写入存活检查点。
  输入参数：path：目标文件路径；resume_room：是否恢复当前房间。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsTutorial、run_->Checkpoint、SaveSnapshot。
 ***************************************************************************/
bool GameSession::WriteLiveCheckpoint(const std::string& path,
                                      bool resume_room) const {
  if (IsTutorial() || run_ == nullptr || active_battle_ || random_ == nullptr) {
    return false;
  }
  const auto checkpoint = run_->Checkpoint();
  if (!checkpoint) {
    // 战斗中或战后普通选牌尚未结束时没有可序列化的当前状态。
    return false;
  }
  return SaveSnapshot(path, *checkpoint, resume_room, next_battle_id_,
                      cards_played_, damage_dealt_, random_->SaveState());
}

/***************************************************************************
  函数名称：GameSession::SaveGame
  功    能：写入当前单机冒险的检查点。
  输入参数：path：目标文件路径。
  返 回 值：成功保存时为 true，否则为 false。
  说    明：要求存在冒险、房间事务已结束且当前房间可保存。
 ***************************************************************************/
bool GameSession::SaveGame(const std::string& path) const {
  return run_ != nullptr && !room_transaction_open_ && CanSaveCompletedRoom() &&
         WriteLiveCheckpoint(path, false);
}

/***************************************************************************
  函数名称：GameSession::CanLeaveCompletedRoom
  功    能：判断能否离开完成房间。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 IsTutorial、CanSaveCompletedRoom、run_->Checkpoint。
 ***************************************************************************/
bool GameSession::CanLeaveCompletedRoom() const {
  return room_transaction_open_ && !event_victory_unsaved_ && !IsTutorial() &&
         run_ && !active_battle_ && CanSaveCompletedRoom() &&
         run_->Checkpoint().has_value();
}

/***************************************************************************
  函数名称：GameSession::LeaveCompletedRoomWithoutSaving
  功    能：离开完成房间缺少保存。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 CanLeaveCompletedRoom、ClearRoomEntry、ClearResumeRoom。
 ***************************************************************************/
bool GameSession::LeaveCompletedRoomWithoutSaving() {
  if (!CanLeaveCompletedRoom()) return false;
  room_transaction_open_ = false;
  ClearRoomEntry();
  ClearResumeRoom();
  return true;
}

/***************************************************************************
  函数名称：GameSession::SaveCompletedRoom
  功    能：保存已完成房间的最新进度。
  输入参数：path：目标文件路径。
  返 回 值：写入成功时为 true，否则为 false。
  说    明：成功写入后关闭房间事务并清除入口记录。
 ***************************************************************************/
bool GameSession::SaveCompletedRoom(const std::string& path) {
  if (!room_transaction_open_ || event_victory_unsaved_ ||
      !CanSaveCompletedRoom() || !WriteLiveCheckpoint(path, false)) {
    return false;
  }
  room_transaction_open_ = false;
  ClearRoomEntry();
  ClearResumeRoom();
  return true;
}

/***************************************************************************
  函数名称：GameSession::CanContinueWonEvent
  功    能：判断能否继续获胜事件。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 current_event。
 ***************************************************************************/
bool GameSession::CanContinueWonEvent() const {
  /***************************************************************************
    类型名称：Phase
    功    能：为阶段定义类型别名。
    说    明：对应 cts::content::EventPhase，用于应用公共层中的阶段。
   ***************************************************************************/
  using Phase = cts::content::EventPhase;
  const auto* event = current_event();
  return event_victory_unsaved_ && event && event->victoryRound > 0 &&
         (event->phase == Phase::Reward || event->phase == Phase::Rematch);
}

/***************************************************************************
  函数名称：GameSession::ContinueWonEventWithoutSaving
  功    能：继续获胜事件缺少保存。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 CanContinueWonEvent、IsTutorial、run_->Checkpoint。
 ***************************************************************************/
bool GameSession::ContinueWonEventWithoutSaving() {
  if (!CanContinueWonEvent() || IsTutorial() || !room_transaction_open_ ||
      active_battle_ || !run_ || !run_->Checkpoint())
    return false;
  ClearRoomEntry();
  event_victory_unsaved_ = false;
  return true;
}

/***************************************************************************
  函数名称：GameSession::SaveWonEvent
  功    能：存档获胜事件。
  输入参数：path：目标文件路径。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 CanContinueWonEvent、WriteLiveCheckpoint。
 ***************************************************************************/
bool GameSession::SaveWonEvent(const std::string& path) {
  if (!CanContinueWonEvent() || !WriteLiveCheckpoint(path, false)) {
    return false;
  }
  // 继续游戏由已保存的 Reward/Rematch 恢复，不能回到战前的入口。
  event_victory_unsaved_ = false;
  rollback_save_path_ = path;
  return true;
}

/***************************************************************************
  函数名称：GameSession::SaveRoomEntry
  功    能：保存或保留当前房间的入场检查点。
  输入参数：path：目标文件路径。
  返 回 值：已有检查点有效或写入成功时为 true，否则为 false。
  说    明：教程及未保存的事件胜利阶段拒绝回退，续房优先复用已有记录。
 ***************************************************************************/
bool GameSession::SaveRoomEntry(const std::string& path) {
  if (IsTutorial() || event_victory_unsaved_) {
    return false;
  }
  if (room_transaction_open_ && !rollback_save_path_.empty()) {
    // 续房、事件战暂停退出、加赛退出都只使用现有检查点，不触碰磁盘内容。
    std::error_code error;
    return path == rollback_save_path_ &&
           std::filesystem::is_regular_file(std::filesystem::u8path(path),
                                            error);
  }
  if (run_ == nullptr || random_ == nullptr || !room_entry_ ||
      room_entry_->node != current_node_) {
    return false;
  }
  // 失败后仍可重试固定的入口快照。首次写入成功后由 rollback_save_path_ 保护旧档。
  const bool saved =
      SaveSnapshot(path, room_entry_->checkpoint, true,
                   room_entry_->next_battle_id, room_entry_->cards_played,
                   room_entry_->damage_dealt, room_entry_->random_state);
  if (saved && room_transaction_open_) rollback_save_path_ = path;
  return saved;
}

/***************************************************************************
  函数名称：GameSession::LoadGame
  功    能：读取单机存档并恢复冒险。
  输入参数：path：目标文件路径。
  返 回 值：读取和恢复成功时为 true，否则为 false。
  说    明：教程禁用读档，文件打开失败时直接返回。
 ***************************************************************************/
bool GameSession::LoadGame(const std::string& path) {
  if (IsTutorial()) {
    return false;
  }
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  if (!in) {
    return false;
  }
  const std::string data((std::istreambuf_iterator<char>(in)),
                         std::istreambuf_iterator<char>());
  BinReader reader(data);
  if (reader.Str() != "CTSSAVE1") {
    return false;
  }
  const std::uint32_t version = reader.U32();
  if (version != 1 && version != 2) {
    return false;
  }
  const bool resume_room = version >= 2 ? reader.Bool() : false;
  const std::uint32_t character_id = reader.U32();
  const std::uint32_t seed = reader.U32();
  const int current_node = reader.I32();
  const std::uint64_t next_battle_id = reader.U64();
  const int cards_played = reader.I32();
  const int damage_dealt = reader.I32();
  const std::string random_state = reader.Str();
  const std::uint32_t blob_size = reader.U32();
  const std::string blob = reader.Bytes(blob_size);
  if (!reader.Done()) {
    return false;
  }
  const auto checkpoint = cts::content::DecodeAdventure(blob);
  if (!checkpoint) {
    return false;
  }
  try {
    auto loaded_run = std::make_unique<cts::content::AdventureRun>(*checkpoint);
    if (!checkpoint->statistics || !checkpoint->statistics->assisted) {
      loaded_run->SetReplayCapture(OpenLocalReplayRecorder());
    }
    auto loaded_client = std::make_unique<cts::content::AdventureBattleClient>(
        *loaded_run, battle::PlayerId{1});
    auto loaded_random = std::make_unique<UiRandom>(0);
    if (!loaded_random->LoadState(random_state)) {
      return false;
    }
    CharacterData loaded_character = BuildCharacterData(character_id);
    if (loaded_character.name.empty()) {
      return false;
    }
    run_ = std::move(loaded_run);
    battle_client_ = std::move(loaded_client);
    random_ = std::move(loaded_random);
    character_ = std::move(loaded_character);
    seed_ = seed;
    current_node_ = current_node;
    next_battle_id_ = next_battle_id;
    cards_played_ = cards_played;
    damage_dealt_ = damage_dealt;
    active_battle_.reset();
    finished_battle_.reset();
    card_reward_rarity_.reset();
    ClearRoomEntry();
    event_victory_unsaved_ = false;
    resume_room_ = resume_room;
    const NodeType type = current_node_type();
    const bool deferred_room =
        type == NodeType::kShop || type == NodeType::kEvent;
    room_transaction_open_ =
        deferred_room && (resume_room || !CanSaveCompletedRoom());
    if (room_transaction_open_) rollback_save_path_ = path;
    if (resume_room) {
      room_entry_ =
          RoomEntrySnapshot{*checkpoint,  current_node, next_battle_id,
                            cards_played, damage_dealt, random_state};
    }
    RefreshCaches();
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

}  // namespace cocosthespire
