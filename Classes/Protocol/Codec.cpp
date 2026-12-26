#include "Protocol/Codec.h"

#include <type_traits>
#include <utility>

#include "Protocol/BinaryReader.h"
#include "Protocol/BinaryWriter.h"

namespace cts::protocol
{

namespace
{

constexpr std::uint8_t kMagic[4] = {'C', 'T', 'S', 'P'};

template <typename Tag>
void WriteId(BinaryWriter& writer, Tag value)
{
    if constexpr (sizeof(Tag) == 8)
    {
        writer.U64(static_cast<std::uint64_t>(value));
    }
    else
    {
        writer.U32(static_cast<std::uint32_t>(value));
    }
}

template <typename Tag>
Tag ReadId(BinaryReader& reader)
{
    if constexpr (sizeof(Tag) == 8)
    {
        return static_cast<Tag>(reader.U64());
    }
    else
    {
        return static_cast<Tag>(reader.U32());
    }
}

template <typename Enum>
void WriteEnum(BinaryWriter& writer, Enum value)
{
    writer.U8(static_cast<std::uint8_t>(value));
}

template <typename Enum>
Enum ReadEnum(BinaryReader& reader, Enum maxValue)
{
    const std::uint8_t raw = reader.U8();
    if (!reader.Ok())
    {
        return Enum{};
    }
    if (raw > static_cast<std::uint8_t>(maxValue))
    {
        reader.Fail();
        return Enum{};
    }
    return static_cast<Enum>(raw);
}

template <typename T, typename Fn>
void WriteVector(BinaryWriter& writer, const std::vector<T>& items, Fn writeItem)
{
    writer.U32(static_cast<std::uint32_t>(items.size()));
    for (const T& item : items)
    {
        writeItem(item);
    }
}

template <typename T, typename Fn>
std::vector<T> ReadVector(BinaryReader& reader, Fn readItem)
{
    std::vector<T> items;
    const std::uint32_t count = reader.CollectionSize();
    if (!reader.Ok())
    {
        return items;
    }
    // 每个元素至少编码一个字节，用剩余字节数约束预分配，防止畸形长度。
    if (count > reader.Remaining())
    {
        reader.Fail();
        return items;
    }
    items.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i)
    {
        items.push_back(readItem());
        if (!reader.Ok())
        {
            return std::vector<T>();
        }
    }
    return items;
}

template <typename T, typename Fn>
void WriteOptional(BinaryWriter& writer, const std::optional<T>& value, Fn writeValue)
{
    writer.Bool(value.has_value());
    if (value.has_value())
    {
        writeValue(*value);
    }
}

template <typename T, typename Fn>
std::optional<T> ReadOptional(BinaryReader& reader, Fn readValue)
{
    const bool hasValue = reader.Bool();
    if (!reader.Ok() || !hasValue)
    {
        return std::nullopt;
    }
    return readValue();
}

void Write(BinaryWriter& writer, const StatusView& value)
{
    WriteId(writer, value.type);
    writer.I32(value.stacks);
    WriteOptional(writer, value.remainingTurns, [&](std::uint32_t turns) { writer.U32(turns); });
}

StatusView ReadStatusView(BinaryReader& reader)
{
    StatusView value;
    value.type = ReadId<StatusTypeId>(reader);
    value.stacks = reader.I32();
    value.remainingTurns = ReadOptional<std::uint32_t>(reader, [&]() { return reader.U32(); });
    return value;
}

void Write(BinaryWriter& writer, const CombatantView& value)
{
    WriteId(writer, value.id);
    writer.I32(value.hp);
    writer.I32(value.maxHp);
    writer.I32(value.block);
    WriteVector(writer, value.statuses, [&](const StatusView& item) { Write(writer, item); });
}

CombatantView ReadCombatantView(BinaryReader& reader)
{
    CombatantView value;
    value.id = ReadId<EntityId>(reader);
    value.hp = reader.I32();
    value.maxHp = reader.I32();
    value.block = reader.I32();
    value.statuses = ReadVector<StatusView>(reader, [&]() { return ReadStatusView(reader); });
    return value;
}

template <typename CardFace>
void WriteCardFace(BinaryWriter& writer, const CardFace& value)
{
    WriteId(writer, value.definition);
    writer.Bool(value.upgraded);
    writer.I32(value.energyCost);
    writer.I32(value.infection);
    writer.Bool(value.inky);
    writer.U8(value.addedKeywords);
    writer.U8(value.replay);
}

template <typename CardFace>
void ReadCardFace(BinaryReader& reader, CardFace& value)
{
    constexpr std::uint8_t kAddedKeywordMask = 0x0F;
    constexpr std::uint8_t kMaxReplay = 32;
    value.definition = ReadId<CardDefinitionId>(reader);
    value.upgraded = reader.Bool();
    value.energyCost = reader.I32();
    value.infection = reader.I32();
    value.inky = reader.Bool();
    value.addedKeywords = reader.U8();
    value.replay = reader.U8();
    if (value.infection < 0 || (value.addedKeywords & ~kAddedKeywordMask) != 0 || value.replay > kMaxReplay)
    {
        reader.Fail();
    }
}

void Write(BinaryWriter& writer, const CardView& value)
{
    WriteId(writer, value.id);
    WriteCardFace(writer, value);
}

CardView ReadCardView(BinaryReader& reader)
{
    CardView value;
    value.id = ReadId<CardInstanceId>(reader);
    ReadCardFace(reader, value);
    return value;
}

void Write(BinaryWriter& writer, const TargetRule& value)
{
    WriteEnum(writer, value.domain);
    writer.U8(value.minCount);
    writer.U8(value.maxCount);
}

TargetRule ReadTargetRule(BinaryReader& reader)
{
    TargetRule value;
    value.domain = ReadEnum(reader, TargetDomain::GeneratedCards);
    value.minCount = reader.U8();
    value.maxCount = reader.U8();
    return value;
}

void Write(BinaryWriter& writer, const IntentPreview& value)
{
    WriteEnum(writer, value.kind);
    writer.I32(value.amount);
    writer.U32(value.repetitions);
    WriteOptional(writer, value.status, [&](StatusTypeId status) { WriteId(writer, status); });
}

IntentPreview ReadIntentPreview(BinaryReader& reader)
{
    IntentPreview value;
    value.kind = ReadEnum(reader, IntentKind::Special);
    value.amount = reader.I32();
    value.repetitions = reader.U32();
    value.status = ReadOptional<StatusTypeId>(reader, [&]() { return ReadId<StatusTypeId>(reader); });
    return value;
}

void Write(BinaryWriter& writer, const EnemyIntent& value)
{
    writer.U32(value.moveId);
    WriteVector(writer, value.targets, [&](EntityId target) { WriteId(writer, target); });
    WriteVector(writer, value.previews, [&](const IntentPreview& item) { Write(writer, item); });
}

EnemyIntent ReadEnemyIntent(BinaryReader& reader)
{
    EnemyIntent value;
    value.moveId = reader.U32();
    value.targets = ReadVector<EntityId>(reader, [&]() { return ReadId<EntityId>(reader); });
    value.previews = ReadVector<IntentPreview>(reader, [&]() { return ReadIntentPreview(reader); });
    return value;
}

void Write(BinaryWriter& writer, const PileCounts& value)
{
    writer.U32(value.draw);
    writer.U32(value.discard);
    writer.U32(value.exhaust);
}

PileCounts ReadPileCounts(BinaryReader& reader)
{
    PileCounts value;
    value.draw = reader.U32();
    value.discard = reader.U32();
    value.exhaust = reader.U32();
    return value;
}

void Write(BinaryWriter& writer, const PlayerView& value)
{
    WriteId(writer, value.player);
    Write(writer, value.combatant);
    writer.I32(value.energy);
    writer.Bool(value.ready);
    WriteVector(writer, value.hand, [&](const CardView& card) { Write(writer, card); });
    Write(writer, value.piles);
    WriteVector(writer, value.potions, [&](PotionDefinitionId potion) { WriteId(writer, potion); });
    writer.U32(value.potionCapacity);
}

PlayerView ReadPlayerView(BinaryReader& reader)
{
    PlayerView value;
    value.player = ReadId<PlayerId>(reader);
    value.combatant = ReadCombatantView(reader);
    value.energy = reader.I32();
    value.ready = reader.Bool();
    value.hand = ReadVector<CardView>(reader, [&]() { return ReadCardView(reader); });
    value.piles = ReadPileCounts(reader);
    value.potions = ReadVector<PotionDefinitionId>(reader, [&]() { return ReadId<PotionDefinitionId>(reader); });
    value.potionCapacity = reader.U32();
    if (value.potions.size() > value.potionCapacity) reader.Fail();
    return value;
}

void Write(BinaryWriter& writer, const EnemyView& value)
{
    Write(writer, value.combatant);
    WriteOptional(writer, value.intent, [&](const EnemyIntent& intent) { Write(writer, intent); });
    writer.U32(value.phase);
}

EnemyView ReadEnemyView(BinaryReader& reader)
{
    EnemyView value;
    value.combatant = ReadCombatantView(reader);
    value.intent = ReadOptional<EnemyIntent>(reader, [&]() { return ReadEnemyIntent(reader); });
    value.phase = reader.U32();
    if (value.phase != 1 && value.phase != 2) reader.Fail();
    return value;
}

void Write(BinaryWriter& writer, const ChoiceView& value)
{
    WriteId(writer, value.request);
    WriteId(writer, value.owner);
    Write(writer, value.rule);
    WriteVector(writer, value.options, [&](const ChoiceOption& option)
    {
        if (std::holds_alternative<EntityId>(option))
        {
            writer.U8(1);
            WriteId(writer, std::get<EntityId>(option));
        }
        else
        {
            writer.U8(2);
            WriteId(writer, std::get<CardInstanceId>(option));
        }
    });
    WriteVector(writer, value.cardOptions, [&](const CardView& card) { Write(writer, card); });
}

ChoiceView ReadChoiceView(BinaryReader& reader)
{
    ChoiceView value;
    value.request = ReadId<ChoiceRequestId>(reader);
    value.owner = ReadId<PlayerId>(reader);
    value.rule = ReadTargetRule(reader);
    value.options = ReadVector<ChoiceOption>(reader, [&]() -> ChoiceOption
    {
        const std::uint8_t tag = reader.U8();
        if (tag == 1)
        {
            return ReadId<EntityId>(reader);
        }
        if (tag == 2)
        {
            return ReadId<CardInstanceId>(reader);
        }
        reader.Fail();
        return EntityId{};
    });
    value.cardOptions = ReadVector<CardView>(reader, [&]() { return ReadCardView(reader); });
    return value;
}

void Write(BinaryWriter& writer, const BattleViewStamp& value)
{
    WriteId(writer, value.battle);
    writer.U32(value.round);
    writer.U64(value.version);
}

BattleViewStamp ReadBattleViewStamp(BinaryReader& reader)
{
    BattleViewStamp value;
    value.battle = ReadId<BattleId>(reader);
    value.round = reader.U32();
    value.version = reader.U64();
    return value;
}

void Write(BinaryWriter& writer, const PrivatePileView& value)
{
    WriteId(writer, value.owner);
    const auto writePile = [&](const std::vector<PileCardFace>& pile) {
        WriteVector(writer, pile, [&](const PileCardFace& card) { WriteCardFace(writer, card); });
    };
    writePile(value.draw);
    writePile(value.discard);
    writePile(value.exhaust);
}

PrivatePileView ReadPrivatePileView(BinaryReader& reader)
{
    PrivatePileView value;
    value.owner = ReadId<PlayerId>(reader);
    const auto readPile = [&]() {
        return ReadVector<PileCardFace>(reader, [&]() {
            PileCardFace card;
            ReadCardFace(reader, card);
            return card;
        });
    };
    value.draw = readPile();
    value.discard = readPile();
    value.exhaust = readPile();
    return value;
}

void Write(BinaryWriter& writer, const BattleSnapshot& value)
{
    Write(writer, value.stamp);
    WriteEnum(writer, value.phase);
    WriteVector(writer, value.players, [&](const PlayerView& player) { Write(writer, player); });
    WriteVector(writer, value.enemies, [&](const EnemyView& enemy) { Write(writer, enemy); });
    WriteOptional(writer, value.pendingChoice, [&](const ChoiceView& choice) { Write(writer, choice); });
    WriteOptional(writer, value.outcome, [&](BattleOutcome outcome) { WriteEnum(writer, outcome); });
    writer.U64(value.lastEvent);
    WriteOptional(writer, value.privatePiles, [&](const PrivatePileView& piles) { Write(writer, piles); });
}

BattleSnapshot ReadBattleSnapshot(BinaryReader& reader)
{
    BattleSnapshot value;
    value.stamp = ReadBattleViewStamp(reader);
    value.phase = ReadEnum(reader, BattlePhase::Defeat);
    value.players = ReadVector<PlayerView>(reader, [&]() { return ReadPlayerView(reader); });
    value.enemies = ReadVector<EnemyView>(reader, [&]() { return ReadEnemyView(reader); });
    value.pendingChoice = ReadOptional<ChoiceView>(reader, [&]() { return ReadChoiceView(reader); });
    value.outcome = ReadOptional<BattleOutcome>(reader, [&]() { return ReadEnum(reader, BattleOutcome::Defeat); });
    value.lastEvent = reader.U64();
    value.privatePiles = ReadOptional<PrivatePileView>(reader, [&]() { return ReadPrivatePileView(reader); });
    return value;
}

void Write(BinaryWriter& writer, const BattleCommand& value)
{
    std::visit([&](const auto& command)
    {
        using T = std::decay_t<decltype(command)>;
        if constexpr (std::is_same_v<T, PlayCardCommand>)
        {
            writer.U8(1);
            WriteId(writer, command.card);
            WriteVector(writer, command.targets, [&](EntityId target) { WriteId(writer, target); });
        }
        else if constexpr (std::is_same_v<T, EndTurnCommand>)
        {
            writer.U8(2);
        }
        else if constexpr (std::is_same_v<T, CancelEndTurnCommand>)
        {
            writer.U8(3);
        }
        else if constexpr (std::is_same_v<T, ChooseTargetCommand>)
        {
            writer.U8(4);
            WriteId(writer, command.request);
            WriteVector(writer, command.targets, [&](EntityId target) { WriteId(writer, target); });
        }
        else if constexpr (std::is_same_v<T, ChooseCardsCommand>)
        {
            writer.U8(5);
            WriteId(writer, command.request);
            WriteVector(writer, command.cards, [&](CardInstanceId card) { WriteId(writer, card); });
        }
        else if constexpr (std::is_same_v<T, UsePotionCommand>)
        {
            writer.U8(6);
            WriteId(writer, command.potion);
            WriteVector(writer, command.targets, [&](EntityId target) { WriteId(writer, target); });
            writer.U32(*command.slot);  // EncodePayload verifies presence before writing.
        }
    }, value);
}

BattleCommand ReadBattleCommand(BinaryReader& reader)
{
    const std::uint8_t tag = reader.U8();
    if (tag == 1)
    {
        PlayCardCommand command;
        command.card = ReadId<CardInstanceId>(reader);
        command.targets = ReadVector<EntityId>(reader, [&]() { return ReadId<EntityId>(reader); });
        return command;
    }
    if (tag == 2)
    {
        return EndTurnCommand{};
    }
    if (tag == 3)
    {
        return CancelEndTurnCommand{};
    }
    if (tag == 4)
    {
        ChooseTargetCommand command;
        command.request = ReadId<ChoiceRequestId>(reader);
        command.targets = ReadVector<EntityId>(reader, [&]() { return ReadId<EntityId>(reader); });
        return command;
    }
    if (tag == 5)
    {
        ChooseCardsCommand command;
        command.request = ReadId<ChoiceRequestId>(reader);
        command.cards = ReadVector<CardInstanceId>(reader, [&]() { return ReadId<CardInstanceId>(reader); });
        return command;
    }
    if (tag == 6)
    {
        UsePotionCommand command;
        command.potion = ReadId<PotionDefinitionId>(reader);
        command.targets = ReadVector<EntityId>(reader, [&]() { return ReadId<EntityId>(reader); });
        command.slot = reader.U32();
        return command;
    }
    reader.Fail();
    return EndTurnCommand{};
}

void Write(BinaryWriter& writer, const CommandEnvelope& value)
{
    Write(writer, value.observed);
    WriteId(writer, value.claimedPlayer);
    WriteId(writer, value.id);
    writer.U64(value.clientSequence);
    Write(writer, value.command);
}

CommandEnvelope ReadCommandEnvelope(BinaryReader& reader)
{
    CommandEnvelope value;
    value.observed = ReadBattleViewStamp(reader);
    value.claimedPlayer = ReadId<PlayerId>(reader);
    value.id = ReadId<CommandId>(reader);
    value.clientSequence = reader.U64();
    value.command = ReadBattleCommand(reader);
    return value;
}

void Write(BinaryWriter& writer, const CommandKey& value)
{
    WriteId(writer, value.battle);
    WriteId(writer, value.player);
    WriteId(writer, value.id);
}

CommandKey ReadCommandKey(BinaryReader& reader)
{
    CommandKey value;
    value.battle = ReadId<BattleId>(reader);
    value.player = ReadId<PlayerId>(reader);
    value.id = ReadId<CommandId>(reader);
    return value;
}

void Write(BinaryWriter& writer, const CommandResult& value)
{
    Write(writer, value.key);
    WriteEnum(writer, value.state);
    WriteEnum(writer, value.error);
    WriteOptional(writer, value.order, [&](HostOrder order) { writer.U64(order); });
    writer.U64(value.nextExpectedSequence);
    writer.U64(value.version);
    WriteOptional(writer, value.pendingChoice, [&](ChoiceRequestId request) { WriteId(writer, request); });
}

CommandResult ReadCommandResult(BinaryReader& reader)
{
    CommandResult value;
    value.key = ReadCommandKey(reader);
    value.state = ReadEnum(reader, CommandState::Interrupted);
    value.error = ReadEnum(reader, CommandError::BattleClosed);
    value.order = ReadOptional<HostOrder>(reader, [&]() { return reader.U64(); });
    value.nextExpectedSequence = reader.U64();
    value.version = reader.U64();
    value.pendingChoice = ReadOptional<ChoiceRequestId>(reader, [&]() { return ReadId<ChoiceRequestId>(reader); });
    return value;
}

void Write(BinaryWriter& writer, const CardPlayedEvent& value)
{
    WriteId(writer, value.player);
    Write(writer, value.card);
}

CardPlayedEvent ReadCardPlayedEvent(BinaryReader& reader)
{
    CardPlayedEvent value;
    value.player = ReadId<PlayerId>(reader);
    value.card = ReadCardView(reader);
    return value;
}

void Write(BinaryWriter& writer, const CardDrawnEvent& value)
{
    WriteId(writer, value.player);
    Write(writer, value.card);
}

CardDrawnEvent ReadCardDrawnEvent(BinaryReader& reader)
{
    CardDrawnEvent value;
    value.player = ReadId<PlayerId>(reader);
    value.card = ReadCardView(reader);
    return value;
}

void Write(BinaryWriter& writer, const CardMovedEvent& value)
{
    WriteId(writer, value.player);
    Write(writer, value.card);
    WriteEnum(writer, value.from);
    WriteEnum(writer, value.to);
}

CardMovedEvent ReadCardMovedEvent(BinaryReader& reader)
{
    CardMovedEvent value;
    value.player = ReadId<PlayerId>(reader);
    value.card = ReadCardView(reader);
    value.from = ReadEnum(reader, CardZone::Exhaust);
    value.to = ReadEnum(reader, CardZone::Exhaust);
    return value;
}

void Write(BinaryWriter& writer, const PileReshuffledEvent& value)
{
    WriteId(writer, value.player);
    writer.U32(value.count);
}

PileReshuffledEvent ReadPileReshuffledEvent(BinaryReader& reader)
{
    PileReshuffledEvent value;
    value.player = ReadId<PlayerId>(reader);
    value.count = reader.U32();
    return value;
}

void Write(BinaryWriter& writer, const DamageAppliedEvent& value)
{
    WriteOptional(writer, value.source, [&](EntityId source) { WriteId(writer, source); });
    WriteId(writer, value.target);
    WriteEnum(writer, value.kind);
    writer.I32(value.blockAbsorbed);
    writer.I32(value.hpLost);
}

DamageAppliedEvent ReadDamageAppliedEvent(BinaryReader& reader)
{
    DamageAppliedEvent value;
    value.source = ReadOptional<EntityId>(reader, [&]() { return ReadId<EntityId>(reader); });
    value.target = ReadId<EntityId>(reader);
    value.kind = ReadEnum(reader, DamageKind::Retaliation);
    value.blockAbsorbed = reader.I32();
    value.hpLost = reader.I32();
    return value;
}

void Write(BinaryWriter& writer, const StatusChangedEvent& value)
{
    WriteId(writer, value.target);
    WriteId(writer, value.status);
    writer.I32(value.stacks);
}

StatusChangedEvent ReadStatusChangedEvent(BinaryReader& reader)
{
    StatusChangedEvent value;
    value.target = ReadId<EntityId>(reader);
    value.status = ReadId<StatusTypeId>(reader);
    value.stacks = reader.I32();
    return value;
}

void Write(BinaryWriter& writer, const EnemyIntentChangedEvent& value)
{
    WriteId(writer, value.enemy);
    WriteOptional(writer, value.intent, [&](const EnemyIntent& intent) { Write(writer, intent); });
}

EnemyIntentChangedEvent ReadEnemyIntentChangedEvent(BinaryReader& reader)
{
    EnemyIntentChangedEvent value;
    value.enemy = ReadId<EntityId>(reader);
    value.intent = ReadOptional<EnemyIntent>(reader, [&]() { return ReadEnemyIntent(reader); });
    return value;
}

void Write(BinaryWriter& writer, const EnemyDiedEvent& value)
{
    WriteId(writer, value.enemy);
}

EnemyDiedEvent ReadEnemyDiedEvent(BinaryReader& reader)
{
    EnemyDiedEvent value;
    value.enemy = ReadId<EntityId>(reader);
    return value;
}

void Write(BinaryWriter& writer, const ReadyChangedEvent& value)
{
    WriteId(writer, value.player);
    writer.Bool(value.ready);
}

ReadyChangedEvent ReadReadyChangedEvent(BinaryReader& reader)
{
    ReadyChangedEvent value;
    value.player = ReadId<PlayerId>(reader);
    value.ready = reader.Bool();
    return value;
}

void Write(BinaryWriter& writer, const PhaseChangedEvent& value)
{
    WriteEnum(writer, value.phase);
    writer.U32(value.round);
}

PhaseChangedEvent ReadPhaseChangedEvent(BinaryReader& reader)
{
    PhaseChangedEvent value;
    value.phase = ReadEnum(reader, BattlePhase::Defeat);
    value.round = reader.U32();
    return value;
}

void Write(BinaryWriter& writer, const ChoiceRequestedEvent& value)
{
    Write(writer, value.choice);
}

ChoiceRequestedEvent ReadChoiceRequestedEvent(BinaryReader& reader)
{
    ChoiceRequestedEvent value;
    value.choice = ReadChoiceView(reader);
    return value;
}

void Write(BinaryWriter& writer, const PlayerDiedEvent& value)
{
    WriteId(writer, value.player);
}

PlayerDiedEvent ReadPlayerDiedEvent(BinaryReader& reader)
{
    PlayerDiedEvent value;
    value.player = ReadId<PlayerId>(reader);
    return value;
}

void Write(BinaryWriter& writer, const PlayerRevivedEvent& value)
{
    WriteId(writer, value.player);
    writer.I32(value.hp);
    writer.I32(value.maxHp);
}

PlayerRevivedEvent ReadPlayerRevivedEvent(BinaryReader& reader)
{
    PlayerRevivedEvent value;
    value.player = ReadId<PlayerId>(reader);
    value.hp = reader.I32();
    value.maxHp = reader.I32();
    return value;
}

void Write(BinaryWriter& writer, const BattleEndedEvent& value)
{
    WriteEnum(writer, value.outcome);
}

BattleEndedEvent ReadBattleEndedEvent(BinaryReader& reader)
{
    BattleEndedEvent value;
    value.outcome = ReadEnum(reader, BattleOutcome::Defeat);
    return value;
}

/***************************************************************************
  函数名称：Write / ReadEnergyGainedEvent
  功    能：编解码玩家实际资源恢复事件。
  输入参数：writer/reader、事件值。
  返 回 值：无 / 解码事件。
  说    明：实际增量必须为正。
 ***************************************************************************/
void Write(BinaryWriter& writer, const EnergyGainedEvent& value)
{
    WriteId(writer, value.player);
    writer.I32(value.amount);
}

EnergyGainedEvent ReadEnergyGainedEvent(BinaryReader& reader)
{
    EnergyGainedEvent value;
    value.player = ReadId<PlayerId>(reader);
    value.amount = reader.I32();
    if (value.amount <= 0) reader.Fail();
    return value;
}

/***************************************************************************
  函数名称：Write / ReadHpHealedEvent
  功    能：编解码玩家实际资源恢复事件。
  输入参数：writer/reader、事件值。
  返 回 值：无 / 解码事件。
  说    明：实际增量必须为正。
 ***************************************************************************/
void Write(BinaryWriter& writer, const HpHealedEvent& value)
{
    WriteId(writer, value.player);
    writer.I32(value.amount);
}

HpHealedEvent ReadHpHealedEvent(BinaryReader& reader)
{
    HpHealedEvent value;
    value.player = ReadId<PlayerId>(reader);
    value.amount = reader.I32();
    if (value.amount <= 0) reader.Fail();
    return value;
}

/***************************************************************************
  函数名称：Write / ReadEnemyPhaseChangedEvent
  功    能：编解码同场第二生命转换事件。
  输入参数：writer/reader、事件。
  返 回 值：无 / 事件。
  说    明：阶段固定 2，生命恢复至新的最大生命。
 ***************************************************************************/
void Write(BinaryWriter& writer, const EnemyPhaseChangedEvent& value)
{
    WriteId(writer, value.enemy);
    writer.U32(value.phase);
    writer.I32(value.hp);
    writer.I32(value.maxHp);
}
EnemyPhaseChangedEvent ReadEnemyPhaseChangedEvent(BinaryReader& reader)
{
    EnemyPhaseChangedEvent value;
    value.enemy = ReadId<EntityId>(reader);
    value.phase = reader.U32();
    value.hp = reader.I32();
    value.maxHp = reader.I32();
    if (value.phase != 2 || value.hp <= 0 || value.hp != value.maxHp) reader.Fail();
    return value;
}
void Write(BinaryWriter& writer, const DeckEntry& value);
DeckEntry ReadDeckEntry(BinaryReader& reader);

bool IsValidCardChangedEvent(const CardChangedEvent& value)
{
    if (value.zone != CardZone::Hand && value.zone != CardZone::Discard &&
        value.zone != CardZone::Exhaust)
    {
        return false;
    }
    if (value.kind == CardChangeKind::Acquired)
    {
        return !value.previous;
    }
    return value.kind == CardChangeKind::Transformed && value.previous &&
        (value.previous->definition != value.card.definition ||
         value.previous->upgraded != value.card.upgraded);
}

void Write(BinaryWriter& writer, const CardChangedEvent& value)
{
    WriteId(writer, value.player);
    WriteEnum(writer, value.kind);
    Write(writer, value.card);
    WriteEnum(writer, value.zone);
    WriteOptional(writer, value.previous, [&](const DeckEntry& entry) { Write(writer, entry); });
}

CardChangedEvent ReadCardChangedEvent(BinaryReader& reader)
{
    CardChangedEvent value;
    value.player = ReadId<PlayerId>(reader);
    value.kind = ReadEnum(reader, CardChangeKind::Transformed);
    value.card = ReadCardView(reader);
    value.zone = ReadEnum(reader, CardZone::Exhaust);
    value.previous = ReadOptional<DeckEntry>(reader, [&]() { return ReadDeckEntry(reader); });
    if (!IsValidCardChangedEvent(value)) reader.Fail();
    return value;
}

void Write(BinaryWriter& writer, const PrivateCardChangeEvent& value)
{
    WriteVector(writer, value.outcomes, [&](const HiddenCardChange& change)
    {
        WriteId(writer, change.player);
        WriteEnum(writer, change.kind);
        Write(writer, change.result);
    });
}

PrivateCardChangeEvent ReadPrivateCardChangeEvent(BinaryReader& reader)
{
    return {ReadVector<HiddenCardChange>(reader, [&]()
    {
        HiddenCardChange change;
        change.player = ReadId<PlayerId>(reader);
        change.kind = ReadEnum(reader, CardChangeKind::Transformed);
        change.result = ReadDeckEntry(reader);
        return change;
    })};
}

void Write(BinaryWriter& writer, const AllyAttackAssistEvent& value)
{
    WriteId(writer, value.player);
    writer.I32(value.prevented);
    writer.I32(value.bonus);
}

AllyAttackAssistEvent ReadAllyAttackAssistEvent(BinaryReader& reader)
{
    AllyAttackAssistEvent value;
    value.player = ReadId<PlayerId>(reader);
    value.prevented = reader.I32();
    value.bonus = reader.I32();
    if (value.prevented < 0 || value.bonus < 0 || (value.prevented == 0 && value.bonus == 0))
        reader.Fail();
    return value;
}

void Write(BinaryWriter& writer, const BattleEvent& value)
{
    WriteId(writer, value.battle);
    writer.U64(value.version);
    writer.U64(value.sequence);
    std::visit([&](const auto& event)
    {
        using T = std::decay_t<decltype(event)>;
        if constexpr (std::is_same_v<T, CardPlayedEvent>)
        {
            writer.U8(1);
        }
        else if constexpr (std::is_same_v<T, CardDrawnEvent>)
        {
            writer.U8(2);
        }
        else if constexpr (std::is_same_v<T, CardMovedEvent>)
        {
            writer.U8(3);
        }
        else if constexpr (std::is_same_v<T, PileReshuffledEvent>)
        {
            writer.U8(4);
        }
        else if constexpr (std::is_same_v<T, DamageAppliedEvent>)
        {
            writer.U8(5);
        }
        else if constexpr (std::is_same_v<T, StatusChangedEvent>)
        {
            writer.U8(6);
        }
        else if constexpr (std::is_same_v<T, EnemyIntentChangedEvent>)
        {
            writer.U8(7);
        }
        else if constexpr (std::is_same_v<T, EnemyDiedEvent>)
        {
            writer.U8(8);
        }
        else if constexpr (std::is_same_v<T, ReadyChangedEvent>)
        {
            writer.U8(9);
        }
        else if constexpr (std::is_same_v<T, PhaseChangedEvent>)
        {
            writer.U8(10);
        }
        else if constexpr (std::is_same_v<T, ChoiceRequestedEvent>)
        {
            writer.U8(11);
        }
        else if constexpr (std::is_same_v<T, PlayerDiedEvent>)
        {
            writer.U8(12);
        }
        else if constexpr (std::is_same_v<T, PlayerRevivedEvent>)
        {
            writer.U8(13);
        }
        else if constexpr (std::is_same_v<T, BattleEndedEvent>)
        {
            writer.U8(14);
        }
        else if constexpr (std::is_same_v<T, EnergyGainedEvent>)
        {
            writer.U8(15);
        }
        else if constexpr (std::is_same_v<T, HpHealedEvent>)
        {
            writer.U8(16);
        }
        else if constexpr (std::is_same_v<T, EnemyPhaseChangedEvent>)
        {
            writer.U8(17);
        }
        else if constexpr (std::is_same_v<T, CardChangedEvent>)
        {
            writer.U8(18);
        }
        else if constexpr (std::is_same_v<T, PrivateCardChangeEvent>)
        {
            writer.U8(19);
        }
        else if constexpr (std::is_same_v<T, AllyAttackAssistEvent>)
        {
            writer.U8(20);
        }
        Write(writer, event);
    }, value.data);
}

BattleEvent ReadBattleEvent(BinaryReader& reader)
{
    BattleEvent value;
    value.battle = ReadId<BattleId>(reader);
    value.version = reader.U64();
    value.sequence = reader.U64();
    const std::uint8_t tag = reader.U8();
    switch (tag)
    {
    case 1:
        value.data = ReadCardPlayedEvent(reader);
        break;
    case 2:
        value.data = ReadCardDrawnEvent(reader);
        break;
    case 3:
        value.data = ReadCardMovedEvent(reader);
        break;
    case 4:
        value.data = ReadPileReshuffledEvent(reader);
        break;
    case 5:
        value.data = ReadDamageAppliedEvent(reader);
        break;
    case 6:
        value.data = ReadStatusChangedEvent(reader);
        break;
    case 7:
        value.data = ReadEnemyIntentChangedEvent(reader);
        break;
    case 8:
        value.data = ReadEnemyDiedEvent(reader);
        break;
    case 9:
        value.data = ReadReadyChangedEvent(reader);
        break;
    case 10:
        value.data = ReadPhaseChangedEvent(reader);
        break;
    case 11:
        value.data = ReadChoiceRequestedEvent(reader);
        break;
    case 12:
        value.data = ReadPlayerDiedEvent(reader);
        break;
    case 13:
        value.data = ReadPlayerRevivedEvent(reader);
        break;
    case 14:
        value.data = ReadBattleEndedEvent(reader);
        break;
    case 15:
        value.data = ReadEnergyGainedEvent(reader);
        break;
    case 16:
        value.data = ReadHpHealedEvent(reader);
        break;
    case 17:
        value.data = ReadEnemyPhaseChangedEvent(reader);
        break;
    case 18:
        value.data = ReadCardChangedEvent(reader);
        break;
    case 19:
        value.data = ReadPrivateCardChangeEvent(reader);
        break;
    case 20:
        value.data = ReadAllyAttackAssistEvent(reader);
        break;
    default:
        reader.Fail();
        break;
    }
    return value;
}

void Write(BinaryWriter& writer, const BattleFrame& value)
{
    Write(writer, value.snapshot);
    WriteVector(writer, value.events, [&](const BattleEvent& event) { Write(writer, event); });
}

BattleFrame ReadBattleFrame(BinaryReader& reader)
{
    BattleFrame value;
    value.snapshot = ReadBattleSnapshot(reader);
    value.events = ReadVector<BattleEvent>(reader, [&]() { return ReadBattleEvent(reader); });
    return value;
}

void Write(BinaryWriter& writer, const DeckEntry& value)
{
    WriteId(writer, value.definition);
    writer.Bool(value.upgraded);
}

DeckEntry ReadDeckEntry(BinaryReader& reader)
{
    DeckEntry value;
    value.definition = ReadId<CardDefinitionId>(reader);
    value.upgraded = reader.Bool();
    return value;
}

void Write(BinaryWriter& writer, const RunPlayerState& value)
{
    WriteId(writer, value.player);
    WriteId(writer, value.character);
    writer.I32(value.hp);
    writer.I32(value.maxHp);
    WriteVector(writer, value.permanentDeck, [&](const DeckEntry& entry) { Write(writer, entry); });
    WriteVector(writer, value.relics, [&](RelicDefinitionId relic) { WriteId(writer, relic); });
}

RunPlayerState ReadRunPlayerState(BinaryReader& reader)
{
    RunPlayerState value;
    value.player = ReadId<PlayerId>(reader);
    value.character = ReadId<CharacterDefinitionId>(reader);
    value.hp = reader.I32();
    value.maxHp = reader.I32();
    value.permanentDeck = ReadVector<DeckEntry>(reader, [&]() { return ReadDeckEntry(reader); });
    value.relics = ReadVector<RelicDefinitionId>(reader, [&]() { return ReadId<RelicDefinitionId>(reader); });
    return value;
}

void Write(BinaryWriter& writer, const GameState& value)
{
    WriteId(writer, value.run);
    WriteVector(writer, value.players, [&](const RunPlayerState& player) { Write(writer, player); });
    WriteVector(writer, value.completedRooms, [&](AdventureRoomId room) { WriteId(writer, room); });
    writer.Bool(value.defeated);
}

GameState ReadGameState(BinaryReader& reader)
{
    GameState value;
    value.run = ReadId<RunId>(reader);
    value.players = ReadVector<RunPlayerState>(reader, [&]() { return ReadRunPlayerState(reader); });
    value.completedRooms = ReadVector<AdventureRoomId>(reader, [&]() { return ReadId<AdventureRoomId>(reader); });
    value.defeated = reader.Bool();
    return value;
}

void Write(BinaryWriter& writer, const RoomEntry& value)
{
    WriteId(writer, value.room);
    writer.U64(value.battleSeed);
    WriteVector(writer, value.encounter, [&](EnemyDefinitionId enemy) { WriteId(writer, enemy); });
}

RoomEntry ReadRoomEntry(BinaryReader& reader)
{
    RoomEntry value;
    value.room = ReadId<AdventureRoomId>(reader);
    value.battleSeed = reader.U64();
    value.encounter = ReadVector<EnemyDefinitionId>(reader, [&]() { return ReadId<EnemyDefinitionId>(reader); });
    return value;
}

void Write(BinaryWriter& writer, const RoomCheckpoint& value)
{
    Write(writer, value.beforeRoom);
    Write(writer, value.entry);
}

RoomCheckpoint ReadRoomCheckpoint(BinaryReader& reader)
{
    RoomCheckpoint value;
    value.beforeRoom = ReadGameState(reader);
    value.entry = ReadRoomEntry(reader);
    return value;
}

void Write(BinaryWriter& writer, const BattleSetup& value)
{
    WriteId(writer, value.battle);
    writer.U64(value.seed);
    WriteVector(writer, value.players, [&](const PlayerSetup& player) { Write(writer, player); });
    WriteVector(writer, value.encounter, [&](EnemyDefinitionId enemy) { WriteId(writer, enemy); });
}

BattleSetup ReadBattleSetup(BinaryReader& reader)
{
    BattleSetup value;
    value.battle = ReadId<BattleId>(reader);
    value.seed = reader.U64();
    value.players = ReadVector<PlayerSetup>(reader, [&]() { return ReadRunPlayerState(reader); });
    value.encounter = ReadVector<EnemyDefinitionId>(reader, [&]() { return ReadId<EnemyDefinitionId>(reader); });
    return value;
}

void Write(BinaryWriter& writer, const BattleMapView& map)
{
    writer.U8(map.stage);
    writer.U16(map.current);
    writer.U16(static_cast<std::uint16_t>(map.nodes.size()));
    for (const BattleMapNode& node : map.nodes)
    {
        writer.U8(node.floor);
        writer.U8(node.column);
        WriteEnum(writer, node.type);
        writer.Bool(node.visited);
        writer.U16(static_cast<std::uint16_t>(node.next.size()));
        for (const std::uint16_t target : node.next)
        {
            writer.U16(target);
        }
    }
}

BattleMapView ReadBattleMapView(BinaryReader& reader)
{
    BattleMapView map;
    map.stage = reader.U8();
    map.current = reader.U16();
    const std::uint16_t count = reader.U16();
    constexpr std::size_t kMinNodeBytes = 6;
    if (!reader.Ok() || count > kMaxBattleMapNodes || map.current >= count ||
        count > reader.Remaining() / kMinNodeBytes)
    {
        reader.Fail();
        return {};
    }
    map.nodes.reserve(count);
    for (std::uint16_t i = 0; i < count; ++i)
    {
        BattleMapNode& node = map.nodes.emplace_back();
        node.floor = reader.U8();
        node.column = reader.U8();
        node.type = ReadEnum(reader, RoomType::Dragon);
        node.visited = reader.Bool();
        const std::uint16_t nextCount = reader.U16();
        if (!reader.Ok() || nextCount >= count || nextCount > reader.Remaining() / sizeof(std::uint16_t))
        {
            reader.Fail();
            return {};
        }
        node.next.reserve(nextCount);
        for (std::uint16_t j = 0; j < nextCount; ++j)
        {
            node.next.push_back(reader.U16());
        }
    }
    if (!IsValidBattleMap(map))
    {
        reader.Fail();
    }
    return map;
}

void Write(BinaryWriter& writer, const RoomPlayer& value)
{
    WriteId(writer, value.player);
    writer.String(value.displayName);
    writer.Bool(value.ready);
    writer.Bool(value.isHost);
    writer.Bool(value.connected);
}

RoomPlayer ReadRoomPlayer(BinaryReader& reader)
{
    RoomPlayer value;
    value.player = ReadId<PlayerId>(reader);
    value.displayName = reader.String();
    value.ready = reader.Bool();
    value.isHost = reader.Bool();
    value.connected = reader.Bool();
    return value;
}

void Write(BinaryWriter& writer, const RoomState& value)
{
    writer.U64(value.room);
    WriteEnum(writer, value.phase);
    WriteVector(writer, value.players, [&](const RoomPlayer& player) { Write(writer, player); });
    WriteOptional(writer, value.battle, [&](BattleId battle) { WriteId(writer, battle); });
}

RoomState ReadRoomState(BinaryReader& reader)
{
    RoomState value;
    value.room = reader.U64();
    value.phase = ReadEnum(reader, RoomPhase::Closed);
    value.players = ReadVector<RoomPlayer>(reader, [&]() { return ReadRoomPlayer(reader); });
    value.battle = ReadOptional<BattleId>(reader, [&]() { return ReadId<BattleId>(reader); });
    return value;
}

std::uint16_t TypeOf(const Message& message)
{
    return static_cast<std::uint16_t>(message.index()) + 1u;
}

void WritePayload(BinaryWriter& writer, const Message& message)
{
    std::visit([&](const auto& value)
    {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, JoinRoomRequest>)
        {
            writer.U64(value.room);
            writer.Bool(value.hasRoom);
            writer.String(value.displayName);
            writer.String(value.credential);
        }
        else if constexpr (std::is_same_v<T, JoinRoomResponse>)
        {
            writer.Bool(value.accepted);
            WriteEnum(writer, value.reason);
            Write(writer, value.state);
            WriteId(writer, value.player);
            WriteId(writer, value.runId);
            writer.String(value.issuedCredential);
            writer.Bool(value.resumed);
        }
        else if constexpr (std::is_same_v<T, RoomStateUpdate>)
        {
            Write(writer, value.state);
        }
        else if constexpr (std::is_same_v<T, ReadyRequest>)
        {
            writer.Bool(value.ready);
        }
        else if constexpr (std::is_same_v<T, StartBattleMessage>)
        {
            Write(writer, value.setup);
            WriteOptional(writer, value.map, [&](const BattleMapView& map) { Write(writer, map); });
        }
        else if constexpr (std::is_same_v<T, CommandEnvelopeMessage>)
        {
            Write(writer, value.envelope);
        }
        else if constexpr (std::is_same_v<T, CommandResultMessage>)
        {
            WriteId(writer, value.routedTo);
            Write(writer, value.result);
        }
        else if constexpr (std::is_same_v<T, BattleFrameMessage>)
        {
            Write(writer, value.frame);
        }
        else if constexpr (std::is_same_v<T, SnapshotRequestMessage>)
        {
            WriteId(writer, value.battle);
        }
        else if constexpr (std::is_same_v<T, SnapshotResponseMessage>)
        {
            Write(writer, value.snapshot);
        }
        else if constexpr (std::is_same_v<T, BattleStoppedMessage>)
        {
            WriteId(writer, value.battle);
            WriteEnum(writer, value.reason);
        }
        else if constexpr (std::is_same_v<T, PingMessage>)
        {
            writer.U64(value.nonce);
        }
        else if constexpr (std::is_same_v<T, PongMessage>)
        {
            writer.U64(value.nonce);
        }
        else if constexpr (std::is_same_v<T, ProtocolErrorMessage>)
        {
            writer.U16(value.code);
            writer.String(value.detail);
        }
        else if constexpr (std::is_same_v<T, AdventureActionMessage>)
        {
            writer.U64(value.request);
            writer.U32(static_cast<std::uint32_t>(value.payload.size()));
            writer.Raw(value.payload.data(), value.payload.size());
        }
        else if constexpr (std::is_same_v<T, AdventureStateMessage>)
        {
            writer.U64(value.revision);
            writer.U32(static_cast<std::uint32_t>(value.payload.size()));
            writer.Raw(value.payload.data(), value.payload.size());
        }
        else if constexpr (std::is_same_v<T, LeaveRoomRequest>)
        {
            WriteEnum(writer, value.reason);
        }
        else if constexpr (std::is_same_v<T, LeaveRoomAck>)
        {
            writer.Bool(value.accepted);
        }
        else if constexpr (std::is_same_v<T, RoomPausedNotice>)
        {
            WriteEnum(writer, value.reason);
            writer.U64(value.room);
            WriteId(writer, value.runId);
        }
    }, message);
}

