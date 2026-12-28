/***************************************************************************
  文件名称：Codec.cpp
  功    能：编解码联机消息并从 TCP 字节流中提取完整帧。
  调用关系：FramedConnection 调用 EncodeMessage 和 FrameDecoder，
            消息字段由 BinaryReader 和 BinaryWriter 读写。
  说    明：先验证魔数、版本、消息类型和载荷长度，完整帧到达后再解码消息。
 ***************************************************************************/
#include "Protocol/Codec.h"

#include <type_traits>
#include <utility>

#include "Protocol/BinaryReader.h"
#include "Protocol/BinaryWriter.h"

namespace cts::protocol {

namespace {

constexpr std::uint8_t kMagic[4] = {'C', 'T', 'S', 'P'};

/***************************************************************************
  函数名称：WriteId
  功    能：按标识类型宽度编码强类型编号。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的标记。
  返 回 值：无。
  说    明：编译期根据 Tag 的大小选择 64 位或 32 位写入。
 ***************************************************************************/
template <typename Tag>
void WriteId(BinaryWriter& writer, Tag value) {
  if constexpr (sizeof(Tag) == 8) {
    writer.U64(static_cast<std::uint64_t>(value));
  } else {
    writer.U32(static_cast<std::uint32_t>(value));
  }
}

/***************************************************************************
  函数名称：ReadId
  功    能：读取强类型编号。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：按 Tag 转换的编号。
  说    明：根据 Tag 的大小选择 64 位或 32 位读取，读错时通过 reader 检查失败状态。
 ***************************************************************************/
template <typename Tag>
Tag ReadId(BinaryReader& reader) {
  if constexpr (sizeof(Tag) == 8) {
    return static_cast<Tag>(reader.U64());
  } else {
    return static_cast<Tag>(reader.U32());
  }
}

/***************************************************************************
  函数名称：WriteEnum
  功    能：将枚举值写入一个字节。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的枚举。
  返 回 值：无。
  说    明：按协议约定将枚举转换为无符号 8 位整数。
 ***************************************************************************/
template <typename Enum>
void WriteEnum(BinaryWriter& writer, Enum value) {
  writer.U8(static_cast<std::uint8_t>(value));
}

/***************************************************************************
  函数名称：ReadEnum
  功    能：读取并校验单字节枚举。
  输入参数：reader：从当前游标读取字节的读取器；maxValue：允许的最大枚举值。
  返 回 值：合法枚举值，读取失败或超过上界时返回默认值。
  说    明：越界时设置读取器失败标记，调用方须检查 Ok。
 ***************************************************************************/
template <typename Enum>
Enum ReadEnum(BinaryReader& reader, Enum maxValue) {
  const std::uint8_t raw = reader.U8();
  if (!reader.Ok()) {
    return Enum{};
  }
  if (raw > static_cast<std::uint8_t>(maxValue)) {
    reader.Fail();
    return Enum{};
  }
  return static_cast<Enum>(raw);
}

/***************************************************************************
  函数名称：WriteVector
  功    能：编码带长度前缀的元素列表。
  输入参数：writer：用于追加编码结果的写入器；items：按顺序写入的元素列表；writeItem：为单个元素编码的回调。
  返 回 值：无。
  说    明：先写入 32 位元素数，再依次调用元素写入函数。
 ***************************************************************************/
template <typename T, typename Fn>
void WriteVector(BinaryWriter& writer, const std::vector<T>& items,
                 Fn writeItem) {
  writer.U32(static_cast<std::uint32_t>(items.size()));
  for (const T& item : items) {
    writeItem(item);
  }
}

/***************************************************************************
  函数名称：ReadVector
  功    能：按元素数和回调解码列表。
  输入参数：reader：从当前游标读取字节的读取器；readItem：读取单个元素的回调。
  返 回 值：已读取的元素序列。
  说    明：预分配前用剩余字节数限制元素数量，调用方须检查读取状态。
 ***************************************************************************/
template <typename T, typename Fn>
std::vector<T> ReadVector(BinaryReader& reader, Fn readItem) {
  std::vector<T> items;
  const std::uint32_t count = reader.CollectionSize();
  if (!reader.Ok()) {
    return items;
  }
  // 每个元素至少编码一个字节，用剩余字节数约束预分配，防止畸形长度。
  if (count > reader.Remaining()) {
    reader.Fail();
    return items;
  }
  items.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    items.push_back(readItem());
    if (!reader.Ok()) {
      return std::vector<T>();
    }
  }
  return items;
}

/***************************************************************************
  函数名称：WriteOptional
  功    能：写入可选。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的可选T；writeValue：写入数值。
  返 回 值：无。
  说    明：处理过程中调用 writer.Bool、writeValue。
 ***************************************************************************/
template <typename T, typename Fn>
void WriteOptional(BinaryWriter& writer, const std::optional<T>& value,
                   Fn writeValue) {
  writer.Bool(value.has_value());
  if (value.has_value()) {
    writeValue(*value);
  }
}

/***************************************************************************
  函数名称：ReadOptional
  功    能：从载荷中解码函数。
  输入参数：reader：从当前游标读取字节的读取器；readValue：读取数值。
  返 回 值：T，未取得结果时为空。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
template <typename T, typename Fn>
std::optional<T> ReadOptional(BinaryReader& reader, Fn readValue) {
  const bool hasValue = reader.Bool();
  if (!reader.Ok() || !hasValue) {
    return std::nullopt;
  }
  return readValue();
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码状态视图。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的状态视图。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const StatusView& value) {
  WriteId(writer, value.type);
  writer.I32(value.stacks);
  WriteOptional(writer, value.remainingTurns,
                [&](std::uint32_t turns) { writer.U32(turns); });
}

/***************************************************************************
  函数名称：ReadStatusView
  功    能：从载荷中解码状态视图。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：状态视图。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
StatusView ReadStatusView(BinaryReader& reader) {
  StatusView value;
  value.type = ReadId<StatusTypeId>(reader);
  value.stacks = reader.I32();
  value.remainingTurns =
      ReadOptional<std::uint32_t>(reader, [&]() { return reader.U32(); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码参战实体视图。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的参战实体视图。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const CombatantView& value) {
  WriteId(writer, value.id);
  writer.I32(value.hp);
  writer.I32(value.maxHp);
  writer.I32(value.block);
  WriteVector(writer, value.statuses,
              [&](const StatusView& item) { Write(writer, item); });
}

/***************************************************************************
  函数名称：ReadCombatantView
  功    能：从载荷中解码参战实体视图。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：参战实体的公开属性。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
CombatantView ReadCombatantView(BinaryReader& reader) {
  CombatantView value;
  value.id = ReadId<EntityId>(reader);
  value.hp = reader.I32();
  value.maxHp = reader.I32();
  value.block = reader.I32();
  value.statuses =
      ReadVector<StatusView>(reader, [&]() { return ReadStatusView(reader); });
  return value;
}

/***************************************************************************
  函数名称：WriteCardFace
  功    能：写入牌牌面。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的牌牌面。
  返 回 值：无。
  说    明：处理过程中调用 WriteId、writer.Bool、writer.I32。
 ***************************************************************************/
template <typename CardFace>
void WriteCardFace(BinaryWriter& writer, const CardFace& value) {
  WriteId(writer, value.definition);
  writer.Bool(value.upgraded);
  writer.I32(value.energyCost);
  writer.I32(value.infection);
  writer.Bool(value.inky);
  writer.U8(value.addedKeywords);
  writer.U8(value.replay);
}

/***************************************************************************
  函数名称：ReadCardFace
  功    能：从载荷中解码牌牌面。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的牌牌面，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
template <typename CardFace>
void ReadCardFace(BinaryReader& reader, CardFace& value) {
  constexpr std::uint8_t kAddedKeywordMask = 0x0F;
  constexpr std::uint8_t kMaxReplay = 32;
  value.definition = ReadId<CardDefinitionId>(reader);
  value.upgraded = reader.Bool();
  value.energyCost = reader.I32();
  value.infection = reader.I32();
  value.inky = reader.Bool();
  value.addedKeywords = reader.U8();
  value.replay = reader.U8();
  if (value.infection < 0 || (value.addedKeywords & ~kAddedKeywordMask) != 0 ||
      value.replay > kMaxReplay) {
    reader.Fail();
  }
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码卡牌控件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的卡牌控件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const CardView& value) {
  WriteId(writer, value.id);
  WriteCardFace(writer, value);
}

/***************************************************************************
  函数名称：ReadCardView
  功    能：从载荷中解码卡牌控件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：供界面读取的卡牌视图。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
CardView ReadCardView(BinaryReader& reader) {
  CardView value;
  value.id = ReadId<CardInstanceId>(reader);
  ReadCardFace(reader, value);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码目标规则。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的目标规则。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const TargetRule& value) {
  WriteEnum(writer, value.domain);
  writer.U8(value.minCount);
  writer.U8(value.maxCount);
}

/***************************************************************************
  函数名称：ReadTargetRule
  功    能：从载荷中解码目标规则。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：目标规则。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
TargetRule ReadTargetRule(BinaryReader& reader) {
  TargetRule value;
  value.domain = ReadEnum(reader, TargetDomain::GeneratedCards);
  value.minCount = reader.U8();
  value.maxCount = reader.U8();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码意图预览。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的意图预览。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const IntentPreview& value) {
  WriteEnum(writer, value.kind);
  writer.I32(value.amount);
  writer.U32(value.repetitions);
  WriteOptional(writer, value.status,
                [&](StatusTypeId status) { WriteId(writer, status); });
}

/***************************************************************************
  函数名称：ReadIntentPreview
  功    能：从载荷中解码意图预览。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：意图预览。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
IntentPreview ReadIntentPreview(BinaryReader& reader) {
  IntentPreview value;
  value.kind = ReadEnum(reader, IntentKind::Special);
  value.amount = reader.I32();
  value.repetitions = reader.U32();
  value.status = ReadOptional<StatusTypeId>(
      reader, [&]() { return ReadId<StatusTypeId>(reader); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码敌人意图。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的敌人意图。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const EnemyIntent& value) {
  writer.U32(value.moveId);
  WriteVector(writer, value.targets,
              [&](EntityId target) { WriteId(writer, target); });
  WriteVector(writer, value.previews,
              [&](const IntentPreview& item) { Write(writer, item); });
}

/***************************************************************************
  函数名称：ReadEnemyIntent
  功    能：从载荷中解码敌人意图。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：展示给玩家的敌方行动意图。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
EnemyIntent ReadEnemyIntent(BinaryReader& reader) {
  EnemyIntent value;
  value.moveId = reader.U32();
  value.targets =
      ReadVector<EntityId>(reader, [&]() { return ReadId<EntityId>(reader); });
  value.previews = ReadVector<IntentPreview>(
      reader, [&]() { return ReadIntentPreview(reader); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码牌堆计数。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的牌堆计数。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const PileCounts& value) {
  writer.U32(value.draw);
  writer.U32(value.discard);
  writer.U32(value.exhaust);
}

/***************************************************************************
  函数名称：ReadPileCounts
  功    能：从载荷中解码牌堆计数。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：牌堆计数。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
PileCounts ReadPileCounts(BinaryReader& reader) {
  PileCounts value;
  value.draw = reader.U32();
  value.discard = reader.U32();
  value.exhaust = reader.U32();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码玩家视图。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的玩家视图。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const PlayerView& value) {
  WriteId(writer, value.player);
  Write(writer, value.combatant);
  writer.I32(value.energy);
  writer.Bool(value.ready);
  WriteVector(writer, value.hand,
              [&](const CardView& card) { Write(writer, card); });
  Write(writer, value.piles);
  WriteVector(writer, value.potions,
              [&](PotionDefinitionId potion) { WriteId(writer, potion); });
  writer.U32(value.potionCapacity);
}

/***************************************************************************
  函数名称：ReadPlayerView
  功    能：从载荷中解码玩家视图。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：玩家视图。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
PlayerView ReadPlayerView(BinaryReader& reader) {
  PlayerView value;
  value.player = ReadId<PlayerId>(reader);
  value.combatant = ReadCombatantView(reader);
  value.energy = reader.I32();
  value.ready = reader.Bool();
  value.hand =
      ReadVector<CardView>(reader, [&]() { return ReadCardView(reader); });
  value.piles = ReadPileCounts(reader);
  value.potions = ReadVector<PotionDefinitionId>(
      reader, [&]() { return ReadId<PotionDefinitionId>(reader); });
  value.potionCapacity = reader.U32();
  if (value.potions.size() > value.potionCapacity) reader.Fail();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码敌人视图。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的敌人视图。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const EnemyView& value) {
  Write(writer, value.combatant);
  WriteOptional(writer, value.intent,
                [&](const EnemyIntent& intent) { Write(writer, intent); });
  writer.U32(value.phase);
}

/***************************************************************************
  函数名称：ReadEnemyView
  功    能：从载荷中解码敌人视图。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：敌人视图。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
EnemyView ReadEnemyView(BinaryReader& reader) {
  EnemyView value;
  value.combatant = ReadCombatantView(reader);
  value.intent = ReadOptional<EnemyIntent>(
      reader, [&]() { return ReadEnemyIntent(reader); });
  value.phase = reader.U32();
  if (value.phase != 1 && value.phase != 2) reader.Fail();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码选择视图。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的选择视图。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const ChoiceView& value) {
  WriteId(writer, value.request);
  WriteId(writer, value.owner);
  Write(writer, value.rule);
  WriteVector(writer, value.options, [&](const ChoiceOption& option) {
    if (std::holds_alternative<EntityId>(option)) {
      writer.U8(1);
      WriteId(writer, std::get<EntityId>(option));
    } else {
      writer.U8(2);
      WriteId(writer, std::get<CardInstanceId>(option));
    }
  });
  WriteVector(writer, value.cardOptions,
              [&](const CardView& card) { Write(writer, card); });
}

/***************************************************************************
  函数名称：ReadChoiceView
  功    能：从载荷中解码选择视图。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：选择视图。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
ChoiceView ReadChoiceView(BinaryReader& reader) {
  ChoiceView value;
  value.request = ReadId<ChoiceRequestId>(reader);
  value.owner = ReadId<PlayerId>(reader);
  value.rule = ReadTargetRule(reader);
  value.options = ReadVector<ChoiceOption>(reader, [&]() -> ChoiceOption {
    const std::uint8_t tag = reader.U8();
    if (tag == 1) {
      return ReadId<EntityId>(reader);
    }
    if (tag == 2) {
      return ReadId<CardInstanceId>(reader);
    }
    reader.Fail();
    return EntityId{};
  });
  value.cardOptions =
      ReadVector<CardView>(reader, [&]() { return ReadCardView(reader); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码战斗标记。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的战斗标记。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const BattleViewStamp& value) {
  WriteId(writer, value.battle);
  writer.U32(value.round);
  writer.U64(value.version);
}

/***************************************************************************
  函数名称：ReadBattleViewStamp
  功    能：从载荷中解码战斗标记。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：战斗标记。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
BattleViewStamp ReadBattleViewStamp(BinaryReader& reader) {
  BattleViewStamp value;
  value.battle = ReadId<BattleId>(reader);
  value.round = reader.U32();
  value.version = reader.U64();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码私有牌堆视图。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的私有牌堆视图。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const PrivatePileView& value) {
  WriteId(writer, value.owner);
  const auto writePile = [&](const std::vector<PileCardFace>& pile) {
    WriteVector(writer, pile,
                [&](const PileCardFace& card) { WriteCardFace(writer, card); });
  };
  writePile(value.draw);
  writePile(value.discard);
  writePile(value.exhaust);
}

/***************************************************************************
  函数名称：ReadPrivatePileView
  功    能：从载荷中解码私有牌堆视图。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：私有牌堆视图。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
PrivatePileView ReadPrivatePileView(BinaryReader& reader) {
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

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码战斗快照。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的战斗快照。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const BattleSnapshot& value) {
  Write(writer, value.stamp);
  WriteEnum(writer, value.phase);
  WriteVector(writer, value.players,
              [&](const PlayerView& player) { Write(writer, player); });
  WriteVector(writer, value.enemies,
              [&](const EnemyView& enemy) { Write(writer, enemy); });
  WriteOptional(writer, value.pendingChoice,
                [&](const ChoiceView& choice) { Write(writer, choice); });
  WriteOptional(writer, value.outcome,
                [&](BattleOutcome outcome) { WriteEnum(writer, outcome); });
  writer.U64(value.lastEvent);
  WriteOptional(writer, value.privatePiles,
                [&](const PrivatePileView& piles) { Write(writer, piles); });
}

/***************************************************************************
  函数名称：ReadBattleSnapshot
  功    能：从载荷中解码战斗快照。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：当前发布状态的快照副本。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
BattleSnapshot ReadBattleSnapshot(BinaryReader& reader) {
  BattleSnapshot value;
  value.stamp = ReadBattleViewStamp(reader);
  value.phase = ReadEnum(reader, BattlePhase::Defeat);
  value.players =
      ReadVector<PlayerView>(reader, [&]() { return ReadPlayerView(reader); });
  value.enemies =
      ReadVector<EnemyView>(reader, [&]() { return ReadEnemyView(reader); });
  value.pendingChoice = ReadOptional<ChoiceView>(
      reader, [&]() { return ReadChoiceView(reader); });
  value.outcome = ReadOptional<BattleOutcome>(
      reader, [&]() { return ReadEnum(reader, BattleOutcome::Defeat); });
  value.lastEvent = reader.U64();
  value.privatePiles = ReadOptional<PrivatePileView>(
      reader, [&]() { return ReadPrivatePileView(reader); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码战斗命令。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的战斗命令。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const BattleCommand& value) {
  std::visit(
      [&](const auto& command) {
        /***************************************************************************
          类型名称：T
          功    能：为T定义类型别名。
          说    明：对应 std::decay_t<decltype(command)>，用于通信协议中的T。
         ***************************************************************************/
        using T = std::decay_t<decltype(command)>;
        if constexpr (std::is_same_v<T, PlayCardCommand>) {
          writer.U8(1);
          WriteId(writer, command.card);
          WriteVector(writer, command.targets,
                      [&](EntityId target) { WriteId(writer, target); });
        } else if constexpr (std::is_same_v<T, EndTurnCommand>) {
          writer.U8(2);
        } else if constexpr (std::is_same_v<T, CancelEndTurnCommand>) {
          writer.U8(3);
        } else if constexpr (std::is_same_v<T, ChooseTargetCommand>) {
          writer.U8(4);
          WriteId(writer, command.request);
          WriteVector(writer, command.targets,
                      [&](EntityId target) { WriteId(writer, target); });
        } else if constexpr (std::is_same_v<T, ChooseCardsCommand>) {
          writer.U8(5);
          WriteId(writer, command.request);
          WriteVector(writer, command.cards,
                      [&](CardInstanceId card) { WriteId(writer, card); });
        } else if constexpr (std::is_same_v<T, UsePotionCommand>) {
          writer.U8(6);
          WriteId(writer, command.potion);
          WriteVector(writer, command.targets,
                      [&](EntityId target) { WriteId(writer, target); });
          writer.U32(
              *command.slot);  // 写入前由 EncodePayload 检查字段是否存在。
        }
      },
      value);
}

