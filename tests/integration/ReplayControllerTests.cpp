#include <cstdlib>
#include <iostream>
#include <limits>
#include <utility>

#include "UI/ReplayController.h"

namespace {
namespace wire = cts::protocol;
using cts::records::ReplayAction;
using cts::records::ReplayActionKind;
using cts::records::ReplayRecord;
using cts::records::ReplayStep;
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
        snapshot.phase = wire::BattlePhase::PlayerAction;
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

void MarkedActions()
{
    auto record = Fixture();
    auto& owner = record.steps[0].frame.snapshot.players.back();
    for (unsigned i = 0; i < 10; ++i)
        owner.hand.push_back({wire::CardInstanceId{100 + i}, wire::CardDefinitionId{501}});
    record.steps[1].markedAction = ReplayAction{ReplayActionKind::Card, record.viewer,
                                               wire::CardInstanceId{109}, wire::CardDefinitionId{501}};
    record.steps[2].action = "席1：出牌";
    record.steps[2].frame.events.push_back({{}, 0, 0, wire::CardPlayedEvent{record.viewer, owner.hand.front()}});
    auto& potions = record.steps[2].frame.snapshot.players.back();
    const auto bottle = wire::PotionDefinitionId{7};
    potions.potionCapacity = 3;
    potions.potions = {bottle, bottle, {}};
    record.steps[3].markedAction = ReplayAction{ReplayActionKind::Potion, record.viewer, {}, {}, false, bottle, 1};
    record.steps[4].markedAction = ReplayAction{ReplayActionKind::Card, wire::kGuestPlayer,
                                               wire::CardInstanceId{44}, wire::CardDefinitionId{700}, true};
    record.steps[5].markedAction = ReplayAction{ReplayActionKind::Potion, wire::kGuestPlayer, {}, {}, false, bottle, 0};
    ReplayController replay(std::move(record));
    auto next = replay.next_action();
    Check(next && next->hand_index == 10 && next->action.card == wire::CardInstanceId{109},
          "finds the exact same-name instance even when it is beyond the first hand page");
    replay.Step(1);
    Check(!replay.next_action(), "no legacy fallback or scan past an unmarked next frame in a v2 record");
    replay.Step(1);
    next = replay.next_action();
    Check(next && next->action.kind == ReplayActionKind::Potion && next->action.slot == 1 && !next->hand_index,
          "uses the marked second bottle, not the first identical potion");
    replay.Step(1);
    next = replay.next_action();
    Check(next && next->action.player == wire::kGuestPlayer && next->action.definition == wire::CardDefinitionId{700} &&
          next->action.upgraded && next->action.card == wire::CardInstanceId{} && !next->hand_index,
          "a teammate's public card face survives without a private match");
    replay.Step(1);
    next = replay.next_action();
    Check(next && next->action.player == wire::kGuestPlayer && !next->action.slot,
          "a teammate's killing potion is shown from the preceding frame without any private slot");
    replay.Step(1);
    Check(!replay.next_action(), "the terminal frame never previews its own action");
}

ReplayRecord LegacyFixture()
{
    auto record = Fixture();
    record.legacy = true;
    for (auto& step : record.steps)
    {
        if (step.frame.snapshot.players.size() == 2)
            step.frame.snapshot.players.back().hand.push_back({wire::CardInstanceId{67}, wire::CardDefinitionId{501}, true});
    }
    return record;
}

void Played(ReplayStep& step, wire::PlayerId player, wire::CardView card)
{
    step.frame.events.push_back({{}, 0, 0, wire::CardPlayedEvent{player, card}});
}

void LegacyActions()
{
    auto record = LegacyFixture();
    const auto host = record.viewer;
    const auto guest = wire::kGuestPlayer;
    const wire::CardView upgraded{wire::CardInstanceId{67}, wire::CardDefinitionId{501}, true};
    const wire::CardView ordinary{wire::CardInstanceId{66}, wire::CardDefinitionId{501}};
    record.steps[1].action = "席1：出牌 打击+ → 敌人";
    Played(record.steps[1], host, upgraded);
    Played(record.steps[1], host, ordinary); // Linked auto-play is not the preview.
    record.steps[2].action = "席1：使用药水 混沌药水 → 敌人";
    Played(record.steps[2], host, ordinary);
    record.steps[2].frame.snapshot.pendingChoice.emplace();
    record.steps[3].action = "席1：确认选牌（1 张）";
    Played(record.steps[3], host, ordinary);
    record.steps[4].action = "席2：完成选择"; // A guest's pending choice may be redacted from the snapshot.
    Played(record.steps[4], guest, {{}, wire::CardDefinitionId{700}});
    record.steps[5].action = "席2：出牌 → 席1 · 战斗失败";
    Played(record.steps[5], guest, {{}, wire::CardDefinitionId{701}, true});
    ReplayController replay(std::move(record));
    auto next = replay.next_action();
    Check(next && next->action.kind == ReplayActionKind::Card && next->hand_index == 1 && next->action.upgraded,
          "v1's explicit play uses the first public CardPlayed and its exact own visible instance");
    replay.Step(1);
    next = replay.next_action();
    Check(next && next->action.kind == ReplayActionKind::Potion && next->action.player == host &&
          next->legacy_potion_name == "混沌药水" && !next->action.slot && !next->hand_index,
          "v1 potion text takes precedence over automatic CardPlayed and never suggests a slot");
    replay.Step(1);
    Check(!replay.next_action(), "v1 private choice continuation supplies no next-action hint");
    replay.Step(1);
    Check(!replay.next_action(), "v1 redacted guest choice continuation supplies no next-action hint");
    replay.Step(1);
    next = replay.next_action();
    Check(next && next->action.player == guest && next->action.definition == wire::CardDefinitionId{701} &&
          next->action.upgraded && !next->hand_index, "v1 guest play uses the public face rather than a private card");
    replay.Step(1);
    Check(!replay.next_action(), "v1 terminal frame has no hint");

    auto non_actions = LegacyFixture();
    non_actions.steps[1].action = "席1：准备结束回合";
    Played(non_actions.steps[1], host, ordinary);
    non_actions.steps[2].action = "席1：出牌 打击"; // Real command text without a public play is insufficient.
    non_actions.steps[3].action = "席1：出牌 打击";
    auto unseen = ordinary;
    unseen.id = wire::CardInstanceId{333};
    Played(non_actions.steps[3], host, unseen);
    non_actions.steps[4].frame.snapshot.outcome = wire::BattleOutcome::Defeat;
    non_actions.steps[5].action = "席1：使用药水 混沌药水 · 战斗失败";
    ReplayController conservative(std::move(non_actions));
    Check(!conservative.next_action(), "v1 auto-play at turn end is not a manual play");
    conservative.Step(1);
    Check(!conservative.next_action(), "v1 does not guess a card from action text alone");
    conservative.Step(1);
    next = conservative.next_action();
    Check(next && next->action.card == wire::CardInstanceId{} && !next->hand_index,
          "v1 never highlights an unseen instance, even with the same definition in hand");
    conservative.Seek(4);
    Check(!conservative.next_action(), "a terminal snapshot cannot predict even if a later frame is supplied");
}

void EmptyAndSingle()
{
    ReplayController empty(ReplayRecord{});
    empty.Toggle();
    empty.Step(-1);
    empty.Step(1);
    Check(!empty.step() && !empty.hand_owner() && !empty.next_action() && !empty.playing() && empty.RoundTarget(1) == 0,
          "empty input is safe");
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
    MarkedActions();
    LegacyActions();
    EmptyAndSingle();
}
