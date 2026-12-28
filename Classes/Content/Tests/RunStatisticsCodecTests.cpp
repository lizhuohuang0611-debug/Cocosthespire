/***************************************************************************
  文件名称：RunStatisticsCodecTests.cpp
  功    能：验证执行统计编解码相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 RunStatistics 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <iostream>
#include <stdexcept>
#include <string>

#include "Content/RunStatistics.h"

namespace {
using namespace cts::content;
using namespace cts::battle;

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：Codec
  功    能：编解码。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 EncodeRunStatistics、DecodeRunStatistics、Check。
 ***************************************************************************/
void Codec() {
  const DeckEntry strike{CardDefinitionId{65537}, true};
  RunStatistics recap;
  recap.id = "recap-regression-1";
  recap.startedAt = 789;
  recap.seed = 42;
  recap.partial = true;
  recap.unattributed = 9;
  recap.seats = {{PlayerId{1},
                  CharacterDefinitionId{1},
                  {28, 2, 3, 4, 5, 6, 1},
                  {{strike, 6}},
                  {strike}},
                 {PlayerId{2},
                  CharacterDefinitionId{2},
                  {10, 0, 7, 8, 9, 0, 0},
                  {},
                  {strike}}};
  recap.fights = {{BattleId{1},
                   1,
                   2,
                   RoomType::Monster,
                   3,
                   BattleOutcome::Victory,
                   7,
                   {{21, 2, 3, 4, 5, 6, 1}, {8}}}};
  recap.active = FightStatistics{BattleId{2},  1, 3,         RoomType::Elite, 1,
                                 std::nullopt, 2, {{7}, {2}}};
  recap.seats[0].totals.allyPrevented = 13;
  recap.seats[1].totals.allyBonus = 7;
  recap.active->seats[0].allyPrevented = 3;

  const auto online =
      EncodeRunStatistics(recap, RunStatisticsEncoding::OnlineProjection);
  const auto decoded = DecodeRunStatistics(online);
  Check(
      decoded && EncodeRunStatistics(*decoded) == online && decoded->partial &&
          decoded->active && decoded->active->seats[1].damage == 2 &&
          decoded->seats[0].deck[0].upgraded &&
          decoded->seats[0].totals.downs == 1 &&
          decoded->fights[0].outcome == BattleOutcome::Victory &&
          decoded->seats[0].totals.allyPrevented == 13 &&
          decoded->seats[1].totals.allyBonus == 7 &&
          decoded->active->seats[0].allyPrevented == 3 && !decoded->allyPartial,
      "live online recap must round-trip all contribution, card, and fight values");
  Check(!DecodeRunStatistics(online + 'x') &&
            !DecodeRunStatistics(online.substr(0, online.size() - 1)) &&
            !DecodeRunStatistics(std::string(kMaxStatisticsBytes + 1, 'x')),
        "invalid or oversized payload must be rejected");
  for (std::size_t i = 0; i < online.size(); ++i)
    Check(!DecodeRunStatistics(online.substr(0, i)),
          "truncated recap accepted");

  recap.outcome = BattleOutcome::Defeat;
  Check(EncodeRunStatistics(recap).empty(),
        "terminal recap cannot contain a live fight");
  recap.active.reset();
  const auto stable = EncodeRunStatistics(recap);
  const auto oldStable = DecodeRunStatistics(stable);
  Check(stable.compare(0, 7, "CTSREC2") == 0 && oldStable &&
            oldStable->outcome == BattleOutcome::Defeat &&
            oldStable->fights[0].replayAttempt == 0,
        "old terminal records have no local recording reference");
  recap.fights[0].replayAttempt = 0xfedcba9876543210ULL;
  const auto local = EncodeRunStatistics(recap);
  const auto localValue = DecodeRunStatistics(local);
  Check(local.compare(0, 7, "CTSREC3") == 0 && localValue &&
            localValue->fights[0].replayAttempt ==
                recap.fights[0].replayAttempt &&
            EncodeRunStatistics(*localValue) == local,
        "local records must retain the exact 64-bit attempt key");
  Check(
      EncodeRunStatistics(recap, RunStatisticsEncoding::OnlineProjection) ==
              stable &&
          DecodeRunStatistics(stable, RunStatisticsEncoding::OnlineProjection)
              .has_value() &&
          !DecodeRunStatistics(local, RunStatisticsEncoding::OnlineProjection),
      "wire projection must preserve CTSREC2 and treat recording references as local-only");
  for (std::size_t i = 0; i < local.size(); ++i)
    Check(!DecodeRunStatistics(local.substr(0, i)),
          "truncated local recording reference accepted");
  recap.outcome.reset();
  recap.active = *decoded->active;
  recap.active->replayAttempt = 1;
  Check(EncodeRunStatistics(recap).empty(),
        "active fights cannot acquire persistent references");
  recap.active.reset();
  recap.seats[1].player = recap.seats[0].player;
  Check(EncodeRunStatistics(recap).empty(), "duplicate seat IDs are rejected");
  recap.seats.resize(1);
  recap.fights[0].seats.resize(1);
  recap.fights.push_back(recap.fights.front());
  Check(EncodeRunStatistics(recap).empty(), "duplicate fight IDs are rejected");
}
/***************************************************************************
  函数名称：AbandonedCodec
  功    能：已放弃编解码。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、IsTerminalRun、EncodeRunStatistics。
 ***************************************************************************/