/***************************************************************************
  函数名称：ReadBattleCommand
  功    能：从载荷中解码战斗命令。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：战斗命令。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
BattleCommand ReadBattleCommand(BinaryReader& reader) {
  const std::uint8_t tag = reader.U8();
  if (tag == 1) {
    PlayCardCommand command;
    command.card = ReadId<CardInstanceId>(reader);
    command.targets = ReadVector<EntityId>(
        reader, [&]() { return ReadId<EntityId>(reader); });
    return command;
  }
  if (tag == 2) {
    return EndTurnCommand{};
  }
  if (tag == 3) {
    return CancelEndTurnCommand{};
  }
  if (tag == 4) {
    ChooseTargetCommand command;
    command.request = ReadId<ChoiceRequestId>(reader);
    command.targets = ReadVector<EntityId>(
        reader, [&]() { return ReadId<EntityId>(reader); });
    return command;
  }
  if (tag == 5) {
    ChooseCardsCommand command;
    command.request = ReadId<ChoiceRequestId>(reader);
    command.cards = ReadVector<CardInstanceId>(
        reader, [&]() { return ReadId<CardInstanceId>(reader); });
    return command;
  }
  if (tag == 6) {
    UsePotionCommand command;
    command.potion = ReadId<PotionDefinitionId>(reader);
    command.targets = ReadVector<EntityId>(
        reader, [&]() { return ReadId<EntityId>(reader); });
    command.slot = reader.U32();
    return command;
  }
  reader.Fail();
  return EndTurnCommand{};
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码命令及其序号。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的命令及其序号。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const CommandEnvelope& value) {
  Write(writer, value.observed);
  WriteId(writer, value.claimedPlayer);
  WriteId(writer, value.id);
  writer.U64(value.clientSequence);
  Write(writer, value.command);
}

/***************************************************************************
  函数名称：ReadCommandEnvelope
  功    能：从载荷中解码命令及其序号。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：命令及其序号。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
CommandEnvelope ReadCommandEnvelope(BinaryReader& reader) {
  CommandEnvelope value;
  value.observed = ReadBattleViewStamp(reader);
  value.claimedPlayer = ReadId<PlayerId>(reader);
  value.id = ReadId<CommandId>(reader);
  value.clientSequence = reader.U64();
  value.command = ReadBattleCommand(reader);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码命令键。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的命令键。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const CommandKey& value) {
  WriteId(writer, value.battle);
  WriteId(writer, value.player);
  WriteId(writer, value.id);
}

/***************************************************************************
  函数名称：ReadCommandKey
  功    能：从载荷中解码命令键。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：命令键。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
CommandKey ReadCommandKey(BinaryReader& reader) {
  CommandKey value;
  value.battle = ReadId<BattleId>(reader);
  value.player = ReadId<PlayerId>(reader);
  value.id = ReadId<CommandId>(reader);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码命令回执。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的命令回执。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const CommandResult& value) {
  Write(writer, value.key);
  WriteEnum(writer, value.state);
  WriteEnum(writer, value.error);
  WriteOptional(writer, value.order,
                [&](HostOrder order) { writer.U64(order); });
  writer.U64(value.nextExpectedSequence);
  writer.U64(value.version);
  WriteOptional(writer, value.pendingChoice,
                [&](ChoiceRequestId request) { WriteId(writer, request); });
}

/***************************************************************************
  函数名称：ReadCommandResult
  功    能：从载荷中解码命令回执。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：命令的受理状态及错误信息。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
CommandResult ReadCommandResult(BinaryReader& reader) {
  CommandResult value;
  value.key = ReadCommandKey(reader);
  value.state = ReadEnum(reader, CommandState::Interrupted);
  value.error = ReadEnum(reader, CommandError::BattleClosed);
  value.order = ReadOptional<HostOrder>(reader, [&]() { return reader.U64(); });
  value.nextExpectedSequence = reader.U64();
  value.version = reader.U64();
  value.pendingChoice = ReadOptional<ChoiceRequestId>(
      reader, [&]() { return ReadId<ChoiceRequestId>(reader); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码牌已打出的牌事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的牌已打出的牌事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const CardPlayedEvent& value) {
  WriteId(writer, value.player);
  Write(writer, value.card);
}

/***************************************************************************
  函数名称：ReadCardPlayedEvent
  功    能：从载荷中解码牌已打出的牌事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：牌已打出的牌事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
CardPlayedEvent ReadCardPlayedEvent(BinaryReader& reader) {
  CardPlayedEvent value;
  value.player = ReadId<PlayerId>(reader);
  value.card = ReadCardView(reader);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码牌已抽到的牌事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的牌已抽到的牌事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const CardDrawnEvent& value) {
  WriteId(writer, value.player);
  Write(writer, value.card);
}

/***************************************************************************
  函数名称：ReadCardDrawnEvent
  功    能：从载荷中解码牌已抽到的牌事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：牌已抽到的牌事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
CardDrawnEvent ReadCardDrawnEvent(BinaryReader& reader) {
  CardDrawnEvent value;
  value.player = ReadId<PlayerId>(reader);
  value.card = ReadCardView(reader);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码牌移动事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的牌移动事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const CardMovedEvent& value) {
  WriteId(writer, value.player);
  Write(writer, value.card);
  WriteEnum(writer, value.from);
  WriteEnum(writer, value.to);
}

/***************************************************************************
  函数名称：ReadCardMovedEvent
  功    能：从载荷中解码牌移动事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：牌移动事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
CardMovedEvent ReadCardMovedEvent(BinaryReader& reader) {
  CardMovedEvent value;
  value.player = ReadId<PlayerId>(reader);
  value.card = ReadCardView(reader);
  value.from = ReadEnum(reader, CardZone::Exhaust);
  value.to = ReadEnum(reader, CardZone::Exhaust);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码牌堆重洗事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的牌堆重洗事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const PileReshuffledEvent& value) {
  WriteId(writer, value.player);
  writer.U32(value.count);
}

/***************************************************************************
  函数名称：ReadPileReshuffledEvent
  功    能：从载荷中解码牌堆重洗事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：牌堆重洗事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
PileReshuffledEvent ReadPileReshuffledEvent(BinaryReader& reader) {
  PileReshuffledEvent value;
  value.player = ReadId<PlayerId>(reader);
  value.count = reader.U32();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码伤害已应用事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的伤害已应用事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const DamageAppliedEvent& value) {
  WriteOptional(writer, value.source,
                [&](EntityId source) { WriteId(writer, source); });
  WriteId(writer, value.target);
  WriteEnum(writer, value.kind);
  writer.I32(value.blockAbsorbed);
  writer.I32(value.hpLost);
}

/***************************************************************************
  函数名称：ReadDamageAppliedEvent
  功    能：从载荷中解码伤害已应用事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：伤害已应用事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
DamageAppliedEvent ReadDamageAppliedEvent(BinaryReader& reader) {
  DamageAppliedEvent value;
  value.source = ReadOptional<EntityId>(
      reader, [&]() { return ReadId<EntityId>(reader); });
  value.target = ReadId<EntityId>(reader);
  value.kind = ReadEnum(reader, DamageKind::Retaliation);
  value.blockAbsorbed = reader.I32();
  value.hpLost = reader.I32();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码状态变化事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的状态变化事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const StatusChangedEvent& value) {
  WriteId(writer, value.target);
  WriteId(writer, value.status);
  writer.I32(value.stacks);
}

/***************************************************************************
  函数名称：ReadStatusChangedEvent
  功    能：从载荷中解码状态变化事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：状态变化事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
StatusChangedEvent ReadStatusChangedEvent(BinaryReader& reader) {
  StatusChangedEvent value;
  value.target = ReadId<EntityId>(reader);
  value.status = ReadId<StatusTypeId>(reader);
  value.stacks = reader.I32();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码敌人意图变化事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的敌人意图变化事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const EnemyIntentChangedEvent& value) {
  WriteId(writer, value.enemy);
  WriteOptional(writer, value.intent,
                [&](const EnemyIntent& intent) { Write(writer, intent); });
}

/***************************************************************************
  函数名称：ReadEnemyIntentChangedEvent
  功    能：从载荷中解码敌人意图变化事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：敌人意图变化事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
EnemyIntentChangedEvent ReadEnemyIntentChangedEvent(BinaryReader& reader) {
  EnemyIntentChangedEvent value;
  value.enemy = ReadId<EntityId>(reader);
  value.intent = ReadOptional<EnemyIntent>(
      reader, [&]() { return ReadEnemyIntent(reader); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码敌人死亡事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的敌人死亡事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const EnemyDiedEvent& value) {
  WriteId(writer, value.enemy);
}

/***************************************************************************
  函数名称：ReadEnemyDiedEvent
  功    能：从载荷中解码敌人死亡事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：敌人死亡事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
EnemyDiedEvent ReadEnemyDiedEvent(BinaryReader& reader) {
  EnemyDiedEvent value;
  value.enemy = ReadId<EntityId>(reader);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码准备状态变化事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的准备状态变化事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const ReadyChangedEvent& value) {
  WriteId(writer, value.player);
  writer.Bool(value.ready);
}

/***************************************************************************
  函数名称：ReadReadyChangedEvent
  功    能：从载荷中解码准备状态变化事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：准备状态变化事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
ReadyChangedEvent ReadReadyChangedEvent(BinaryReader& reader) {
  ReadyChangedEvent value;
  value.player = ReadId<PlayerId>(reader);
  value.ready = reader.Bool();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码阶段变化事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的阶段变化事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const PhaseChangedEvent& value) {
  WriteEnum(writer, value.phase);
  writer.U32(value.round);
}

/***************************************************************************
  函数名称：ReadPhaseChangedEvent
  功    能：从载荷中解码阶段变化事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：阶段变化事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
PhaseChangedEvent ReadPhaseChangedEvent(BinaryReader& reader) {
  PhaseChangedEvent value;
  value.phase = ReadEnum(reader, BattlePhase::Defeat);
  value.round = reader.U32();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码选择请求事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的选择请求事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const ChoiceRequestedEvent& value) {
  Write(writer, value.choice);
}

/***************************************************************************
  函数名称：ReadChoiceRequestedEvent
  功    能：从载荷中解码选择请求事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：选择请求事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
ChoiceRequestedEvent ReadChoiceRequestedEvent(BinaryReader& reader) {
  ChoiceRequestedEvent value;
  value.choice = ReadChoiceView(reader);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码玩家死亡事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的玩家死亡事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const PlayerDiedEvent& value) {
  WriteId(writer, value.player);
}

/***************************************************************************
  函数名称：ReadPlayerDiedEvent
  功    能：从载荷中解码玩家死亡事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：玩家死亡事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
PlayerDiedEvent ReadPlayerDiedEvent(BinaryReader& reader) {
  PlayerDiedEvent value;
  value.player = ReadId<PlayerId>(reader);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码玩家复活事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的玩家复活事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const PlayerRevivedEvent& value) {
  WriteId(writer, value.player);
  writer.I32(value.hp);
  writer.I32(value.maxHp);
}

/***************************************************************************
  函数名称：ReadPlayerRevivedEvent
  功    能：从载荷中解码玩家复活事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：玩家复活事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
PlayerRevivedEvent ReadPlayerRevivedEvent(BinaryReader& reader) {
  PlayerRevivedEvent value;
  value.player = ReadId<PlayerId>(reader);
  value.hp = reader.I32();
  value.maxHp = reader.I32();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码战斗结束事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的战斗结束事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const BattleEndedEvent& value) {
  WriteEnum(writer, value.outcome);
}

/***************************************************************************
  函数名称：ReadBattleEndedEvent
  功    能：从载荷中解码战斗结束事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：战斗结束事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
BattleEndedEvent ReadBattleEndedEvent(BinaryReader& reader) {
  BattleEndedEvent value;
  value.outcome = ReadEnum(reader, BattleOutcome::Defeat);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码能量获得事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的能量获得事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const EnergyGainedEvent& value) {
  WriteId(writer, value.player);
  writer.I32(value.amount);
}

/***************************************************************************
  函数名称：ReadEnergyGainedEvent
  功    能：从载荷中解码能量获得事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：能量获得事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
EnergyGainedEvent ReadEnergyGainedEvent(BinaryReader& reader) {
  EnergyGainedEvent value;
  value.player = ReadId<PlayerId>(reader);
  value.amount = reader.I32();
  if (value.amount <= 0) reader.Fail();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码生命值治疗事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的生命值治疗事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const HpHealedEvent& value) {
  WriteId(writer, value.player);
  writer.I32(value.amount);
}

/***************************************************************************
  函数名称：ReadHpHealedEvent
  功    能：从载荷中解码生命值治疗事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：生命值治疗事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
HpHealedEvent ReadHpHealedEvent(BinaryReader& reader) {
  HpHealedEvent value;
  value.player = ReadId<PlayerId>(reader);
  value.amount = reader.I32();
  if (value.amount <= 0) reader.Fail();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码敌人阶段变化事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的敌人阶段变化事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const EnemyPhaseChangedEvent& value) {
  WriteId(writer, value.enemy);
  writer.U32(value.phase);
  writer.I32(value.hp);
  writer.I32(value.maxHp);
}
/***************************************************************************
  函数名称：ReadEnemyPhaseChangedEvent
  功    能：从载荷中解码敌人阶段变化事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：敌人阶段变化事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
EnemyPhaseChangedEvent ReadEnemyPhaseChangedEvent(BinaryReader& reader) {
  EnemyPhaseChangedEvent value;
  value.enemy = ReadId<EntityId>(reader);
  value.phase = reader.U32();
  value.hp = reader.I32();
  value.maxHp = reader.I32();
  if (value.phase != 2 || value.hp <= 0 || value.hp != value.maxHp)
    reader.Fail();
  return value;
}
/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码牌组条目。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的牌组条目。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const DeckEntry& value);
/***************************************************************************
  函数名称：ReadDeckEntry
  功    能：从载荷中解码牌组条目。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：对应的永久牌组条目。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
DeckEntry ReadDeckEntry(BinaryReader& reader);

/***************************************************************************
  函数名称：IsValidCardChangedEvent
  功    能：判断是否有效牌变化事件。
  输入参数：value：待编码的牌变化事件。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool IsValidCardChangedEvent(const CardChangedEvent& value) {
  if (value.zone != CardZone::Hand && value.zone != CardZone::Discard &&
      value.zone != CardZone::Exhaust) {
    return false;
  }
  if (value.kind == CardChangeKind::Acquired) {
    return !value.previous;
  }
  return value.kind == CardChangeKind::Transformed && value.previous &&
         (value.previous->definition != value.card.definition ||
          value.previous->upgraded != value.card.upgraded);
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码牌变化事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的牌变化事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const CardChangedEvent& value) {
  WriteId(writer, value.player);
  WriteEnum(writer, value.kind);
  Write(writer, value.card);
  WriteEnum(writer, value.zone);
  WriteOptional(writer, value.previous,
                [&](const DeckEntry& entry) { Write(writer, entry); });
}

/***************************************************************************
  函数名称：ReadCardChangedEvent
  功    能：从载荷中解码牌变化事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：牌变化事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
CardChangedEvent ReadCardChangedEvent(BinaryReader& reader) {
  CardChangedEvent value;
  value.player = ReadId<PlayerId>(reader);
  value.kind = ReadEnum(reader, CardChangeKind::Transformed);
  value.card = ReadCardView(reader);
  value.zone = ReadEnum(reader, CardZone::Exhaust);
  value.previous =
      ReadOptional<DeckEntry>(reader, [&]() { return ReadDeckEntry(reader); });
  if (!IsValidCardChangedEvent(value)) reader.Fail();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码私有牌变化事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的私有牌变化事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const PrivateCardChangeEvent& value) {
  WriteVector(writer, value.outcomes, [&](const HiddenCardChange& change) {
    WriteId(writer, change.player);
    WriteEnum(writer, change.kind);
    Write(writer, change.result);
  });
}

/***************************************************************************
  函数名称：ReadPrivateCardChangeEvent
  功    能：从载荷中解码私有牌变化事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：私有牌变化事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
PrivateCardChangeEvent ReadPrivateCardChangeEvent(BinaryReader& reader) {
  return {ReadVector<HiddenCardChange>(reader, [&]() {
    HiddenCardChange change;
    change.player = ReadId<PlayerId>(reader);
    change.kind = ReadEnum(reader, CardChangeKind::Transformed);
    change.result = ReadDeckEntry(reader);
    return change;
  })};
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码队友攻击协助事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的队友攻击协助事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const AllyAttackAssistEvent& value) {
  WriteId(writer, value.player);
  writer.I32(value.prevented);
  writer.I32(value.bonus);
}

/***************************************************************************
  函数名称：ReadAllyAttackAssistEvent
  功    能：从载荷中解码队友攻击协助事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：队友攻击协助事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
AllyAttackAssistEvent ReadAllyAttackAssistEvent(BinaryReader& reader) {
  AllyAttackAssistEvent value;
  value.player = ReadId<PlayerId>(reader);
  value.prevented = reader.I32();
  value.bonus = reader.I32();
  if (value.prevented < 0 || value.bonus < 0 ||
      (value.prevented == 0 && value.bonus == 0))
    reader.Fail();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码战斗事件。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的战斗事件。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const BattleEvent& value) {
  WriteId(writer, value.battle);
  writer.U64(value.version);
  writer.U64(value.sequence);
  std::visit(
      [&](const auto& event) {
        /***************************************************************************
          类型名称：T
          功    能：为T定义类型别名。
          说    明：对应 std::decay_t<decltype(event)>，用于通信协议中的T。
         ***************************************************************************/
        using T = std::decay_t<decltype(event)>;
        if constexpr (std::is_same_v<T, CardPlayedEvent>) {
          writer.U8(1);
        } else if constexpr (std::is_same_v<T, CardDrawnEvent>) {
          writer.U8(2);
        } else if constexpr (std::is_same_v<T, CardMovedEvent>) {
          writer.U8(3);
        } else if constexpr (std::is_same_v<T, PileReshuffledEvent>) {
          writer.U8(4);
        } else if constexpr (std::is_same_v<T, DamageAppliedEvent>) {
          writer.U8(5);
        } else if constexpr (std::is_same_v<T, StatusChangedEvent>) {
          writer.U8(6);
        } else if constexpr (std::is_same_v<T, EnemyIntentChangedEvent>) {
          writer.U8(7);
        } else if constexpr (std::is_same_v<T, EnemyDiedEvent>) {
          writer.U8(8);
        } else if constexpr (std::is_same_v<T, ReadyChangedEvent>) {
          writer.U8(9);
        } else if constexpr (std::is_same_v<T, PhaseChangedEvent>) {
          writer.U8(10);
        } else if constexpr (std::is_same_v<T, ChoiceRequestedEvent>) {
          writer.U8(11);
        } else if constexpr (std::is_same_v<T, PlayerDiedEvent>) {
          writer.U8(12);
        } else if constexpr (std::is_same_v<T, PlayerRevivedEvent>) {
          writer.U8(13);
        } else if constexpr (std::is_same_v<T, BattleEndedEvent>) {
          writer.U8(14);
        } else if constexpr (std::is_same_v<T, EnergyGainedEvent>) {
          writer.U8(15);
        } else if constexpr (std::is_same_v<T, HpHealedEvent>) {
          writer.U8(16);
        } else if constexpr (std::is_same_v<T, EnemyPhaseChangedEvent>) {
          writer.U8(17);
        } else if constexpr (std::is_same_v<T, CardChangedEvent>) {
          writer.U8(18);
        } else if constexpr (std::is_same_v<T, PrivateCardChangeEvent>) {
          writer.U8(19);
        } else if constexpr (std::is_same_v<T, AllyAttackAssistEvent>) {
          writer.U8(20);
        }
        Write(writer, event);
      },
      value.data);
}

