#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

#include "Records/Replay.h"

namespace cocosthespire {

// Owns only a recorded value. No command, clock, live client or mutable view escapes.
class ReplayController {
public:
    explicit ReplayController(cts::records::ReplayRecord record) : record_(std::move(record)) {}

    const cts::records::ReplayRecord& record() const { return record_; }
    std::size_t count() const { return record_.steps.size(); }
    std::size_t index() const { return index_; }
    bool at_end() const { return count() == 0 || index_ == count() - 1; }
    bool playing() const { return playing_; }
    int speed() const { return speed_; }

    const cts::records::ReplayStep* step() const {
        return count() ? &record_.steps[index_] : nullptr;
    }

    const cts::protocol::PlayerView* hand_owner() const {
        const auto* current = step();
        if (!current || record_.viewer == cts::protocol::PlayerId{}) return nullptr;
        for (const auto& player : current->frame.snapshot.players)
            if (player.player == record_.viewer) return &player;
        return nullptr;
    }

    void SetSpeed(int speed) {
        if (speed == 1 || speed == 2 || speed == 4) speed_ = speed;
    }

    void Pause() { playing_ = false; elapsed_ = 0.0; }
    void Toggle() {
        if (playing_) return Pause();
        if (count() < 2) return;
        if (at_end()) Seek(0);
        playing_ = true;
    }

    void Seek(std::size_t index) {
        Pause();
        index_ = count() ? std::min(index, count() - 1) : 0;
    }

    void Step(int direction) {
        if (direction < 0) Seek(index_ > 0 ? index_ - 1 : 0);
        if (direction > 0 && !at_end()) Seek(index_ + 1);
    }

    std::size_t RoundTarget(int direction) const {
        if (!step() || direction == 0) return index_;
        const auto round_at = [this](std::size_t i) { return record_.steps[i].frame.snapshot.stamp.round; };
        const auto current = round_at(index_);
        std::size_t i = index_;
        if (direction > 0) {
            while (i + 1 < count() && round_at(i + 1) == current) ++i;
            return i + 1 < count() ? i + 1 : index_;
        }
        while (i > 0 && round_at(i - 1) == current) --i;
        if (i < index_ || i == 0) return i;
        const auto previous = round_at(--i);
        while (i > 0 && round_at(i - 1) == previous) --i;
        return i;
    }

    // Synthetic transport cadence: frame order is authoritative, wall time is not recorded.
    bool Tick(double seconds) {
        if (!playing_ || !std::isfinite(seconds) || seconds <= 0.0) return false;
        constexpr double kSecondsPerStep = 0.8;
        elapsed_ += std::min(seconds, 0.25) * speed_;
        const auto first = index_;
        while (!at_end() && elapsed_ >= kSecondsPerStep) {
            elapsed_ -= kSecondsPerStep;
            ++index_;
        }
        if (at_end()) Pause();
        return first != index_;
    }

private:
    cts::records::ReplayRecord record_;
    std::size_t index_ = 0;
    int speed_ = 1;
    bool playing_ = false;
    double elapsed_ = 0.0;
};

} // namespace cocosthespire
