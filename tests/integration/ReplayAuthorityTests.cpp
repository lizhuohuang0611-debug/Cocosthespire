#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

#include "Content/AdventureRun.h"
#include "Content/AdventureSave.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr PlayerId kPlayer{1};
constexpr BattleId kBattle{201}, kRetry{202};
constexpr std::uint64_t kBattleSeed = 1;

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

struct Trace {
  std::uint64_t nextKey = 0;
  unsigned begins = 0, frames = 0, aborts = 0, completes = 0;
  BattleId battle{};
  std::uint64_t seed = 0;
  bool consistent = true;
  std::array<std::optional<CommandId>, 128> commands{};
  std::optional<BattleOutcome> observedOutcome, completedOutcome;
};

class Spy final : public ReplayCapture {
 public:
  explicit Spy(Trace& trace) : trace_(trace) {}

  void Begin(const std::string& runId, const FightStatistics& fight,
             const BattleSetup& setup) noexcept override {
    ++trace_.begins;
    trace_.battle = fight.id;
    trace_.seed = setup.seed;
    trace_.consistent &=
        !runId.empty() && fight.id == setup.battle && fight.stage == 1 &&
        fight.floor == 1 && fight.room == RoomType::Boss &&
        fight.replayAttempt == 0 && setup.players.size() == 1 &&
        setup.players.front().player == kPlayer;
    trace_.observedOutcome.reset();
  }

  void Observe(const BattleFrame& frame,
               const CommandEnvelope* accepted) noexcept override {
    trace_.consistent &=
        frame.snapshot.stamp.battle == trace_.battle &&
        (!accepted || (accepted->observed.battle == trace_.battle &&
                       accepted->claimedPlayer == kPlayer));
    if (trace_.frames < trace_.commands.size() && accepted) {
      trace_.commands[trace_.frames] = accepted->id;
    }
    ++trace_.frames;
    trace_.observedOutcome = frame.snapshot.outcome;
  }

  std::uint64_t Complete(BattleOutcome outcome) noexcept override {
    ++trace_.completes;
    trace_.completedOutcome = outcome;
    trace_.consistent &= trace_.observedOutcome == outcome;
    return trace_.nextKey;
  }

  void Abort() noexcept override { ++trace_.aborts; }

 private:
  Trace& trace_;
};

StageMap BossRoute() {
  StageMap map;
  map.stage = 1;
  map.boss = StageBoss::Taotie;
  map.nodes.push_back({1, 1, RoomType::Boss, {}});
  return map;
}

CommandEnvelope Command(const AdventureRun& run, ClientSequence sequence,
                        BattleCommand move) {
  return {run.Snapshot().stamp, kPlayer, CommandId{sequence}, sequence,
          std::move(move)};
}

std::optional<CommandState> Receipt(const BattleUpdate& update, CommandId id) {
  for (const auto& receipt : update.results) {
    if (receipt.key.id == id && receipt.key.player == kPlayer)
      return receipt.state;
  }
  return std::nullopt;
}

void CheckChoicesAndCancel() {
  Trace trace{91};
  {
    AdventureRun run({{kPlayer, kSilentCharacter}}, BossRoute(), 4);
    run.SetReplayCapture(std::make_unique<Spy>(trace));
    Check(run.StartBattle(kBattle, kBattleSeed).error.has_value() &&
              trace.begins == 0,
          "failed start invoked recorder");
    Check(run.Enter(0).has_value() &&
              run.StartBattle(kBattle, kBattleSeed).update.frame &&
              trace.consistent && trace.begins == 1 &&
              trace.seed == kBattleSeed && trace.frames == 1 &&
              !trace.commands[0],
          "authoritative opening frame missing");
    Check(!run.Finish() && trace.completes == 0,
          "live battle completed recording");
    const auto opening = run.Snapshot();
    const auto survivor =
        std::find_if(opening.players[0].hand.begin(),
                     opening.players[0].hand.end(), [](const auto& card) {
                       return card.definition == CardId(CardPool::Silent, 4);
                     });
    Check(survivor != opening.players[0].hand.end(),
          "fixed opening is missing Survivor");
    const auto play = Command(run, 1, PlayCardCommand{survivor->id, {}});
    const auto waiting = run.Submit(kPlayer, play);
    Check(waiting.frame &&
              Receipt(waiting, play.id) == CommandState::WaitingForInput &&
              trace.frames == 2 && trace.commands[1] == play.id,
          "waiting command was not recorded");
    const auto duplicate = run.Submit(kPlayer, play);
    Check(!duplicate.frame &&
              Receipt(duplicate, play.id) == CommandState::WaitingForInput &&
              trace.frames == 2,
          "cached waiting receipt generated an extra recording");
    const auto pending = run.Snapshot().pendingChoice;
    Check(pending && !pending->options.empty(),
          "choice fixture did not publish a pending choice");
    const auto bad = Command(
        run, 2, ChooseCardsCommand{pending->request, {CardInstanceId{0}}});
    Check(Receipt(run.Submit(kPlayer, bad), bad.id) == CommandState::Rejected &&
              trace.frames == 2,
          "rejected choice was recorded");
    const auto choice =
        Command(run, 3,
                ChooseCardsCommand{
                    pending->request,
                    {std::get<CardInstanceId>(pending->options.front())}});
    const auto resumed = run.Submit(kPlayer, choice);
    Check(resumed.frame &&
              Receipt(resumed, play.id) == CommandState::Resolved &&
              Receipt(resumed, choice.id) == CommandState::Resolved &&
              trace.frames == 3 && trace.commands[2] == choice.id,
          "must record the reply, not the resumed original command");
    BattleUpdate stopped;
    Check(!run.Cancel(kRetry) && run.Cancel(kBattle, &stopped) &&
              !run.Cancel(kBattle) &&
              stopped.stopped == BattleStopReason::RoomAborted &&
              trace.frames == 3 && trace.aborts == 1 && trace.completes == 0 &&
              run.Statistics().fights.empty(),
          "cancel published a replay reference");
    Check(run.StartBattle(kRetry, kBattleSeed).update.frame &&
              trace.begins == 2 && trace.frames == 4 && !trace.commands[3],
          "retry failed to start a new capture");
  }
  Check(trace.consistent && trace.aborts == 2 && trace.completes == 0,
        "destroying a run must abort its live attempt once");
}