/***************************************************************************
  函数名称：ReadBattleEvent
  功    能：从载荷中解码战斗事件。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：战斗事件。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
BattleEvent ReadBattleEvent(BinaryReader& reader) {
  BattleEvent value;
  value.battle = ReadId<BattleId>(reader);
  value.version = reader.U64();
  value.sequence = reader.U64();
  const std::uint8_t tag = reader.U8();
  switch (tag) {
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

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码战斗帧。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的战斗帧。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const BattleFrame& value) {
  Write(writer, value.snapshot);
  WriteVector(writer, value.events,
              [&](const BattleEvent& event) { Write(writer, event); });
}

/***************************************************************************
  函数名称：ReadBattleFrame
  功    能：从载荷中解码战斗帧。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：战斗帧。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
BattleFrame ReadBattleFrame(BinaryReader& reader) {
  BattleFrame value;
  value.snapshot = ReadBattleSnapshot(reader);
  value.events = ReadVector<BattleEvent>(
      reader, [&]() { return ReadBattleEvent(reader); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码牌组条目。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的牌组条目。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const DeckEntry& value) {
  WriteId(writer, value.definition);
  writer.Bool(value.upgraded);
}

/***************************************************************************
  函数名称：ReadDeckEntry
  功    能：从载荷中解码牌组条目。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：对应的永久牌组条目。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
DeckEntry ReadDeckEntry(BinaryReader& reader) {
  DeckEntry value;
  value.definition = ReadId<CardDefinitionId>(reader);
  value.upgraded = reader.Bool();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码执行玩家状态。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的执行玩家状态。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const RunPlayerState& value) {
  WriteId(writer, value.player);
  WriteId(writer, value.character);
  writer.I32(value.hp);
  writer.I32(value.maxHp);
  WriteVector(writer, value.permanentDeck,
              [&](const DeckEntry& entry) { Write(writer, entry); });
  WriteVector(writer, value.relics,
              [&](RelicDefinitionId relic) { WriteId(writer, relic); });
}

/***************************************************************************
  函数名称：ReadRunPlayerState
  功    能：从载荷中解码执行玩家状态。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：执行玩家状态。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
RunPlayerState ReadRunPlayerState(BinaryReader& reader) {
  RunPlayerState value;
  value.player = ReadId<PlayerId>(reader);
  value.character = ReadId<CharacterDefinitionId>(reader);
  value.hp = reader.I32();
  value.maxHp = reader.I32();
  value.permanentDeck =
      ReadVector<DeckEntry>(reader, [&]() { return ReadDeckEntry(reader); });
  value.relics = ReadVector<RelicDefinitionId>(
      reader, [&]() { return ReadId<RelicDefinitionId>(reader); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码游戏状态。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的游戏状态。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const GameState& value) {
  WriteId(writer, value.run);
  WriteVector(writer, value.players,
              [&](const RunPlayerState& player) { Write(writer, player); });
  WriteVector(writer, value.completedRooms,
              [&](AdventureRoomId room) { WriteId(writer, room); });
  writer.Bool(value.defeated);
}

/***************************************************************************
  函数名称：ReadGameState
  功    能：从载荷中解码游戏状态。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：游戏状态。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
GameState ReadGameState(BinaryReader& reader) {
  GameState value;
  value.run = ReadId<RunId>(reader);
  value.players = ReadVector<RunPlayerState>(
      reader, [&]() { return ReadRunPlayerState(reader); });
  value.completedRooms = ReadVector<AdventureRoomId>(
      reader, [&]() { return ReadId<AdventureRoomId>(reader); });
  value.defeated = reader.Bool();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码房间条目。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的房间条目。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const RoomEntry& value) {
  WriteId(writer, value.room);
  writer.U64(value.battleSeed);
  WriteVector(writer, value.encounter,
              [&](EnemyDefinitionId enemy) { WriteId(writer, enemy); });
}

/***************************************************************************
  函数名称：ReadRoomEntry
  功    能：从载荷中解码房间条目。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：房间条目。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
RoomEntry ReadRoomEntry(BinaryReader& reader) {
  RoomEntry value;
  value.room = ReadId<AdventureRoomId>(reader);
  value.battleSeed = reader.U64();
  value.encounter = ReadVector<EnemyDefinitionId>(
      reader, [&]() { return ReadId<EnemyDefinitionId>(reader); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码房间检查点。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的房间检查点。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const RoomCheckpoint& value) {
  Write(writer, value.beforeRoom);
  Write(writer, value.entry);
}

/***************************************************************************
  函数名称：ReadRoomCheckpoint
  功    能：从载荷中解码房间检查点。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：房间检查点。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
RoomCheckpoint ReadRoomCheckpoint(BinaryReader& reader) {
  RoomCheckpoint value;
  value.beforeRoom = ReadGameState(reader);
  value.entry = ReadRoomEntry(reader);
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码入场配置。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的入场配置。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const BattleSetup& value) {
  WriteId(writer, value.battle);
  writer.U64(value.seed);
  WriteVector(writer, value.players,
              [&](const PlayerSetup& player) { Write(writer, player); });
  WriteVector(writer, value.encounter,
              [&](EnemyDefinitionId enemy) { WriteId(writer, enemy); });
}

/***************************************************************************
  函数名称：ReadBattleSetup
  功    能：从载荷中解码入场配置。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：入场配置。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
BattleSetup ReadBattleSetup(BinaryReader& reader) {
  BattleSetup value;
  value.battle = ReadId<BattleId>(reader);
  value.seed = reader.U64();
  value.players = ReadVector<PlayerSetup>(
      reader, [&]() { return ReadRunPlayerState(reader); });
  value.encounter = ReadVector<EnemyDefinitionId>(
      reader, [&]() { return ReadId<EnemyDefinitionId>(reader); });
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码战斗地图视图。
  输入参数：writer：用于追加编码结果的写入器；map：当前章节地图。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const BattleMapView& map) {
  writer.U8(map.stage);
  writer.U16(map.current);
  writer.U16(static_cast<std::uint16_t>(map.nodes.size()));
  for (const BattleMapNode& node : map.nodes) {
    writer.U8(node.floor);
    writer.U8(node.column);
    WriteEnum(writer, node.type);
    writer.Bool(node.visited);
    writer.U16(static_cast<std::uint16_t>(node.next.size()));
    for (const std::uint16_t target : node.next) {
      writer.U16(target);
    }
  }
}

/***************************************************************************
  函数名称：ReadBattleMapView
  功    能：从载荷中解码战斗地图视图。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：战斗地图视图。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
BattleMapView ReadBattleMapView(BinaryReader& reader) {
  BattleMapView map;
  map.stage = reader.U8();
  map.current = reader.U16();
  const std::uint16_t count = reader.U16();
  constexpr std::size_t kMinNodeBytes = 6;
  if (!reader.Ok() || count > kMaxBattleMapNodes || map.current >= count ||
      count > reader.Remaining() / kMinNodeBytes) {
    reader.Fail();
    return {};
  }
  map.nodes.reserve(count);
  for (std::uint16_t i = 0; i < count; ++i) {
    BattleMapNode& node = map.nodes.emplace_back();
    node.floor = reader.U8();
    node.column = reader.U8();
    node.type = ReadEnum(reader, RoomType::Dragon);
    node.visited = reader.Bool();
    const std::uint16_t nextCount = reader.U16();
    if (!reader.Ok() || nextCount >= count ||
        nextCount > reader.Remaining() / sizeof(std::uint16_t)) {
      reader.Fail();
      return {};
    }
    node.next.reserve(nextCount);
    for (std::uint16_t j = 0; j < nextCount; ++j) {
      node.next.push_back(reader.U16());
    }
  }
  if (!IsValidBattleMap(map)) {
    reader.Fail();
  }
  return map;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码房间玩家。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的房间玩家。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const RoomPlayer& value) {
  WriteId(writer, value.player);
  writer.String(value.displayName);
  writer.Bool(value.ready);
  writer.Bool(value.isHost);
  writer.Bool(value.connected);
}

/***************************************************************************
  函数名称：ReadRoomPlayer
  功    能：从载荷中解码房间玩家。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：房间玩家。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
RoomPlayer ReadRoomPlayer(BinaryReader& reader) {
  RoomPlayer value;
  value.player = ReadId<PlayerId>(reader);
  value.displayName = reader.String();
  value.ready = reader.Bool();
  value.isHost = reader.Bool();
  value.connected = reader.Bool();
  return value;
}

/***************************************************************************
  函数名称：Write
  功    能：按协议字段顺序编码房间状态。
  输入参数：writer：用于追加编码结果的写入器；value：待编码的房间状态。
  返 回 值：无。
  说    明：将编码结果追加到 writer，读取端须采用相同的字段次序。
 ***************************************************************************/
