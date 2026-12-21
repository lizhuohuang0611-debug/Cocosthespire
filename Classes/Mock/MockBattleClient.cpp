#include "Mock/MockBattleClient.h"

#include <algorithm>

#include "Core/Contracts/StatusIds.h"

namespace cocosthespire {
namespace {

using battle::EntityId;
using battle::PlayerId;

// 原型期约定：玩家实体固定为 1，敌人实体沿用 MockBattleFacade 的 100+ 编号。
constexpr std::uint64_t kPlayerEntity = 1;

EntityId ToEntityId(int mock_id)
{
    return mock_id == 0 ? EntityId{kPlayerEntity} : EntityId{static_cast<std::uint64_t>(mock_id)};
}

int FromEntityId(EntityId id)
{
    return id == EntityId{kPlayerEntity} ? 0 : static_cast<int>(id);
}

battle::StatusTypeId ToStatusId(StatusType type)
{
    switch (type)
    {
        case StatusType::kPoison:
            return battle::kPoisonStatus;
        case StatusType::kStrength:
            return battle::kStrengthStatus;
        case StatusType::kWeak:
            return battle::kWeakStatus;
        case StatusType::kVulnerable:
            return battle::kVulnerableStatus;
        // 以下两种状态 A 的 StatusIds.h 尚未分配，暂用扩展编号。
        case StatusType::kDexterity:
            return battle::StatusTypeId{5};
        case StatusType::kThorns:
            return battle::StatusTypeId{6};
    }
    return battle::StatusTypeId{0};
}

battle::IntentKind ToIntentKind(IntentKind kind)
{
    switch (kind)
    {
        case IntentKind::kAttack:
            return battle::IntentKind::Attack;
        case IntentKind::kDefend:
            return battle::IntentKind::Block;
        case IntentKind::kDebuff:
            return battle::IntentKind::Status;
        case IntentKind::kBuff:
        case IntentKind::kUnknown:
            return battle::IntentKind::Special;
    }
    return battle::IntentKind::Special;
}

}  // namespace

MockBattleClient::MockBattleClient(NodeType node_type, const std::vector<CardData>& deck,
                                   int player_hp, int player_max_hp)
{
    core_ = std::make_unique<MockBattleFacade>(deck, node_type, player_hp, player_max_hp);
    RefreshSnapshot();
}

const CardData* MockBattleClient::FindCard(battle::CardDefinitionId definition) const
{
    const auto index = static_cast<std::size_t>(definition);
    if (index >= 1 && index <= hand_cards_.size())
    {
        return &hand_cards_[index - 1];
    }
    return nullptr;
}

std::string MockBattleClient::EnemyName(EntityId entity) const
{
    const auto it = enemy_names_.find(static_cast<std::uint64_t>(entity));
    return it == enemy_names_.end() ? std::string("敌人") : it->second;
}

void MockBattleClient::RefreshSnapshot()
{
    const BattleViewState& state = core_->GetState();
    hand_cards_.clear();
    hand_cards_.reserve(state.hand.size());
    enemy_names_.clear();

    battle::BattleSnapshot snapshot;
    snapshot.stamp = battle::BattleViewStamp{
        battle_id_, static_cast<std::uint32_t>(state.turn_number), version_};
    snapshot.phase =
        state.battle_over
            ? (state.victory ? battle::BattlePhase::Victory : battle::BattlePhase::Defeat)
            : (state.phase == TurnPhase::kPlayerTurn ? battle::BattlePhase::PlayerAction
                                                     : battle::BattlePhase::EnemyAction);
    snapshot.lastEvent = sequence_;
    if (state.battle_over)
    {
        snapshot.outcome =
            state.victory ? battle::BattleOutcome::Victory : battle::BattleOutcome::Defeat;
    }

    battle::PlayerView player;
    player.player = PlayerId{1};
    player.combatant.id = EntityId{kPlayerEntity};
    player.combatant.hp = state.player.hp;
    player.combatant.maxHp = state.player.max_hp;
    player.combatant.block = state.player.block;
    for (const auto& status : state.player.statuses)
    {
        player.combatant.statuses.push_back(
            battle::StatusView{ToStatusId(status.type), status.amount, std::nullopt});
    }
    player.energy = state.player.energy;
    player.ready = false;
    for (std::size_t i = 0; i < state.hand.size(); ++i)
    {
        const CardViewData& card = state.hand[i];
        const auto index = static_cast<std::uint64_t>(i + 1);
        player.hand.push_back(
            battle::CardView{battle::CardInstanceId{index},
                             battle::CardDefinitionId{static_cast<std::uint32_t>(index)},
                             card.upgraded, card.cost});
        CardData data;
        data.name = card.name;
        data.description = card.description;
        data.cost = card.cost;
        data.type = card.type;
        data.rarity = card.rarity;
        data.target = card.target;
        data.faction = card.faction;
        data.upgraded = card.upgraded;
        hand_cards_.push_back(data);
    }
    player.piles.draw = static_cast<std::uint32_t>(state.draw_pile_size);
    player.piles.discard = static_cast<std::uint32_t>(state.discard_pile_size);
    player.piles.exhaust = static_cast<std::uint32_t>(state.exhaust_pile_size);
    snapshot.players.push_back(player);

    for (const auto& enemy : state.enemies)
    {
        battle::EnemyView view;
        view.combatant.id = ToEntityId(enemy.id);
        view.combatant.hp = enemy.hp;
        view.combatant.maxHp = enemy.max_hp;
        view.combatant.block = enemy.block;
        for (const auto& status : enemy.statuses)
        {
            view.combatant.statuses.push_back(
                battle::StatusView{ToStatusId(status.type), status.amount, std::nullopt});
        }
        if (enemy.alive)
        {
            battle::EnemyIntent intent;
            intent.moveId = 0;
            intent.previews.push_back(battle::IntentPreview{ToIntentKind(enemy.intent.kind),
                                                            enemy.intent.value, 1, std::nullopt});
            view.intent = intent;
        }
        enemy_names_[static_cast<std::uint64_t>(view.combatant.id)] = enemy.name;
        snapshot.enemies.push_back(view);
    }

    snapshot_ = snapshot;
}

battle::CommandResult MockBattleClient::MakeResult(battle::CommandState state,
                                                   battle::CommandError error)
{
    battle::CommandResult result;
    result.key = battle::CommandKey{battle_id_, PlayerId{1}, next_command_};
    result.state = state;
    result.error = error;
    result.nextExpectedSequence = client_sequence_;
    result.version = version_;
    return result;
}

battle::CommandId MockBattleClient::submit(battle::BattleViewStamp observed,
                                           battle::BattleCommand command)
{
    (void)observed;
    const battle::CommandId command_id = next_command_;
    next_command_ =
        battle::CommandId{static_cast<std::uint64_t>(next_command_) + 1};
    ++client_sequence_;

    battle::CommandResult result =
        MakeResult(battle::CommandState::Resolved, battle::CommandError::None);

    if (const auto* play = std::get_if<battle::PlayCardCommand>(&command))
    {
        const auto& snapshot = snapshot_.value();
        const auto& hand = snapshot.players.front().hand;
        int index = -1;
        for (std::size_t i = 0; i < hand.size(); ++i)
        {
            if (hand[i].id == play->card)
            {
                index = static_cast<int>(i);
                break;
            }
        }
        if (index < 0)
        {
            result.state = battle::CommandState::Rejected;
            result.error = battle::CommandError::CardNotInHand;
        }
        else
        {
            const int target = play->targets.empty() ? -1 : FromEntityId(play->targets.front());
            const PlayResult played = core_->PlayCard(index, target);
            if (!played.ok())
            {
                result.state = battle::CommandState::Rejected;
                switch (played.error)
                {
                    case PlayCardError::kNotEnoughEnergy:
                        result.error = battle::CommandError::InsufficientEnergy;
                        break;
                    case PlayCardError::kInvalidTarget:
                    case PlayCardError::kTargetDead:
                        result.error = battle::CommandError::InvalidTarget;
                        break;
                    case PlayCardError::kCardNotInHand:
                        result.error = battle::CommandError::CardNotInHand;
                        break;
                    case PlayCardError::kNotPlayerTurn:
                        result.error = battle::CommandError::WrongPhase;
                        break;
                    default:
                        result.error = battle::CommandError::BattleClosed;
                        break;
                }
            }
        }
    }
    else if (std::holds_alternative<battle::EndTurnCommand>(command))
    {
        const PlayResult ended = core_->EndTurn();
        if (!ended.ok())
        {
            result.state = battle::CommandState::Rejected;
            result.error = battle::CommandError::WrongPhase;
        }
    }
    else
    {
        // 撤销与中途选择尚未在原型中实现。
        result.state = battle::CommandState::Rejected;
        result.error = battle::CommandError::WrongPhase;
    }

    if (result.state == battle::CommandState::Resolved)
    {
        ++version_;
    }
    result.version = version_;
    result.key.id = command_id;
    result.nextExpectedSequence = client_sequence_;

    battle::BattleUpdate update;
    update.results.push_back(result);

    const auto raw_events = core_->ConsumeEvents();
    if (!raw_events.empty())
    {
        battle::BattleFrame frame;
        frame.events.reserve(raw_events.size());
        for (const auto& raw : raw_events)
        {
            battle::BattleEvent event;
            event.battle = battle_id_;
            event.version = version_;
            event.sequence = ++sequence_;
            switch (raw.type)
            {
                case BattleEventType::kDamage:
                    event.data = battle::DamageAppliedEvent{
                        raw.source_id >= 0 ? std::optional<EntityId>(ToEntityId(raw.source_id))
                                           : std::nullopt,
                        ToEntityId(raw.target_id), battle::DamageKind::Attack, 0, raw.value};
                    break;
                case BattleEventType::kPoisonTick:
                    event.data =
                        battle::DamageAppliedEvent{std::nullopt, ToEntityId(raw.target_id),
                                                   battle::DamageKind::Poison, 0, raw.value};
                    break;
                case BattleEventType::kDeath:
                    if (raw.target_id == 0)
                    {
                        event.data = battle::PlayerDiedEvent{PlayerId{1}};
                    }
                    else
                    {
                        event.data = battle::EnemyDiedEvent{ToEntityId(raw.target_id)};
                    }
                    break;
                case BattleEventType::kShuffle:
                    event.data = battle::PileReshuffledEvent{PlayerId{1},
                                                             static_cast<std::uint32_t>(raw.value)};
                    break;
                case BattleEventType::kTurnStart:
                    event.data = battle::PhaseChangedEvent{battle::BattlePhase::PlayerAction,
                                                           static_cast<std::uint32_t>(raw.value)};
                    break;
                case BattleEventType::kTurnEnd:
                    event.data = battle::PhaseChangedEvent{battle::BattlePhase::EnemyAction,
                                                           static_cast<std::uint32_t>(raw.value)};
                    break;
                case BattleEventType::kDraw:
                    event.data = battle::CardDrawnEvent{PlayerId{1}, battle::CardView{}};
                    break;
                default:
                    event.data = battle::ReadyChangedEvent{PlayerId{1}, false};
                    break;
            }
            frame.events.push_back(event);
        }
        RefreshSnapshot();
        frame.snapshot = snapshot_.value();
        update.frame = frame;
    }
    else
    {
        RefreshSnapshot();
    }

    pending_.push_back(update);
    return command_id;
}

std::optional<battle::BattleSnapshot> MockBattleClient::latestSnapshot() const
{
    return snapshot_;
}

std::vector<battle::BattleUpdate> MockBattleClient::pollUpdates()
{
    std::vector<battle::BattleUpdate> updates;
    updates.swap(pending_);
    return updates;
}

}  // namespace cocosthespire