void AbandonedCodec() {
  RunStatistics recap;
  recap.id = "abandoned";
  recap.seats = {{PlayerId{1}, CharacterDefinitionId{1}, {}, {}, {}}};
  recap.abandoned = true;
  Check(IsTerminalRun(recap) && !recap.outcome,
        "abandonment is terminal without a win/loss");
  const auto withoutFight = EncodeRunStatistics(recap);
  const auto decodedWithoutFight = DecodeRunStatistics(withoutFight);
  Check(withoutFight.compare(0, 7, "CTSREC4") == 0 && decodedWithoutFight &&
            decodedWithoutFight->abandoned && !decodedWithoutFight->outcome &&
            decodedWithoutFight->fights.empty(),
        "abandoning on the map cannot invent a fight or run outcome");

  recap.fights = {{BattleId{1},
                   1,
                   2,
                   RoomType::Monster,
                   3,
                   BattleOutcome::Victory,
                   0,
                   {{21}},
                   77},
                  {BattleId{2},
                   1,
                   3,
                   RoomType::Elite,
                   2,
                   std::nullopt,
                   0,
                   {{12}},
                   88,
                   true}};
  const auto bytes = EncodeRunStatistics(recap);
  const auto decoded = DecodeRunStatistics(bytes);
  Check(
      bytes.compare(0, 7, "CTSREC4") == 0 && decoded && decoded->abandoned &&
          !decoded->active && decoded->fights.size() == 2 &&
          !decoded->fights.front().abandoned &&
          decoded->fights.front().outcome == BattleOutcome::Victory &&
          decoded->fights.front().replayAttempt == 77 &&
          IsArchivedFight(decoded->fights.back()) &&
          decoded->fights.back().abandoned && !decoded->fights.back().outcome &&
          decoded->fights.back().seats[0].damage == 12 &&
          decoded->fights.back().replayAttempt == 88 &&
          EncodeRunStatistics(*decoded) == bytes,
      "abandoned records retain genuine previous outcomes, partial contribution, and local replay keys");
  Check(
      EncodeRunStatistics(recap, RunStatisticsEncoding::OnlineProjection)
              .empty() &&
          !DecodeRunStatistics(bytes, RunStatisticsEncoding::OnlineProjection),
      "online projection must reject abandonment rather than downgrade it");
  for (std::size_t i = 0; i < bytes.size(); ++i)
    Check(!DecodeRunStatistics(bytes.substr(0, i)),
          "truncated abandoned record accepted");
  auto invalid = bytes;
  const auto runFlag = 7 + 1 + recap.id.size() + 8 + 8 + 4;
  invalid[runFlag] = 0;
  Check(!DecodeRunStatistics(invalid),
        "CTSREC4 must be reserved for abandoned runs");
  invalid = bytes;
  invalid[bytes.size() - 2] = 2;
  Check(!DecodeRunStatistics(invalid),
        "abandoned fight flag must be a strict boolean");

  recap.abandoned = false;
  Check(EncodeRunStatistics(recap).empty(),
        "an unfinished run cannot contain an abandoned fight");
  recap.abandoned = true;
  recap.outcome = BattleOutcome::Defeat;
  Check(EncodeRunStatistics(recap).empty(),
        "an abandoned run cannot have a real run outcome");
  recap.outcome.reset();
  recap.fights.back().outcome = BattleOutcome::Victory;
  Check(EncodeRunStatistics(recap).empty(),
        "an abandoned fight cannot have a real battle outcome");
  recap.fights.back().outcome.reset();
  recap.active = recap.fights.back();
  recap.fights.pop_back();
  Check(EncodeRunStatistics(recap).empty(),
        "an abandoned run cannot still have an active fight");
}

/***************************************************************************
  函数名称：LegacyCodec
  功    能：旧版编解码。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 write、DecodeRunStatistics、Check。
 ***************************************************************************/
void LegacyCodec() {
  std::string old = "CTSREC1";
  const auto write = [&](std::uint64_t value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i)
      old.push_back(static_cast<char>((value >> (i * 8)) & 0xff));
  };
  write(3, 1);
  old += "old";
  write(100, 8);
  write(42, 8);  // 开始时间和种子
  write(0, 1);
  write(0, 1);
  write(1, 1);  // 部分记录、辅助标记、胜负
  write(0, 8);
  write(1, 1);  // 未归属伤害和席位
  write(1, 8);
  write(1, 4);  // 席位与角色
  write(17, 8);
  for (int i = 0; i < 6; ++i) write(0, 8);  // 旧版贡献计数
  write(0, 4);
  write(0, 4);
  write(0, 4);
  write(0, 1);  // 使用记录、牌组、战斗列表、无进行中战斗
  const auto archived = DecodeRunStatistics(old);
  Check(
      archived && archived->allyPartial &&
          archived->outcome == BattleOutcome::Victory &&
          archived->seats[0].totals.damage == 17 &&
          archived->seats[0].totals.allyPrevented == 0,
      "existing CTSREC1 archives must remain readable without backfilling assistance");
  const auto current = DecodeRunStatistics(EncodeRunStatistics(*archived));
  Check(
      current && current->allyPartial && current->seats[0].totals.damage == 17,
      "upgraded history must preserve the old record's assistance-coverage marker");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行执行统计编解码相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    Codec();
    AbandonedCodec();
    LegacyCodec();
    std::cout
        << "[PASS] Run recap codec: live round-trip, stable records, strict and bounded decoding\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
  }
}