void Write(BinaryWriter& writer, const RoomState& value) {
  writer.U64(value.room);
  WriteEnum(writer, value.phase);
  WriteVector(writer, value.players,
              [&](const RoomPlayer& player) { Write(writer, player); });
  WriteOptional(writer, value.battle,
                [&](BattleId battle) { WriteId(writer, battle); });
}

/***************************************************************************
  函数名称：ReadRoomState
  功    能：从载荷中解码房间状态。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：房间状态。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
RoomState ReadRoomState(BinaryReader& reader) {
  RoomState value;
  value.room = reader.U64();
  value.phase = ReadEnum(reader, RoomPhase::Closed);
  value.players =
      ReadVector<RoomPlayer>(reader, [&]() { return ReadRoomPlayer(reader); });
  value.battle = ReadOptional<BattleId>(
      reader, [&]() { return ReadId<BattleId>(reader); });
  return value;
}

/***************************************************************************
  函数名称：TypeOf
  功    能：取得类型的。
  输入参数：message：错误提示或待处理的消息。
  返 回 值：类型的。
  说    明：以 static_cast<std::uint16_t>(message.index()) + 1u 为依据。
 ***************************************************************************/
std::uint16_t TypeOf(const Message& message) {
  return static_cast<std::uint16_t>(message.index()) + 1u;
}

