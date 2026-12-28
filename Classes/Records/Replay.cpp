/***************************************************************************
  文件名称：Replay.cpp
  功    能：实现记录、存储和读取战斗回放。
  调用关系：录制器接收战斗更新，后台写入队列负责落盘，读取入口校验记录。
  说    明：专用目录按容量和条目数限制写入，退出时可等待队列清空。
 ***************************************************************************/
#include "Records/Replay.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <iterator>
#include <mutex>
#include <random>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "Content/CardCatalog.h"
#include "Content/Characters.h"
#include "Content/Potions/PotionCatalog.h"
#include "Integration/EnemyDisplayInfo.h"
#include "Network/ProtocolConversions.h"
#include "Protocol/BinaryReader.h"
#include "Protocol/BinaryWriter.h"
#include "Protocol/Codec.h"

namespace cts::records {
namespace {
namespace fs = std::filesystem;
namespace net = cts::network;
namespace wire = cts::protocol;
/***************************************************************************
  类型名称：Bytes
  功    能：为字节定义类型别名。
  说    明：对应 std::vector<std::uint8_t>，用于战报与回放中的字节。
 ***************************************************************************/
using Bytes = std::vector<std::uint8_t>;

// 文件按小端序保存：8 字节标识、格式和负载编码（各 u16）、正文长度（u32）、身份与元数据、结束原因（仅 v3，u8）、帧数（u32）、各步数据及覆盖前文的 CRC-32（u32）。每步记录操作文本、操作标记（v2/v3）、手牌数和带长度的 BattleFrame。只有战斗帧负载采用网络编码。
constexpr std::uint8_t kMagic[] = {'C', 'T', 'S', 'R', 'E', 'P', 'L', 'Y'};
constexpr std::uint16_t kLegacyFormat = 1, kFileFormat = 2,
                        kAbandonedFormat = 3;
constexpr std::uint8_t kAbandonedReason = 1;
constexpr std::uint16_t kPayloadCodec = 25;
constexpr std::uint16_t kFrameType =
    static_cast<std::uint16_t>(wire::MessageType::BattleFrame);
constexpr std::size_t kHeaderBytes = 16, kCrcBytes = 4;
constexpr std::size_t kBattleBytes = 64u * 1024u * 1024u;
constexpr std::size_t kFrameBytes = 1344u * 1024u;
constexpr std::size_t kFrames = 16384, kEventsPerFrame = 8192, kEvents = 262144;
constexpr std::size_t kMaxEnemies = 64;
constexpr std::size_t kMaxHand = 1024;
constexpr std::string_view kExtension = ".ctsreplay";
constexpr std::string_view kTemporaryExtension = ".tmp";
constexpr auto kViewer = wire::kHostPlayer;

/***************************************************************************
  函数名称：Hex
  功    能：取得十六进制。
  输入参数：value：待处理的值。
  返 回 值：十六进制对应的文本。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
std::string Hex(std::uint64_t value) {
  constexpr char digits[] = "0123456789abcdef";
  std::string result(16, '0');
  for (std::size_t i = result.size(); i != 0; value >>= 4)
    result[--i] = digits[value & 15];
  return result;
}

/***************************************************************************
  函数名称：ValidRunId
  功    能：检查冒险编号是否合法。
  输入参数：value：待处理的值。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
bool ValidRunId(std::string_view value) {
  // 局号使用小写十六进制。其他键限制为安全的小写 ASCII，避免大小写冲突，禁止当作路径解析。
  return !value.empty() && value.size() <= 64 &&
         std::all_of(value.begin(), value.end(), [](char c) {
           return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                  c == '-' || c == '_';
         });
}

/***************************************************************************
  函数名称：ReplayPath
  功    能：取得回放路径。
  输入参数：root：本轮执行的根行为；runId：本局冒险编号；battle：战斗场次；attempt：本场战斗的尝试编号。
  返 回 值：fs路径。
  说    明：处理过程中调用 Hex。
 ***************************************************************************/
fs::path ReplayPath(const fs::path& root, const std::string& runId,
                    wire::BattleId battle, std::uint64_t attempt) {
  return root / ("r-" + runId + "-b" + Hex(static_cast<std::uint64_t>(battle)) +
                 "-a" + Hex(attempt) + std::string(kExtension));
}

/***************************************************************************
  函数名称：NewAttempt
  功    能：取得新建尝试。
  输入参数：无。
  返 回 值：新建尝试。
  说    明：处理过程中调用 next.fetch_add。
 ***************************************************************************/
std::uint64_t NewAttempt() {
  static std::atomic<std::uint64_t> next{[] {
    std::random_device random;
    std::uniform_int_distribution<std::uint64_t> distribution;
    return distribution(random) ^
           static_cast<std::uint64_t>(
               std::chrono::steady_clock::now().time_since_epoch().count());
  }()};
  auto result = next.fetch_add(1, std::memory_order_relaxed);
  if (result == 0) result = next.fetch_add(1, std::memory_order_relaxed);
  return result;
}

/***************************************************************************
  函数名称：MakeCrcTable
  功    能：构造校验值表。
  输入参数：无。
  返 回 值：自动。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
constexpr auto MakeCrcTable() {
  std::array<std::uint32_t, 256> table{};
  for (std::uint32_t i = 0; i < table.size(); ++i) {
    auto value = i;
    for (int bit = 0; bit < 8; ++bit)
      value = (value >> 1) ^ ((value & 1) ? 0xedb88320u : 0);
    table[i] = value;
  }
  return table;
}

/***************************************************************************
  函数名称：UpdateCrc
  功    能：更新校验值。
  输入参数：crc：校验值；bytes：待处理的字节序列；size：输入数据的字节数。
  返 回 值：更新校验值。
  说    明：处理过程中调用 MakeCrcTable。
 ***************************************************************************/
std::uint32_t UpdateCrc(std::uint32_t crc, const std::uint8_t* bytes,
                        std::size_t size) {
  static constexpr auto table = MakeCrcTable();
  for (std::size_t i = 0; i < size; ++i)
    crc = (crc >> 8) ^ table[(crc ^ bytes[i]) & 0xff];
  return crc;
}

/***************************************************************************
  函数名称：ValidText
  功    能：检查文本是否合法。
  输入参数：text：待处理的文本；required：是否标志参数，默认为 true。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool ValidText(std::string_view text, bool required = true) {
  if ((required && text.empty()) || text.size() > wire::kMaxStringBytes)
    return false;
  // 文件或自定义版本中的展示文本只接受合法 UTF-8，排除空字符和控制字符。
  for (std::size_t i = 0; i < text.size();) {
    const auto lead = static_cast<unsigned char>(text[i++]);
    if (lead < 0x80) {
      if (lead < 0x20 || lead == 0x7f) return false;
      continue;
    }
    unsigned count = 0, value = 0, minimum = 0;
    if (lead >= 0xc2 && lead <= 0xdf) {
      count = 1;
      value = lead & 0x1f;
      minimum = 0x80;
    } else if (lead >= 0xe0 && lead <= 0xef) {
      count = 2;
      value = lead & 0x0f;
      minimum = 0x800;
    } else if (lead >= 0xf0 && lead <= 0xf4) {
      count = 3;
      value = lead & 0x07;
      minimum = 0x10000;
    } else
      return false;
    if (count > text.size() - i) return false;
    for (unsigned j = 0; j < count; ++j) {
      const auto next = static_cast<unsigned char>(text[i++]);
      if ((next & 0xc0) != 0x80) return false;
      value = (value << 6) | (next & 0x3f);
    }
    if (value < minimum || (value >= 0x80 && value <= 0x9f) ||
        (value >= 0xd800 && value <= 0xdfff) || value > 0x10ffff)
      return false;
  }
  return true;
}

/***************************************************************************
  函数名称：ValidMetadata
  功    能：检查元数据是否合法。
  输入参数：record：待处理的记录。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 ValidRunId、ValidText。
 ***************************************************************************/
bool ValidMetadata(const ReplayRecord& record) {
  if (!ValidRunId(record.runId) || record.battle == wire::BattleId{} ||
      record.attempt == 0 || record.stage < 0 || record.stage > 4 ||
      record.floor < 0 || record.floor > 128 ||
      record.room < content::RoomType::Monster ||
      record.room > content::RoomType::Dragon ||
      !ValidText(record.gameVersion) || !ValidText(record.contentVersion) ||
      record.viewer != kViewer || record.seats.empty() ||
      record.seats.size() > 2 || record.enemies.empty() ||
      record.enemies.size() > kMaxEnemies)
    return false;
  bool host = false, guest = false;
  for (const auto& seat : record.seats) {
    if (seat.player == kViewer && !host)
      host = true;
    else if (seat.player == wire::kGuestPlayer && !guest)
      guest = true;
    else
      return false;
    if (seat.character == 0 || !ValidText(seat.name)) return false;
  }
  // 核心在初始化时确定全部遭遇位置，包括尚未激活的随从。
  for (std::size_t i = 0; i < record.enemies.size(); ++i) {
    const auto& enemy = record.enemies[i];
    if (enemy.entity != wire::EntityId{record.seats.size() + i + 1} ||
        enemy.definition == 0 || !ValidText(enemy.name))
      return false;
  }
  return host;
}

/***************************************************************************
  函数名称：WriteMetadata
  功    能：写入元数据。
  输入参数：writer：用于追加编码结果的写入器；record：待处理的记录。
  返 回 值：无。
  说    明：处理过程中调用 writer.String、writer.U64、writer.U32。
 ***************************************************************************/
void WriteMetadata(wire::BinaryWriter& writer, const ReplayRecord& record) {
  writer.String(record.runId);
  writer.U64(static_cast<std::uint64_t>(record.battle));
  writer.U64(record.attempt);
  writer.U32(static_cast<std::uint32_t>(record.stage));
  writer.U32(static_cast<std::uint32_t>(record.floor));
  writer.U8(static_cast<std::uint8_t>(record.room));
  writer.String(record.gameVersion);
  writer.String(record.contentVersion);
  writer.U64(static_cast<std::uint64_t>(record.viewer));
  writer.U8(static_cast<std::uint8_t>(record.seats.size()));
  for (const auto& seat : record.seats) {
    writer.U64(static_cast<std::uint64_t>(seat.player));
    writer.U32(seat.character);
    writer.String(seat.name);
  }
  writer.U8(static_cast<std::uint8_t>(record.enemies.size()));
  for (const auto& enemy : record.enemies) {
    writer.U64(static_cast<std::uint64_t>(enemy.entity));
    writer.U32(enemy.definition);
    writer.String(enemy.name);
  }
}

/***************************************************************************
  函数名称：ReadMetadata
  功    能：读取元数据。
  输入参数：reader：从当前游标读取字节的读取器；out：接收回放记录的输出位置，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 reader.String、reader.U64、reader.U32。
 ***************************************************************************/
bool ReadMetadata(wire::BinaryReader& reader, ReplayRecord& out) {
  out.runId = reader.String();
  out.battle = static_cast<wire::BattleId>(reader.U64());
  out.attempt = reader.U64();
  const auto stage = reader.U32();
  const auto floor = reader.U32();
  const auto room = reader.U8();
  if (stage > 4 || floor > 128 ||
      room > static_cast<std::uint8_t>(content::RoomType::Dragon))
    return false;
  out.stage = static_cast<int>(stage);
  out.floor = static_cast<int>(floor);
  out.room = static_cast<content::RoomType>(room);
  out.gameVersion = reader.String();
  out.contentVersion = reader.String();
  out.viewer = static_cast<wire::PlayerId>(reader.U64());
  const auto seats = reader.U8();
  if (seats < 1 || seats > 2) return false;
  for (unsigned i = 0; i < seats; ++i) {
    out.seats.push_back({static_cast<wire::PlayerId>(reader.U64()),
                         reader.U32(), reader.String()});
  }
  const auto enemies = reader.U8();
  if (enemies < 1 || enemies > kMaxEnemies) return false;
  for (unsigned i = 0; i < enemies; ++i) {
    out.enemies.push_back({static_cast<wire::EntityId>(reader.U64()),
                           reader.U32(), reader.String()});
  }
  return reader.Ok() && ValidMetadata(out);
}

// 回放使用独立的权威帧视图。原位替换私有事件，保留每帧和事件的位置、版本及序号。
/***************************************************************************
  函数名称：LimitToViewer
  功    能：上限转为观看者。
  输入参数：frame：当前状态帧。
  返 回 值：无。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
void LimitToViewer(wire::BattleFrame& frame) {
  auto& snapshot = frame.snapshot;
  snapshot.privatePiles.reset();
  if (snapshot.pendingChoice && snapshot.pendingChoice->owner != kViewer)
    snapshot.pendingChoice.reset();
  for (auto& player : snapshot.players) {
    if (player.player != kViewer) {
      player.hand.clear();
      player.potions.clear();
    }
  }
  for (auto& event : frame.events) {
    const bool redact = std::visit(
        [](auto& data) {
          /***************************************************************************
            类型名称：T
            功    能：为T定义类型别名。
            说    明：对应 std::decay_t<decltype(data)>，用于战报与回放中的T。
           ***************************************************************************/
          using T = std::decay_t<decltype(data)>;
          if constexpr (std::is_same_v<T, wire::CardPlayedEvent>) {
            // 出牌时可公开牌面，后续帧须隐藏实例编号，以免暴露手牌身份。
            if (data.player != kViewer) data.card.id = {};
            return false;
          } else if constexpr (std::is_same_v<T, wire::CardDrawnEvent> ||
                               std::is_same_v<T, wire::CardMovedEvent> ||
                               std::is_same_v<T, wire::CardChangedEvent> ||
                               std::is_same_v<T, wire::PileReshuffledEvent>) {
            return data.player != kViewer;
          } else if constexpr (std::is_same_v<T, wire::ChoiceRequestedEvent>) {
            return data.choice.owner != kViewer;
          } else if constexpr (std::is_same_v<T,
                                              wire::PrivateCardChangeEvent>) {
            auto& outcomes = data.outcomes;
            outcomes.erase(std::remove_if(outcomes.begin(), outcomes.end(),
                                          [](const auto& change) {
                                            return change.player != kViewer;
                                          }),
                           outcomes.end());
            return false;
          } else {
            return false;
          }
        },
        event.data);
    if (redact) event.data = wire::PrivateCardChangeEvent{};
  }
}

