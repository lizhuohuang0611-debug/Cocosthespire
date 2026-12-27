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

struct Writer {
  std::string bytes;
  void Number(std::uint64_t n, unsigned width) {
    for (unsigned i = 0; i < width; ++i)
      bytes.push_back(static_cast<char>(n >> (8 * i) & 0xff));
  }
  void U8(std::uint64_t n) { Number(n, 1); }
  void U32(std::uint64_t n) { Number(n, 4); }
  void U64(std::uint64_t n) { Number(n, 8); }
};

struct Reader {
  explicit Reader(std::string_view input) : bytes(input) {}
  bool ok = true;
  std::string_view bytes;
  std::string_view Read(std::size_t size) {
    if (!ok || size > bytes.size()) {
      ok = false;
      return {};
    }
    const auto out = bytes.substr(0, size);
    bytes.remove_prefix(size);
    return out;
  }
  std::uint64_t Number(unsigned width) {
    const auto data = Read(width);
    std::uint64_t out = 0;
    for (unsigned i = 0; i < data.size(); ++i) {
      out |= static_cast<std::uint64_t>(static_cast<unsigned char>(data[i]))
             << (8 * i);
    }
    return out;
  }
  std::uint8_t U8() { return static_cast<std::uint8_t>(Number(1)); }
  std::uint32_t U32() { return static_cast<std::uint32_t>(Number(4)); }
  std::uint64_t U64() { return Number(8); }
  bool Bool() {
    const auto value = U8();
    if (value > 1) ok = false;
    return value == 1;
  }
  std::uint32_t Count(std::size_t cap) {
    const auto count = U32();
    if (count > cap) ok = false;
    return ok ? count : 0;
  }
};

bool IsOutcome(std::optional<BattleOutcome> outcome) {
  return !outcome || *outcome == BattleOutcome::Victory ||
         *outcome == BattleOutcome::Defeat;
}

void Outcome(Writer& w, std::optional<BattleOutcome> outcome) {
  w.U8(!outcome ? 0 : *outcome == BattleOutcome::Victory ? 1 : 2);
}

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

void Card(Writer& w, DeckEntry value) {
  w.U32(static_cast<std::uint32_t>(value.definition));
  w.U8(value.upgraded);
}

DeckEntry Card(Reader& r) {
  return {battle::CardDefinitionId{r.U32()}, r.Bool()};
}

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

Contribution Totals(Reader& r, bool withAid) {
  Contribution value{r.U64(), r.U64(), r.U64(), r.U64(),
                     r.U64(), r.U64(), r.U64()};
  if (withAid) {
    value.allyPrevented = r.U64();
    value.allyBonus = r.U64();
  }
  return value;
}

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