/***************************************************************************
  函数名称：WritePayload
  功    能：写入载荷。
  输入参数：writer：用于追加编码结果的写入器；message：错误提示或待处理的消息。
  返 回 值：无。
  说    明：用于通信协议中的编解码联机消息并从 TCP 字节流中提取完整帧。
 ***************************************************************************/
void WritePayload(BinaryWriter& writer, const Message& message) {
  std::visit(
      [&](const auto& value) {
        /***************************************************************************
          类型名称：T
          功    能：为T定义类型别名。
          说    明：对应 std::decay_t<decltype(value)>，用于通信协议中的T。
         ***************************************************************************/
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, JoinRoomRequest>) {
          writer.U64(value.room);
          writer.Bool(value.hasRoom);
          writer.String(value.displayName);
          writer.String(value.credential);
        } else if constexpr (std::is_same_v<T, JoinRoomResponse>) {
          writer.Bool(value.accepted);
          WriteEnum(writer, value.reason);
          Write(writer, value.state);
          WriteId(writer, value.player);
          WriteId(writer, value.runId);
          writer.String(value.issuedCredential);
          writer.Bool(value.resumed);
        } else if constexpr (std::is_same_v<T, RoomStateUpdate>) {
          Write(writer, value.state);
        } else if constexpr (std::is_same_v<T, ReadyRequest>) {
          writer.Bool(value.ready);
        } else if constexpr (std::is_same_v<T, StartBattleMessage>) {
          Write(writer, value.setup);
          WriteOptional(writer, value.map,
                        [&](const BattleMapView& map) { Write(writer, map); });
        } else if constexpr (std::is_same_v<T, CommandEnvelopeMessage>) {
          Write(writer, value.envelope);
        } else if constexpr (std::is_same_v<T, CommandResultMessage>) {
          WriteId(writer, value.routedTo);
          Write(writer, value.result);
        } else if constexpr (std::is_same_v<T, BattleFrameMessage>) {
          Write(writer, value.frame);
        } else if constexpr (std::is_same_v<T, SnapshotRequestMessage>) {
          WriteId(writer, value.battle);
        } else if constexpr (std::is_same_v<T, SnapshotResponseMessage>) {
          Write(writer, value.snapshot);
        } else if constexpr (std::is_same_v<T, BattleStoppedMessage>) {
          WriteId(writer, value.battle);
          WriteEnum(writer, value.reason);
        } else if constexpr (std::is_same_v<T, PingMessage>) {
          writer.U64(value.nonce);
        } else if constexpr (std::is_same_v<T, PongMessage>) {
          writer.U64(value.nonce);
        } else if constexpr (std::is_same_v<T, ProtocolErrorMessage>) {
          writer.U16(value.code);
          writer.String(value.detail);
        } else if constexpr (std::is_same_v<T, AdventureActionMessage>) {
          writer.U64(value.request);
          writer.U32(static_cast<std::uint32_t>(value.payload.size()));
          writer.Raw(value.payload.data(), value.payload.size());
        } else if constexpr (std::is_same_v<T, AdventureStateMessage>) {
          writer.U64(value.revision);
          writer.U32(static_cast<std::uint32_t>(value.payload.size()));
          writer.Raw(value.payload.data(), value.payload.size());
        } else if constexpr (std::is_same_v<T, LeaveRoomRequest>) {
          WriteEnum(writer, value.reason);
        } else if constexpr (std::is_same_v<T, LeaveRoomAck>) {
          writer.Bool(value.accepted);
        } else if constexpr (std::is_same_v<T, RoomPausedNotice>) {
          WriteEnum(writer, value.reason);
          writer.U64(value.room);
          WriteId(writer, value.runId);
        }
      },
      message);
}