template <typename T>
bool ReadInto(BinaryReader& reader, Message& out, void (*readFn)(BinaryReader&, T&))
{
    T value;
    readFn(reader, value);
    if (!reader.Ok() || reader.Remaining() != 0)
    {
        return false;
    }
    out = std::move(value);
    return true;
}

void ReadJoinRoomRequest(BinaryReader& reader, JoinRoomRequest& value)
{
    value.room = reader.U64();
    value.hasRoom = reader.Bool();
    value.displayName = reader.String();
    value.credential = reader.String();
}

void ReadJoinRoomResponse(BinaryReader& reader, JoinRoomResponse& value)
{
    value.accepted = reader.Bool();
    value.reason = ReadEnum(reader, JoinRejectReason::RoomCompleted);
    value.state = ReadRoomState(reader);
    value.player = ReadId<PlayerId>(reader);
    value.runId = ReadId<RunId>(reader);
    value.issuedCredential = reader.String();
    value.resumed = reader.Bool();
}

void ReadLeaveRoomRequest(BinaryReader& reader, LeaveRoomRequest& value)
{
    value.reason = ReadEnum(reader, LeaveRoomReason::SavedAndQuit);
}

void ReadLeaveRoomAck(BinaryReader& reader, LeaveRoomAck& value)
{
    value.accepted = reader.Bool();
}

