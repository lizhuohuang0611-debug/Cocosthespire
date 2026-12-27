#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>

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

    struct NextAction {
        cts::records::ReplayAction action;
        std::optional<std::size_t> hand_index;
        std::string_view legacy_potion_name; // Borrows the v1 action text from record().
    };

    std::optional<NextAction> next_action() const {
        namespace wire = cts::protocol;
        using cts::records::ReplayActionKind;
        if (at_end()) return std::nullopt;
        const auto& snapshot = step()->frame.snapshot;
        if (snapshot.outcome || snapshot.phase == wire::BattlePhase::Victory ||
            snapshot.phase == wire::BattlePhase::Defeat) return std::nullopt;

        const auto& next = record_.steps[index_ + 1];
        std::optional<NextAction> result;
        if (next.markedAction) result = NextAction{*next.markedAction, {}, {}};
        else if (record_.legacy && snapshot.phase == wire::BattlePhase::PlayerAction && !snapshot.pendingChoice)
            result = LegacyAction(next);
        if (!result) return std::nullopt;

        auto& action = result->action;
        const auto* owner = action.player == record_.viewer ? hand_owner() : nullptr;
        if (action.kind == ReplayActionKind::Card) {
            if (owner && action.card != wire::CardInstanceId{}) {
                const auto found = std::find_if(owner->hand.begin(), owner->hand.end(), [&](const auto& card) {
                    return card.id == action.card;
                });
                if (found != owner->hand.end()) result->hand_index = static_cast<std::size_t>(found - owner->hand.begin());
            }
            if (!result->hand_index) action.card = {};
        } else if (action.slot && (!owner || *action.slot >= owner->potionCapacity ||
                   *action.slot >= owner->potions.size() || owner->potions[*action.slot] != action.potion)) {
            action.slot.reset();
        }
        return result;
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
    std::optional<NextAction> LegacyAction(const cts::records::ReplayStep& next) const {
        namespace wire = cts::protocol;
        using cts::records::ReplayActionKind;
        auto text = std::string_view(next.action);
        const auto take = [&text](std::string_view prefix) {
            if (text.substr(0, prefix.size()) != prefix) return false;
            text.remove_prefix(prefix.size());
            return true;
        };
        // v1's recorder used fixed host/guest prefixes, not the roster's display order.
        wire::PlayerId player;
        if (take("席1：")) player = wire::kHostPlayer;
        else if (take("席2：")) player = wire::kGuestPlayer;
        else return std::nullopt;

        text = text.substr(0, std::min(text.find(" → "), text.find(" · ")));
        const auto is_command = [&text](std::string_view verb) {
            return text == verb || (text.size() > verb.size() && text[verb.size()] == ' ' &&
                                    text.substr(0, verb.size()) == verb);
        };
        constexpr std::string_view potion_verb = "使用药水";
        if (is_command(potion_verb)) {
            // Use the recorded public name only; v1 never supplies a slot.
            if (text.size() > potion_verb.size()) text.remove_prefix(potion_verb.size() + 1);
            else text = {};
            cts::records::ReplayAction action{};
            action.kind = ReplayActionKind::Potion;
            action.player = player;
            return NextAction{action, {}, text};
        }
        // CardPlayed also describes auto-play, repeats, and resolution after a choice.
        // Require the v1 recorder's explicit manual command before reading its first play.
        if (!is_command("出牌")) return std::nullopt;
        for (const auto& event : next.frame.events) {
            const auto* played = std::get_if<wire::CardPlayedEvent>(&event.data);
            if (!played) continue;
            if (played->player != player || played->card.definition == wire::CardDefinitionId{}) return std::nullopt;
            cts::records::ReplayAction action{};
            action.kind = ReplayActionKind::Card;
            action.player = player;
            if (player == record_.viewer) action.card = played->card.id;
            action.definition = played->card.definition;
            action.upgraded = played->card.upgraded;
            return NextAction{action, {}, {}};
        }
        return std::nullopt;
    }

    cts::records::ReplayRecord record_;
    std::size_t index_ = 0;
    int speed_ = 1;
    bool playing_ = false;
    double elapsed_ = 0.0;
};

} // namespace cocosthespire
