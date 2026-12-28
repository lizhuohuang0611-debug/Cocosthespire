/***************************************************************************
  文件名称：RunStatistics.cpp
  功    能：实现汇总冒险统计并编解码战报数据。
  调用关系：RunHistory、AdventureRun、AdventureSave 引用本文件的实现。
  说    明：对应 RunStatistics.h 的接口，文件内辅助逻辑服务于汇总冒险统计并编解码战报数据。
 ***************************************************************************/
#include "Content/RunStatistics.h"

#include <algorithm>
#include <set>
#include <string_view>
#include <utility>

namespace cts::content {
namespace {

using battle::BattleOutcome;
using battle::DeckEntry;

// 统计格式不含手牌、抽牌顺序、命令或 RNG。只有本地格式保存录像键。
constexpr std::string_view kOldMagic = "CTSREC1";
constexpr std::string_view kMagic = "CTSREC2";
constexpr std::string_view kReplayMagic = "CTSREC3";
constexpr std::string_view kAbandonedMagic = "CTSREC4";
constexpr std::size_t kMaxRunIdBytes = 96;
constexpr std::size_t kMaxSeats = 2;

/***************************************************************************
  类型名称：Writer
  功    能：保存写入器相关的字节。
  说    明：通过 Number、U8、U32 提供相关操作。
 ***************************************************************************/
struct Writer {
  std::string bytes;
  /***************************************************************************
    函数名称：Number
    功    能：编号。
    输入参数：n：64 位无符号整数参数；width：宽度。
    返 回 值：无。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  void Number(std::uint64_t n, unsigned width) {
    for (unsigned i = 0; i < width; ++i)
      bytes.push_back(static_cast<char>(n >> (8 * i) & 0xff));
  }
  /***************************************************************************
    函数名称：U8
    功    能：写入单字节整数。
    输入参数：n：64 位无符号整数参数。
    返 回 值：无。
    说    明：处理过程中调用 Number。
   ***************************************************************************/
  void U8(std::uint64_t n) { Number(n, 1); }
  /***************************************************************************
    函数名称：U32
    功    能：写入32 位无符号整数。
    输入参数：n：64 位无符号整数参数。
    返 回 值：无。
    说    明：处理过程中调用 Number。
   ***************************************************************************/
  void U32(std::uint64_t n) { Number(n, 4); }
  /***************************************************************************
    函数名称：U64
    功    能：写入64 位无符号整数。
    输入参数：n：64 位无符号整数参数。
    返 回 值：无。
    说    明：处理过程中调用 Number。
   ***************************************************************************/
  void U64(std::uint64_t n) { Number(n, 8); }
};

/***************************************************************************
  类型名称：Reader
  功    能：保存读取器相关的成功、字节。
  说    明：通过 Read、Number、U8 提供相关操作。
 ***************************************************************************/
struct Reader {
  /***************************************************************************
    函数名称：Reader
    功    能：初始化 Reader 对象，接收输入。
    输入参数：input：当前步骤的输入。
    返 回 值：无。
    说    明：由 Reader 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit Reader(std::string_view input) : bytes(input) {}
  bool ok = true;
  std::string_view bytes;
  /***************************************************************************
    函数名称：Read
    功    能：获取文本。
    输入参数：size：本次处理的大小。
    返 回 值：读取对应的文本。
    说    明：处理过程中调用 bytes.substr、bytes.remove_prefix。
   ***************************************************************************/
  std::string_view Read(std::size_t size) {
    if (!ok || size > bytes.size()) {
      ok = false;
      return {};
    }
    const auto out = bytes.substr(0, size);
    bytes.remove_prefix(size);
    return out;
  }
  /***************************************************************************
    函数名称：Number
    功    能：获取编号信息。
    输入参数：width：宽度。
    返 回 值：编号。
    说    明：处理过程中调用 Read。
   ***************************************************************************/
  std::uint64_t Number(unsigned width) {
    const auto data = Read(width);
    std::uint64_t out = 0;
    for (unsigned i = 0; i < data.size(); ++i) {
      out |= static_cast<std::uint64_t>(static_cast<unsigned char>(data[i]))
             << (8 * i);
    }
    return out;
  }
  /***************************************************************************
    函数名称：U8
    功    能：读取单字节整数。
    输入参数：无。
    返 回 值：本次读取的单字节整数。
    说    明：以 static_cast<std::uint8_t>(Number(1)) 为依据。
   ***************************************************************************/
  std::uint8_t U8() { return static_cast<std::uint8_t>(Number(1)); }
  /***************************************************************************
    函数名称：U32
    功    能：读取32 位无符号整数。
    输入参数：无。
    返 回 值：本次读取的32 位无符号整数。
    说    明：以 static_cast<std::uint32_t>(Number(4)) 为依据。
   ***************************************************************************/
  std::uint32_t U32() { return static_cast<std::uint32_t>(Number(4)); }
  /***************************************************************************
    函数名称：U64
    功    能：读取64 位无符号整数。
    输入参数：无。
    返 回 值：本次读取的64 位无符号整数。
    说    明：以 Number(8) 为依据。
   ***************************************************************************/
  std::uint64_t U64() { return Number(8); }
  /***************************************************************************
    函数名称：Bool
    功    能：读取布尔标记。
    输入参数：无。
    返 回 值：本次读取的布尔标记。
    说    明：以 value == 1 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool Bool() {
    const auto value = U8();
    if (value > 1) ok = false;
    return value == 1;
  }
  /***************************************************************************
    函数名称：Count
    功    能：获取数量信息。
    输入参数：cap：数量参数。
    返 回 值：数量。
    说    明：处理过程中调用 U32。
   ***************************************************************************/
  std::uint32_t Count(std::size_t cap) {
    const auto count = U32();
    if (count > cap) ok = false;
    return ok ? count : 0;
  }
};

/***************************************************************************
  函数名称：IsOutcome
  功    能：判断是否胜负。
  输入参数：outcome：战斗胜负。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于游戏内容中的汇总冒险统计并编解码战报数据。
 ***************************************************************************/
bool IsOutcome(std::optional<BattleOutcome> outcome) {
  return !outcome || *outcome == BattleOutcome::Victory ||
         *outcome == BattleOutcome::Defeat;
}

/***************************************************************************
  函数名称：Outcome
  功    能：胜负。
  输入参数：w：用于追加编码结果的写入器；outcome：战斗胜负。
  返 回 值：无。
  说    明：处理过程中调用 w.U8。
 ***************************************************************************/
void Outcome(Writer& w, std::optional<BattleOutcome> outcome) {
  w.U8(!outcome ? 0 : *outcome == BattleOutcome::Victory ? 1 : 2);
}

/***************************************************************************
  函数名称：Outcome
  功    能：获取胜负信息。
  输入参数：r：从当前游标读取字节的读取器。
  返 回 值：胜负结果，未取得结果时为空。
  说    明：处理过程中调用 r.U8。
 ***************************************************************************/
std::optional<BattleOutcome> Outcome(Reader& r) {
  switch (r.U8()) {
    case 0:
      return std::nullopt;
    case 1:
      return BattleOutcome::Victory;
    case 2:
      return BattleOutcome::Defeat;
    default:
      r.ok = false;
      return std::nullopt;
  }
}

/***************************************************************************
  函数名称：Card
  功    能：牌。
  输入参数：w：用于追加编码结果的写入器；value：待处理的值。
  返 回 值：无。
  说    明：处理过程中调用 w.U32、w.U8。
 ***************************************************************************/
void Card(Writer& w, DeckEntry value) {
  w.U32(static_cast<std::uint32_t>(value.definition));
  w.U8(value.upgraded);
}

/***************************************************************************
  函数名称：Card
  功    能：获取牌信息。
  输入参数：r：从当前游标读取字节的读取器。
  返 回 值：对应的永久牌组条目。
  说    明：处理过程中调用 r.U32、r.Bool。
 ***************************************************************************/
DeckEntry Card(Reader& r) {
  return {battle::CardDefinitionId{r.U32()}, r.Bool()};
}

/***************************************************************************
  函数名称：Totals
  功    能：总计。
  输入参数：w：用于追加编码结果的写入器；value：待处理的值。
  返 回 值：无。
  说    明：处理过程中调用 w.U64。
 ***************************************************************************/
void Totals(Writer& w, const Contribution& value) {
  w.U64(value.damage);
  w.U64(value.enemyBlock);
  w.U64(value.block);
  w.U64(value.taken);
  w.U64(value.healing);
  w.U64(value.plays);
  w.U64(value.downs);
  w.U64(value.allyPrevented);
  w.U64(value.allyBonus);
}

/***************************************************************************
  函数名称：Totals
  功    能：计算贡献中的总计。
  输入参数：r：从当前游标读取字节的读取器；withAid：是否带有支援。
  返 回 值：贡献。
  说    明：处理过程中调用 r.U64。
 ***************************************************************************/
Contribution Totals(Reader& r, bool withAid) {
  Contribution value{r.U64(), r.U64(), r.U64(), r.U64(),
                     r.U64(), r.U64(), r.U64()};
  if (withAid) {
    value.allyPrevented = r.U64();
    value.allyBonus = r.U64();
  }
  return value;
}

/***************************************************************************
  函数名称：Fight
  功    能：战斗。
  输入参数：w：用于追加编码结果的写入器；value：待处理的值。
  返 回 值：无。
  说    明：处理过程中调用 w.U64、w.U8、w.U32。
 ***************************************************************************/
void Fight(Writer& w, const FightStatistics& value) {
  w.U64(static_cast<std::uint64_t>(value.id));
  w.U8(value.stage);
  w.U8(value.floor);
  w.U8(static_cast<unsigned>(value.room));
  w.U32(value.rounds);
  Outcome(w, value.outcome);
  w.U64(value.unattributed);
  for (const auto& seat : value.seats) Totals(w, seat);
}

/***************************************************************************
  函数名称：Fight
  功    能：获取战斗信息。
  输入参数：r：从当前游标读取字节的读取器；seats：参战席位数；withAid：是否带有支援。
  返 回 值：战斗统计。
  说    明：处理过程中调用 r.U64、r.U8、r.U32。
 ***************************************************************************/
FightStatistics Fight(Reader& r, std::size_t seats, bool withAid) {
  FightStatistics out;
  out.id = battle::BattleId{r.U64()};
  out.stage = r.U8();
  out.floor = r.U8();
  out.room = static_cast<RoomType>(r.U8());
  out.rounds = r.U32();
  out.outcome = Outcome(r);
  out.unattributed = r.U64();
  for (std::size_t i = 0; i < seats; ++i)
    out.seats.push_back(Totals(r, withAid));
  return out;
}

/***************************************************************************
  函数名称：Valid
  功    能：检查是否合法。
  输入参数：value：待处理的值。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 IsOutcome、IsTerminalRun、forms.emplace。
 ***************************************************************************/
bool Valid(const RunStatistics& value) {
  if (value.id.empty() || value.id.size() > kMaxRunIdBytes ||
      !IsOutcome(value.outcome) || value.seats.empty() ||
      value.seats.size() > kMaxSeats ||
      value.fights.size() > kMaxStatisticsFights ||
      (IsTerminalRun(value) && value.active) ||
      (value.abandoned && (value.outcome || value.seats.size() != 1)) ||
      !std::all_of(value.id.begin(), value.id.end(),
                   [](unsigned char ch) { return ch >= 33 && ch <= 126; }))
    return false;
  std::set<battle::PlayerId> players;
  for (const auto& seat : value.seats) {
    if (seat.character == battle::CharacterDefinitionId{} ||
        !players.insert(seat.player).second ||
        seat.cards.size() > kMaxStatisticsCards ||
        seat.deck.size() > kMaxStatisticsDeck)
      return false;
    std::set<std::pair<battle::CardDefinitionId, bool>> forms;
    for (const auto& usage : seat.cards) {
      if (usage.card.definition == battle::CardDefinitionId{} || !usage.plays ||
          !forms.emplace(usage.card.definition, usage.card.upgraded).second)
        return false;
    }
    for (const auto& card : seat.deck)
      if (card.definition == battle::CardDefinitionId{}) return false;
  }
  std::set<battle::BattleId> fights;
  const auto validFight = [&](const FightStatistics& fight) {
    return fights.insert(fight.id).second && fight.stage >= 0 &&
           fight.stage <= 4 && fight.floor >= 0 && fight.floor <= 128 &&
           fight.room >= RoomType::Monster && fight.room <= RoomType::Dragon &&
           IsOutcome(fight.outcome) && fight.seats.size() == value.seats.size();
  };
  for (const auto& fight : value.fights) {
    if (!IsArchivedFight(fight) || !validFight(fight) ||
        (fight.abandoned &&
         (!value.abandoned || fight.outcome || &fight != &value.fights.back())))
      return false;
  }
  return !value.active ||
         (!value.active->abandoned && value.active->replayAttempt == 0 &&
          validFight(*value.active));
}

}  // namespace

/***************************************************************************
  函数名称：EncodeRunStatistics
  功    能：编码执行统计。
  输入参数：value：待处理的值；encoding：编码。
  返 回 值：编码执行统计对应的文本。
  说    明：处理过程中调用 Valid、w.bytes.append、w.U8。
 ***************************************************************************/
std::string EncodeRunStatistics(const RunStatistics& value,
                                RunStatisticsEncoding encoding) {
  if (!Valid(value) ||
      (value.abandoned && encoding == RunStatisticsEncoding::OnlineProjection))
    return {};
  const bool withReplay =
      encoding == RunStatisticsEncoding::Local &&
      (value.abandoned ||
       std::any_of(value.fights.begin(), value.fights.end(),
                   [](const auto& fight) { return fight.replayAttempt != 0; }));
  Writer w;
  w.bytes.append(value.abandoned ? kAbandonedMagic
                 : withReplay    ? kReplayMagic
                                 : kMagic);
  w.U8(value.id.size());
  w.bytes.append(value.id);
  w.U64(value.startedAt);
  w.U64(value.seed);
  w.U8(value.partial);
  w.U8(value.assisted);
  w.U8(value.allyPartial);
  Outcome(w, value.outcome);
  if (value.abandoned) w.U8(value.abandoned);
  w.U64(value.unattributed);
  w.U8(value.seats.size());
  for (const auto& seat : value.seats) {
    w.U64(static_cast<std::uint64_t>(seat.player));
    w.U32(static_cast<std::uint32_t>(seat.character));
    Totals(w, seat.totals);
    w.U32(seat.cards.size());
    for (const auto& card : seat.cards) {
      Card(w, card.card);
      w.U64(card.plays);
    }
    w.U32(seat.deck.size());
    for (const auto& card : seat.deck) Card(w, card);
  }
  w.U32(value.fights.size());
  for (const auto& fight : value.fights) {
    Fight(w, fight);
    if (withReplay) w.U64(fight.replayAttempt);
    if (value.abandoned) w.U8(fight.abandoned);
  }
  w.U8(value.active.has_value());
  if (value.active) Fight(w, *value.active);
  return w.bytes.size() <= kMaxStatisticsBytes ? std::move(w.bytes)
                                               : std::string{};
}

/***************************************************************************
  函数名称：DecodeRunStatistics
  功    能：解码执行统计。
  输入参数：bytes：待处理的字节序列；encoding：编码。
  返 回 值：整局的统计信息，未取得结果时为空。
  说    明：处理过程中调用 r.Read、r.U8、r.U64。
 ***************************************************************************/
std::optional<RunStatistics> DecodeRunStatistics(
    const std::string& bytes, RunStatisticsEncoding encoding) {
  if (bytes.size() > kMaxStatisticsBytes) return std::nullopt;
  Reader r(bytes);
  const auto magic = r.Read(kMagic.size());
  const bool withAbandon = magic == kAbandonedMagic;
  const bool withReplay = magic == kReplayMagic || withAbandon;
  if (withReplay && encoding == RunStatisticsEncoding::OnlineProjection)
    return std::nullopt;
  const bool withAid = magic == kMagic || withReplay;
  if (!withAid && magic != kOldMagic) return std::nullopt;
  RunStatistics out;
  const auto idSize = r.U8();
  if (!idSize || idSize > kMaxRunIdBytes) return std::nullopt;
  out.id = r.Read(idSize);
  out.startedAt = r.U64();
  out.seed = r.U64();
  out.partial = r.Bool();
  out.assisted = r.Bool();
  out.allyPartial = !withAid || r.Bool();
  out.outcome = Outcome(r);
  if (withAbandon) {
    out.abandoned = r.Bool();
    if (!out.abandoned) return std::nullopt;
  }
  out.unattributed = r.U64();
  const auto seats = r.U8();
  if (!r.ok || !seats || seats > kMaxSeats) return std::nullopt;
  for (unsigned i = 0; i < seats; ++i) {
    auto& seat = out.seats.emplace_back();
    seat.player = battle::PlayerId{r.U64()};
    seat.character = battle::CharacterDefinitionId{r.U32()};
    seat.totals = Totals(r, withAid);
    const auto usage = r.Count(kMaxStatisticsCards);
    for (unsigned j = 0; r.ok && j < usage; ++j)
      seat.cards.push_back({Card(r), r.U64()});
    const auto deck = r.Count(kMaxStatisticsDeck);
    for (unsigned j = 0; r.ok && j < deck; ++j) seat.deck.push_back(Card(r));
  }
  const auto fights = r.Count(kMaxStatisticsFights);
  for (unsigned i = 0; r.ok && i < fights; ++i) {
    auto& fight = out.fights.emplace_back(Fight(r, seats, withAid));
    if (withReplay) fight.replayAttempt = r.U64();
    if (withAbandon) fight.abandoned = r.Bool();
  }
  if (r.Bool()) out.active = Fight(r, seats, withAid);
  if (!r.ok || !r.bytes.empty() || !Valid(out)) return std::nullopt;
  return out;
}

}  // namespace cts::content