void ReadRoomPausedNotice(BinaryReader& reader, RoomPausedNotice& value)
{
    value.reason = ReadEnum(reader, RoomPauseReason::HostSavedAndQuit);
    value.room = reader.U64();
    value.runId = ReadId<RunId>(reader);
}

void ReadRoomStateUpdate(BinaryReader& reader, RoomStateUpdate& value)
{
    value.state = ReadRoomState(reader);
}

void ReadReadyRequest(BinaryReader& reader, ReadyRequest& value)
{
    value.ready = reader.Bool();
}

void ReadStartBattleMessage(BinaryReader& reader, StartBattleMessage& value)
{
    value.setup = ReadBattleSetup(reader);
    value.map = ReadOptional<BattleMapView>(reader, [&]() { return ReadBattleMapView(reader); });
}

void ReadCommandEnvelopeMessage(BinaryReader& reader, CommandEnvelopeMessage& value)
{
    value.envelope = ReadCommandEnvelope(reader);
}

void ReadCommandResultMessage(BinaryReader& reader, CommandResultMessage& value)
{
    value.routedTo = ReadId<PlayerId>(reader);
    value.result = ReadCommandResult(reader);
}

void ReadBattleFrameMessage(BinaryReader& reader, BattleFrameMessage& value)
{
    value.frame = ReadBattleFrame(reader);
}

