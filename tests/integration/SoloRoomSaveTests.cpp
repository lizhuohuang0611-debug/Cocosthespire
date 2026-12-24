#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

#include "Common/AdventureSave.h"
#include "Common/GameSession.h"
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

void Check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

struct PrivateSaveDirectory
{
    explicit PrivateSaveDirectory(const fs::path& base)
        : path(base / (L"solo-save-测试-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                       std::to_wstring(GetTickCount64())))
    {
        Check(path.is_absolute() && fs::create_directory(path), "private save directory unavailable");
        Check(SetEnvironmentVariableW(L"CTS_SAVE_DIR", path.c_str()) != 0, "CTS_SAVE_DIR failed");
    }

    ~PrivateSaveDirectory()
    {
        std::error_code error;
        fs::remove_all(path, error);
    }

    fs::path path;
};

std::string ReadFile(const std::string& path)
{
    std::ifstream file(fs::u8path(path), std::ios::binary);
    Check(static_cast<bool>(file), "could not read private save");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

StageMap Route(std::initializer_list<RoomType> types)
{
    StageMap route;
    route.stage = 1;
    route.boss = StageBoss::Taotie;
    for (const auto type : types)
    {
        const auto index = route.nodes.size();
        if (index) route.nodes.back().next.push_back(index);
        route.nodes.push_back({1, static_cast<int>(index + 1), type, {}});
    }
    return route;
}

// Fixture using the original CTSSAVE1 envelope (v1 lacks the room-resume byte).
void WriteOldSave(const std::string& path, const AdventureRun& run, unsigned version,
                  bool resume = false)
{
    const auto checkpoint = run.Checkpoint();
    Check(checkpoint.has_value(), "fixture requires a stable checkpoint");
    std::string bytes;
    const auto number = [&](std::uint64_t value, int width = 4) {
        for (int i = 0; i < width; ++i) bytes.push_back(static_cast<char>(value >> (8 * i)));
    };
    const auto text = [&](std::string_view value) {
        number(value.size());
        bytes.append(value);
    };
    text("CTSSAVE1");
    number(version);
    if (version >= 2) number(resume, 1);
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

void CheckShop(const std::string& path)
{
    auto& session = GameSession::Get();
    AdventureRun start({{kPlayer, kIroncladCharacter}}, Route({RoomType::Shop, RoomType::Shop}), 236);
    WriteOldSave(path, start, 1);
    Check(session.LoadGame(path) && !session.ShouldResumeRoom(), "legacy v1 map load");
    Check(session.DebugAddGold(999) && session.EnterNode(0) && session.HasOpenRoomTransaction() &&
              session.SaveRoomEntry(path), "shop entrance checkpoint");
    const int gold = session.gold();
    const auto deck = session.deck().size();
    const auto stock = session.OpenShopStock().value();
    const auto removal = session.ShopRemovalPrice().value();
    const std::string entry = ReadFile(path);
    const auto entryTime = fs::last_write_time(fs::u8path(path));
    Check(session.BuyShopCard(0) && session.BuyShopPotion(0) && session.RemoveShopCard(0),
          "shop transactions");
    Check(session.EnterNode(0) && session.SaveRoomEntry(path) && !session.SaveGame(path) &&
              !session.EnterNode(1) && ReadFile(path) == entry &&
              fs::last_write_time(fs::u8path(path)) == entryTime,
          "transactions or reopening changed the fixed checkpoint");
    session.Reset();
    Check(session.LoadGame(path) && session.ShouldResumeRoom() && session.EnterNode(0) &&
              session.gold() == gold && session.deck().size() == deck && session.held_potions().empty() &&
              session.ShopRemovalPrice() == removal, "shop rollback did not restore resources");
    const auto reopened = session.OpenShopStock().value();
    Check(reopened.cards.at(0).card.definition == stock.cards.at(0).card.definition &&
              reopened.cards.at(0).price == stock.cards.at(0).price && !reopened.cards.at(0).sold &&
              reopened.potions.at(0).potion == stock.potions.at(0).potion && !reopened.potions.at(0).sold,
          "rollback rerolled or depleted the shelf");
    Check(session.BuyShopCard(0) && session.BuyShopPotion(0), "purchase after continuing");
    const int spent = session.gold();
    const HANDLE locked = CreateFileW(fs::u8path(path).c_str(), GENERIC_READ, FILE_SHARE_READ,
                                     nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    Check(locked != INVALID_HANDLE_VALUE, "cannot lock private save for failure test");
    const bool completionWhileLocked = session.SaveCompletedRoom(path);
    CloseHandle(locked);
    Check(!completionWhileLocked && session.HasOpenRoomTransaction() && ReadFile(path) == entry,
          "failed commit did not preserve old checkpoint and room state");
    Check(session.SaveCompletedRoom(path) && !session.HasRoomEntryCheckpoint() &&
              !session.SaveRoomEntry(path), "return to map did not invalidate obsolete entrance");
    Check(session.LoadGame(path) && !session.ShouldResumeRoom() && !session.HasOpenRoomTransaction() &&
              session.gold() == spent && session.deck().size() == deck + 1 &&
              session.held_potions().size() == 1 && session.OpenShopStock()->cards.at(0).sold &&
              session.EnterNode(1), "completed purchase or route did not survive Continue");
}

void StartEvent(const std::string& path, EventId id)
{
    auto& session = GameSession::Get();
    const auto route = Route({RoomType::Campfire, RoomType::Campfire, RoomType::Campfire,
                              RoomType::Campfire, RoomType::Campfire, RoomType::Event, RoomType::Shop});
    std::set<EventId> seen;
    for (const auto& info : EventCatalog()) if (info.id != id) seen.insert(info.id);
    for (unsigned seed = 0; seed < 64; ++seed)
    {
        AdventureRun run({{kPlayer, kIroncladCharacter}}, route, seed, seen);
        for (int i = 0; i < 5; ++i)
        {
            Check(run.Enter(i).has_value() && run.Camp(kPlayer, CampAction::Rest), "event approach");
        }
        AdventureRun preview(*run.Checkpoint());
        if (!preview.Enter(5) || !preview.Rooms().Current()) continue;
        WriteOldSave(path, run, 2);
        Check(session.LoadGame(path) && session.EnterNode(5) && session.current_event()->id == id &&
                  session.SaveRoomEntry(path), "event entrance checkpoint");
        return;
    }
    throw std::runtime_error("could not find deterministic event fixture");
}

void CheckEventChoices(const std::string& path)
{
    auto& session = GameSession::Get();
    StartEvent(path, EventId::T07);
    const auto entry = ReadFile(path);
    const auto deck = session.deck().size();
    Check(session.Vote(1) && session.SettleEvent() && session.NextEventCardGroup() == 0 &&
              !session.SaveCompletedRoom(path), "event commit allowed with open reward groups");
    Check(session.ChooseEventCard(0, 0) && session.NextEventCardGroup() == 1 &&
              session.ChooseEventCard(1, std::nullopt) && session.deck().size() == deck + 1 &&
              !session.SaveGame(path) && ReadFile(path) == entry,
          "option, reward, or receipt saved ahead of Return Map");
    Check(session.LoadGame(path) && session.ShouldResumeRoom() && session.current_event()->id == EventId::T07 &&
              session.current_event()->phase == EventPhase::Choosing && session.deck().size() == deck,
          "event rollback did not restore the original choice");
    Check(session.Vote(0) && session.SettleEvent() && session.ChooseEventCard(0, 0) &&
              session.SaveCompletedRoom(path) && session.LoadGame(path) && !session.ShouldResumeRoom() &&
              !session.HasOpenRoomTransaction() && session.deck().size() == deck + 1 &&
              session.current_event()->phase == EventPhase::Done && !session.SettleEvent(),
          "event completion did not persist or could reward twice");
}

void CheckEventWin(const std::string& path, EventId id)
{
    auto& session = GameSession::Get();
    const bool arena = id == EventId::T23;
    const auto nextPhase = arena ? EventPhase::Rematch : EventPhase::Reward;
    StartEvent(path, id);
    const auto entry = ReadFile(path);
    Check(session.Vote(0) && session.BeginBattle() && session.SaveRoomEntry(path) &&
              ReadFile(path) == entry && session.DebugWinBattle() && session.FinishBattle() &&
              session.HasUnsavedEventVictory() && !session.HasRoomEntryCheckpoint() &&
              !session.SaveRoomEntry(path) && !session.SettleEvent() && !session.Vote(0),
          "winning event combat retained an obsolete checkpoint or allowed pre-save rewards");
    if (!arena)
    {
        Check(session.PendingCardRewardGroup().has_value() && !session.SaveWonEvent(path) &&
                  ReadFile(path) == entry, "normal-fight victory checkpoint bypassed unresolved card rewards");
        while (const auto group = session.PendingCardRewardGroup())
        {
            Check(session.OpenCardRewards(*group).has_value() && session.ChooseCard(std::nullopt, *group),
                  "could not skip normal-fight card reward");
        }
    }
    Check(session.current_event()->phase == nextPhase && session.SaveWonEvent(path),
          "won event could not checkpoint its continuing phase");
    const auto win = ReadFile(path);
    const int gold = session.gold();
    Check(win != entry && !session.ShouldResumeRoom() && !session.SaveGame(path), "win did not replace entry");
    if (arena)
    {
        // An attempted rematch must not overwrite the first win before it settles.
        Check(session.Vote(1) && session.BeginBattle() && session.SaveRoomEntry(path) &&
                  ReadFile(path) == win && session.LoadGame(path) && session.current_event()->phase == nextPhase,
              "rematch pause rewound the first win");
        Check(session.Vote(0), "could not take arena payout after Continue");
    }
    Check(session.SettleEvent() && session.gold() == gold + (arena ? 45 : 20) && ReadFile(path) == win,
          "event payout was not rollbackable until Return Map");
    Check(session.LoadGame(path) && session.HasOpenRoomTransaction() && !session.ShouldResumeRoom() &&
              session.current_event()->phase == nextPhase && session.gold() == gold,
          "Continue did not preserve victory while rolling back post-win choices");
    Check((!arena || session.Vote(0)) && session.SettleEvent(), "restored win could not be claimed");
    while (session.HasEventPotionReward())
    {
        Check(session.run()->RevealPotion(kPlayer).has_value() && session.run()->ResolvePotion(kPlayer, false),
              "could not resolve normal-fight potion");
    }
    Check(session.SaveCompletedRoom(path) && session.LoadGame(path) && !session.HasOpenRoomTransaction() &&
              session.gold() == gold + (arena ? 45 : 20) && !session.SettleEvent(),
          "won event could not complete exactly once");
}
} // namespace

int wmain(int argc, wchar_t** argv)
{
    try
    {
        Check(argc == 2, "provide an absolute private test build directory");
        PrivateSaveDirectory directory{argv[1]};
        const auto path = cocosthespire::SaveFilePath();
        Check(fs::u8path(path).parent_path() == directory.path, "save would escape CTS_SAVE_DIR");
        CheckShop(path);
        CheckEventChoices(path);
        CheckEventWin(path, EventId::T23);
        CheckEventWin(path, EventId::T06);
        std::cout << "[PASS] solo shop/event rollback, victory, completion, and legacy saves\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