/***************************************************************************
  函数名称：HasSeat
  功    能：检查是否存在席位。
  输入参数：record：待处理的记录；player：玩家身份。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
bool HasSeat(const ReplayRecord& record, wire::PlayerId player) {
  return std::any_of(
      record.seats.begin(), record.seats.end(),
      [player](const auto& seat) { return seat.player == player; });
}

// 本地 v2/v3 操作标记后接玩家编号（u64）。卡牌记录实例（u64）、定义（u32）和升级标记；药水记录定义（u32）、位置存在标记和可选位置（u32）。
/***************************************************************************
  类型名称：ActionTag
  功    能：区分行为标记的取值。
  说    明：取值包括 None、Card、Potion。
 ***************************************************************************/
enum class ActionTag : std::uint8_t { None, Card, Potion };

/***************************************************************************
  函数名称：WriteMarkedAction
  功    能：写入已标记行为。
  输入参数：writer：用于追加编码结果的写入器；action：待执行的行为。
  返 回 值：无。
  说    明：处理过程中调用 writer.U8、writer.U64、writer.U32。
 ***************************************************************************/
void WriteMarkedAction(wire::BinaryWriter& writer,
                       const std::optional<ReplayAction>& action) {
  if (!action) {
    writer.U8(static_cast<std::uint8_t>(ActionTag::None));
    return;
  }
  const bool card = action->kind == ReplayActionKind::Card;
  writer.U8(
      static_cast<std::uint8_t>(card ? ActionTag::Card : ActionTag::Potion));
  writer.U64(static_cast<std::uint64_t>(action->player));
  if (card) {
    writer.U64(static_cast<std::uint64_t>(action->card));
    writer.U32(static_cast<std::uint32_t>(action->definition));
    writer.Bool(action->upgraded);
  } else {
    writer.U32(static_cast<std::uint32_t>(action->potion));
    writer.Bool(action->slot.has_value());
    if (action->slot) writer.U32(*action->slot);
  }
}

/***************************************************************************
  函数名称：ReadMarkedAction
  功    能：读取已标记行为。
  输入参数：reader：从当前游标读取字节的读取器；out：接收可选回放行为的输出位置，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 reader.U8、reader.Ok、reader.U64。
 ***************************************************************************/