void ReadSnapshotRequestMessage(BinaryReader& reader, SnapshotRequestMessage& value)
{
    value.battle = ReadId<BattleId>(reader);
}

void ReadSnapshotResponseMessage(BinaryReader& reader, SnapshotResponseMessage& value)
{
    value.snapshot = ReadBattleSnapshot(reader);
}

void ReadBattleStoppedMessage(BinaryReader& reader, BattleStoppedMessage& value)
{
    value.battle = ReadId<BattleId>(reader);
    value.reason = ReadEnum(reader, BattleStopReason::InternalFault);
}

void ReadPingMessage(BinaryReader& reader, PingMessage& value)
{
    value.nonce = reader.U64();
}

void ReadPongMessage(BinaryReader& reader, PongMessage& value)
{
    value.nonce = reader.U64();
}

void ReadProtocolErrorMessage(BinaryReader& reader, ProtocolErrorMessage& value)
{
    value.code = reader.U16();
    value.detail = reader.String();
}

void ReadAdventureActionMessage(BinaryReader& reader, AdventureActionMessage& value)
{
    value.request = reader.U64();
    value.payload = reader.Bytes(kMaxPayloadBytes);
}

void ReadAdventureStateMessage(BinaryReader& reader, AdventureStateMessage& value)
{
    value.revision = reader.U64();
    value.payload = reader.Bytes(kMaxPayloadBytes);
}

} // namespace