/***************************************************************************
  函数名称：ReadInto
  功    能：从载荷中解码void。
  输入参数：reader：从当前游标读取字节的读取器；out：接收协议消息的输出位置，通过引用传入；readFn：读取函数。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
template <typename T>
bool ReadInto(BinaryReader& reader, Message& out,
              void (*readFn)(BinaryReader&, T&)) {
  T value;
  readFn(reader, value);
  if (!reader.Ok() || reader.Remaining() != 0) {
    return false;
  }
  out = std::move(value);
  return true;
}

/***************************************************************************
  函数名称：ReadJoinRoomRequest
  功    能：从载荷中解码加入房间请求。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的加入房间请求，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadJoinRoomRequest(BinaryReader& reader, JoinRoomRequest& value) {
  value.room = reader.U64();
  value.hasRoom = reader.Bool();
  value.displayName = reader.String();
  value.credential = reader.String();
}

/***************************************************************************
  函数名称：ReadJoinRoomResponse
  功    能：从载荷中解码加入房间响应。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的加入房间响应，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadJoinRoomResponse(BinaryReader& reader, JoinRoomResponse& value) {
  value.accepted = reader.Bool();
  value.reason = ReadEnum(reader, JoinRejectReason::RoomCompleted);
  value.state = ReadRoomState(reader);
  value.player = ReadId<PlayerId>(reader);
  value.runId = ReadId<RunId>(reader);
  value.issuedCredential = reader.String();
  value.resumed = reader.Bool();
}

/***************************************************************************
  函数名称：ReadLeaveRoomRequest
  功    能：从载荷中解码离开房间请求。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的离开房间请求，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadLeaveRoomRequest(BinaryReader& reader, LeaveRoomRequest& value) {
  value.reason = ReadEnum(reader, LeaveRoomReason::SavedAndQuit);
}

/***************************************************************************
  函数名称：ReadLeaveRoomAck
  功    能：从载荷中解码离开房间确认。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的离开房间确认，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadLeaveRoomAck(BinaryReader& reader, LeaveRoomAck& value) {
  value.accepted = reader.Bool();
}

/***************************************************************************
  函数名称：ReadRoomPausedNotice
  功    能：从载荷中解码房间已暂停提示。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的房间已暂停提示，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadRoomPausedNotice(BinaryReader& reader, RoomPausedNotice& value) {
  value.reason = ReadEnum(reader, RoomPauseReason::HostSavedAndQuit);
  value.room = reader.U64();
  value.runId = ReadId<RunId>(reader);
}

/***************************************************************************
  函数名称：ReadRoomStateUpdate
  功    能：从载荷中解码房间状态更新。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的房间状态更新，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadRoomStateUpdate(BinaryReader& reader, RoomStateUpdate& value) {
  value.state = ReadRoomState(reader);
}

/***************************************************************************
  函数名称：ReadReadyRequest
  功    能：从载荷中解码准备状态请求。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的准备状态请求，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadReadyRequest(BinaryReader& reader, ReadyRequest& value) {
  value.ready = reader.Bool();
}

/***************************************************************************
  函数名称：ReadStartBattleMessage
  功    能：从载荷中解码开始战斗消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的开始战斗消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadStartBattleMessage(BinaryReader& reader, StartBattleMessage& value) {
  value.setup = ReadBattleSetup(reader);
  value.map = ReadOptional<BattleMapView>(
      reader, [&]() { return ReadBattleMapView(reader); });
}

/***************************************************************************
  函数名称：ReadCommandEnvelopeMessage
  功    能：从载荷中解码命令命令封装消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的命令命令封装消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadCommandEnvelopeMessage(BinaryReader& reader,
                                CommandEnvelopeMessage& value) {
  value.envelope = ReadCommandEnvelope(reader);
}

/***************************************************************************
  函数名称：ReadCommandResultMessage
  功    能：从载荷中解码命令结果消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的命令结果消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadCommandResultMessage(BinaryReader& reader,
                              CommandResultMessage& value) {
  value.routedTo = ReadId<PlayerId>(reader);
  value.result = ReadCommandResult(reader);
}

/***************************************************************************
  函数名称：ReadBattleFrameMessage
  功    能：从载荷中解码战斗状态帧消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的战斗状态帧消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadBattleFrameMessage(BinaryReader& reader, BattleFrameMessage& value) {
  value.frame = ReadBattleFrame(reader);
}

/***************************************************************************
  函数名称：ReadSnapshotRequestMessage
  功    能：从载荷中解码快照请求消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的快照请求消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadSnapshotRequestMessage(BinaryReader& reader,
                                SnapshotRequestMessage& value) {
  value.battle = ReadId<BattleId>(reader);
}

/***************************************************************************
  函数名称：ReadSnapshotResponseMessage
  功    能：从载荷中解码快照响应消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的快照响应消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadSnapshotResponseMessage(BinaryReader& reader,
                                 SnapshotResponseMessage& value) {
  value.snapshot = ReadBattleSnapshot(reader);
}

/***************************************************************************
  函数名称：ReadBattleStoppedMessage
  功    能：从载荷中解码战斗已停止消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的战斗已停止消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadBattleStoppedMessage(BinaryReader& reader,
                              BattleStoppedMessage& value) {
  value.battle = ReadId<BattleId>(reader);
  value.reason = ReadEnum(reader, BattleStopReason::InternalFault);
}

/***************************************************************************
  函数名称：ReadPingMessage
  功    能：从载荷中解码探测请求消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的探测请求消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadPingMessage(BinaryReader& reader, PingMessage& value) {
  value.nonce = reader.U64();
}

/***************************************************************************
  函数名称：ReadPongMessage
  功    能：从载荷中解码探测响应消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的探测响应消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadPongMessage(BinaryReader& reader, PongMessage& value) {
  value.nonce = reader.U64();
}

/***************************************************************************
  函数名称：ReadProtocolErrorMessage
  功    能：从载荷中解码协议错误消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的协议错误消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadProtocolErrorMessage(BinaryReader& reader,
                              ProtocolErrorMessage& value) {
  value.code = reader.U16();
  value.detail = reader.String();
}

/***************************************************************************
  函数名称：ReadAdventureActionMessage
  功    能：从载荷中解码冒险行为消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的冒险行为消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadAdventureActionMessage(BinaryReader& reader,
                                AdventureActionMessage& value) {
  value.request = reader.U64();
  value.payload = reader.Bytes(kMaxPayloadBytes);
}

/***************************************************************************
  函数名称：ReadAdventureStateMessage
  功    能：从载荷中解码冒险状态消息。
  输入参数：reader：从当前游标读取字节的读取器；value：接收解码结果的冒险状态消息，通过引用传入。
  返 回 值：无。
  说    明：按写入顺序读取字段，调用方通过 reader.Ok() 检查解码状态。
 ***************************************************************************/