bool ReadMarkedAction(wire::BinaryReader& reader,
                      std::optional<ReplayAction>& out) {
  const auto tag = static_cast<ActionTag>(reader.U8());
  if (tag == ActionTag::None) return reader.Ok();
  if (tag != ActionTag::Card && tag != ActionTag::Potion) return false;
  const auto player = static_cast<wire::PlayerId>(reader.U64());
  auto& action = out.emplace();
  action.player = player;
  if (tag == ActionTag::Card) {
    action.kind = ReplayActionKind::Card;
    action.card = static_cast<wire::CardInstanceId>(reader.U64());
    action.definition = static_cast<wire::CardDefinitionId>(reader.U32());
    action.upgraded = reader.Bool();
  } else {
    action.kind = ReplayActionKind::Potion;
    action.potion = static_cast<wire::PotionDefinitionId>(reader.U32());
    if (reader.Bool()) action.slot = reader.U32();
  }
  return reader.Ok();
}

/***************************************************************************
  函数名称：ViewerPotions
  功    能：取得观看者药水。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：传输药水定义编号列表的引用。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
const std::vector<wire::PotionDefinitionId>& ViewerPotions(
    const wire::BattleSnapshot& snapshot) {
  for (const auto& player : snapshot.players) {
    if (player.player == kViewer && player.potionCapacity != 0)
      return player.potions;
  }
  static const std::vector<wire::PotionDefinitionId> empty;
  return empty;
}

/***************************************************************************
  函数名称：ConfirmPotionSlot
  功    能：取得确认药水槽位。
  输入参数：before：变化前的数据；potion：药水；slot：目标槽位的索引。
  返 回 值：32 位无符号整数，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
 ***************************************************************************/
std::optional<std::uint32_t> ConfirmPotionSlot(
    const std::vector<wire::PotionDefinitionId>& before,
    wire::PotionDefinitionId potion, std::optional<std::uint32_t> slot) {
  if (slot) {
    return *slot < before.size() && before[*slot] == potion ? slot
                                                            : std::nullopt;
  }
  // 与 PotionSystem::TryUse 一致，省略位置时使用首瓶匹配药水。
  const auto found = std::find(before.begin(), before.end(), potion);
  if (found == before.end()) return std::nullopt;
  return static_cast<std::uint32_t>(found - before.begin());
}

/***************************************************************************
  函数名称：ValidMarkedAction
  功    能：检查已标记行为是否合法。
  输入参数：record：待处理的记录；step：当前步骤；previous：上一。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 HasSeat、ConfirmPotionSlot、ViewerPotions。
 ***************************************************************************/
bool ValidMarkedAction(const ReplayRecord& record, const ReplayStep& step,
                       const ReplayStep& previous) {
  const auto& action = *step.markedAction;
  if (!HasSeat(record, action.player)) return false;
  if (action.kind == ReplayActionKind::Card) {
    if ((action.card != wire::CardInstanceId{}) != (action.player == kViewer))
      return false;
    return std::any_of(step.frame.events.begin(), step.frame.events.end(),
                       [&](const auto& event) {
                         const auto* played =
                             std::get_if<wire::CardPlayedEvent>(&event.data);
                         return played && played->player == action.player &&
                                played->card.id == action.card &&
                                played->card.definition == action.definition &&
                                played->card.upgraded == action.upgraded;
                       });
  }
  if (action.potion == wire::PotionDefinitionId{}) return false;
  if (!action.slot) return true;
  return action.player == kViewer &&
         ConfirmPotionSlot(ViewerPotions(previous.frame.snapshot),
                           action.potion, action.slot)
             .has_value();
}

/***************************************************************************
  函数名称：HasEntity
  功    能：检查是否存在实体。
  输入参数：record：待处理的记录；id：实体编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
bool HasEntity(const ReplayRecord& record, wire::EntityId id) {
  const auto number = static_cast<std::uint64_t>(id);
  return number > 0 && number <= record.seats.size() + record.enemies.size();
}

/***************************************************************************
  函数名称：HasEnemy
  功    能：检查是否存在敌人。
  输入参数：record：待处理的记录；id：实体编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 HasEntity。
 ***************************************************************************/
bool HasEnemy(const ReplayRecord& record, wire::EntityId id) {
  return HasEntity(record, id) &&
         static_cast<std::uint64_t>(id) > record.seats.size();
}

/***************************************************************************
  函数名称：ValidCard
  功    能：检查牌是否合法。
  输入参数：card：卡牌控件；identified：是否标志参数，默认为 true。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
bool ValidCard(const wire::CardView& card, bool identified = true) {
  return (card.id != wire::CardInstanceId{}) == identified &&
         card.definition != wire::CardDefinitionId{} && card.infection >= 0 &&
         (card.addedKeywords & ~0xfu) == 0 && card.replay <= 32;
}

/***************************************************************************
  函数名称：ValidChoice
  功    能：检查选择是否合法。
  输入参数：record：待处理的记录；choice：本次选择。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 HasEntity。
 ***************************************************************************/
bool ValidChoice(const ReplayRecord& record, const wire::ChoiceView& choice) {
  if (choice.owner != kViewer || choice.request == wire::ChoiceRequestId{} ||
      choice.rule.domain > wire::TargetDomain::GeneratedCards ||
      choice.rule.minCount > choice.rule.maxCount ||
      choice.options.size() > wire::kMaxCollectionElements ||
      choice.cardOptions.size() > wire::kMaxCollectionElements)
    return false;
  for (const auto& option : choice.options) {
    if (const auto* entity = std::get_if<wire::EntityId>(&option)) {
      if (!HasEntity(record, *entity)) return false;
    } else if (std::get<wire::CardInstanceId>(option) == wire::CardInstanceId{})
      return false;
  }
  return std::all_of(choice.cardOptions.begin(), choice.cardOptions.end(),
                     [](const auto& card) { return ValidCard(card); });
}

/***************************************************************************
  函数名称：ValidIntent
  功    能：检查意图是否合法。
  输入参数：record：待处理的记录；intent：敌方行动意图。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
bool ValidIntent(const ReplayRecord& record,
                 const std::optional<wire::EnemyIntent>& intent) {
  return !intent ||
         (intent->targets.size() <= wire::kMaxCollectionElements &&
          intent->previews.size() <= wire::kMaxCollectionElements &&
          std::all_of(intent->targets.begin(), intent->targets.end(),
                      [&](auto id) { return HasEntity(record, id); }) &&
          std::all_of(intent->previews.begin(), intent->previews.end(),
                      [](const auto& preview) {
                        return preview.kind >= wire::IntentKind::Attack &&
                               preview.kind <= wire::IntentKind::Special;
                      }));
}

/***************************************************************************
  函数名称：ValidEvent
  功    能：检查事件是否合法。
  输入参数：record：待处理的记录；event：当前事件；round：当前轮次。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
bool ValidEvent(const ReplayRecord& record, const wire::BattleEventData& event,
                std::uint32_t round) {
  return std::visit(
      [&](const auto& data) {
        /***************************************************************************
          类型名称：T
          功    能：为T定义类型别名。
          说    明：对应 std::decay_t<decltype(data)>，用于战报与回放中的T。
         ***************************************************************************/
        using T = std::decay_t<decltype(data)>;
        if constexpr (std::is_same_v<T, wire::CardPlayedEvent>) {
          return HasSeat(record, data.player) &&
                 ValidCard(data.card, data.player == kViewer);
        } else if constexpr (std::is_same_v<T, wire::CardDrawnEvent> ||
                             std::is_same_v<T, wire::CardChangedEvent> ||
                             std::is_same_v<T, wire::CardMovedEvent>) {
          return data.player == kViewer && ValidCard(data.card);
        } else if constexpr (std::is_same_v<T, wire::PrivateCardChangeEvent>) {
          return data.outcomes.size() <= wire::kMaxCollectionElements &&
                 std::all_of(data.outcomes.begin(), data.outcomes.end(),
                             [](const auto& change) {
                               return change.player == kViewer &&
                                      change.result.definition !=
                                          wire::CardDefinitionId{};
                             });
        } else if constexpr (std::is_same_v<T, wire::PileReshuffledEvent>) {
          return data.player == kViewer;
        } else if constexpr (std::is_same_v<T, wire::ChoiceRequestedEvent>) {
          return ValidChoice(record, data.choice);
        } else if constexpr (std::is_same_v<T, wire::DamageAppliedEvent>) {
          return HasEntity(record, data.target) &&
                 (!data.source || HasEntity(record, *data.source));
        } else if constexpr (std::is_same_v<T, wire::StatusChangedEvent>) {
          return HasEntity(record, data.target);
        } else if constexpr (std::is_same_v<T, wire::EnemyIntentChangedEvent>) {
          return HasEnemy(record, data.enemy) &&
                 ValidIntent(record, data.intent);
        } else if constexpr (std::is_same_v<T, wire::EnemyDiedEvent> ||
                             std::is_same_v<T, wire::EnemyPhaseChangedEvent>) {
          return HasEnemy(record, data.enemy);
        } else if constexpr (std::is_same_v<T, wire::PhaseChangedEvent>) {
          return data.round <= round && round - data.round <= 1;
        } else if constexpr (std::is_same_v<T, wire::BattleEndedEvent>) {
          return true;  // 下方结合结果和阶段校验。
        } else {
          static_assert(std::is_same_v<T, wire::ReadyChangedEvent> ||
                        std::is_same_v<T, wire::PlayerDiedEvent> ||
                        std::is_same_v<T, wire::PlayerRevivedEvent> ||
                        std::is_same_v<T, wire::EnergyGainedEvent> ||
                        std::is_same_v<T, wire::HpHealedEvent> ||
                        std::is_same_v<T, wire::AllyAttackAssistEvent>);
          return HasSeat(record, data.player);
        }
      },
      event);
}