bool IsValidBattleMap(const BattleMapView& map)
{
    const std::size_t count = map.nodes.size();
    if (map.stage == 0 || count > kMaxBattleMapNodes || map.current >= count ||
        !map.nodes[map.current].visited)
    {
        return false;
    }
    for (const BattleMapNode& node : map.nodes)
    {
        if (node.floor == 0 || node.column == 0 || node.type > RoomType::Dragon ||
            node.next.size() >= count)
        {
            return false;
        }
        bool seen[kMaxBattleMapNodes]{};
        for (const std::uint16_t target : node.next)
        {
            if (target >= count || seen[target] || map.nodes[target].floor != node.floor + 1)
            {
                return false;
            }
            seen[target] = true;
        }
    }
    return true;
}

std::vector<std::uint8_t> EncodePayload(const Message& message, std::uint16_t* typeOut)
{
    if (const auto* start = std::get_if<StartBattleMessage>(&message);
        start && start->map && !IsValidBattleMap(*start->map))
    {
        return {};
    }
    if (const auto* envelope = std::get_if<CommandEnvelopeMessage>(&message))
    {
        const auto* potion = std::get_if<UsePotionCommand>(&envelope->envelope.command);
        if (potion && !potion->slot.has_value())
        {
            return {};
        }
    }
    if (const auto* frame = std::get_if<BattleFrameMessage>(&message))
    {
        for (const auto& event : frame->frame.events)
        {
            const auto* changed = std::get_if<CardChangedEvent>(&event.data);
            if (changed && !IsValidCardChangedEvent(*changed)) return {};
        }
    }
    BinaryWriter writer;
    WritePayload(writer, message);
    if (typeOut != nullptr)
    {
        *typeOut = TypeOf(message);
    }
    return writer.Take();
}

