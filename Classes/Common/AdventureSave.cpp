#include "Common/AdventureSave.h"

#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <random>
#include <string>
#include <utility>

#include "cocos2d.h"

#include "Common/GameSession.h"
#include "Content/AdventureSave.h"

namespace {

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
    return cocos2d::FileUtils::getInstance()->getWritablePath() + "cts_save.dat";
}

bool HasSaveFile()
{
    return cocos2d::FileUtils::getInstance()->isFileExist(SaveFilePath());
}

bool DeleteSaveFile()
{
    if (!HasSaveFile())
    {
        return true;
    }
    return std::remove(SaveFilePath().c_str()) == 0;
}

bool GameSession::SaveSnapshot(const std::string& path,
                               const cts::content::AdventureCheckpoint& checkpoint,
                               bool resume_room, std::uint64_t next_battle_id, int cards_played,
                               int damage_dealt, const std::string& random_state) const
{
    if (run_ == nullptr || random_ == nullptr)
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
    writer.U32(static_cast<std::uint32_t>(blob.size()));
    writer.data.append(blob);

    try
    {
        const auto destination = std::filesystem::u8path(path);
        std::random_device random;
        auto temp = destination;
        temp += ".tmp-" + std::to_string(random()) + "-" + std::to_string(random());
        std::error_code error;
        if (std::filesystem::exists(temp, error) || error) return false;
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(writer.data.data(), static_cast<std::streamsize>(writer.data.size()));
        out.close();
        if (out) std::filesystem::rename(temp, destination, error);
        if (!out || error)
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

bool GameSession::SaveGame(const std::string& path) const
{
    if (run_ == nullptr || active_battle_ || random_ == nullptr)
    {
        return false;
    }
    const auto checkpoint = run_->Checkpoint();
    if (!checkpoint)
    {
        // 战斗中或奖励尚未确认时没有稳定的冒险快照，不能写入半场存档。
        return false;
    }
    return SaveSnapshot(path, *checkpoint, false, next_battle_id_, cards_played_, damage_dealt_,
                        random_->SaveState());
}

bool GameSession::SaveRoomEntry(const std::string& path) const
{
    if (run_ == nullptr || random_ == nullptr || !room_entry_)
    {
        return false;
    }
    return SaveSnapshot(path, room_entry_->checkpoint, true, room_entry_->next_battle_id,
                        room_entry_->cards_played, room_entry_->damage_dealt,
                        room_entry_->random_state);
}

bool GameSession::LoadGame(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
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
        room_entry_.reset();
        resume_room_ = false;
        if (resume_room)
        {
            room_entry_ = RoomEntrySnapshot{*checkpoint, next_battle_id, cards_played,
                                            damage_dealt, random_state};
            resume_room_ = true;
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