/***************************************************************************
  类型名称：Progress
  功    能：保存进度相关的版本、序号、轮次。
  说    明：通过 CanAbandon 提供相关操作。
 ***************************************************************************/
struct Progress {
  wire::BattleVersion version = 0;
  wire::EventSequence sequence = 0;
  std::uint32_t round = 0;
  std::optional<wire::BattleOutcome> outcome;
  bool terminalPhaseEvent = false;

  /***************************************************************************
    函数名称：CanAbandon
    功    能：判断能否放弃。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：以 version != 0 && !outcome && !terminalPhaseEvent 为依据，
              返回值随当前状态变化。
   ***************************************************************************/
  bool CanAbandon() const {
    return version != 0 && !outcome && !terminalPhaseEvent;
  }
};

/***************************************************************************
  函数名称：Advance
  功    能：推进。
  输入参数：record：待处理的记录；frame：当前状态帧；counts：计数；progress：进度；
            maxBatch：最大批次；maxEvents：最大事件。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ValidChoice、ValidIntent、ValidEvent。
 ***************************************************************************/
bool Advance(const ReplayRecord& record, const wire::BattleFrame& frame,
             const std::vector<std::uint32_t>& counts, Progress& progress,
             std::size_t maxBatch, std::size_t maxEvents) {
  const auto& snapshot = frame.snapshot;
  const auto& stamp = snapshot.stamp;
  if (progress.outcome || stamp.battle != record.battle ||
      stamp.version != progress.version + 1 || stamp.round < progress.round ||
      stamp.round - progress.round > 1 || stamp.round == 0 ||
      counts.size() != record.seats.size() ||
      snapshot.players.size() != record.seats.size() ||
      snapshot.enemies.size() != record.enemies.size() ||
      snapshot.privatePiles || frame.events.size() > maxBatch ||
      progress.sequence > maxEvents ||
      frame.events.size() > maxEvents - progress.sequence ||
      snapshot.lastEvent != progress.sequence + frame.events.size() ||
      (snapshot.pendingChoice && !ValidChoice(record, *snapshot.pendingChoice)))
    return false;
  for (std::size_t i = 0; i < snapshot.players.size(); ++i) {
    const auto& player = snapshot.players[i];
    if (player.player != record.seats[i].player ||
        player.combatant.id != wire::EntityId{i + 1} ||
        player.combatant.statuses.size() > wire::kMaxCollectionElements ||
        counts[i] > kMaxHand || player.potionCapacity > 6 ||
        player.potions.size() > player.potionCapacity)
      return false;
    if (player.player != kViewer) {
      if (!player.hand.empty() || !player.potions.empty()) return false;
    } else if (counts[i] != player.hand.size() ||
               !std::all_of(player.hand.begin(), player.hand.end(),
                            [](const auto& c) { return ValidCard(c); })) {
      return false;
    }
  }
  for (std::size_t i = 0; i < snapshot.enemies.size(); ++i) {
    const auto& enemy = snapshot.enemies[i];
    if (enemy.combatant.id != record.enemies[i].entity || enemy.phase == 0 ||
        enemy.combatant.statuses.size() > wire::kMaxCollectionElements ||
        !ValidIntent(record, enemy.intent)) {
      return false;
    }
  }
  std::optional<wire::BattleOutcome> end;
  auto sequence = progress.sequence;
  auto terminalPhaseEvent = progress.terminalPhaseEvent;
  for (const auto& event : frame.events) {
    if (event.battle != record.battle || event.version != stamp.version ||
        event.sequence != ++sequence ||
        !ValidEvent(record, event.data, stamp.round))
      return false;
    if (const auto* ended = std::get_if<wire::BattleEndedEvent>(&event.data)) {
      if (end) return false;
      end = ended->outcome;
    } else if (const auto* phase =
                   std::get_if<wire::PhaseChangedEvent>(&event.data)) {
      terminalPhaseEvent |= phase->phase == wire::BattlePhase::Victory ||
                            phase->phase == wire::BattlePhase::Defeat;
    }
  }
  std::optional<wire::BattleOutcome> phaseOutcome;
  if (snapshot.phase == wire::BattlePhase::Victory)
    phaseOutcome = wire::BattleOutcome::Victory;
  if (snapshot.phase == wire::BattlePhase::Defeat)
    phaseOutcome = wire::BattleOutcome::Defeat;
  if (end != snapshot.outcome || end != phaseOutcome ||
      (end && snapshot.pendingChoice))
    return false;
  progress = {stamp.version, sequence, stamp.round, end, terminalPhaseEvent};
  return true;
}

/***************************************************************************
  函数名称：EntityName
  功    能：取得实体名称。
  输入参数：record：待处理的记录；target：实体编号。
  返 回 值：实体名称对应的文本。
  说    明：处理过程中调用 HasEntity。
 ***************************************************************************/
std::string EntityName(const ReplayRecord& record, wire::EntityId target) {
  if (!HasEntity(record, target)) return {};
  const auto index = static_cast<std::size_t>(target) - 1;
  if (index >= record.seats.size())
    return record.enemies[index - record.seats.size()].name;
  const auto& seat = record.seats[index];
  return (seat.player == kViewer ? "席1 " : "席2 ") + seat.name;
}

/***************************************************************************
  函数名称：CardName
  功    能：取得牌名称。
  输入参数：view：待补充的公开视图。
  返 回 值：牌名称对应的文本。
  说    明：处理过程中调用 content::FindCardInfo、net::ToBattle。
 ***************************************************************************/
std::string CardName(const wire::CardView& view) {
  const auto* card = content::FindCardInfo(net::ToBattle(view.definition));
  return card ? std::string(card->name) + (view.upgraded ? "+" : "")
              : std::string{};
}

/***************************************************************************
  函数名称：AppendNames
  功    能：追加名称。
  输入参数：action：待执行的行为；names：名称。
  返 回 值：无。
  说    明：用于战报与回放中的记录、存储和读取战斗回放。
 ***************************************************************************/
void AppendNames(std::string& action, const std::vector<std::string>& names) {
  bool first = true;
  for (const auto& name : names) {
    if (name.empty()) continue;
    if (action.size() + name.size() + 8 > 220) {
      action += "…";
      break;
    }
    action += first ? " → " : "、";
    action += name;
    first = false;
  }
}

/***************************************************************************
  类型名称：ActionDescription
  功    能：保存行为描述相关的文本、marker。
  说    明：包含 text、marker 字段。
 ***************************************************************************/
struct ActionDescription {
  std::string text;
  std::optional<ReplayAction> marker;
};

/***************************************************************************
  函数名称：Describe
  功    能：生成回放步骤的操作描述。
  输入参数：record：待处理的记录；frame：当前状态帧；lastOwnChoice：上一次自己的选择；
            lastOwnPotions：上一次自己的药水；accepted：本帧关联的已受理命令，可为空。
  返 回 值：行为描述。
  说    明：处理过程中调用 net::ToProtocol。
 ***************************************************************************/