void ReadAdventureStateMessage(BinaryReader& reader,
                               AdventureStateMessage& value) {
  value.revision = reader.U64();
  value.payload = reader.Bytes(kMaxPayloadBytes);
}

}  // namespace

/***************************************************************************
  函数名称：IsValidBattleMap
  功    能：判断是否有效战斗地图。
  输入参数：map：当前章节地图。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool IsValidBattleMap(const BattleMapView& map) {
  const std::size_t count = map.nodes.size();
  if (map.stage == 0 || count > kMaxBattleMapNodes || map.current >= count ||
      !map.nodes[map.current].visited) {
    return false;
  }
  for (const BattleMapNode& node : map.nodes) {
    if (node.floor == 0 || node.column == 0 || node.type > RoomType::Dragon ||
        node.next.size() >= count) {
      return false;
    }
    bool seen[kMaxBattleMapNodes]{};
    for (const std::uint16_t target : node.next) {
      if (target >= count || seen[target] ||
          map.nodes[target].floor != node.floor + 1) {
        return false;
      }
      seen[target] = true;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：EncodePayload
  功    能：校验消息内容并编码载荷。
  输入参数：message：错误提示或待处理的消息；typeOut：用于接收消息类型的可选指针。
  返 回 值：消息载荷，校验未通过时为空。
  说    明：成功时通过非空 typeOut 写入消息类型，帧头由外层编码。
 ***************************************************************************/
