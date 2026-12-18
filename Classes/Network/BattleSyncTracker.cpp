#include "Network/BattleSyncTracker.h"

#include <algorithm>

namespace cts::network
{

SyncOutcome BattleSyncTracker::ApplyFrame(const protocol::BattleFrame& frame)
{
    SyncOutcome outcome;
    const protocol::BattleSnapshot& snapshot = frame.snapshot;
    if (battle_.has_value() && snapshot.stamp.battle != *battle_)
    {
        outcome.ignored = true;
        return outcome;
    }
    const bool newBattle = !battle_.has_value();
    if (newBattle)
    {
        battle_ = snapshot.stamp.battle;
        appliedVersion_ = 0;
        lastAppliedEvent_ = 0;
        needsResync_ = false;
        snapshotRequested_ = false;
        outcome.battleChanged = true;
    }
    if (snapshot.stamp.version < appliedVersion_)
    {
        outcome.ignored = true;
        return outcome;
    }
    if (snapshot.stamp.version > appliedVersion_)
    {
        snapshot_ = snapshot;
        appliedVersion_ = snapshot.stamp.version;
        outcome.snapshotUpdated = true;
    }

    std::vector<protocol::BattleEvent> events;
    events.reserve(frame.events.size());
    for (const protocol::BattleEvent& event : frame.events)
    {
        if (event.battle == *battle_)
        {
            events.push_back(event);
        }
    }
    std::stable_sort(events.begin(), events.end(),
                     [](const protocol::BattleEvent& left, const protocol::BattleEvent& right)
                     {
                         return left.sequence < right.sequence;
                     });

    for (const protocol::BattleEvent& event : events)
    {
        if (event.sequence <= lastAppliedEvent_)
        {
            continue;
        }
        if (event.sequence != lastAppliedEvent_ + 1)
        {
            outcome.gapDetected = true;
            needsResync_ = true;
            snapshotRequested_ = false;
            break;
        }
        outcome.orderedEvents.push_back(event);
        lastAppliedEvent_ = event.sequence;
    }
    if (!outcome.gapDetected && outcome.snapshotUpdated && lastAppliedEvent_ < snapshot.lastEvent)
    {
        // 新基准或初始快照覆盖了未逐条下发的事件，直接以快照的 lastEvent 作为后续起点。
        lastAppliedEvent_ = snapshot.lastEvent;
    }
    if (outcome.gapDetected)
    {
        lastAppliedEvent_ = snapshot.lastEvent;
        needsResync_ = true;
    }
    outcome.accepted = outcome.snapshotUpdated || !outcome.orderedEvents.empty();
    if (!outcome.accepted)
    {
        outcome.ignored = true;
    }
    return outcome;
}

SyncOutcome BattleSyncTracker::ApplySnapshot(const protocol::BattleSnapshot& snapshot)
{
    SyncOutcome outcome;
    if (battle_.has_value() && snapshot.stamp.battle != *battle_)
    {
        outcome.ignored = true;
        return outcome;
    }
    if (snapshot.stamp.version < appliedVersion_)
    {
        // 过期的补发快照不影响当前视图，但视为本次请求结束，允许后续缺口重新请求。
        outcome.ignored = true;
        snapshotRequested_ = false;
        return outcome;
    }
    if (!battle_.has_value())
    {
        battle_ = snapshot.stamp.battle;
        outcome.battleChanged = true;
    }
    const bool sameVersion = snapshot.stamp.version == appliedVersion_;
    snapshot_ = snapshot;
    appliedVersion_ = snapshot.stamp.version;
    if (sameVersion)
    {
        // 版本未变时不回退已经播放过的事件位置。
        lastAppliedEvent_ = std::max(lastAppliedEvent_, snapshot.lastEvent);
    }
    else
    {
        lastAppliedEvent_ = snapshot.lastEvent;
    }
    needsResync_ = false;
    snapshotRequested_ = false;
    outcome.snapshotUpdated = true;
    outcome.accepted = true;
    return outcome;
}

const std::optional<protocol::BattleSnapshot>& BattleSyncTracker::LatestSnapshot() const
{
    return snapshot_;
}

std::optional<protocol::BattleId> BattleSyncTracker::CurrentBattle() const
{
    return battle_;
}

protocol::BattleVersion BattleSyncTracker::AppliedVersion() const
{
    return appliedVersion_;
}

protocol::EventSequence BattleSyncTracker::LastAppliedEvent() const
{
    return lastAppliedEvent_;
}

bool BattleSyncTracker::NeedsResync() const
{
    return needsResync_;
}

bool BattleSyncTracker::SnapshotRequestOutstanding() const
{
    return snapshotRequested_;
}

void BattleSyncTracker::MarkSnapshotRequested()
{
    snapshotRequested_ = true;
}

void BattleSyncTracker::Reset()
{
    snapshot_.reset();
    battle_.reset();
    appliedVersion_ = 0;
    lastAppliedEvent_ = 0;
    needsResync_ = false;
    snapshotRequested_ = false;
}

} // namespace cts::network
