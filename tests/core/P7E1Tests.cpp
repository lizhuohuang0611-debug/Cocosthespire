/***************************************************************************
  文件名称：P7E1Tests.cpp
  功    能：检查抽牌堆和弃牌堆选择的合法性。
  调用关系：独立CTest目标，使用真实BattleSystem和测试内容注册表。
  说    明：不替代B的正式卡牌测试；不依赖Cocos界面。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <variant>
#include <vector>

#include "Core/Contracts/BattleSystem.h"
#include "EventTestRegistry.h"

namespace {
namespace b = cts::battle;
namespace f = cts::test::event_fixture;
constexpr b::CardDefinitionId kConditional{999};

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
  功    能：登记测试专用的无目标群攻牌，普通和升级均受同一条件限制。
  输入参数：registry：测试注册表；cost：普通费用，默认为 0。
  返 回 值：无。
  说    明：伤害为测试值，正式#302的定义由B提交。
 ***************************************************************************/
void Configure(f::Registry& registry, int cost = 0) {
  registry.enemy.maxHp = 200;
  b::CardDefinition card{};
  card.id = kConditional;
  card.base.energyCost = cost;
  card.base.playCondition = b::PlayCondition::OwnDrawEmpty;
  card.base.effects = {b::PrimitiveEffectSpec{
      b::TargetBinding::AllLivingEnemies, b::DealDamageSpec{6}}};
  card.upgraded = card.base;
  card.upgraded->effects = {b::PrimitiveEffectSpec{
      b::TargetBinding::AllLivingEnemies, b::DealDamageSpec{9}}};
  registry.cards.push_back(card);
}

/***************************************************************************
  函数名称：CheckRejected
  功    能：验证正常规则拒绝不发布新帧、不停止战斗、不改变公开状态。
  输入参数：core：真实战斗；command：原始命令；expected：回执错误。
  返 回 值：无。
  说    明：同时重发原命令，验证原拒绝回执幂等。
 ***************************************************************************/
void CheckRejected(b::BattleSystem& core, const b::CommandEnvelope& command,
                   b::CommandError expected) {
  const auto before = core.snapshot();
  const auto update = core.submit(f::kA, command);
  Require(!update.stopped && !update.frame && update.results.size() == 1,
          "rejection must not stop or publish");
  const auto& result = update.results.front();
  Require(result.state == b::CommandState::Rejected &&
              result.error == expected &&
              result.version == before.stamp.version,
          "rejected receipt and unchanged version");
  const auto after = core.snapshot();
  Require(
      after.stamp.version == before.stamp.version &&
          after.lastEvent == before.lastEvent &&
          after.players[0].energy == before.players[0].energy &&
          after.players[0].hand.size() == before.players[0].hand.size() &&
          after.players[0].hand.front().id ==
              before.players[0].hand.front().id &&
          after.players[0].piles.draw == before.players[0].piles.draw &&
          after.players[0].piles.discard == before.players[0].piles.discard &&
          after.enemies[0].combatant.hp == before.enemies[0].combatant.hp,
      "rejection must preserve published state");
  const auto replay = core.submit(f::kA, command);
  Require(!replay.stopped && !replay.frame && replay.results.size() == 1 &&
              replay.results.front().state == b::CommandState::Rejected &&
              replay.results.front().error == expected &&
              replay.results.front().version == result.version &&
              replay.results.front().nextExpectedSequence ==
                  result.nextExpectedSequence,
          "rejected command replay must be idempotent");
}

/***************************************************************************
  函数名称：CheckOwnDrawNonempty
  功    能：验证即使零费、队友抽牌堆为空，本人抽牌堆非空仍拒绝。
  输入参数：无。
  返 回 值：无。
  说    明：使用全同定义的牌组，不依赖洗牌顺序。
 ***************************************************************************/