std::vector<std::uint8_t> EncodePayload(const Message& message,
                                        std::uint16_t* typeOut) {
  if (const auto* start = std::get_if<StartBattleMessage>(&message);
      start && start->map && !IsValidBattleMap(*start->map)) {
    return {};
  }
  if (const auto* envelope = std::get_if<CommandEnvelopeMessage>(&message)) {
    const auto* potion =
        std::get_if<UsePotionCommand>(&envelope->envelope.command);
    if (potion && !potion->slot.has_value()) {
      return {};
    }
  }
  if (const auto* frame = std::get_if<BattleFrameMessage>(&message)) {
    for (const auto& event : frame->frame.events) {
      const auto* changed = std::get_if<CardChangedEvent>(&event.data);
      if (changed && !IsValidCardChangedEvent(*changed)) return {};
    }
  }
  BinaryWriter writer;
  WritePayload(writer, message);
  if (typeOut != nullptr) {
    *typeOut = TypeOf(message);
  }
  return writer.Take();
}

/***************************************************************************
  函数名称：EncodeMessage
  功    能：编码可发送的完整消息帧。
  输入参数：message：错误提示或待处理的消息。
  返 回 值：帧头和载荷组成的字节序列，编码失败时为空。
  说    明：依次写入魔数、协议版本、消息类型及载荷长度。
 ***************************************************************************/
std::vector<std::uint8_t> EncodeMessage(const Message& message) {
  std::uint16_t type = 0;
  const std::vector<std::uint8_t> payload = EncodePayload(message, &type);
  if (type == 0) {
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

/***************************************************************************
  函数名称：DecodeMessage
  功    能：根据消息类型分派载荷解码函数。
  输入参数：type：消息类型编号；payload：待传输的消息内容；size：输入数据的字节数；
            out：接收协议消息的输出位置，通过引用传入。
  返 回 值：解码状态，成功时通过 out 提供消息。
  说    明：按类型选择对应的读取入口，调用方根据状态决定是否使用输出。
 ***************************************************************************/
DecodeStatus DecodeMessage(std::uint16_t type, const std::uint8_t* payload,
                           std::size_t size, Message& out) {
  BinaryReader reader(payload, size);
  bool ok = false;
  switch (static_cast<MessageType>(type)) {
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

/***************************************************************************
  函数名称：FrameDecoder::Append
  功    能：将新到达的字节追加到缓冲区。
  输入参数：data：输入字节缓冲区的起始地址；size：输入数据的字节数。
  返 回 值：无。
  说    明：保留已接收的半包，下一次 Next 继续解析。
 ***************************************************************************/
void FrameDecoder::Append(const std::uint8_t* data, std::size_t size) {
  if (size == 0) {
    return;
  }
  buffer_.insert(buffer_.end(), data, data + size);
}

/***************************************************************************
  函数名称：FrameDecoder::Compact
  功    能：回收已经消费的帧数据。
  输入参数：无。
  返 回 值：无。
  说    明：保留尚未处理的字节并调整消费位置。
 ***************************************************************************/
void FrameDecoder::Compact() {
  if (head_ == 0) {
    return;
  }
  if (head_ >= buffer_.size()) {
    buffer_.clear();
    head_ = 0;
    return;
  }
  buffer_.erase(buffer_.begin(),
                buffer_.begin() + static_cast<std::ptrdiff_t>(head_));
  head_ = 0;
}

/***************************************************************************
  函数名称：FrameDecoder::Reset
  功    能：清除解帧状态。
  输入参数：无。
  返 回 值：无。
  说    明：重置缓冲区、消费位置和错误标记。
 ***************************************************************************/
void FrameDecoder::Reset() {
  buffer_.clear();
  head_ = 0;
  fatalStatus_ = FrameStatus::Ok;
}

/***************************************************************************
  函数名称：FrameDecoder::BufferedBytes
  功    能：查询尚未消费的字节数。
  输入参数：无。
  返 回 值：缓冲区总长度减去消费位置。
  说    明：包含未完成帧的字节。
 ***************************************************************************/
std::size_t FrameDecoder::BufferedBytes() const {
  return buffer_.size() - head_;
}

/***************************************************************************
  函数名称：FrameDecoder::Next
  功    能：从缓冲区读取一帧。
  输入参数：header：接收帧头的输出指针；payload：接收完整帧载荷的输出指针。
  返 回 值：Ok 表示取出完整帧，NeedMore 表示字节不足，其余状态表示帧错误。
  说    明：校验帧头后再读取载荷，只有完整帧才移动消费位置。
 ***************************************************************************/
FrameStatus FrameDecoder::Next(FrameHeader* header,
                               std::vector<std::uint8_t>* payload) {
  if (fatalStatus_ != FrameStatus::Ok) {
    return fatalStatus_;
  }
  const std::size_t available = buffer_.size() - head_;
  if (available < kFrameHeaderBytes) {
    return FrameStatus::NeedMore;
  }
  const std::uint8_t* frame = buffer_.data() + head_;
  for (std::size_t i = 0; i < 4; ++i) {
    if (frame[i] != kMagic[i]) {
      fatalStatus_ = FrameStatus::InvalidMagic;
      return fatalStatus_;
    }
  }
  const std::uint16_t version =
      static_cast<std::uint16_t>(frame[4]) |
      static_cast<std::uint16_t>(static_cast<std::uint16_t>(frame[5]) << 8);
  if (version != kProtocolVersion) {
    fatalStatus_ = FrameStatus::UnsupportedVersion;
    return fatalStatus_;
  }
  const std::uint16_t type =
      static_cast<std::uint16_t>(frame[6]) |
      static_cast<std::uint16_t>(static_cast<std::uint16_t>(frame[7]) << 8);
  if (type < static_cast<std::uint16_t>(MessageType::JoinRoomRequest) ||
      type > static_cast<std::uint16_t>(MessageType::RoomPausedNotice)) {
    fatalStatus_ = FrameStatus::UnknownMessage;
    return fatalStatus_;
  }
  const std::uint32_t length = static_cast<std::uint32_t>(frame[8]) |
                               (static_cast<std::uint32_t>(frame[9]) << 8) |
                               (static_cast<std::uint32_t>(frame[10]) << 16) |
                               (static_cast<std::uint32_t>(frame[11]) << 24);
  if (length > kMaxPayloadBytes) {
    fatalStatus_ = FrameStatus::PayloadTooLarge;
    return fatalStatus_;
  }
  if (available < kFrameHeaderBytes + length) {
    return FrameStatus::NeedMore;
  }
  if (header != nullptr) {
    header->version = version;
    header->type = type;
    header->payloadLength = length;
  }
  if (payload != nullptr) {
    payload->assign(frame + kFrameHeaderBytes,
                    frame + kFrameHeaderBytes + length);
  }
  head_ += kFrameHeaderBytes + length;
  Compact();
  return FrameStatus::Ok;
}

}  // namespace cts::protocol