AdventureCheckpoint Restore(const AdventureCheckpoint& checkpoint) {
  auto saved = DecodeAdventure(EncodeAdventure(checkpoint));
  Check(saved.has_value(),
        "checkpoint did not round-trip through the save codec");
  return std::move(*saved);
}

void CheckCheckpointBranches() {
  const AdventureSeat seat{
      kPlayer, kIroncladCharacter,
      AncientResult{
          ancient::C01, {{CardId(CardPool::Ironclad, 113), false}}, 1, 80}};
  AdventureRun initial({seat}, BossRoute(), 4);
  Check(initial.Enter(0).has_value(), "could not enter the boss room");
  const auto entry = initial.Checkpoint();
  Check(entry.has_value(), "room entry is not checkpointable");
  const auto diskEntry = Restore(*entry);
  const auto id = initial.Statistics().id;
  for (const auto key : {0xfedcba9876543210ULL, 0xfedcba9876543211ULL, 0ULL}) {
    Trace trace{key};
    AdventureRun branch(diskEntry);
    branch.SetReplayCapture(std::make_unique<Spy>(trace));
    Check(branch.StartBattle(kBattle, kBattleSeed).update.frame.has_value(),
          "SL reused-id start failed");
    for (ClientSequence n = 1; n <= 20 && !branch.Snapshot().outcome; ++n) {
      const auto turn = Command(branch, n, EndTurnCommand{});
      Check(Receipt(branch.Submit(kPlayer, turn), turn.id) ==
                CommandState::Resolved,
            "defeat fixture could not end turn");
    }
    const auto live = branch.Statistics();
    const auto entrance = branch.Checkpoint();
    Check(live.active && live.active->outcome == BattleOutcome::Defeat &&
              !live.active->replayAttempt && live.fights.empty() && entrance &&
              entrance->statistics && entrance->statistics->fights.empty() &&
              trace.completes == 0,
          "unsettled terminal frame leaked into persistent statistics");
    Check(
        branch.Finish().has_value() && !branch.Finish() && trace.consistent &&
            trace.completes == 1 &&
            trace.completedOutcome == BattleOutcome::Defeat &&
            trace.aborts == 0,
        "settlement did not complete the genuine terminal recording exactly once");
    const auto checkpoint = branch.Checkpoint();
    Check(checkpoint.has_value(), "completed defeat is missing its checkpoint");
    const auto stats = AdventureRun(Restore(*checkpoint)).Statistics();
    Check(stats.id == id && stats.fights.size() == 1 &&
              stats.fights[0].id == kBattle &&
              stats.fights[0].replayAttempt == key && !stats.active,
          "save did not keep the exact reference for the settled branch");
  }
  Check(
      diskEntry.statistics && diskEntry.statistics->id == id &&
          diskEntry.statistics->fights.empty(),
      "rolling back to the original save picked up a later recording with the same battle ID");
}

void CheckUnsupportedModesAndDebug() {
  for (const auto mode : {AdventureMode::Tutorial, AdventureMode::BattleTest}) {
    Trace trace{1};
    AdventureRun run({{kPlayer, kIroncladCharacter}}, BossRoute(), 4, {}, {},
                     mode);
    run.SetReplayCapture(std::make_unique<Spy>(trace));
    Check(run.Enter(0).has_value() &&
              run.StartBattle(kBattle, kBattleSeed).update.frame &&
              run.Cancel(kBattle) && trace.begins == 0 && trace.frames == 0 &&
              trace.aborts == 0,
          "non-campaign battle touched recorder");
  }
  for (const bool debugWin : {false, true}) {
    Trace trace{1};
    AdventureRun run({{kPlayer, kIroncladCharacter}}, BossRoute(), 4);
    run.SetReplayCapture(std::make_unique<Spy>(trace));
    Check(run.Enter(0).has_value() &&
              run.StartBattle(kBattle, kBattleSeed).update.frame,
          "assistance fixture failed to start");
    if (debugWin) {
      Check(run.DebugWin(kBattle).frame.has_value() &&
                run.Finish().has_value() &&
                run.Statistics().fights[0].replayAttempt == 0,
            "debug win attached a recording");
    } else {
      Check(run.DebugAddGold(1) && run.Cancel(kBattle) &&
                run.StartBattle(kRetry, kBattleSeed).update.frame,
            "assisted run failed to retry");
    }
    Check(run.Statistics().assisted && trace.begins == 1 && trace.frames == 1 &&
              trace.aborts == 1 && trace.completes == 0,
          "debug must abort an active recording and exclude future recordings");
  }
}
}  // namespace

int main() {
  try {
    CheckChoicesAndCancel();
    CheckCheckpointBranches();
    CheckUnsupportedModesAndDebug();
    std::cout
        << "[PASS] Replay authority: commands, cancellation, single settlement and SL references\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
  }
}