std::vector<std::uint8_t> EncodeMessage(const Message& message)
{
    std::uint16_t type = 0;
    const std::vector<std::uint8_t> payload = EncodePayload(message, &type);
    if (type == 0)
    {
        return {};
    }
    BinaryWriter writer;
    writer.Raw(kMagic, 4);
    writer.U16(kProtocolVersion);
    writer.U16(type);
    writer.U32(static_cast<std::uint32_t>(payload.size()));
    writer.Raw(payload.data(), payload.size());
    return writer.Take();
}

DecodeStatus DecodeMessage(std::uint16_t type, const std::uint8_t* payload,
                           std::size_t size, Message& out)
{
    BinaryReader reader(payload, size);
    bool ok = false;
    switch (static_cast<MessageType>(type))
    {
    case MessageType::JoinRoomRequest:
        ok = ReadInto(reader, out, ReadJoinRoomRequest);
        break;
    case MessageType::JoinRoomResponse:
        ok = ReadInto(reader, out, ReadJoinRoomResponse);
        break;
    case MessageType::RoomStateUpdate:
        ok = ReadInto(reader, out, ReadRoomStateUpdate);
        break;
    case MessageType::ReadyRequest:
        ok = ReadInto(reader, out, ReadReadyRequest);
        break;
    case MessageType::StartBattle:
        ok = ReadInto(reader, out, ReadStartBattleMessage);
        break;
    case MessageType::CommandEnvelope:
        ok = ReadInto(reader, out, ReadCommandEnvelopeMessage);
        break;
    case MessageType::CommandResult:
        ok = ReadInto(reader, out, ReadCommandResultMessage);
        break;
    case MessageType::BattleFrame:
        ok = ReadInto(reader, out, ReadBattleFrameMessage);
        break;
    case MessageType::SnapshotRequest:
        ok = ReadInto(reader, out, ReadSnapshotRequestMessage);
        break;
    case MessageType::SnapshotResponse:
        ok = ReadInto(reader, out, ReadSnapshotResponseMessage);
        break;
    case MessageType::BattleStopped:
        ok = ReadInto(reader, out, ReadBattleStoppedMessage);
        break;
    case MessageType::Ping:
        ok = ReadInto(reader, out, ReadPingMessage);
        break;
    case MessageType::Pong:
        ok = ReadInto(reader, out, ReadPongMessage);
        break;
    case MessageType::ProtocolError:
        ok = ReadInto(reader, out, ReadProtocolErrorMessage);
        break;
    case MessageType::AdventureAction:
        ok = ReadInto(reader, out, ReadAdventureActionMessage);
        break;
    case MessageType::AdventureState:
        ok = ReadInto(reader, out, ReadAdventureStateMessage);
        break;
    case MessageType::LeaveRoomRequest:
        ok = ReadInto(reader, out, ReadLeaveRoomRequest);
        break;
    case MessageType::LeaveRoomAck:
        ok = ReadInto(reader, out, ReadLeaveRoomAck);
        break;
    case MessageType::RoomPausedNotice:
        ok = ReadInto(reader, out, ReadRoomPausedNotice);
        break;
    default:
        return DecodeStatus::UnknownType;
    }
    return ok ? DecodeStatus::Ok : DecodeStatus::InvalidPayload;
}

