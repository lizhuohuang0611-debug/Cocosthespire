#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "Common/AdventureSave.h"
#include "Common/GameSession.h"
#include "Common/ReplayLocal.h"
#include "Common/RunHistory.h"
#include "Content/CardCatalog.h"
#include "Content/Characters.h"
#include "Content/Potions/PotionCatalog.h"
#include "UI/ReplayController.h"

namespace {
namespace fs = std::filesystem;
using namespace cts::battle;
using namespace cts::content;
using namespace cocosthespire;

void Check(bool ok, const char* why)
{
    if (!ok) throw std::runtime_error(why);
}

std::string ReadBytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    Check(in.good(), "could not read private fixture file");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void PlayBattle(GameSession& session, bool win)
{
    Check(session.BeginBattle(), "could not start a real first-stage battle");
    auto& client = *session.battle_client();
    for (int actions = 0; actions < 220; ++actions)
    {
        const auto state = client.latestSnapshot();
        Check(state && !state->players.empty(), "battle lacks an authority snapshot");
        if (state->outcome)
        {
            Check(*state->outcome == (win ? BattleOutcome::Victory : BattleOutcome::Defeat),
                  "fixture reached the wrong real battle outcome");
            Check(session.FinishBattle() && !session.FinishBattle(), "unexpected settlement result");
            return;
        }
        const auto& player = state->players.front();
        BattleCommand command = EndTurnCommand{};
        const auto enemy = std::find_if(state->enemies.begin(), state->enemies.end(),
            [](const auto& e) { return e.combatant.hp > 0; });
        if (win && actions == 0 && player.potions.size() == 2)
        {
            command = UsePotionCommand{player.potions[1], {}, 1};
        }
        else if (win && enemy != state->enemies.end())
        {
            int topDamage = 0;
            for (const auto& card : player.hand)
            {
                const auto info = GameSession::BuildCardData({card.definition, card.upgraded});
                if (info.damage > topDamage && card.energyCost <= player.energy)
                {
                    topDamage = info.damage;
                    command = PlayCardCommand{card.id, {enemy->combatant.id}};
                }
            }
        }
        client.pollUpdates();
        const auto id = client.submit(state->stamp, std::move(command));
        const auto submitted = client.pollUpdates();
        Check(std::any_of(submitted.begin(), submitted.end(), [id](const auto& update) {
            return !update.stopped && update.frame &&
                std::any_of(update.results.begin(), update.results.end(), [id](const auto& result) {
                    return result.key.id == id && result.state == CommandState::Resolved;
                });
        }), "a fixture action failed authority validation");
    }
    throw std::runtime_error("real battle ran past its action budget");
}

void RunFixture(const fs::path& directory)
{
    Check(SetEnvironmentVariableW(L"CTS_SAVE_DIR", directory.c_str()) != 0, "cannot set private save root");
    const auto save = SaveFilePath();
    Check(fs::u8path(save).parent_path() == directory, "save directory did not stay isolated");
    auto& session = GameSession::Get();
    // Equip a fixture with one starting potion request and one map-entry request.
    // Both bottles are still claimed through the actual reward and inventory authority.
    AncientResult opening{ancient::C08, StarterDeck(CardPool::Ironclad), 80, 80};
    opening.potionRequest = Rarity::Common;
    session.StartNewRun(GameSession::BuildCharacterData(static_cast<std::uint32_t>(kIroncladCharacter)), 236,
                        std::move(opening));
    for (int i = 0; i < 2; ++i)
    {
        Check(session.run()->OfferPotion(PlayerId{1}, PotionId::BlockPotion) &&
              session.run()->ResolvePotion(PlayerId{1}, true), "fixture could not stock duplicate potions");
    }
    Check(session.EnterNode(0).has_value(), "could not enter the seed-236 ordinary room");
    PlayBattle(session, true);
    while (const auto group = session.PendingCardRewardGroup())
    {
        Check(session.OpenCardRewards(*group).has_value(), "real card reward is unavailable");
        Check(session.ChooseCard(std::nullopt, *group), "could not skip real card reward");
    }
    while (session.run()->RevealPotion(PlayerId{1}))
        Check(session.run()->ResolvePotion(PlayerId{1}, false), "could not skip real potion drop");
    const auto first = session.run()->Statistics();
    Check(first.fights.size() == 1 && first.fights[0].replayAttempt, "completed first fight has no replay reference");
    Check(session.SaveGame(save) && session.LoadGame(save), "could not round-trip an ordinary save");
    const auto loaded = session.run()->Statistics();
    Check(loaded.id == first.id && loaded.fights.at(0).replayAttempt == first.fights.at(0).replayAttempt,
          "room checkpoint lost the committed attempt key");
    const auto next = session.map().AvailableNodes(session.current_node());
    const auto room = std::find_if(next.begin(), next.end(), [&](int id) {
        const auto* node = session.map().Find(id);
        return node && node->type == NodeType::kBattle;
    });
    Check(room != next.end() && session.EnterNode(*room), "seed no longer provides a second ordinary room");
    PlayBattle(session, false);
    const auto recap = session.run()->Statistics();
    Check(recap.outcome == BattleOutcome::Defeat && recap.fights.size() == 2 &&
          recap.fights[1].replayAttempt, "no stable replay reference on genuine run defeat");
    const auto archivedBeforeAnyScene = LoadRunHistory();
    Check(archivedBeforeAnyScene.size() == 1 && archivedBeforeAnyScene[0].id == recap.id &&
          archivedBeforeAnyScene[0].outcome == BattleOutcome::Defeat &&
          archivedBeforeAnyScene[0].fights.at(1).replayAttempt == recap.fights[1].replayAttempt,
          "GameSession did not archive its genuine defeat without a result scene");
    auto statsOnly = recap;
    for (auto& fight : statsOnly.fights) fight.replayAttempt = 0;
    Check(StoreRunHistory(statsOnly) && StoreRunHistory(recap),
          "a matching statistics-only entry prevented adding local replay references");
    auto differentBranch = recap;
    ++differentBranch.fights.front().rounds;
    differentBranch.fights.front().replayAttempt += 1;
    Check(StoreRunHistory(differentBranch), "duplicate run handling failed");
    cts::records::FlushReplayWrites();
    const auto historyPath = directory / "cts_run_history.dat";
    const auto beforeSave = ReadBytes(fs::u8path(save));
    const auto beforeHistory = ReadBytes(historyPath);
    const auto saved = LoadRunHistory();
    Check(saved.size() == 1 && saved[0].id == recap.id, "terminal history not readable");
    for (const auto& fight : saved[0].fights)
    {
        const auto begin = std::chrono::steady_clock::now();
        auto replay = LoadLocalReplay(saved[0].id, fight.id, fight.replayAttempt);
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - begin).count();
        Check(replay.record && replay.record->steps.size() > 1, "history replay is unreadable or empty");
        const auto& steps = replay.record->steps;
        Check(steps.front().frame.snapshot.stamp.version == 1 &&
              steps.back().frame.snapshot.outcome.has_value(), "loaded timeline lacks its authority endpoints");
        if (fight.outcome == BattleOutcome::Victory)
        {
            const auto& mark = steps[1].markedAction;
            Check(mark && mark->kind == cts::records::ReplayActionKind::Potion && mark->slot == 1 &&
                  steps[0].frame.snapshot.players.front().potions.size() == 2 &&
                  steps[1].frame.snapshot.players.front().potions.size() == 1,
                  "authority did not mark the exact second same-kind potion on its result frame");
            Check(steps.size() > 2 && steps[2].markedAction &&
                  steps[2].markedAction->kind == cts::records::ReplayActionKind::Card &&
                  steps[2].markedAction->card != cts::protocol::CardInstanceId{},
                  "authority did not record the next exact card instance");
        }
        ReplayController playback(std::move(*replay.record));
        playback.Seek(playback.count() - 1);
        const auto finish = fight.outcome == BattleOutcome::Victory
            ? cts::protocol::BattleOutcome::Victory : cts::protocol::BattleOutcome::Defeat;
        Check(playback.step()->frame.snapshot.outcome == finish, "seek did not restore the true terminal state");
        playback.Step(-1);
        Check(!playback.step()->frame.snapshot.outcome, "back step retained HP/state from terminal frame");
        playback.Seek(0);
        playback.SetSpeed(4);
        playback.Toggle();
        for (std::size_t i = 0; playback.playing() && i <= playback.count(); ++i) playback.Tick(0.25);
        Check(playback.at_end() && playback.step()->frame.snapshot.outcome == finish,
              "playback did not reach the same terminal state");
        std::cout << "Battle " << static_cast<std::uint64_t>(fight.id) << ": " << playback.count()
                  << " frames, read+validate " << elapsed << " us\n";
    }
    for (const auto& file : fs::recursive_directory_iterator(directory / "replays"))
        if (file.is_regular_file()) std::cout << "Replay file: " << file.file_size() << " bytes\n";
    Check(ReadBytes(fs::u8path(save)) == beforeSave && ReadBytes(historyPath) == beforeHistory,
          "opening replays changed save or history bytes");
    session.Reset();
}
} // namespace

int wmain(int argc, wchar_t** argv)
{
    fs::path directory;
    bool keep = false;
    try
    {
        Check(argc == 2 || (argc == 3 && std::wstring_view(argv[2]) == L"--keep"),
              "pass the absolute build directory (optional --keep leaves the dedicated GUI fixture)");
        const fs::path base(argv[1]);
        Check(base.is_absolute() && fs::is_directory(base), "fixture base must be an absolute build directory");
        directory = base / ("replay-history-" + std::to_string(GetCurrentProcessId()));
        Check(fs::create_directory(directory), "fixture directory already exists");
        keep = argc == 3;
        RunFixture(directory);
        if (keep) std::wcout << L"GUI fixture: " << directory.c_str() << L'\n';
        else fs::remove_all(directory);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
