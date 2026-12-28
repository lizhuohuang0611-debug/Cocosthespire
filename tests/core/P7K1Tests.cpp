/***************************************************************************
  文件名称：P7K1Tests.cpp
  功    能：检查固有牌在首轮和后续轮次的抽取。
  调用关系：独立CTest目标，使用真实BattleSystem开场及回合流程。
  说    明：固有只影响首局初始堆顶，不额外抽牌，不修改正常洗牌规则。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "Core/Contracts/BattleSystem.h"
#include "EventTestRegistry.h"

namespace {
namespace b = cts::battle;
namespace f = cts::test::event_fixture;
constexpr b::CardDefinitionId kInnate{900};
constexpr b::CardDefinitionId kUpgradeInnate{901};

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：实际条件；message：失败说明。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：Configure
  功    能：登记两类测试牌：两形态均固有、仅升级固有。
  输入参数：registry：测试注册表；draw：正常补牌数；extra：开战额外抽数，默认为 0。
  返 回 值：无。
  说    明：模拟蛇之戒指的抽牌时点，不复制B的正式遗物定义。
 ***************************************************************************/
void Configure(f::Registry& registry, unsigned draw, unsigned extra = 0) {
  registry.character.drawPerTurn = draw;
  registry.enemy.maxHp = 200;
  b::CardDefinition card{};
  card.id = kInnate;
  card.base.innate = true;
  card.base.effects = {
      b::PrimitiveEffectSpec{b::TargetBinding::Actor, b::GainBlockSpec{1}}};
  card.upgraded = card.base;
  registry.cards.push_back(card);
  card.id = kUpgradeInnate;
  card.base.innate = false;
  registry.cards.push_back(card);
  if (extra != 0) {
    registry.character.hooks.push_back(
        {b::HookPoint::BattleStarted,
         0,
         {b::PrimitiveEffectSpec{b::TargetBinding::Actor,
                                 b::DrawCardsSpec{extra}}}});
  }
}

/***************************************************************************
  函数名称：IsInnate
  功    能：判断是否固有。
  输入参数：card：卡牌控件。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：供P7K1相关用例使用。
 ***************************************************************************/
bool IsInnate(const b::CardView& card) {
  return card.definition == kInnate ||
         (card.definition == kUpgradeInnate && card.upgraded);
}
/***************************************************************************
  函数名称：CountInnate
  功    能：取得数量固有。
  输入参数：player：玩家席位标识。
  返 回 值：数量固有。
  说    明：供P7K1相关用例使用。
 ***************************************************************************/
std::size_t CountInnate(const b::PlayerView& player) {
  return std::count_if(player.hand.begin(), player.hand.end(), IsInnate);
}
/***************************************************************************
  函数名称：HandIds
  功    能：取得手牌编号集合。
  输入参数：player：玩家席位标识。
  返 回 值：b牌实例编号列表。
  说    明：供P7K1相关用例使用。
 ***************************************************************************/
std::vector<b::CardInstanceId> HandIds(const b::PlayerView& player) {
  std::vector<b::CardInstanceId> result;
  for (const auto& card : player.hand) result.push_back(card.id);
  return result;
}

/***************************************************************************
  函数名称：CheckFormsAndNextRound
  功    能：普通/升级独立标记，首手固有优先，第二轮不重复强制。
  输入参数：无。
  返 回 值：无。
  说    明：首手恰好两个固有，第二轮必须抽原堆中的两个非固有。
 ***************************************************************************/
void CheckFormsAndNextRound() {
  f::Registry registry;
  Configure(registry, 2);
  auto setup = f::Setup({{kUpgradeInnate, false},
                         {kInnate, false},
                         {f::kStrike, false},
                         {kUpgradeInnate, true}});
  b::BattleSystem core(registry);
  auto start = core.start(setup);
  Require(!start.error && !start.update.stopped && start.update.frame, "start");
  const auto first = core.snapshot();
  Require(first.players[0].hand.size() == 2 &&
              CountInnate(first.players[0]) == 2 &&
              first.players[0].piles.draw == 2,
          "exactly two innate cards in first hand, no extra draw");
  auto update = core.submit(
      f::kA, {first.stamp, f::kA, b::CommandId{1}, 1, b::EndTurnCommand{}});
  Require(!update.stopped && update.frame, "advance second round");
  auto second = core.snapshot();
  Require(second.stamp.round == 2 && second.players[0].hand.size() == 2 &&
              CountInnate(second.players[0]) == 0 &&
              second.players[0].piles.draw == 0,
          "no forced draw from discarded innate cards next round");
}

/***************************************************************************
  函数名称：CheckOverflowAndSeed
  功    能：固有超出首手数量时仍按正常数量抽取，且同种子确定。
  输入参数：无。
  返 回 值：无。
  说    明：未抽到的固有保留在初始堆，不丢失或额外加入手牌。
 ***************************************************************************/
void CheckOverflowAndSeed() {
  f::Registry registry;
  Configure(registry, 2);
  const auto setup = f::Setup({{kInnate, false},
                               {kInnate, true},
                               {kInnate, false},
                               {kUpgradeInnate, true},
                               {f::kStrike, false}});
  b::BattleSystem first(registry);
  b::BattleSystem replay(registry);
  auto a = first.start(setup);
  auto b = replay.start(setup);
  Require(!a.error && !a.update.stopped && a.update.frame && !b.error &&
              !b.update.stopped && b.update.frame,
          "start/replay");
  const auto x = first.snapshot().players[0];
  const auto y = replay.snapshot().players[0];
  Require(x.hand.size() == 2 && CountInnate(x) == 2 && x.piles.draw == 3 &&
              HandIds(x) == HandIds(y),
          "seeded overflow priority");
}

/***************************************************************************
  函数名称：CheckExtraDrawAndSeats
  功    能：开战额外抽牌保持原数量，两席位的固有安排相互独立。
  输入参数：无。
  返 回 值：无。
  说    明：每席正常抽3、开战额外抽2，总计5，另有2张在抽牌堆。
 ***************************************************************************/
void CheckExtraDrawAndSeats() {
  f::Registry registry;
  Configure(registry, 3, 2);
  auto setup = f::Setup({{kInnate, false},
                         {kInnate, true},
                         {kUpgradeInnate, true},
                         {f::kStrike, false},
                         {f::kStrike, false},
                         {f::kDraw, false},
                         {f::kBurn, false}});
  setup.players.push_back({f::kB,
                           f::kCharacter,
                           50,
                           60,
                           {{kUpgradeInnate, true},
                            {kUpgradeInnate, false},
                            {f::kStrike, false},
                            {f::kStrike, false},
                            {f::kDraw, false},
                            {f::kDraw, false},
                            {f::kBurn, false}},
                           {}});
  b::BattleSystem core(registry);
  const auto start = core.start(setup);
  Require(!start.error && !start.update.stopped && start.update.frame,
          "start two seats");
  const auto snap = core.snapshot();
  Require(snap.players[0].hand.size() == 5 && snap.players[0].piles.draw == 2 &&
              CountInnate(snap.players[0]) == 3 &&
              snap.players[1].hand.size() == 5 &&
              snap.players[1].piles.draw == 2 &&
              CountInnate(snap.players[1]) == 1,
          "normal + extra counts and seat isolation");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：检查固有牌在首轮和后续轮次的抽取。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckFormsAndNextRound();
    CheckOverflowAndSeed();
    CheckExtraDrawAndSeats();
    std::cout << "[PASS] P7 K1 innate opening priority\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