ActionDescription Describe(
    const ReplayRecord& record, const wire::BattleFrame& frame,
    const std::optional<wire::ChoiceView>& lastOwnChoice,
    const std::vector<wire::PotionDefinitionId>& lastOwnPotions,
    const battle::CommandEnvelope* accepted) {
  ActionDescription description;
  auto& action = description.text;
  const auto appendTargets = [&](const auto& targets) {
    std::vector<std::string> names;
    for (const auto id : targets)
      names.push_back(EntityName(record, net::ToProtocol(id)));
    AppendNames(action, names);
  };
  if (accepted) {
    const auto seat = net::ToProtocol(accepted->claimedPlayer);
    action = seat == kViewer ? "席1：" : "席2：";
    std::visit(
        [&](const auto& command) {
          /***************************************************************************
            类型名称：T
            功    能：为T定义类型别名。
            说    明：对应 std::decay_t<decltype(command)>，用于战报与回放中的T。
           ***************************************************************************/
          using T = std::decay_t<decltype(command)>;
          if constexpr (std::is_same_v<T, battle::PlayCardCommand>) {
            action += "出牌";
            const auto id = net::ToProtocol(command.card);
            for (const auto& event : frame.events) {
              const auto* played =
                  std::get_if<wire::CardPlayedEvent>(&event.data);
              if (!played || played->player != seat || played->card.id != id ||
                  id == wire::CardInstanceId{})
                continue;
              auto& marker = description.marker.emplace();
              marker.kind = ReplayActionKind::Card;
              marker.player = seat;
              if (seat == kViewer) marker.card = played->card.id;
              marker.definition = played->card.definition;
              marker.upgraded = played->card.upgraded;
              const auto name = CardName(played->card);
              if (!name.empty()) action += " " + name;
              break;
            }
            appendTargets(command.targets);
          } else if constexpr (std::is_same_v<T, battle::UsePotionCommand>) {
            action += "使用药水";
            // 此处只处理已接受的命令。核心不发布药水使用事件，仅为已知战斗药水公开信息。
            if (const auto* potion = content::FindPotionInfo(
                    static_cast<content::PotionId>(command.potion));
                potion && potion->CanUseInBattle()) {
              auto& marker = description.marker.emplace();
              marker.kind = ReplayActionKind::Potion;
              marker.player = seat;
              marker.potion = net::ToProtocol(command.potion);
              if (seat == kViewer)
                marker.slot = ConfirmPotionSlot(lastOwnPotions, marker.potion,
                                                command.slot);
              action += " ";
              action += potion->name;
            }
            appendTargets(command.targets);
          } else if constexpr (std::is_same_v<T, battle::EndTurnCommand>) {
            action += "准备结束回合";
          } else if constexpr (std::is_same_v<T,
                                              battle::CancelEndTurnCommand>) {
            action += "取消准备";
          } else if constexpr (std::is_same_v<T, battle::ChooseCardsCommand> ||
                               std::is_same_v<T, battle::ChooseTargetCommand>) {
            if (seat != kViewer || !lastOwnChoice ||
                lastOwnChoice->request != net::ToProtocol(command.request)) {
              action += "完成选择";
            } else if constexpr (std::is_same_v<T,
                                                battle::ChooseCardsCommand>) {
              action +=
                  "确认选牌（" + std::to_string(command.cards.size()) + " 张）";
              std::vector<std::string> names;
              for (const auto id : command.cards) {
                const auto& options = lastOwnChoice->cardOptions;
                const auto found = std::find_if(
                    options.begin(), options.end(), [&](const auto& option) {
                      return option.id == net::ToProtocol(id);
                    });
                if (found != options.end()) names.push_back(CardName(*found));
              }
              AppendNames(action, names);
            } else {
              action += "确认目标";
              appendTargets(command.targets);
            }
          }
        },
        accepted->command);
  } else {
    action = frame.snapshot.stamp.version == 1 ? "战斗开始" : "战斗结算";
  }
  if (frame.snapshot.outcome) {
    action += *frame.snapshot.outcome == wire::BattleOutcome::Victory
                  ? " · 战斗胜利"
                  : " · 战斗失败";
  }
  return description;
}

// 只有消费线程或主动加载回放的调用方访问文件系统。根目录由应用指定，路径不取自文件内容。拒绝重解析点和符号链接。
/***************************************************************************
  函数名称：PlainPath
  功    能：普通路径。
  输入参数：path：目标文件路径。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 GetFileAttributesW、fs::is_symlink、fs::symlink_status。
 ***************************************************************************/
