#include "FakeBattleCore.h"

#include <algorithm>
#include <type_traits>

namespace cts::test
{

using namespace cts::protocol;

namespace
{

template <typename Tag>
std::uint64_t RawId(Tag value)
{
    return static_cast<std::uint64_t>(value);
}

bool SameCommand(const BattleCommand& left, const BattleCommand& right)
{
    if (left.index() != right.index())
    {
        return false;
    }
    if (const auto* a = std::get_if<PlayCardCommand>(&left))
    {
        const PlayCardCommand& b = std::get<PlayCardCommand>(right);
        return a->card == b.card && a->targets == b.targets;
    }
    if (const auto* a = std::get_if<ChooseTargetCommand>(&left))
    {
        const ChooseTargetCommand& b = std::get<ChooseTargetCommand>(right);
        return a->request == b.request && a->targets == b.targets;
    }
    if (const auto* a = std::get_if<ChooseCardsCommand>(&left))
    {
        const ChooseCardsCommand& b = std::get<ChooseCardsCommand>(right);
        return a->request == b.request && a->cards == b.cards;
    }
    return true;
}

bool SameEnvelope(const CommandEnvelope& left, const CommandEnvelope& right)
{
    return left.observed.battle == right.observed.battle &&
           left.observed.round == right.observed.round &&
           left.observed.version == right.observed.version &&
           left.claimedPlayer == right.claimedPlayer &&
           left.id == right.id &&
           left.clientSequence == right.clientSequence &&
           SameCommand(left.command, right.command);
}


} // namespace

FakeBattleCore::FakeBattleCore(int enemyMaxHp)
    : enemyMaxHp_(enemyMaxHp)
{
}

void FakeBattleCore::SetEnemyMaxHp(int hp)
{
    enemyMaxHp_ = hp;
}

int FakeBattleCore::StartCount() const
{
    return startCount_;
}

int FakeBattleCore::AbortCount() const
{
    return abortCount_;
}

int FakeBattleCore::AppliedCount() const
{
    return appliedCount_;
}

std::optional<BattleId> FakeBattleCore::AbortedBattle() const
{
    return abortedBattle_;
}

FakeBattleCore::FakePlayer* FakeBattleCore::FindPlayer(PlayerId id)
{
    for (FakePlayer& player : players_)
    {
        if (player.id == id)
        {
            return &player;
        }
    }
    return nullptr;
}

FakeBattleCore::FakeEnemy* FakeBattleCore::FindEnemy(EntityId id)
{
    for (FakeEnemy& enemy : enemies_)
    {
        if (enemy.entity == id)
        {
            return &enemy;
        }
    }
    return nullptr;
}

bool FakeBattleCore::AllEnemiesDead() const
{
    for (const FakeEnemy& enemy : enemies_)
    {
        if (enemy.hp > 0)
        {
            return false;
        }
    }
    return !enemies_.empty();
}

bool FakeBattleCore::AllLivingPlayersDead() const
{
    for (const FakePlayer& player : players_)
    {
        if (player.hp > 0)
        {
            return false;
        }
    }
    return true;
}

bool FakeBattleCore::AllAlivePlayersReady() const
{
    for (const FakePlayer& player : players_)
    {
        if (player.hp > 0 && !player.ready)
        {
            return false;
        }
    }
    return true;
}

BattleSnapshot FakeBattleCore::BuildSnapshot() const
{
    BattleSnapshot snapshot;
    snapshot.stamp.battle = battle_;
    snapshot.stamp.round = round_;
    snapshot.stamp.version = version_;
    snapshot.phase = phase_;
    snapshot.outcome = outcome_;
    snapshot.lastEvent = eventSeq_;
    for (const FakePlayer& player : players_)
    {
        PlayerView view;
        view.player = player.id;
        view.combatant.id = player.entity;
        view.combatant.hp = player.hp;
        view.combatant.maxHp = player.maxHp;
        view.combatant.block = player.block;
        view.energy = player.energy;
        view.ready = player.ready;
        for (const FakeCard& card : player.hand)
        {
            view.hand.push_back(CardView{card.id, card.definition, false, card.energyCost});
        }
        view.piles.draw = player.drawCount;
        view.piles.discard = player.discardCount;
        view.piles.exhaust = player.exhaustCount;
        snapshot.players.push_back(view);
    }
    EntityId firstAlivePlayer{};
    bool hasAlivePlayer = false;
    for (const FakePlayer& player : players_)
    {
        if (player.hp > 0)
        {
            firstAlivePlayer = player.entity;
            hasAlivePlayer = true;
            break;
        }
    }
    for (const FakeEnemy& enemy : enemies_)
    {
        EnemyView view;
        view.combatant.id = enemy.entity;
        view.combatant.hp = enemy.hp;
        view.combatant.maxHp = enemy.maxHp;
        view.combatant.block = enemy.block;
        if (enemy.hp > 0 && hasAlivePlayer)
        {
            EnemyIntent intent;
            intent.moveId = 1;
            intent.targets.push_back(firstAlivePlayer);
            intent.previews.push_back(IntentPreview{IntentKind::Attack, kFakeEnemyAttack, 1, std::nullopt});
            view.intent = intent;
        }
        snapshot.enemies.push_back(view);
    }
    snapshot.pendingChoice = pendingChoice_;
    return snapshot;
}

BattleResolution FakeBattleCore::BuildResolution(BattleOutcome outcomeValue) const
{
    BattleResolution resolution;
    resolution.battle = battle_;
    resolution.outcome = outcomeValue;
    for (const FakePlayer& player : players_)
    {
        PlayerBattleResolution part;
        part.player = player.id;
        part.hp = player.hp;
        part.maxHp = player.maxHp;
        resolution.players.push_back(part);
    }
    return resolution;
}

std::optional<BattleFrame> FakeBattleCore::Emit(std::vector<BattleEventData> data)
{
    if (data.empty())
    {
        return std::nullopt;
    }
    ++version_;
    BattleFrame frame;
    frame.events.reserve(data.size());
    for (BattleEventData& item : data)
    {
        BattleEvent event;
        event.battle = battle_;
        event.version = version_;
        event.sequence = ++eventSeq_;
        event.data = std::move(item);
        frame.events.push_back(std::move(event));
    }
    frame.snapshot = BuildSnapshot();
    return frame;
}

void FakeBattleCore::ApplyDamageToEnemy(FakePlayer& source, FakeEnemy& enemy, std::int32_t damage,
                                        std::vector<BattleEventData>& events)
{
    const std::int32_t absorbed = std::min(enemy.block, damage);
    enemy.block -= absorbed;
    const std::int32_t lost = std::min(enemy.hp, damage - absorbed);
    enemy.hp -= lost;
    events.push_back(DamageAppliedEvent{source.entity, enemy.entity, DamageKind::Attack, absorbed, lost});
    if (enemy.hp <= 0)
    {
        events.push_back(EnemyDiedEvent{enemy.entity});
    }
}

BattleStartResult FakeBattleCore::Start(const BattleSetup& setup)
{
    BattleStartResult startResult;
    if (active_)
    {
        startResult.error = SetupError::AlreadyActive;
        return startResult;
    }
    if (setup.players.empty() || setup.players.size() > 2)
    {
        startResult.error = SetupError::InvalidParticipants;
        return startResult;
    }
    if (setup.encounter.empty())
    {
        startResult.error = SetupError::InvalidEncounter;
        return startResult;
    }
    for (const PlayerSetup& setupPlayer : setup.players)
    {
        if (setupPlayer.maxHp <= 0 || setupPlayer.hp <= 0 || setupPlayer.hp > setupPlayer.maxHp)
        {
            startResult.error = SetupError::InvalidStats;
            return startResult;
        }
    }

    players_.clear();
    enemies_.clear();
    ledger_.clear();
    nextSequence_.clear();
    pendingChoice_.reset();
    outcome_.reset();
    battle_ = setup.battle;
    version_ = 0;
    hostOrder_ = 0;
    eventSeq_ = 0;
    round_ = 1;
    phase_ = BattlePhase::PlayerAction;
    choiceCounter_ = 0;

    std::vector<BattleEventData> events;
    events.push_back(PhaseChangedEvent{BattlePhase::PlayerAction, round_});
    for (std::size_t index = 0; index < setup.players.size(); ++index)
    {
        const PlayerSetup& setupPlayer = setup.players[index];
        FakePlayer player;
        player.id = setupPlayer.player;
        player.entity = EntityId{100 + index};
        player.hp = setupPlayer.hp;
        player.maxHp = setupPlayer.maxHp;
        player.energy = kFakeEnergyPerTurn;
        for (std::size_t cardIndex = 0; cardIndex < setupPlayer.permanentDeck.size(); ++cardIndex)
        {
            FakeCard card;
            card.id = CardInstanceId{cardCounter_++};
            card.definition = setupPlayer.permanentDeck[cardIndex].definition;
            card.energyCost = static_cast<std::int32_t>(cardIndex) + 1;
            if (player.hand.size() < 5)
            {
                player.hand.push_back(card);
                events.push_back(CardDrawnEvent{player.id, CardView{card.id, card.definition, false, card.energyCost}});
            }
            else
            {
                ++player.drawCount;
            }
        }
        players_.push_back(player);
        nextSequence_[RawId(player.id)] = 1;
    }
    for (std::size_t index = 0; index < setup.encounter.size(); ++index)
    {
        FakeEnemy enemy;
        enemy.entity = EntityId{900 + index};
        enemy.hp = enemyMaxHp_;
        enemy.maxHp = enemyMaxHp_;
        enemies_.push_back(enemy);
    }
    active_ = true;
    ++startCount_;
    std::optional<BattleFrame> frame = Emit(std::move(events));
    if (frame.has_value())
    {
        startResult.update.frame = frame;
    }
    return startResult;
}

BattleUpdate FakeBattleCore::Submit(PlayerId authenticated, const CommandEnvelope& envelope)
{
    BattleUpdate update;
    CommandResult result;
    result.key.battle = envelope.observed.battle;
    result.key.player = envelope.claimedPlayer;
    result.key.id = envelope.id;
    result.state = CommandState::Rejected;
    result.error = CommandError::None;
    result.nextExpectedSequence = 0;
    result.version = version_;

    auto PushResult = [&]() -> BattleUpdate
    {
        update.results.push_back(result);
        return update;
    };

    if (!active_)
    {
        result.error = CommandError::BattleClosed;
        return PushResult();
    }
    if (envelope.observed.battle != battle_)
    {
        result.error = CommandError::WrongBattle;
        return PushResult();
    }
    if (envelope.claimedPlayer != authenticated)
    {
        result.error = CommandError::WrongPlayer;
        return PushResult();
    }
    FakePlayer* player = FindPlayer(authenticated);
    if (player == nullptr)
    {
        result.error = CommandError::WrongPlayer;
        return PushResult();
    }
    const ClientSequence expected = nextSequence_[RawId(authenticated)];
    result.nextExpectedSequence = expected;

    const auto ledgerKey = std::make_pair(RawId(authenticated), RawId(envelope.id));
    const auto existing = ledger_.find(ledgerKey);
    if (existing != ledger_.end())
    {
        if (SameEnvelope(existing->second.envelope, envelope))
        {
            update.results.push_back(existing->second.result);
            return update;
        }
        result.error = CommandError::CommandIdConflict;
        result.version = version_;
        return PushResult();
    }
    if (envelope.clientSequence > expected)
    {
        result.error = CommandError::SequenceGap;
        return PushResult();
    }
    if (envelope.clientSequence < expected)
    {
        result.error = CommandError::StaleSequence;
        return PushResult();
    }

    // 入口检查通过：消费席位序号并分配房主总顺序，后续规则拒绝同样保留该序号。
    const ClientSequence next = expected + 1;
    nextSequence_[RawId(authenticated)] = next;
    result.nextExpectedSequence = next;
    result.order = ++hostOrder_;
    result.version = version_;
    result.pendingChoice = pendingChoice_.has_value()
                               ? std::optional<ChoiceRequestId>{pendingChoice_->request}
                               : std::nullopt;

    auto Store = [&]()
    {
        ledger_[ledgerKey] = LedgerEntry{envelope, result};
    };
    auto Reject = [&](CommandError error) -> BattleUpdate
    {
        result.state = CommandState::Rejected;
        result.error = error;
        result.version = version_;
        result.pendingChoice = pendingChoice_.has_value()
                                   ? std::optional<ChoiceRequestId>{pendingChoice_->request}
                                   : std::nullopt;
        Store();
        return PushResult();
    };
    auto Publish = [&](std::vector<BattleEventData> events)
    {
        std::optional<BattleFrame> frame = Emit(std::move(events));
        if (frame.has_value())
        {
            update.frame = frame;
        }
        result.version = version_;
        result.pendingChoice = pendingChoice_.has_value()
                                   ? std::optional<ChoiceRequestId>{pendingChoice_->request}
                                   : std::nullopt;
    };

    if (envelope.observed.round != round_)
    {
        return Reject(CommandError::WrongRound);
    }
    if (envelope.observed.version > version_)
    {
        return Reject(CommandError::FutureVersion);
    }

    if (pendingChoice_.has_value())
    {
        if (const auto* choose = std::get_if<ChooseTargetCommand>(&envelope.command))
        {
            const ChoiceView& pending = *pendingChoice_;
            bool valid = pending.owner == authenticated &&
                         choose->request == pending.request &&
                         choose->targets.size() >= pending.rule.minCount &&
                         choose->targets.size() <= pending.rule.maxCount;
            if (valid)
            {
                for (EntityId target : choose->targets)
                {
                    bool offered = false;
                    for (const ChoiceOption& option : pending.options)
                    {
                        if (const auto* entity = std::get_if<EntityId>(&option))
                        {
                            if (*entity == target)
                            {
                                offered = true;
                            }
                        }
                    }
                    if (!offered)
                    {
                        valid = false;
                    }
                }
            }
            if (!valid)
            {
                return Reject(CommandError::InvalidChoice);
            }
            std::vector<BattleEventData> events;
            for (EntityId target : choose->targets)
            {
                FakeEnemy* enemy = FindEnemy(target);
                if (enemy != nullptr && enemy->hp > 0)
                {
                    ApplyDamageToEnemy(*player, *enemy, kFakeCardDamage, events);
                }
            }
            ++appliedCount_;
            pendingChoice_.reset();
            std::optional<BattleResolution> resolution;
            if (AllEnemiesDead())
            {
                phase_ = BattlePhase::Victory;
                outcome_ = BattleOutcome::Victory;
                active_ = false;
                events.push_back(PhaseChangedEvent{BattlePhase::Victory, round_});
                events.push_back(BattleEndedEvent{BattleOutcome::Victory});
                resolution = BuildResolution(BattleOutcome::Victory);
            }
            Publish(std::move(events));
            result.state = CommandState::Resolved;
            result.error = CommandError::None;
            Store();
            if (resolution.has_value())
            {
                update.resolution = resolution;
            }
            return PushResult();
        }
        if (std::holds_alternative<ChooseCardsCommand>(envelope.command))
        {
            return Reject(CommandError::InvalidChoice);
        }
        result.state = CommandState::WaitingForInput;
        result.error = CommandError::WaitingForChoice;
        result.version = version_;
        result.pendingChoice = pendingChoice_->request;
        Store();
        return PushResult();
    }
    if (std::holds_alternative<ChooseTargetCommand>(envelope.command) ||
        std::holds_alternative<ChooseCardsCommand>(envelope.command))
    {
        return Reject(CommandError::InvalidChoice);
    }
    if (phase_ != BattlePhase::PlayerAction)
    {
        return Reject(CommandError::WrongPhase);
    }

    if (const auto* play = std::get_if<PlayCardCommand>(&envelope.command))
    {
        if (player->hp <= 0)
        {
            return Reject(CommandError::PlayerDead);
        }
        if (player->ready)
        {
            return Reject(CommandError::AlreadyReady);
        }
        std::size_t cardIndex = 0;
        for (; cardIndex < player->hand.size(); ++cardIndex)
        {
            if (player->hand[cardIndex].id == play->card)
            {
                break;
            }
        }
        if (cardIndex == player->hand.size())
        {
            return Reject(CommandError::CardNotInHand);
        }
        const FakeCard chosen = player->hand[cardIndex];
        if (chosen.energyCost > player->energy)
        {
            return Reject(CommandError::InsufficientEnergy);
        }
        bool targetsValid = !play->targets.empty();
        for (EntityId target : play->targets)
        {
            const FakeEnemy* enemy = FindEnemy(target);
            if (enemy == nullptr || enemy->hp <= 0)
            {
                targetsValid = false;
            }
        }
        if (!targetsValid)
        {
            return Reject(CommandError::InvalidTarget);
        }

        const CardView cardView{chosen.id, chosen.definition, false, chosen.energyCost};
        player->energy -= chosen.energyCost;
        player->hand.erase(player->hand.begin() + static_cast<std::ptrdiff_t>(cardIndex));
        ++player->discardCount;

        std::vector<BattleEventData> events;
        events.push_back(CardPlayedEvent{authenticated, cardView});
        events.push_back(CardMovedEvent{authenticated, cardView, CardZone::Hand, CardZone::Discard});
        std::optional<BattleResolution> resolution;
        if (chosen.definition == kChoiceDefinition)
        {
            ChoiceView choice;
            choice.request = ChoiceRequestId{++choiceCounter_};
            choice.owner = authenticated;
            choice.rule = TargetRule{TargetDomain::LivingEnemies, 1, 1};
            for (const FakeEnemy& enemy : enemies_)
            {
                if (enemy.hp > 0)
                {
                    choice.options.push_back(enemy.entity);
                }
            }
            pendingChoice_ = choice;
            events.push_back(ChoiceRequestedEvent{choice});
            ++appliedCount_;
            Publish(std::move(events));
            result.state = CommandState::WaitingForInput;
            result.error = CommandError::None;
            Store();
            return PushResult();
        }
        for (EntityId target : play->targets)
        {
            FakeEnemy* enemy = FindEnemy(target);
            if (enemy != nullptr && enemy->hp > 0)
            {
                ApplyDamageToEnemy(*player, *enemy, kFakeCardDamage, events);
            }
        }
        ++appliedCount_;
        if (AllEnemiesDead())
        {
            phase_ = BattlePhase::Victory;
            outcome_ = BattleOutcome::Victory;
            active_ = false;
            events.push_back(PhaseChangedEvent{BattlePhase::Victory, round_});
            events.push_back(BattleEndedEvent{BattleOutcome::Victory});
            resolution = BuildResolution(BattleOutcome::Victory);
        }
        Publish(std::move(events));
        result.state = CommandState::Resolved;
        result.error = CommandError::None;
        Store();
        if (resolution.has_value())
        {
            update.resolution = resolution;
        }
        return PushResult();
    }

    if (std::holds_alternative<EndTurnCommand>(envelope.command))
    {
        if (player->hp <= 0)
        {
            return Reject(CommandError::PlayerDead);
        }
        if (player->ready)
        {
            return Reject(CommandError::AlreadyReady);
        }
        player->ready = true;
        std::vector<BattleEventData> events;
        events.push_back(ReadyChangedEvent{authenticated, true});
        std::optional<BattleResolution> resolution;
        if (AllAlivePlayersReady() && !AllLivingPlayersDead())
        {
            events.push_back(PhaseChangedEvent{BattlePhase::EndTurnSettlement, round_});
            for (FakeEnemy& enemy : enemies_)
            {
                if (enemy.hp <= 0)
                {
                    continue;
                }
                FakePlayer* target = nullptr;
                for (FakePlayer& candidate : players_)
                {
                    if (candidate.hp > 0)
                    {
                        target = &candidate;
                        break;
                    }
                }
                if (target == nullptr)
                {
                    break;
                }
                const std::int32_t absorbed = std::min(target->block, kFakeEnemyAttack);
                target->block -= absorbed;
                const std::int32_t lost = std::min(target->hp, kFakeEnemyAttack - absorbed);
                target->hp -= lost;
                events.push_back(DamageAppliedEvent{enemy.entity, target->entity, DamageKind::Attack,
                                                    absorbed, lost});
                if (target->hp <= 0)
                {
                    events.push_back(PlayerDiedEvent{target->id});
                }
            }
            if (AllLivingPlayersDead())
            {
                phase_ = BattlePhase::Defeat;
                outcome_ = BattleOutcome::Defeat;
                active_ = false;
                events.push_back(PhaseChangedEvent{BattlePhase::Defeat, round_});
                events.push_back(BattleEndedEvent{BattleOutcome::Defeat});
                resolution = BuildResolution(BattleOutcome::Defeat);
            }
            else
            {
                ++round_;
                for (FakePlayer& candidate : players_)
                {
                    if (candidate.hp > 0)
                    {
                        candidate.ready = false;
                        candidate.energy = kFakeEnergyPerTurn;
                        events.push_back(ReadyChangedEvent{candidate.id, false});
                    }
                }
                events.push_back(PhaseChangedEvent{BattlePhase::PlayerAction, round_});
            }
        }
        ++appliedCount_;
        Publish(std::move(events));
        result.state = CommandState::Resolved;
        result.error = CommandError::None;
        Store();
        if (resolution.has_value())
        {
            update.resolution = resolution;
        }
        return PushResult();
    }

    if (std::holds_alternative<CancelEndTurnCommand>(envelope.command))
    {
        if (player->hp <= 0)
        {
            return Reject(CommandError::PlayerDead);
        }
        if (!player->ready)
        {
            return Reject(CommandError::NotReady);
        }
        player->ready = false;
        std::vector<BattleEventData> events;
        events.push_back(ReadyChangedEvent{authenticated, false});
        ++appliedCount_;
        Publish(std::move(events));
        result.state = CommandState::Resolved;
        result.error = CommandError::None;
        Store();
        return PushResult();
    }

    return Reject(CommandError::WrongPhase);
}

BattleSnapshot FakeBattleCore::Snapshot() const
{
    return BuildSnapshot();
}

BattleUpdate FakeBattleCore::Abort(BattleId battle, BattleStopReason reason)
{
    ++abortCount_;
    abortedBattle_ = battle;
    BattleUpdate update;
    if (!active_ || battle != battle_)
    {
        return update;
    }
    active_ = false;
    pendingChoice_.reset();
    update.stopped = reason;
    return update;
}

} // namespace cts::test
