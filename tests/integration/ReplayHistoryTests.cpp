/***************************************************************************
  文件名称：ReplayHistoryTests.cpp
  功    能：验证回放历史相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 AdventureSave、GameSession、ReplayLocal 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；why：文本参数。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const char* why) {
  if (!ok) throw std::runtime_error(why);
}

/***************************************************************************
  函数名称：ReadBytes
  功    能：计算字符串中的读取字节。
  输入参数：path：目标文件路径。
  返 回 值：读取字节对应的文本。
  说    明：处理过程中调用 Check、in.good。
 ***************************************************************************/
std::string ReadBytes(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  Check(in.good(), "could not read private fixture file");
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/***************************************************************************
  函数名称：PlayBattle
  功    能：出牌战斗。
  输入参数：session：当前会话；win：是否胜利。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void PlayBattle(GameSession& session, bool win) {
  Check(session.BeginBattle(), "could not start a real first-stage battle");
  auto& client = *session.battle_client();
  for (int actions = 0; actions < 220; ++actions) {
    const auto state = client.latestSnapshot();
    Check(state && !state->players.empty(),
          "battle lacks an authority snapshot");
    if (state->outcome) {
      Check(*state->outcome ==
                (win ? BattleOutcome::Victory : BattleOutcome::Defeat),
            "fixture reached the wrong real battle outcome");
      Check(session.FinishBattle() && !session.FinishBattle(),
            "unexpected settlement result");
      return;
    }
    const auto& player = state->players.front();
    BattleCommand command = EndTurnCommand{};
    const auto enemy =
        std::find_if(state->enemies.begin(), state->enemies.end(),
                     [](const auto& e) { return e.combatant.hp > 0; });
    if (win && actions == 0 && player.potions.size() == 2) {
      command = UsePotionCommand{player.potions[1], {}, 1};
    } else if (win && enemy != state->enemies.end()) {
      int topDamage = 0;
      for (const auto& card : player.hand) {
        const auto info =
            GameSession::BuildCardData({card.definition, card.upgraded});
        if (info.damage > topDamage && card.energyCost <= player.energy) {
          topDamage = info.damage;
          command = PlayCardCommand{card.id, {enemy->combatant.id}};
        }
      }
    }
    client.pollUpdates();
    const auto id = client.submit(state->stamp, std::move(command));
    const auto submitted = client.pollUpdates();
    Check(std::any_of(submitted.begin(), submitted.end(),
                      [id](const auto& update) {
                        return !update.stopped && update.frame &&
                               std::any_of(update.results.begin(),
                                           update.results.end(),
                                           [id](const auto& result) {
                                             return result.key.id == id &&
                                                    result.state ==
                                                        CommandState::Resolved;
                                           });
                      }),
          "a fixture action failed authority validation");
  }
  throw std::runtime_error("real battle ran past its action budget");
}

/***************************************************************************
  函数名称：RunFixture
  功    能：验证测试环境的行为。
  输入参数：directory：存档目录。
  返 回 值：无。
  说    明：处理过程中调用 Check、SetEnvironmentVariableW、SaveFilePath。
 ***************************************************************************/
void RunFixture(const fs::path& directory) {
  Check(SetEnvironmentVariableW(L"CTS_SAVE_DIR", directory.c_str()) != 0,
        "cannot set private save root");
  const auto save = SaveFilePath();
  Check(fs::u8path(save).parent_path() == directory,
        "save directory did not stay isolated");
  auto& session = GameSession::Get();
  // 初始药水和地图入场药水各申请一次，两瓶药水均通过正式奖励和库存流程领取。
  AncientResult opening{ancient::C08, StarterDeck(CardPool::Ironclad), 80, 80};
  opening.potionRequest = Rarity::Common;
  session.StartNewRun(GameSession::BuildCharacterData(
                          static_cast<std::uint32_t>(kIroncladCharacter)),
                      236, std::move(opening));
  for (int i = 0; i < 2; ++i) {
    Check(session.run()->OfferPotion(PlayerId{1}, PotionId::BlockPotion) &&
              session.run()->ResolvePotion(PlayerId{1}, true),
          "fixture could not stock duplicate potions");
  }
  Check(session.EnterNode(0).has_value(),
        "could not enter the seed-236 ordinary room");
  PlayBattle(session, true);
  while (const auto group = session.PendingCardRewardGroup()) {
    Check(session.OpenCardRewards(*group).has_value(),
          "real card reward is unavailable");
    Check(session.ChooseCard(std::nullopt, *group),
          "could not skip real card reward");
  }
  while (session.run()->RevealPotion(PlayerId{1}))
    Check(session.run()->ResolvePotion(PlayerId{1}, false),
          "could not skip real potion drop");
  const auto first = session.run()->Statistics();
  Check(first.fights.size() == 1 && first.fights[0].replayAttempt,
        "completed first fight has no replay reference");
  Check(session.SaveGame(save) && session.LoadGame(save),
        "could not round-trip an ordinary save");
  const auto loaded = session.run()->Statistics();
  Check(loaded.id == first.id && loaded.fights.at(0).replayAttempt ==
                                     first.fights.at(0).replayAttempt,
        "room checkpoint lost the committed attempt key");
  const auto next = session.map().AvailableNodes(session.current_node());
  const auto room = std::find_if(next.begin(), next.end(), [&](int id) {
    const auto* node = session.map().Find(id);
    return node && node->type == NodeType::kBattle;
  });
  Check(room != next.end() && session.EnterNode(*room),
        "seed no longer provides a second ordinary room");
  PlayBattle(session, false);
  const auto recap = session.run()->Statistics();
  Check(recap.outcome == BattleOutcome::Defeat && recap.fights.size() == 2 &&
            recap.fights[1].replayAttempt,
        "no stable replay reference on genuine run defeat");
  const auto archivedBeforeAnyScene = LoadRunHistory();
  Check(
      archivedBeforeAnyScene.size() == 1 &&
          archivedBeforeAnyScene[0].id == recap.id &&
          archivedBeforeAnyScene[0].outcome == BattleOutcome::Defeat &&
          archivedBeforeAnyScene[0].fights.at(1).replayAttempt ==
              recap.fights[1].replayAttempt,
      "GameSession did not archive its genuine defeat without a result scene");
  auto statsOnly = recap;
  for (auto& fight : statsOnly.fights) fight.replayAttempt = 0;
  Check(
      StoreRunHistory(statsOnly) && StoreRunHistory(recap),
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
  Check(saved.size() == 1 && saved[0].id == recap.id,
        "terminal history not readable");
  for (const auto& fight : saved[0].fights) {
    const auto begin = std::chrono::steady_clock::now();
    auto replay = LoadLocalReplay(saved[0].id, fight.id, fight.replayAttempt);
    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
                             std::chrono::steady_clock::now() - begin)
                             .count();
    Check(replay.record && replay.record->steps.size() > 1,
          "history replay is unreadable or empty");
    const auto& steps = replay.record->steps;
    Check(steps.front().frame.snapshot.stamp.version == 1 &&
              steps.back().frame.snapshot.outcome.has_value(),
          "loaded timeline lacks its authority endpoints");
    if (fight.outcome == BattleOutcome::Victory) {
      const auto& mark = steps[1].markedAction;
      Check(
          mark && mark->kind == cts::records::ReplayActionKind::Potion &&
              mark->slot == 1 &&
              steps[0].frame.snapshot.players.front().potions.size() == 2 &&
              steps[1].frame.snapshot.players.front().potions.size() == 1,
          "authority did not mark the exact second same-kind potion on its result frame");
      Check(steps.size() > 2 && steps[2].markedAction &&
                steps[2].markedAction->kind ==
                    cts::records::ReplayActionKind::Card &&
                steps[2].markedAction->card != cts::protocol::CardInstanceId{},
            "authority did not record the next exact card instance");
    }
    ReplayController playback(std::move(*replay.record));
    playback.Seek(playback.count() - 1);
    const auto finish = fight.outcome == BattleOutcome::Victory
                            ? cts::protocol::BattleOutcome::Victory
                            : cts::protocol::BattleOutcome::Defeat;
    Check(playback.step()->frame.snapshot.outcome == finish,
          "seek did not restore the true terminal state");
    playback.Step(-1);
    Check(!playback.step()->frame.snapshot.outcome,
          "back step retained HP/state from terminal frame");
    playback.Seek(0);
    playback.SetSpeed(4);
    playback.Toggle();
    for (std::size_t i = 0; playback.playing() && i <= playback.count(); ++i)
      playback.Tick(0.25);
    Check(
        playback.at_end() && playback.step()->frame.snapshot.outcome == finish,
        "playback did not reach the same terminal state");
    std::cout << "Battle " << static_cast<std::uint64_t>(fight.id) << ": "
              << playback.count() << " frames, read+validate " << elapsed
              << " us\n";
  }
  for (const auto& file :
       fs::recursive_directory_iterator(directory / "replays"))
    if (file.is_regular_file())
      std::cout << "Replay file: " << file.file_size() << " bytes\n";
  Check(ReadBytes(fs::u8path(save)) == beforeSave &&
            ReadBytes(historyPath) == beforeHistory,
        "opening replays changed save or history bytes");
  session.Reset();
}
/***************************************************************************
  函数名称：CheckAbandonment
  功    能：验证Abandonment的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 GameSession::Get、SaveFilePath、start。
 ***************************************************************************/
void CheckAbandonment() {
  auto& session = GameSession::Get();
  const auto save = SaveFilePath();
  const auto start = [&](CharacterDefinitionId character, unsigned seed) {
    session.StartNewRun(
        GameSession::BuildCharacterData(static_cast<std::uint32_t>(character)),
        seed);
    Check(session.HasRun(), "could not start abandonment fixture");
  };
  const auto archived = [](const std::string& id) {
    const auto history = LoadRunHistory();
    const auto found =
        std::find_if(history.begin(), history.end(),
                     [&](const auto& result) { return result.id == id; });
    Check(found != history.end() && found->abandoned && !found->outcome &&
              !found->active &&
              std::count_if(
                  history.begin(), history.end(),
                  [&](const auto& result) { return result.id == id; }) == 1,
          "abandonment was not uniquely archived as its own outcome");
    return *found;
  };

  start(kIroncladCharacter, 236);
  const auto emptyId = session.run()->Statistics().id;
  Check(session.SaveGame(save), "could not save before map abandonment");
  const auto lock =
      CreateFileW(fs::u8path(save).c_str(), GENERIC_READ, FILE_SHARE_READ,
                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  Check(lock != INVALID_HANDLE_VALUE,
        "could not hold continue save for negative test");
  const bool rejected =
      !session.AbandonGame() && session.run()->CanAbandon() && HasSaveFile();
  CloseHandle(lock);
  Check(rejected, "locked continue save must not end the current run");
  Check(session.AbandonGame() && !HasSaveFile() && !session.AbandonGame() &&
            !session.SaveGame(save),
        "map abandonment must end the run once and disable continuation");
  Check(archived(emptyId).fights.empty(),
        "map abandonment created a nonexistent battle");

  start(kIroncladCharacter, 236);
  Check(session.EnterNode(0).has_value(),
        "could not open ordinary room before map abandonment");
  PlayBattle(session, true);
  while (const auto group = session.PendingCardRewardGroup()) {
    Check(session.OpenCardRewards(*group).has_value() &&
              session.ChooseCard(std::nullopt, *group),
          "could not resolve existing victory reward");
  }
  while (session.run()->RevealPotion(PlayerId{1}))
    Check(session.run()->ResolvePotion(PlayerId{1}, false),
          "could not skip ordinary potion reward");
  const auto cleared = session.run()->Statistics();
  Check(cleared.fights.size() == 1 && cleared.fights[0].replayAttempt &&
            session.AbandonGame(),
        "could not abandon after a completed fight");
  const auto mapRecap = archived(cleared.id);
  Check(
      mapRecap.fights.size() == 1 &&
          mapRecap.fights[0].outcome == BattleOutcome::Victory &&
          mapRecap.fights[0].replayAttempt == cleared.fights[0].replayAttempt,
      "map abandonment did not retain the completed fight and its existing replay");

  // 使用幸存者触发弃牌并保持未回应，确认录像终点是最后的权威帧，排除取消时的清理快照。
  std::optional<CardInstanceId> survivor;
  for (unsigned seed = 236; !survivor && seed < 260; ++seed) {
    start(kSilentCharacter, seed);
    Check(session.EnterNode(0).has_value() && session.BeginBattle(),
          "could not open Survivor battle");
    const auto initial = session.battle_client()->latestSnapshot();
    Check(initial && !initial->players.empty(),
          "Survivor battle did not publish an opening frame");
    for (const auto& card : initial->players.front().hand)
      if (card.definition == CardId(CardPool::Silent, 4)) survivor = card.id;
  }
  Check(survivor.has_value(),
        "fixture could not find the real Survivor in an opening hand");
  Check(session.SaveRoomEntry(save),
        "could not write ordinary room continue file");
  auto& client = *session.battle_client();
  const auto opening = client.latestSnapshot();
  client.submit(opening->stamp, PlayCardCommand{*survivor, {}});
  const auto last = client.latestSnapshot();
  Check(last && last->pendingChoice && !last->outcome &&
            last->stamp.version > opening->stamp.version,
        "Survivor did not create a real published discard choice");
  const auto live = session.run()->Statistics();
  Check(live.active && live.active->seats[0].plays == 1,
        "the attempted card is absent from battle statistics");
  const int gold = session.gold();
  const int hp = session.hp();
  Check(
      session.AbandonGame() && !session.PendingCardRewardGroup() &&
          !session.HasActiveBattle() && !session.IsDead() &&
          session.hp() == hp && session.gold() == gold && !HasSaveFile(),
      "abandonment incorrectly settled rewards, changed HP or left a continue save");
  const auto terminal = archived(live.id);
  Check(terminal.fights.size() == 1 && terminal.fights[0].abandoned &&
            !terminal.fights[0].outcome &&
            terminal.fights[0].seats[0].plays == 1 &&
            terminal.seats[0].totals.plays == 1,
        "abandonment did not commit actual battle contribution exactly once");
  cts::records::FlushReplayWrites();
  const auto film = LoadLocalReplay(terminal.id, terminal.fights[0].id,
                                    terminal.fights[0].replayAttempt);
  Check(
      film.record && film.record->abandoned && film.record->steps.size() == 2 &&
          film.record->steps.back().frame.snapshot.stamp.version ==
              last->stamp.version &&
          film.record->steps.back().frame.snapshot.lastEvent ==
              last->lastEvent &&
          film.record->steps.back().frame.snapshot.pendingChoice &&
          !film.record->steps.back().frame.snapshot.outcome,
      "abandoned replay must stop on the last real snapshot and retain the pending choice");
  session.Reset();
}
}  // namespace

/***************************************************************************
  函数名称：wmain
  功    能：获取入口信息。
  输入参数：argc：命令行参数个数；argv：命令行参数列表。
  返 回 值：入口。
  说    明：处理过程中调用 Check、base.is_absolute、fs::is_directory。
 ***************************************************************************/
int wmain(int argc, wchar_t** argv) {
  fs::path directory;
  bool keep = false;
  try {
    Check(
        argc == 2 || (argc == 3 && std::wstring_view(argv[2]) == L"--keep"),
        "pass the absolute build directory (optional --keep leaves the dedicated GUI fixture)");
    const fs::path base(argv[1]);
    Check(base.is_absolute() && fs::is_directory(base),
          "fixture base must be an absolute build directory");
    directory =
        base / ("replay-history-" + std::to_string(GetCurrentProcessId()));
    Check(fs::create_directory(directory), "fixture directory already exists");
    keep = argc == 3;
    RunFixture(directory);
    CheckAbandonment();
    if (keep)
      std::wcout << L"GUI fixture: " << directory.c_str() << L'\n';
    else
      fs::remove_all(directory);
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
