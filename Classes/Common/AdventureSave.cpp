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

std::filesystem::path SaveDirectory()
{
#if defined(_WIN32)
    if (const auto size = GetEnvironmentVariableW(L"CTS_SAVE_DIR", nullptr, 0); size != 0)
    {
        std::wstring override_dir(size, L'\0');
        const auto length = GetEnvironmentVariableW(L"CTS_SAVE_DIR", override_dir.data(), size);
        if (length == 0 || length >= size)
        {
            return {};
        }
        override_dir.resize(length);
        std::filesystem::path path(override_dir);
        // An invalid override must not fall through to the player's live save.
        return path.is_absolute() ? path : std::filesystem::path{};
    }

    // Keep official builds on the original save path, regardless of release version.
    std::wstring executable(32768, L'\0');
    const auto capacity = static_cast<DWORD>(executable.size());
    const auto length = GetModuleFileNameW(nullptr, executable.data(), capacity);
    if (length == 0 || length >= capacity)
    {
        return {};
    }
    executable.resize(length);
    static const std::wregex official_name(LR"(CocosTheSpire(-v[0-9]+\.[0-9]+\.[0-9]+)?\.exe)",
                                           std::regex_constants::icase);
    if (std::regex_match(std::filesystem::path(executable).filename().native(), official_name))
    {
        wchar_t local_app_data[MAX_PATH]{};
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT,
                                      local_app_data)))
        {
            return std::filesystem::path(local_app_data) / L"CocosTheSpire";
        }
        return {};
    }
#endif
    // Developer copies keep the engine's executable-specific writable directory.
    return std::filesystem::u8path(cocos2d::FileUtils::getInstance()->getWritablePath());
}

const std::filesystem::path& ActiveSavePath()
{
    static const auto path = [] {
        const auto directory = SaveDirectory();
        return directory.empty() ? std::filesystem::path{} : directory / "cts_save.dat";
    }();
    return path;
}

