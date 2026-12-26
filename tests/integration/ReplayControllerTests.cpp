#include <cstdlib>
#include <iostream>
#include <limits>
#include <utility>

#include "UI/ReplayController.h"

namespace {
namespace wire = cts::protocol;
using cts::records::ReplayRecord;
using cocosthespire::ReplayController;

void Check(bool value, const char* message)
{
    if (value) return;
    std::cerr << message << '\n';
    std::exit(1);
}

ReplayRecord Fixture()
{
    ReplayRecord record;
    record.viewer = wire::kHostPlayer;
    record.battle = wire::BattleId{47};
    const std::uint32_t rounds[]{0, 1, 1, 2, 2, 5};
    for (std::size_t i = 0; i < 6; ++i)
    {
        cts::records::ReplayStep step;
        auto& snapshot = step.frame.snapshot;
        snapshot.stamp = {record.battle, rounds[i], 101 + i * 3};
        snapshot.lastEvent = 24 + i * 2;
        wire::PlayerView guest;
        guest.player = wire::kGuestPlayer;
        guest.hand.push_back({wire::CardInstanceId{44}, wire::CardDefinitionId{700}});
        // An intentionally malformed extra private hand must not displace the fixed owner.
        snapshot.players.push_back(guest);
        if (i != 3)
        {
            wire::PlayerView host;
            host.player = wire::kHostPlayer;
            host.hand.push_back({wire::CardInstanceId{66}, wire::CardDefinitionId{501}});
            snapshot.players.push_back(host);
        }
        if (i == 5) snapshot.outcome = wire::BattleOutcome::Defeat;
        record.steps.push_back(std::move(step));
    }
    return record;
}

void NavigationAndScope()
{
    ReplayController replay(Fixture());
    Check(replay.count() == 6 && replay.index() == 0 && !replay.playing(), "starts paused on the first recorded frame");
    Check(replay.hand_owner() && replay.hand_owner()->player == wire::kHostPlayer, "uses fixed viewer ID, not roster position");
    Check(replay.hand_owner()->hand.front().definition == wire::CardDefinitionId{501}, "reads only own recorded hand");
    replay.Step(-1);
    Check(replay.index() == 0, "backward step clamps at the beginning");
    replay.Step(1);
    Check(replay.index() == 1 && replay.step()->frame.snapshot.stamp.version == 104, "step follows stored frame order across version gaps");
    replay.Seek(2);
    Check(replay.RoundTarget(-1) == 1 && replay.RoundTarget(1) == 3, "round navigation finds frame boundaries");
    replay.Seek(replay.RoundTarget(1));
    Check(!replay.hand_owner(), "missing viewer never falls back to another player's hand");
    Check(replay.RoundTarget(1) == 5 && replay.RoundTarget(-1) == 1, "round navigation tolerates sparse round numbers");
    replay.Seek(std::numeric_limits<std::size_t>::max());
    Check(replay.at_end() && replay.index() == 5 && replay.step()->frame.snapshot.outcome == wire::BattleOutcome::Defeat,
          "seeking beyond the end shows the authoritative terminal snapshot");
    replay.Step(1);
    Check(replay.index() == 5, "forward step clamps at the end");
}

void PlaybackTiming()
{
    ReplayController replay(Fixture());
    Check(!replay.Tick(0.25), "paused playback does not advance");
    replay.Toggle();
    for (int i = 0; i < 3; ++i) Check(!replay.Tick(0.25), "1x retains frames for the nominal interval");
    Check(replay.Tick(0.25) && replay.index() == 1, "1x advances automatically");
    replay.SetSpeed(3);
    Check(replay.speed() == 1, "invalid speed ignored");
    replay.Seek(0);
    Check(!replay.playing(), "manual seeking pauses playback");
    replay.SetSpeed(2);
    replay.Toggle();
    Check(!replay.Tick(0.25) && replay.Tick(0.25) && replay.index() == 1, "2x cadence");
    replay.Pause();
    replay.SetSpeed(4);
    replay.Toggle();
    Check(replay.Tick(0.25) && replay.index() == 2, "4x cadence");
    Check(!replay.Tick(-1) && !replay.Tick(std::numeric_limits<double>::quiet_NaN()), "invalid ticks ignored");
    while (replay.playing()) replay.Tick(0.25);
    Check(replay.at_end() && replay.index() == 5, "automatic playback pauses at the final recorded frame");
    replay.Toggle();
    Check(replay.playing() && replay.index() == 0, "play at end restarts from the beginning");
    replay.Step(1);
    Check(replay.index() == 1 && !replay.playing(), "manual step pauses playback");
}

void EmptyAndSingle()
{
    ReplayController empty(ReplayRecord{});
    empty.Toggle();
    empty.Step(-1);
    empty.Step(1);
    Check(!empty.step() && !empty.hand_owner() && !empty.playing() && empty.RoundTarget(1) == 0, "empty input is safe");
    auto fixture = Fixture();
    fixture.steps.resize(1);
    fixture.viewer = wire::PlayerId{};
    ReplayController single(std::move(fixture));
    single.Toggle();
    Check(single.at_end() && single.step() && !single.playing() && !single.hand_owner(), "one frame cannot play; zero viewer has no scope");
}
} // namespace

int main()
{
    NavigationAndScope();
    PlaybackTiming();
    EmptyAndSingle();
}