bool PlainPath(const fs::path& path) {
#ifdef _WIN32
  const auto attributes = GetFileAttributesW(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES &&
         !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
#else
  return !fs::is_symlink(fs::symlink_status(path));
#endif
}

/***************************************************************************
  类型名称：QuotaLock
  功    能：组织配额锁的运算符。
  说    明：通过 operator= 提供相关操作。
 ***************************************************************************/
class QuotaLock {
 public:
  /***************************************************************************
    函数名称：QuotaLock
    功    能：初始化 QuotaLock 对象，接收路径。
    输入参数：path：目标文件路径。
    返 回 值：无。
    说    明：处理过程中调用 CreateFileW、GetFileInformationByHandle、CloseHandle。
   ***************************************************************************/
  explicit QuotaLock(const fs::path& path) {
#ifdef _WIN32
    handle_ = CreateFileW(
        path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle_ != INVALID_HANDLE_VALUE) {
      BY_HANDLE_FILE_INFORMATION info{};
      if (!GetFileInformationByHandle(handle_, &info) ||
          (info.dwFileAttributes &
           (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
        CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
      }
    }
#else
    fd_ = open(path.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC, 0600);
    struct stat info{};
    if (fd_ >= 0 && (fstat(fd_, &info) != 0 || !S_ISREG(info.st_mode) ||
                     flock(fd_, LOCK_EX | LOCK_NB) != 0)) {
      close(fd_);
      fd_ = -1;
    }
#endif
  }
  /***************************************************************************
    函数名称：~QuotaLock
    功    能：结束 QuotaLock 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 CloseHandle、close。
   ***************************************************************************/
  ~QuotaLock() {
#ifdef _WIN32
    if (*this) CloseHandle(handle_);
#else
    if (*this) close(fd_);
#endif
  }
  /***************************************************************************
    函数名称：operator bool
    功    能：检查是否已取得文件锁。
    输入参数：无。
    返 回 值：持有有效锁时为 true，否则为 false。
    说    明：Windows 检查句柄，其他平台检查文件描述符。
   ***************************************************************************/
  explicit operator bool() const {
#ifdef _WIN32
    return handle_ != INVALID_HANDLE_VALUE;
#else
    return fd_ >= 0;
#endif
  }
  /***************************************************************************
    函数名称：QuotaLock
    功    能：禁止复制构造 QuotaLock 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  QuotaLock(const QuotaLock&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 QuotaLock 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  QuotaLock& operator=(const QuotaLock&) = delete;

 private:
#ifdef _WIN32
  HANDLE handle_;
#else
  int fd_;
#endif
};

/***************************************************************************
  类型名称：Job
  功    能：保存任务相关的路径、帧头、磁盘字节。
  说    明：通过 Size、Memory 提供相关操作。
 ***************************************************************************/
struct Job {
  fs::path path;
  Bytes header, stepBytes;
  std::uint64_t diskBytes;
  std::size_t diskBattles;

  /***************************************************************************
    函数名称：Size
    功    能：计算回放数据大小。
    输入参数：无。
    返 回 值：尺寸。
    说    明：以 header.size() + stepBytes.size() + kCrcBytes 为依据。
   ***************************************************************************/
  std::size_t Size() const {
    return header.size() + stepBytes.size() + kCrcBytes;
  }
  /***************************************************************************
    函数名称：Memory
    功    能：计算回放占用的内存。
    输入参数：无。
    返 回 值：内存。
    说    明：以 header.capacity() + stepBytes.capacity() + kCrcBytes 为依据。
   ***************************************************************************/
  std::size_t Memory() const {
    return header.capacity() + stepBytes.capacity() + kCrcBytes;
  }
};

/***************************************************************************
  函数名称：HasDiskSpace
  功    能：检查是否存在磁盘空间。
  输入参数：job：待处理的写入任务；root：本轮执行的根行为。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 job.Size、fs::directory_iterator、entry.path。
 ***************************************************************************/
bool HasDiskSpace(const Job& job, const fs::path& root) {
  if (job.Size() > job.diskBytes || job.diskBattles == 0) return false;
  auto remaining = job.diskBytes - job.Size();
  std::size_t filesLeft = job.diskBattles - 1;
  for (const auto& entry : fs::directory_iterator(root)) {
    const auto& path = entry.path();
    const auto extension = path.extension();
    if (extension != kExtension && !(extension == kTemporaryExtension &&
                                     path.stem().extension() == kExtension))
      continue;
    if (filesLeft == 0 || !PlainPath(path) ||
        !fs::is_regular_file(entry.symlink_status()))
      return false;
    const auto size = entry.file_size();
    if (size > remaining) return false;
    remaining -= size;
    --filesLeft;
  }
  return true;
}

/***************************************************************************
  函数名称：Publish
  功    能：发布任务。
  输入参数：job：待处理的写入任务。
  返 回 值：无。
  说    明：处理过程中调用 job.path.parent_path、fs::create_directories、PlainPath。
 ***************************************************************************/
void Publish(const Job& job) {
  const auto root = job.path.parent_path();
  fs::create_directories(root);
  if (!PlainPath(root) || !fs::is_directory(root)) return;
  const QuotaLock lock(root / ".quota.lock");
  if (!lock || !HasDiskSpace(job, root)) return;
  auto temp = job.path;
  temp += kTemporaryExtension;
  auto crc = UpdateCrc(~std::uint32_t{0}, job.header.data(), job.header.size());
  crc = ~UpdateCrc(crc, job.stepBytes.data(), job.stepBytes.size());
  const std::uint8_t checksum[] = {static_cast<std::uint8_t>(crc),
                                   static_cast<std::uint8_t>(crc >> 8),
                                   static_cast<std::uint8_t>(crc >> 16),
                                   static_cast<std::uint8_t>(crc >> 24)};

#ifdef _WIN32
  const auto file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr,
                                CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return;
  const auto write = [&](const std::uint8_t* data, std::size_t size) {
    DWORD written = 0;
    return WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr) &&
           written == size;
  };
  const bool ok = write(job.header.data(), job.header.size()) &&
                  write(job.stepBytes.data(), job.stepBytes.size()) &&
                  write(checksum, sizeof checksum) && FlushFileBuffers(file);
  const bool closed = CloseHandle(file) != 0;
  if (ok && closed &&
      MoveFileExW(temp.c_str(), job.path.c_str(), MOVEFILE_WRITE_THROUGH))
    return;
  DeleteFileW(temp.c_str());
#else
  const int file = open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (file < 0) return;
  const auto writeAll = [&](const std::uint8_t* data, std::size_t size) {
    while (size > 0) {
      const auto written = write(file, data, size);
      if (written < 0 && errno == EINTR) continue;
      if (written <= 0) return false;
      size -= static_cast<std::size_t>(written);
      data += written;
    }
    return true;
  };
  const bool ok = writeAll(job.header.data(), job.header.size()) &&
                  writeAll(job.stepBytes.data(), job.stepBytes.size()) &&
                  writeAll(checksum, sizeof checksum) && fsync(file) == 0;
  const bool closed = close(file) == 0;
  // POSIX 下用 link() 在同一卷内原子发布，保留已有文件。
  if (ok && closed) link(temp.c_str(), job.path.c_str());
  unlink(temp.c_str());
#endif
}

/***************************************************************************
  类型名称：Writer
  功    能：保存写入器相关的mutex、准备状态、jobs。
  说    明：通过 lock、Enqueue、lock 提供相关操作。
 ***************************************************************************/
class Writer {
 public:
  /***************************************************************************
    函数名称：Writer
    功    能：初始化 Writer 对象。
    输入参数：无。
    返 回 值：无。
    说    明：由 Writer 提供，使用当前实例的状态。
   ***************************************************************************/
  Writer() : thread_([this] { Run(); }) {}
  /***************************************************************************
    函数名称：~Writer
    功    能：结束 Writer 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ready_.notify_one、thread_.join。
   ***************************************************************************/
  ~Writer() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stopping_ = true;
    }
    ready_.notify_one();
    thread_.join();
  }

  /***************************************************************************
    函数名称：Enqueue
    功    能：排入队列。
    输入参数：job：待处理的写入任务；limits：数据大小及数量限制。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 job.Memory、ready_.notify_one。
   ***************************************************************************/
  bool Enqueue(Job job, const ReplayLimits& limits) {
    const auto size = job.Memory();
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (stopping_ || count_ >= limits.queuedBattles ||
          bytes_ > limits.queuedBytes || size > limits.queuedBytes - bytes_)
        return false;
      jobs_.push_back(std::move(job));
      ++count_;
      bytes_ += size;
    }
    ready_.notify_one();
    return true;
  }

  /***************************************************************************
    函数名称：Flush
    功    能：等待当前回放写入队列清空。
    输入参数：无。
    返 回 值：无。
    说    明：通过条件变量等待未完成任务计数归零。
   ***************************************************************************/
  void Flush() {
    std::unique_lock<std::mutex> lock(mutex_);
    drained_.wait(lock, [this] { return count_ == 0; });
  }

 private:
  /***************************************************************************
    函数名称：Run
    功    能：在后台处理待写入的回放任务。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 ready_.wait、jobs_.pop_front、job.Memory。
   ***************************************************************************/
  void Run() {
    for (;;) {
      std::size_t size = 0;
      {
        Job job;
        {
          std::unique_lock<std::mutex> lock(mutex_);
          ready_.wait(lock, [this] { return stopping_ || !jobs_.empty(); });
          if (jobs_.empty()) return;  // 退出前处理完队列。
          job = std::move(jobs_.front());
          jobs_.pop_front();
          size = job.Memory();
        }
        try {
          Publish(job);
        } catch (...) { /* 仅发布完整录像。 */
        }
      }
      {
        std::lock_guard<std::mutex> lock(mutex_);
        --count_;
        bytes_ -= size;
        if (count_ == 0) drained_.notify_all();
      }
    }
  }

  std::mutex mutex_;
  std::condition_variable ready_, drained_;
  std::deque<Job> jobs_;
  bool stopping_ = false;
  std::size_t count_ = 0, bytes_ = 0;
  std::thread thread_;
};

/***************************************************************************
  函数名称：BackgroundWriter
  功    能：取得后台写入器。
  输入参数：无。
  返 回 值：写入器的引用。
  说    明：以 writer 为依据。
 ***************************************************************************/
Writer& BackgroundWriter() {
  static Writer writer;
  return writer;
}

/***************************************************************************
  类型名称：Recorder
  功    能：保存录制器相关的根、版本、限制。
  说    明：继承 content::ReplayCapture，实现 Begin、Observe、Complete。
 ***************************************************************************/
class Recorder final : public content::ReplayCapture {
 public:
  /***************************************************************************
    函数名称：Recorder
    功    能：初始化 Recorder 对象，接收根、版本、限制。
    输入参数：root：本轮执行的根行为；versions：游戏和内容版本；limits：数据大小及数量限制。
    返 回 值：无。
    说    明：由 Recorder 提供，使用当前实例的状态。
   ***************************************************************************/
  Recorder(fs::path root, ReplayVersions versions, ReplayLimits limits)
      : root_(root.empty() ? fs::path{}
                           : fs::absolute(root).lexically_normal()),
        versions_(std::move(versions)),
        limits_(limits) {
    limits_.battleBytes = std::min(limits_.battleBytes, kBattleBytes);
    limits_.frameBytes = std::min(limits_.frameBytes, kFrameBytes);
    limits_.frames = std::min(limits_.frames, kFrames);
    limits_.eventsPerFrame = std::min(limits_.eventsPerFrame, kEventsPerFrame);
    limits_.events = std::min(limits_.events, kEvents);
    limits_.queuedBattles = std::min<std::size_t>(limits_.queuedBattles, 16);
    limits_.queuedBytes =
        std::min<std::size_t>(limits_.queuedBytes, 256u * 1024u * 1024u);
  }