bool ReplaceFileAtomically(const std::filesystem::path& from,
                           const std::filesystem::path& to)
{
#if defined(_WIN32)
    return MoveFileExW(from.c_str(), to.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code error;
    std::filesystem::rename(from, to, error);
    return !error;
#endif
}

class BinWriter
{
public:
    std::string data;

    void U8(std::uint8_t value)
    {
        data.push_back(static_cast<char>(value));
    }
    void Bool(bool value)
    {
        U8(value ? 1u : 0u);
    }
    void U32(std::uint32_t value)
    {
        for (int i = 0; i < 4; ++i)
        {
            U8(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
        }
    }
    void I32(std::int32_t value)
    {
        U32(static_cast<std::uint32_t>(value));
    }
    void U64(std::uint64_t value)
    {
        for (int i = 0; i < 8; ++i)
        {
            U8(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
        }
    }
    void Str(const std::string& value)
    {
        U32(static_cast<std::uint32_t>(value.size()));
        data.append(value);
    }
};

class BinReader
{
public:
    explicit BinReader(const std::string& data) : data_(data)
    {
    }

    std::uint8_t U8()
    {
        if (!ok_ || pos_ + 1 > data_.size())
        {
            ok_ = false;
            return 0;
        }
        return static_cast<std::uint8_t>(data_[pos_++]);
    }
    bool Bool()
    {
        return U8() != 0;
    }
    std::uint32_t U32()
    {
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i)
        {
            value |= static_cast<std::uint32_t>(U8()) << (8 * i);
        }
        return value;
    }
    std::int32_t I32()
    {
        return static_cast<std::int32_t>(U32());
    }
    std::uint64_t U64()
    {
        std::uint64_t value = 0;
        for (int i = 0; i < 8; ++i)
        {
            value |= static_cast<std::uint64_t>(U8()) << (8 * i);
        }
        return value;
    }
    std::string Str()
    {
        const std::uint32_t size = U32();
        return Bytes(size);
    }
    std::string Bytes(std::size_t size)
    {
        if (!ok_ || pos_ + size > data_.size())
        {
            ok_ = false;
            return {};
        }
        std::string value = data_.substr(pos_, size);
        pos_ += size;
        return value;
    }
    bool ok() const
    {
        return ok_;
    }
    bool Done() const
    {
        return ok_ && pos_ == data_.size();
    }

private:
    const std::string& data_;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

} // namespace

namespace cocosthespire {

std::string SaveFilePath()
{
    return ActiveSavePath().u8string();
}

bool HasSaveFile()
{
    std::error_code error;
    return std::filesystem::is_regular_file(ActiveSavePath(), error);
}

bool DeleteSaveFile()
{
    if (!HasSaveFile())
    {
        return true;
    }
    std::error_code error;
    std::filesystem::remove(ActiveSavePath(), error);
    return !error;
}

bool GameSession::AbandonGame()
{
    if (!run_ || IsTutorial() || !run_->CanAbandon()) return false;
    const auto path = ActiveSavePath();
    if (path.empty()) return false;

    std::pair<int, int> hp_at_exit{hp(), max_hp()};
    if (active_battle_ && battle_client_)
    {
        if (const auto snapshot = battle_client_->latestSnapshot();
            snapshot && snapshot->stamp.battle == active_battle_ && !snapshot->players.empty())
        {
            const auto& player = snapshot->players.front().combatant;
            hp_at_exit = {player.hp, player.maxHp};
        }
    }

    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    const bool absent = status.type() == std::filesystem::file_type::not_found &&
                        (!error || error == std::errc::no_such_file_or_directory);
    if (!absent && (error || !std::filesystem::is_regular_file(status))) return false;

    // Hide the old continue file before committing, but retain it if the authority rejects the request.
    std::filesystem::path retired_dir, retired_file;
    if (!absent)
    {
        std::random_device random;
        retired_dir = path;
        retired_dir += ".abandoned-" + std::to_string(random()) + "-" + std::to_string(random());
        retired_file = retired_dir / path.filename();
        if (!std::filesystem::create_directory(retired_dir, error)) return false;
        std::filesystem::rename(path, retired_file, error);
        if (error)
        {
            std::filesystem::remove(retired_dir, error);
            return false;
        }
    }

    bool abandoned = false;
    try
    {
        abandoned = run_->Abandon();
    }
    catch (const std::exception&)
    {
    }
    if (!retired_file.empty())
    {
        if (abandoned) std::filesystem::remove(retired_file, error);
        else std::filesystem::rename(retired_file, path, error);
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

bool GameSession::SaveSnapshot(const std::string& path,
                               const cts::content::AdventureCheckpoint& checkpoint,
                               bool resume_room, std::uint64_t next_battle_id, int cards_played,
                               int damage_dealt, const std::string& random_state) const
{
    if (IsTutorial() || path.empty() || run_ == nullptr || random_ == nullptr)
    {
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
    const std::string blob =
        cts::content::EncodeAdventure(checkpoint);
    if (blob.empty()) return false;
    writer.U32(static_cast<std::uint32_t>(blob.size()));
    writer.data.append(blob);

    try
    {
        const auto destination = std::filesystem::u8path(path);
        std::error_code error;
        if (const auto directory = destination.parent_path(); !directory.empty())
        {
            std::filesystem::create_directories(directory, error);
            if (error) return false;
        }
        std::random_device random;
        auto temp = destination;
        temp += ".tmp-" + std::to_string(random()) + "-" + std::to_string(random());
        if (std::filesystem::exists(temp, error) || error) return false;
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(writer.data.data(), static_cast<std::streamsize>(writer.data.size()));
        out.flush();
        if (!out)
        {
            out.close();
            std::filesystem::remove(temp, error);
            return false;
        }
        out.close();
        if (!out || !ReplaceFileAtomically(temp, destination))
        {
            std::filesystem::remove(temp, error);
            return false;
        }
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

bool GameSession::WriteLiveCheckpoint(const std::string& path, bool resume_room) const
{
    if (IsTutorial() || run_ == nullptr || active_battle_ || random_ == nullptr)
    {
        return false;
    }
    const auto checkpoint = run_->Checkpoint();
    if (!checkpoint)
    {
        // 战斗中或战后普通选牌尚未结束时没有可序列化的当前状态。
        return false;
    }
    return SaveSnapshot(path, *checkpoint, resume_room, next_battle_id_, cards_played_,
                        damage_dealt_, random_->SaveState());
}

bool GameSession::SaveGame(const std::string& path) const
{
    return run_ != nullptr && !room_transaction_open_ && CanSaveCompletedRoom() &&
           WriteLiveCheckpoint(path, false);
}

bool GameSession::CanLeaveCompletedRoom() const
{
    return room_transaction_open_ && !event_victory_unsaved_ && !IsTutorial() &&
           run_ && !active_battle_ && CanSaveCompletedRoom() && run_->Checkpoint().has_value();
}

bool GameSession::LeaveCompletedRoomWithoutSaving()
{
    if (!CanLeaveCompletedRoom()) return false;
    room_transaction_open_ = false;
    ClearRoomEntry();
    ClearResumeRoom();
    return true;
}

bool GameSession::SaveCompletedRoom(const std::string& path)
{
    if (!room_transaction_open_ || event_victory_unsaved_ || !CanSaveCompletedRoom() ||
        !WriteLiveCheckpoint(path, false))
    {
        return false;
    }
    room_transaction_open_ = false;
    ClearRoomEntry();
    ClearResumeRoom();
    return true;
}

bool GameSession::CanContinueWonEvent() const
{
    using Phase = cts::content::EventPhase;
    const auto* event = current_event();
    return event_victory_unsaved_ && event && event->victoryRound > 0 &&
           (event->phase == Phase::Reward || event->phase == Phase::Rematch);
}

bool GameSession::ContinueWonEventWithoutSaving()
{
    if (!CanContinueWonEvent() || IsTutorial() || !room_transaction_open_ ||
        active_battle_ || !run_ || !run_->Checkpoint()) return false;
    ClearRoomEntry();
    event_victory_unsaved_ = false;
    return true;
}

bool GameSession::SaveWonEvent(const std::string& path)
{
    if (!CanContinueWonEvent() || !WriteLiveCheckpoint(path, false))
    {
        return false;
    }
    // 继续游戏由已保存的 Reward/Rematch 恢复，不能回到战前的入口。
    event_victory_unsaved_ = false;
    rollback_save_path_ = path;
    return true;
}

bool GameSession::SaveRoomEntry(const std::string& path)
{
    if (IsTutorial() || event_victory_unsaved_)
    {
        return false;
    }
    if (room_transaction_open_ && !rollback_save_path_.empty())
    {
        // 续房、事件战暂停退出、加赛退出都只使用现有检查点，不触碰磁盘内容。
        std::error_code error;
        return path == rollback_save_path_ &&
               std::filesystem::is_regular_file(std::filesystem::u8path(path), error);
    }
    if (run_ == nullptr || random_ == nullptr || !room_entry_ || room_entry_->node != current_node_)
    {
        return false;
    }
    // 失败后仍可重试固定的入口快照。首次写入成功后由 rollback_save_path_ 保护旧档。
    const bool saved = SaveSnapshot(path, room_entry_->checkpoint, true, room_entry_->next_battle_id,
                                    room_entry_->cards_played, room_entry_->damage_dealt,
                                    room_entry_->random_state);
    if (saved && room_transaction_open_) rollback_save_path_ = path;
    return saved;
}

bool GameSession::LoadGame(const std::string& path)
{
    if (IsTutorial())
    {
        return false;
    }
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in)
    {
        return false;
    }
    const std::string data((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    BinReader reader(data);
    if (reader.Str() != "CTSSAVE1")
    {
        return false;
    }
    const std::uint32_t version = reader.U32();
    if (version != 1 && version != 2)
    {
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
    if (!reader.Done())
    {
        return false;
    }
    const auto checkpoint = cts::content::DecodeAdventure(blob);
    if (!checkpoint)
    {
        return false;
    }
    try
    {
        auto loaded_run =
            std::make_unique<cts::content::AdventureRun>(*checkpoint);
        if (!checkpoint->statistics || !checkpoint->statistics->assisted)
        {
            loaded_run->SetReplayCapture(OpenLocalReplayRecorder());
        }
        auto loaded_client = std::make_unique<cts::content::AdventureBattleClient>(
            *loaded_run, battle::PlayerId{1});
        auto loaded_random = std::make_unique<UiRandom>(0);
        if (!loaded_random->LoadState(random_state))
        {
            return false;
        }
        CharacterData loaded_character = BuildCharacterData(character_id);
        if (loaded_character.name.empty())
        {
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
        const bool deferred_room = type == NodeType::kShop || type == NodeType::kEvent;
        room_transaction_open_ = deferred_room && (resume_room || !CanSaveCompletedRoom());
        if (room_transaction_open_) rollback_save_path_ = path;
        if (resume_room)
        {
            room_entry_ = RoomEntrySnapshot{*checkpoint, current_node, next_battle_id,
                                            cards_played, damage_dealt, random_state};
        }
        RefreshCaches();
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

} // namespace cocosthespire