void FrameDecoder::Append(const std::uint8_t* data, std::size_t size)
{
    if (size == 0)
    {
        return;
    }
    buffer_.insert(buffer_.end(), data, data + size);
}

void FrameDecoder::Compact()
{
    if (head_ == 0)
    {
        return;
    }
    if (head_ >= buffer_.size())
    {
        buffer_.clear();
        head_ = 0;
        return;
    }
    buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(head_));
    head_ = 0;
}

void FrameDecoder::Reset()
{
    buffer_.clear();
    head_ = 0;
    fatalStatus_ = FrameStatus::Ok;
}

std::size_t FrameDecoder::BufferedBytes() const
{
    return buffer_.size() - head_;
}

FrameStatus FrameDecoder::Next(FrameHeader* header, std::vector<std::uint8_t>* payload)
{
    if (fatalStatus_ != FrameStatus::Ok)
    {
        return fatalStatus_;
    }
    const std::size_t available = buffer_.size() - head_;
    if (available < kFrameHeaderBytes)
    {
        return FrameStatus::NeedMore;
    }
    const std::uint8_t* frame = buffer_.data() + head_;
    for (std::size_t i = 0; i < 4; ++i)
    {
        if (frame[i] != kMagic[i])
        {
            fatalStatus_ = FrameStatus::InvalidMagic;
            return fatalStatus_;
        }
    }
    const std::uint16_t version = static_cast<std::uint16_t>(frame[4]) |
                                  static_cast<std::uint16_t>(static_cast<std::uint16_t>(frame[5]) << 8);
    if (version != kProtocolVersion)
    {
        fatalStatus_ = FrameStatus::UnsupportedVersion;
        return fatalStatus_;
    }
    const std::uint16_t type = static_cast<std::uint16_t>(frame[6]) |
                               static_cast<std::uint16_t>(static_cast<std::uint16_t>(frame[7]) << 8);
    if (type < static_cast<std::uint16_t>(MessageType::JoinRoomRequest) ||
        type > static_cast<std::uint16_t>(MessageType::RoomPausedNotice))
    {
        fatalStatus_ = FrameStatus::UnknownMessage;
        return fatalStatus_;
    }
    const std::uint32_t length = static_cast<std::uint32_t>(frame[8]) |
                                 (static_cast<std::uint32_t>(frame[9]) << 8) |
                                 (static_cast<std::uint32_t>(frame[10]) << 16) |
                                 (static_cast<std::uint32_t>(frame[11]) << 24);
    if (length > kMaxPayloadBytes)
    {
        fatalStatus_ = FrameStatus::PayloadTooLarge;
        return fatalStatus_;
    }
    if (available < kFrameHeaderBytes + length)
    {
        return FrameStatus::NeedMore;
    }
    if (header != nullptr)
    {
        header->version = version;
        header->type = type;
        header->payloadLength = length;
    }
    if (payload != nullptr)
    {
        payload->assign(frame + kFrameHeaderBytes, frame + kFrameHeaderBytes + length);
    }
    head_ += kFrameHeaderBytes + length;
    Compact();
    return FrameStatus::Ok;
}

} // namespace cts::protocol