  /***************************************************************************
    函数名称：Begin
    功    能：为一次战斗开始录制。
    输入参数：runId：本局冒险编号；fight：关联的战斗记录；setup：本场战斗的入场配置。
    返 回 值：无。
    说    明：记录本局身份、战斗统计和入场配置。
   ***************************************************************************/
  void Begin(const std::string& runId, const content::FightStatistics& fight,
             const battle::BattleSetup& setup) noexcept override {
    Abort();
    try {
      if (wire::kBattleFramePayloadVersion != kPayloadCodec || root_.empty() ||
          !ValidRunId(runId) || setup.battle != fight.id ||
          setup.players.empty() || setup.players.size() > 2 ||
          setup.encounter.empty() || setup.encounter.size() > kMaxEnemies)
        return;
      ReplayRecord record;
      record.runId = runId;
      record.battle = net::ToProtocol(setup.battle);
      record.attempt = NewAttempt();
      record.stage = fight.stage;
      record.floor = fight.floor;
      record.room = fight.room;
      record.gameVersion = versions_.game;
      record.contentVersion = versions_.content;
      record.viewer = kViewer;
      for (const auto& player : setup.players) {
        const auto* info = content::FindCharacterInfo(player.character);
        record.seats.push_back({net::ToProtocol(player.player),
                                static_cast<std::uint32_t>(player.character),
                                info ? std::string(info->name) : "角色"});
      }
      for (const auto id : setup.encounter) {
        const auto info = cocosthespire::ResolveEnemyDisplayInfo(id);
        record.enemies.push_back(
            {wire::EntityId{record.seats.size() + record.enemies.size() + 1},
             static_cast<std::uint32_t>(id),
             info.name.empty() ? "敌人" : std::string(info.name)});
      }
      if (!ValidMetadata(record)) return;
      wire::BinaryWriter metadata;
      WriteMetadata(metadata, record);
      metadata_ = metadata.Take();
      if (FixedSize() >= limits_.battleBytes) {
        Abort();
        return;
      }
      record_ = std::move(record);
    } catch (...) {
      Abort();
    }
  }

  /***************************************************************************
    函数名称：Observe
    功    能：记录权威帧及对应的已受理命令。
    输入参数：frame：当前状态帧；accepted：本帧关联的已受理命令，可为空。
    返 回 值：无。
    说    明：观察过程不改变核心状态，管理性停止帧不传入本接口。
   ***************************************************************************/
  void Observe(const battle::BattleFrame& frame,
               const battle::CommandEnvelope* accepted) noexcept override {
    if (!record_) return;
    try {
      if (!Append(frame, accepted)) Abort();
    } catch (...) {
      Abort();
    }
  }

  /***************************************************************************
    函数名称：Complete
    功    能：完成已结束战斗的录制。
    输入参数：outcome：战斗胜负。
    返 回 值：成功入队后的尝试编号，零表示未取得编号。
    说    明：入队与文件发布分别确认。
   ***************************************************************************/
  std::uint64_t Complete(battle::BattleOutcome outcome) noexcept override {
    return Seal(outcome);
  }

  /***************************************************************************
    函数名称：CompleteAbandoned
    功    能：封存已放弃战斗的已有帧。
    输入参数：无。
    返 回 值：尝试编号，默认实现返回零。
    说    明：只封存已观察的游戏帧，放弃记录不附加战斗结果。
   ***************************************************************************/
  std::uint64_t CompleteAbandoned() noexcept override {
    return Seal(std::nullopt);
  }

  /***************************************************************************
    函数名称：Abort
    功    能：中止当前录制。
    输入参数：无。
    返 回 值：无。
    说    明：不将未完成的录制作为正常战斗结果提交。
   ***************************************************************************/
  void Abort() noexcept override {
    record_.reset();
    Bytes{}.swap(stepBytes_);
    Bytes{}.swap(metadata_);
    progress_ = {};
    lastOwnChoice_.reset();
    lastOwnPotions_.clear();
  }

 private:
  /***************************************************************************
    函数名称：FixedSize
    功    能：取得固定尺寸。
    输入参数：abandoned：是否已放弃，默认为 false。
    返 回 值：固定尺寸。
    说    明：由 Recorder 提供，使用当前实例的状态。
   ***************************************************************************/
  std::size_t FixedSize(bool abandoned = false) const {
    return kHeaderBytes + metadata_.size() + (abandoned ? 1 : 0) + 4 +
           kCrcBytes;
  }

  /***************************************************************************
    函数名称：Seal
    功    能：封存回放并提交后台写入。
    输入参数：outcome：战斗胜负。
    返 回 值：本次入队的尝试编号，失败时返回零。
    说    明：处理过程中调用 FixedSize、net::ToProtocol、progress_.CanAbandon。
   ***************************************************************************/
  std::uint64_t Seal(std::optional<battle::BattleOutcome> outcome) noexcept {
    std::uint64_t receipt = 0;
    try {
      const bool abandoned = !outcome;
      const auto size = FixedSize(abandoned) + stepBytes_.size();
      if (record_ && size <= limits_.battleBytes &&
          (outcome ? progress_.outcome == net::ToProtocol(*outcome)
                   : progress_.CanAbandon())) {
        wire::BinaryWriter header;
        header.Raw(kMagic, sizeof kMagic);
        header.U16(abandoned ? kAbandonedFormat : kFileFormat);
        header.U16(kPayloadCodec);
        header.U32(static_cast<std::uint32_t>(size - kHeaderBytes - kCrcBytes));
        header.Raw(metadata_.data(), metadata_.size());
        if (abandoned) header.U8(kAbandonedReason);
        header.U32(static_cast<std::uint32_t>(progress_.version));
        Job job{ReplayPath(root_, record_->runId, record_->battle,
                           record_->attempt),
                header.Take(), std::move(stepBytes_), limits_.diskBytes,
                limits_.diskBattles};
        if (BackgroundWriter().Enqueue(std::move(job), limits_))
          receipt = record_->attempt;
      }
    } catch (...) { /* 录制失败不能影响权威结算。 */
    }
    Abort();
    return receipt;
  }

  /***************************************************************************
    函数名称：Append
    功    能：追加。
    输入参数：source：战斗帧；accepted：本帧关联的已受理命令，可为空。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 HasSeat、net::ToProtocol、Describe。
   ***************************************************************************/
  bool Append(const battle::BattleFrame& source,
              const battle::CommandEnvelope* accepted) {
    if (progress_.version >= limits_.frames ||
        source.events.size() > limits_.eventsPerFrame ||
        source.snapshot.players.size() != record_->seats.size() ||
        source.snapshot.enemies.size() != record_->enemies.size())
      return false;
    if (accepted &&
        (progress_.version == 0 ||
         !HasSeat(*record_, net::ToProtocol(accepted->claimedPlayer)) ||
         accepted->observed.battle != source.snapshot.stamp.battle ||
         accepted->observed.version > progress_.version ||
         accepted->observed.round != progress_.round))
      return false;
    std::vector<std::uint32_t> counts;
    for (const auto& player : source.snapshot.players) {
      if (player.hand.size() > kMaxHand) return false;
      counts.push_back(static_cast<std::uint32_t>(player.hand.size()));
    }
    auto frame = net::ToProtocol(source);
    const auto action =
        Describe(*record_, frame, lastOwnChoice_, lastOwnPotions_, accepted);
    LimitToViewer(frame);
    if (!Advance(*record_, frame, counts, progress_, limits_.eventsPerFrame,
                 limits_.events) ||
        !ValidText(action.text))
      return false;
    // 只为下一次操作保留观看者可见的上下文。
    lastOwnChoice_ = frame.snapshot.pendingChoice;
    lastOwnPotions_ = ViewerPotions(frame.snapshot);
    const auto payload = wire::EncodePayload(
        wire::BattleFrameMessage{std::move(frame)}, nullptr);
    if (payload.empty() || payload.size() > limits_.frameBytes) return false;
    // EncodePayload 不负责校验，完整录像入队前必须拒绝格式错误的编码结果。
    wire::Message verified;
    if (wire::DecodeMessage(kFrameType, payload.data(), payload.size(),
                            verified) != wire::DecodeStatus::Ok)
      return false;
    wire::BinaryWriter prefix;
    prefix.String(action.text);
    WriteMarkedAction(prefix, action.marker);
    for (const auto count : counts) prefix.U32(count);
    prefix.U32(static_cast<std::uint32_t>(payload.size()));
    const auto& head = prefix.Data();
    const auto newSize = stepBytes_.size() + head.size() + payload.size();
    const auto cap = limits_.battleBytes - FixedSize();
    if (newSize > cap) return false;
    if (newSize > stepBytes_.capacity()) {
      stepBytes_.reserve(
          std::min(cap, std::max(newSize, stepBytes_.capacity() * 2)));
    }
    stepBytes_.insert(stepBytes_.end(), head.begin(), head.end());
    stepBytes_.insert(stepBytes_.end(), payload.begin(), payload.end());
    return true;
  }

