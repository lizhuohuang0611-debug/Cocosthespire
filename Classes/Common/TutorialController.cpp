#include "Common/TutorialController.h"

#include <algorithm>

#include "Common/GameSession.h"
#include "Common/TutorialScenario.h"
#include "Content/CardCatalog.h"
#include "Core/Contracts/StatusIds.h"

namespace cocosthespire {
namespace {

constexpr battle::PlayerId kLocalPlayer{1};

const battle::CardForm* PlayedForm(const battle::CardView& card)
{
    const auto* info = cts::content::FindCardInfo(card.definition);
    if (!info || !info->playable) return nullptr;
    const auto& definition = *info->playable;
    return card.upgraded ? (definition.upgraded ? &*definition.upgraded : nullptr)
                         : &definition.base;
}

bool GivesBlock(const battle::CardForm& form)
{
    return std::any_of(form.effects.begin(), form.effects.end(), [](const auto& effect) {
        const auto* primitive = std::get_if<battle::PrimitiveEffectSpec>(&effect);
        return primitive && std::holds_alternative<battle::GainBlockSpec>(primitive->effect);
    });
}

} // namespace

int TutorialController::TargetNode() const
{
    switch (step_)
    {
        case TutorialStep::Map: return kTutorialNode;
        case TutorialStep::EventMap: return kTutorialRelicNode;
        case TutorialStep::PotionMap: return kTutorialPotionNode;
        case TutorialStep::FinalMap: return kTutorialFinalNode;
        default: return -1;
    }
}

void TutorialController::EnterRoom(const GameSession& session)
{
    if (!session.IsTutorial() || TargetNode() < 0 || session.current_node() != TargetNode()) return;
    const auto* event = session.current_event();
    switch (step_)
    {
        case TutorialStep::Map:
            if (session.current_node_type() == NodeType::kBattle) step_ = TutorialStep::Hand;
            break;
        case TutorialStep::EventMap:
            if (event && event->id == kTutorialRelicEvent) step_ = TutorialStep::Event;
            break;
        case TutorialStep::PotionMap:
            if (event && event->id == kTutorialPotionEvent) step_ = TutorialStep::PotionEvent;
            break;
        case TutorialStep::FinalMap:
            if (session.current_node_type() != NodeType::kBattle) break;
            final_battle_ = true;
            first_battle_ = battle_;
            battle_.reset();
            version_ = 0;
            last_event_ = 0;
            phase_ = battle::BattlePhase::Initialization;
            step_ = TutorialStep::PotionUse;
            break;
        default: break;
    }
}

bool TutorialController::LeaveEvent(GameSession& session)
{
    const bool relic = step_ == TutorialStep::Event && session.current_node() == kTutorialRelicNode;
    const bool potion = step_ == TutorialStep::PotionEvent && session.current_node() == kTutorialPotionNode;
    if ((!relic && !potion) || !session.CompleteTutorialEvent()) return false;
    step_ = relic ? TutorialStep::PotionMap : TutorialStep::FinalMap;
    return true;
}

void TutorialController::Observe(const battle::BattleUpdate& update)
{
    switch (step_)
    {
        case TutorialStep::Hand: case TutorialStep::Attack: case TutorialStep::Status:
        case TutorialStep::Guard: case TutorialStep::EndTurn: case TutorialStep::NewRound:
        case TutorialStep::Victory: case TutorialStep::PotionUse: case TutorialStep::FinalVictory:
            break;
        default: return;
    }
    if (update.stopped)
    {
        if (*update.stopped == battle::BattleStopReason::InternalFault) Fail();
        return;
    }
    if (!update.frame) return; // A rejected or cancelled input is not an authoritative state change.

    const auto& snapshot = update.frame->snapshot;
    if (first_battle_ == snapshot.stamp.battle ||
        (battle_ && (*battle_ != snapshot.stamp.battle || snapshot.stamp.version <= version_))) return;
    const auto player = std::find_if(snapshot.players.begin(), snapshot.players.end(),
        [](const auto& view) { return view.player == kLocalPlayer; });
    if (player == snapshot.players.end()) return;
    if (!battle_) previous_block_ = player->combatant.block;
    battle_ = snapshot.stamp.battle;
    version_ = snapshot.stamp.version;

    // This fixed potion has a synchronous effect. A real accepted use consumes
    // it and produces both status events in the same authoritative frame.
    if (final_battle_)
    {
        constexpr auto potion = static_cast<battle::PotionDefinitionId>(kTutorialPotion);
        const auto held = static_cast<int>(std::count(player->potions.begin(), player->potions.end(), potion));
        const auto applied = [&](battle::StatusTypeId type) {
            return std::any_of(update.frame->events.begin(), update.frame->events.end(), [&](const auto& event) {
                const auto* status = std::get_if<battle::StatusChangedEvent>(&event.data);
                return event.battle == *battle_ && event.sequence > last_event_ && status &&
                       status->target == player->combatant.id && status->status == type && status->stacks > 0;
            });
        };
        if (step_ == TutorialStep::PotionUse && phase_ == battle::BattlePhase::PlayerAction &&
            previous_tutorial_potions_ == held + 1 &&
            std::any_of(update.results.begin(), update.results.end(), [](const auto& result) {
                return result.key.player == kLocalPlayer && result.state == battle::CommandState::Resolved &&
                       result.error == battle::CommandError::None;
            }) && applied(battle::kStrengthStatus) && applied(battle::kDexterityStatus))
        {
            step_ = TutorialStep::FinalVictory;
        }
        previous_tutorial_potions_ = held;
    }

    const auto is_enemy = [&](battle::EntityId id) {
        return std::any_of(snapshot.enemies.begin(), snapshot.enemies.end(),
            [id](const auto& enemy) { return enemy.combatant.id == id; });
    };
    for (const auto& event : update.frame->events)
    {
        if (event.battle != *battle_ || event.sequence <= last_event_) continue;
        last_event_ = event.sequence;
        if (const auto* ended = std::get_if<battle::BattleEndedEvent>(&event.data))
        {
            step_ = ended->outcome == battle::BattleOutcome::Victory &&
                    (!final_battle_ || step_ == TutorialStep::FinalVictory)
                ? TutorialStep::Reward : TutorialStep::Failed;
            return;
        }
        if (const auto* phase = std::get_if<battle::PhaseChangedEvent>(&event.data))
        {
            phase_ = phase->phase;
            if (phase_ != battle::BattlePhase::PlayerAction)
            {
                attack_pending_ = false;
                guard_pending_ = false;
            }
            if (phase_ == battle::BattlePhase::EnemyAction &&
                (step_ == TutorialStep::EndTurn ||
                 (step_ == TutorialStep::NewRound && !new_round_ready_)))
            {
                enemy_round_ = phase->round;
                block_absorbed_ = 0;
                hp_lost_ = 0;
            }
        }
        if (const auto* played = std::get_if<battle::CardPlayedEvent>(&event.data);
            played && played->player == kLocalPlayer)
        {
            const auto* form = PlayedForm(played->card);
            attack_pending_ = step_ == TutorialStep::Attack && form &&
                              form->cardClass == battle::CardClass::Attack;
            guard_pending_ = step_ == TutorialStep::Guard && form && GivesBlock(*form);
        }
        if (const auto* damage = std::get_if<battle::DamageAppliedEvent>(&event.data))
        {
            if (attack_pending_ && damage->kind == battle::DamageKind::Attack &&
                damage->source == player->combatant.id && damage->hpLost > 0 &&
                is_enemy(damage->target))
            {
                attack_pending_ = false;
                step_ = TutorialStep::Status;
            }
            if (enemy_round_ && phase_ == battle::BattlePhase::EnemyAction &&
                !new_round_ready_ && damage->target == player->combatant.id)
            {
                block_absorbed_ += damage->blockAbsorbed;
                hp_lost_ += damage->hpLost;
            }
        }
    }

    // Core publishes block on combatants, not as a BlockGained event. Require both the
    // accepted block card and a real increase, rather than counting any Skill or click.
    if (guard_pending_ && player->combatant.block > previous_block_)
    {
        guard_played_ = true;
        if (intent_inspected_) step_ = TutorialStep::EndTurn;
    }
    previous_block_ = player->combatant.block;
    phase_ = snapshot.phase;
    if (step_ == TutorialStep::Status)
    {
        status_ready_ = std::any_of(snapshot.enemies.begin(), snapshot.enemies.end(), [](const auto& enemy) {
            return enemy.combatant.hp > 0 && std::any_of(enemy.combatant.statuses.begin(),
                enemy.combatant.statuses.end(), [](const auto& status) {
                    return status.type == battle::kVulnerableStatus && status.stacks > 0;
                });
        });
    }
    // Keep pending evidence only while the authoritative chain waits for more input.
    if (!snapshot.pendingChoice)
    {
        attack_pending_ = false;
        guard_pending_ = false;
    }
    if (phase_ == battle::BattlePhase::PlayerAction && snapshot.stamp.round != 0)
    {
        hand_ready_ = true;
        if (enemy_round_ && snapshot.stamp.round > *enemy_round_ &&
            (step_ == TutorialStep::EndTurn || step_ == TutorialStep::NewRound))
        {
            new_round_ready_ = true;
            step_ = TutorialStep::NewRound;
        }
    }
}

void TutorialController::Acknowledge()
{
    if (step_ == TutorialStep::Hand && hand_ready_) step_ = TutorialStep::Attack;
    else if (step_ == TutorialStep::NewRound && new_round_ready_) step_ = TutorialStep::Victory;
}

void TutorialController::InspectIntent()
{
    if (step_ != TutorialStep::Guard) return;
    intent_inspected_ = true;
    if (guard_played_) step_ = TutorialStep::EndTurn;
}

void TutorialController::InspectStatus()
{
    if (step_ == TutorialStep::Status && status_ready_) step_ = TutorialStep::Guard;
}

void TutorialController::SkipHint()
{
    switch (step_)
    {
        case TutorialStep::Hand: step_ = TutorialStep::Attack; break;
        case TutorialStep::Attack: step_ = TutorialStep::Status; break;
        case TutorialStep::Status: step_ = TutorialStep::Guard; break;
        case TutorialStep::Guard: step_ = TutorialStep::EndTurn; break;
        case TutorialStep::EndTurn: step_ = TutorialStep::NewRound; break;
        case TutorialStep::NewRound: step_ = TutorialStep::Victory; break;
        default: return;
    }
    attack_pending_ = false;
    guard_pending_ = false;
}

void TutorialController::CardRewardResolved(std::size_t before, std::size_t after)
{
    // The real reward operation either adds one card or explicitly declines it.
    if (step_ != TutorialStep::Reward || reward_resolved_ || after < before || after - before > 1) return;
    deck_before_reward_ = before;
    deck_after_reward_ = after;
    reward_resolved_ = true;
}

void TutorialController::LeaveReward()
{
    if (step_ != TutorialStep::Reward || !reward_resolved_) return;
    if (final_battle_)
    {
        step_ = TutorialStep::Complete;
        return;
    }
    reward_resolved_ = false;
    deck_before_reward_ = deck_after_reward_ = 0;
    step_ = TutorialStep::EventMap;
}

void TutorialController::Fail()
{
    if (step_ != TutorialStep::Complete) step_ = TutorialStep::Failed;
}

} // namespace cocosthespire