void CheckOwnDrawNonempty() {
  f::Registry registry;
  Configure(registry);
  registry.character.drawPerTurn = 1;
  auto setup = f::Setup({{kConditional, false}, {kConditional, false}});
  setup.players.push_back(
      {f::kB, f::kCharacter, 50, 60, {{kConditional, false}}, {}});
  b::BattleSystem core(registry);
  const auto start = core.start(setup);
  Require(!start.error && !start.update.stopped && start.update.frame,
          "start A/B");
  const auto snap = core.snapshot();
  Require(snap.players[0].piles.draw == 1 && snap.players[1].piles.draw == 0,
          "own and partner draw piles must differ");
  const b::CommandEnvelope command{
      snap.stamp, f::kA, b::CommandId{1}, 1,
      b::PlayCardCommand{snap.players[0].hand.front().id, {}}};
  CheckRejected(core, command, b::CommandError::InvalidChoice);
}

/***************************************************************************
  函数名称：CheckOwnDrawEmpty
  功    能：验证本人空抽牌堆、弃牌堆非空时允许出牌且不主动洗牌。
  输入参数：upgraded：是否使用升级形态。
  返 回 值：无。
  说    明：检查错误目标、正常群攻、费用扣除、事件及弃牌归宿。
 ***************************************************************************/
void CheckOwnDrawEmpty(bool upgraded) {
  f::Registry registry;
  Configure(registry, 1);
  registry.character.drawPerTurn = 2;
  auto setup = f::Setup({{kConditional, upgraded}, {kConditional, upgraded}});
  setup.encounter.push_back(f::kEnemy);
  b::BattleSystem core(registry);
  const auto start = core.start(setup);
  Require(!start.error && !start.update.stopped && start.update.frame,
          "start solo");
  auto snap = core.snapshot();
  Require(snap.players[0].piles.draw == 0 && snap.players[0].hand.size() == 2,
          "opening draw empty");
  CheckRejected(core,
                {snap.stamp, f::kA, b::CommandId{1}, 1,
                 b::PlayCardCommand{snap.players[0].hand.front().id,
                                    {snap.enemies[0].combatant.id}}},
                b::CommandError::InvalidTarget);
  for (int i = 0; i < 2; ++i) {
    snap = core.snapshot();
    const auto sequence = static_cast<unsigned>(i + 2);
    const b::CommandEnvelope command{
        snap.stamp, f::kA, b::CommandId{sequence}, sequence,
        b::PlayCardCommand{snap.players[0].hand.front().id, {}}};
    const auto update = core.submit(f::kA, command);
    Require(!update.stopped && update.frame && !update.results.empty() &&
                update.results.front().state == b::CommandState::Resolved,
            "empty draw must permit play");
    const auto& frame = *update.frame;
    const auto& after = frame.snapshot;
    Require(
        after.players[0].energy == snap.players[0].energy - 1 &&
            after.players[0].piles.draw == 0 &&
            after.players[0].piles.discard == static_cast<unsigned>(i + 1) &&
            after.players[0].hand.size() == static_cast<unsigned>(1 - i) &&
            after.players[0].combatant.hp == snap.players[0].combatant.hp,
        "pay once, no reshuffle, ordinary discard");
    for (std::size_t j = 0; j < after.enemies.size(); ++j) {
      Require(after.enemies[j].combatant.hp ==
                  snap.enemies[j].combatant.hp - (upgraded ? 9 : 6),
              "group attack once per living enemy");
    }
    const auto played = std::count_if(
        frame.events.begin(), frame.events.end(), [](const auto& event) {
          return std::holds_alternative<b::CardPlayedEvent>(event.data);
        });
    Require(played == 1, "one CardPlayedEvent");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：检查抽牌堆和弃牌堆选择的合法性。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckOwnDrawNonempty();
    CheckOwnDrawEmpty(false);
    CheckOwnDrawEmpty(true);
    std::cout << "[PASS] P7 E1 play condition\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