  fs::path root_;
  ReplayVersions versions_;
  ReplayLimits limits_;
  std::optional<ReplayRecord> record_;
  Bytes metadata_, stepBytes_;
  Progress progress_;
  std::optional<wire::ChoiceView> lastOwnChoice_;
  std::vector<wire::PotionDefinitionId> lastOwnPotions_;
};

/***************************************************************************
  函数名称：Parse
  功    能：解析字节。
  输入参数：bytes：待处理的字节序列；runId：本局冒险编号；battle：战斗场次；attempt：本场战斗的尝试编号。
  返 回 值：回放读取结果。
  说    明：处理过程中调用 header.U16、header.U32、checksum.U32。
 ***************************************************************************/
ReplayLoad Parse(const Bytes& bytes, const std::string& runId,
                 wire::BattleId battle, std::uint64_t attempt) {
  if (bytes.size() < kHeaderBytes + kCrcBytes ||
      !std::equal(std::begin(kMagic), std::end(kMagic), bytes.begin())) {
    return {ReplayStatus::Invalid, {}};
  }
  wire::BinaryReader header(bytes.data() + sizeof kMagic,
                            kHeaderBytes - sizeof kMagic);
  const auto format = header.U16();
  const auto codec = header.U16();
  if ((format != kLegacyFormat && format != kFileFormat &&
       format != kAbandonedFormat) ||
      codec != kPayloadCodec ||
      wire::kBattleFramePayloadVersion != kPayloadCodec) {
    return {ReplayStatus::Unsupported, {}};
  }
  const auto length = header.U32();
  if (length != bytes.size() - kHeaderBytes - kCrcBytes)
    return {ReplayStatus::Invalid, {}};
  wire::BinaryReader checksum(bytes.data() + bytes.size() - kCrcBytes,
                              kCrcBytes);
  if (checksum.U32() !=
      ~UpdateCrc(~std::uint32_t{0}, bytes.data(), bytes.size() - kCrcBytes)) {
    return {ReplayStatus::Invalid, {}};
  }
  wire::BinaryReader reader(bytes.data() + kHeaderBytes, length);
  ReplayRecord record;
  if (!ReadMetadata(reader, record) || record.runId != runId ||
      record.battle != battle || record.attempt != attempt) {
    return {ReplayStatus::Invalid, {}};
  }
  record.legacy = format == kLegacyFormat;
  if (format == kAbandonedFormat) {
    if (reader.U8() != kAbandonedReason) return {ReplayStatus::Invalid, {}};
    record.abandoned = true;
  }
  const auto frameCount = reader.U32();
  const auto minStepBytes = record.legacy ? 13u : 14u;
  if (frameCount == 0 || frameCount > kFrames ||
      frameCount > reader.Remaining() / minStepBytes) {
    return {ReplayStatus::Invalid, {}};
  }
  record.steps.reserve(frameCount);
  Progress progress;
  for (std::uint32_t i = 0; i < frameCount; ++i) {
    ReplayStep step;
    step.action = reader.String();
    if (!reader.Ok() || !ValidText(step.action) ||
        (!record.legacy && !ReadMarkedAction(reader, step.markedAction))) {
      return {ReplayStatus::Invalid, {}};
    }
    for (std::size_t seat = 0; seat < record.seats.size(); ++seat)
      step.handCounts.push_back(reader.U32());
    const auto frameLength = reader.U32();
    if (!reader.Ok() || frameLength == 0 || frameLength > kFrameBytes ||
        frameLength > reader.Remaining()) {
      return {ReplayStatus::Invalid, {}};
    }
    const auto offset = kHeaderBytes + length - reader.Remaining();
    wire::Message message;
    if (wire::DecodeMessage(kFrameType, bytes.data() + offset, frameLength,
                            message) != wire::DecodeStatus::Ok ||
        !reader.Skip(frameLength))
      return {ReplayStatus::Invalid, {}};
    step.frame = std::move(std::get<wire::BattleFrameMessage>(message).frame);
    if (!Advance(record, step.frame, step.handCounts, progress, kEventsPerFrame,
                 kEvents) ||
        (step.markedAction &&
         (record.steps.empty() ||
          !ValidMarkedAction(record, step, record.steps.back())))) {
      return {ReplayStatus::Invalid, {}};
    }
    record.steps.push_back(std::move(step));
  }
  const bool complete =
      record.abandoned ? progress.CanAbandon() : progress.outcome.has_value();
  if (reader.Remaining() != 0 || !complete) return {ReplayStatus::Invalid, {}};
  return {ReplayStatus::Ready, std::move(record)};
}

}  // namespace

/***************************************************************************
  函数名称：MakeReplayRecorder
  功    能：创建战斗回放录制器。
  输入参数：root：本轮执行的根行为；versions：游戏和内容版本；limits：数据大小及数量限制。
  返 回 值：由调用方独占的 ReplayCapture 实现。
  说    明：专用目录和限制配置用于后续录制及写入。
 ***************************************************************************/
std::unique_ptr<content::ReplayCapture> MakeReplayRecorder(
    fs::path root, ReplayVersions versions, ReplayLimits limits) {
  return std::make_unique<Recorder>(std::move(root), std::move(versions),
                                    limits);
}

/***************************************************************************
  函数名称：LoadReplay
  功    能：按冒险、战斗和尝试编号读取回放。
  输入参数：root：本轮执行的根行为；runId：本局冒险编号；battle：战斗场次；attempt：本场战斗的尝试编号。
  返 回 值：读取状态及可用的回放记录。
  说    明：只有 Ready 状态表示记录已成功发布。
 ***************************************************************************/
ReplayLoad LoadReplay(const fs::path& root, const std::string& runId,
                      battle::BattleId battle, std::uint64_t attempt) {
  if (root.empty() || !ValidRunId(runId) || battle == battle::BattleId{} ||
      attempt == 0) {
    return {ReplayStatus::Invalid, {}};
  }
  try {
    if (!fs::exists(fs::symlink_status(root)))
      return {ReplayStatus::Missing, {}};
    if (!PlainPath(root) || !fs::is_directory(root))
      return {ReplayStatus::Invalid, {}};
    const auto path = ReplayPath(root, runId, net::ToProtocol(battle), attempt);
    const auto status = fs::symlink_status(path);
    if (!fs::exists(status)) return {ReplayStatus::Missing, {}};
    if (!fs::is_regular_file(status) || !PlainPath(path))
      return {ReplayStatus::Invalid, {}};
    const auto size = fs::file_size(path);
    if (size < kHeaderBytes + kCrcBytes || size > kBattleBytes)
      return {ReplayStatus::Invalid, {}};
    std::ifstream input(path, std::ios::binary);
    if (!input) return {ReplayStatus::IoError, {}};
    Bytes bytes(static_cast<std::size_t>(size));
    if (!input.read(reinterpret_cast<char*>(bytes.data()),
                    static_cast<std::streamsize>(bytes.size()))) {
      return {input.bad() ? ReplayStatus::IoError : ReplayStatus::Invalid, {}};
    }
    if (input.peek() != std::ifstream::traits_type::eof())
      return {ReplayStatus::Invalid, {}};
    if (input.bad()) return {ReplayStatus::IoError, {}};
    return Parse(bytes, runId, net::ToProtocol(battle), attempt);
  } catch (...) {
    return {ReplayStatus::IoError, {}};
  }
}

/***************************************************************************
  函数名称：FlushReplayWrites
  功    能：等待后台回放写入完成。
  输入参数：无。
  返 回 值：无。
  说    明：只用于退出或测试，战斗中调用会阻塞当前流程。
 ***************************************************************************/
void FlushReplayWrites() { BackgroundWriter().Flush(); }

}  // namespace cts::records
