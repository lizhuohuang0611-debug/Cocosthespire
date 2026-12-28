/***************************************************************************
  文件名称：P8M2Tests.cpp
  功    能：检查筛选后的选择候选与实例身份。
  调用关系：独立CTest；分别走真实BattleSystem和ChoiceSystem。
  说    明：正式牌的定义及数值仍由B实现；不依赖Cocos。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <variant>
#include <vector>

#include "Battle/Systems/ChoiceSystem.h"
#include "Core/Contracts/BattleSystem.h"
#include "Model/BattleState.h"
#include "EventTestRegistry.h"

namespace {
namespace b = cts::battle;
namespace f = cts::test::event_fixture;
constexpr b::CardDefinitionId kSelect{910};
constexpr b::CardDefinitionId kRandom{911};
constexpr b::CardDefinitionId kAll{912};
constexpr b::CardDefinitionId kNoMatch{913};

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：Configure
  功    能：创建四张测试定义，覆盖筛选、自动随机、全部及空白名单。
  输入参数：registry：测试注册表。
  返 回 值：无。
  说    明：白名单以定义ID表达，两个同名实例仍各自独立。
 ***************************************************************************/
void Configure(f::Registry& registry) {
  b::CardDefinition card{};
  card.id = kSelect;
  b::RequestChoiceSpec request{{b::TargetDomain::OwnHand, 1, 1}};
  request.allowedDefinitions = std::vector<b::CardDefinitionId>{f::kStrike};
  card.base.effects = {
      b::PrimitiveEffectSpec{b::TargetBinding::Actor, request},
      b::PrimitiveEffectSpec{
          b::TargetBinding::ChoiceTargets,
          b::MoveChosenCardsSpec{b::CardZone::Discard, true}},
      b::PrimitiveEffectSpec{b::TargetBinding::Actor, b::GainBlockSpec{2}}};
  registry.cards.push_back(card);

  b::AutomaticCardSelectionSpec automatic;
  automatic.destination = b::CardZone::Exhaust;
  automatic.allowedDefinitions = std::vector<b::CardDefinitionId>{f::kStrike};
  card.id = kRandom;
  card.base.effects = {
      b::PrimitiveEffectSpec{b::TargetBinding::Actor, automatic}};
  registry.cards.push_back(card);
  automatic.mode = b::CardSelectionMode::All;
  automatic.destination = b::CardZone::Discard;
  automatic.allowedDefinitions.reset();
  card.id = kAll;
  card.base.effects = {
      b::PrimitiveEffectSpec{b::TargetBinding::Actor, automatic}};
  registry.cards.push_back(card);
  automatic.allowedDefinitions = std::vector<b::CardDefinitionId>{};
  card.id = kNoMatch;
  card.base.effects = {
      b::PrimitiveEffectSpec{b::TargetBinding::Actor, automatic},
      b::PrimitiveEffectSpec{b::TargetBinding::Actor, b::GainBlockSpec{3}}};
  registry.cards.push_back(card);
}

/***************************************************************************
  函数名称：Submit
  功    能：通过公开入口提交权威命令。
  输入参数：core：执行战斗规则的核心对象；sequence：消息序号；command：待提交的战斗操作。
  返 回 值：战斗更新。
  说    明：不使用客户端伪造候选。
 ***************************************************************************/
b::BattleUpdate Submit(b::BattleSystem& core, std::uint64_t sequence,
                       b::BattleCommand command) {
  return core.submit(
      f::kA, {core.snapshot().stamp, f::kA, b::CommandId{sequence}, sequence,
              std::move(command)});
}

/***************************************************************************
  函数名称：CheckFilteredSelection
  功    能：验证过滤后的公开候选与仅选择不会移动牌。
  输入参数：无。
  返 回 值：无。
  说    明：越权选项被拒绝、重试成功；两个打击实例都合法。
 ***************************************************************************/
void CheckFilteredSelection() {
  f::Registry registry;
  Configure(registry);
  b::BattleSystem core(registry);
  auto setup = f::Setup({{kSelect, false},
                         {f::kStrike, false},
                         {f::kDraw, false},
                         {f::kStrike, true}});
  setup.players.push_back(
      {f::kB, f::kCharacter, 50, 60, {{f::kStrike, false}}, {}});
  const auto start = core.start(setup);
  Require(!start.error && start.update.frame && !start.update.stopped, "start");
  auto update = Submit(core, 1, b::PlayCardCommand{b::CardInstanceId{1}, {}});
  Require(update.frame && !update.stopped && core.snapshot().pendingChoice,
          "filtered wait");
  const auto pending = *core.snapshot().pendingChoice;
  Require(pending.cardOptions.size() == 2 && pending.options.size() == 2,
          "only two own attack definitions shown");
  for (const auto& card : pending.cardOptions) {
    Require(card.definition == f::kStrike, "filtered definition only");
  }
  const auto version = core.snapshot().stamp.version;
  update = Submit(
      core, 2, b::ChooseCardsCommand{pending.request, {b::CardInstanceId{3}}});
  Require(!update.frame && !update.stopped && !update.results.empty() &&
              update.results.front().state == b::CommandState::Rejected &&
              core.snapshot().stamp.version == version,
          "filtered-out instance rejected");
  update = Submit(
      core, 3, b::ChooseCardsCommand{pending.request, {b::CardInstanceId{5}}});
  Require(!update.frame && !update.stopped && !update.results.empty() &&
              update.results.front().state == b::CommandState::Rejected,
          "partner instance rejected");
  update = Submit(
      core, 4, b::ChooseCardsCommand{pending.request, {b::CardInstanceId{4}}});
  Require(update.frame && !update.stopped && !core.snapshot().pendingChoice &&
              core.snapshot().players[0].hand.size() == 3 &&
              core.snapshot().players[0].piles.discard == 1 &&
              core.snapshot().players[1].hand.size() == 1 &&
              core.snapshot().players[0].combatant.block == 2,
          "select only does not move chosen card");
}

/***************************************************************************
  函数名称：CheckAutomaticPublic
  功    能：从正式出牌入口验证三种自动选择结果。
  输入参数：id：卡牌定义编号；expected：预期剩余手牌数。
  返 回 值：无。
  说    明：非交互效果不生成选择请求，重发不再移动。
 ***************************************************************************/
void CheckAutomaticPublic(b::CardDefinitionId id, std::size_t expected) {
  f::Registry registry;
  Configure(registry);
  b::BattleSystem core(registry);
  const auto start = core.start(f::Setup({{id, false},
                                          {f::kStrike, false},
                                          {f::kDraw, false},
                                          {f::kStrike, true}}));
  Require(!start.error && start.update.frame && !start.update.stopped,
          "auto start");
  const b::CommandEnvelope command{
      core.snapshot().stamp, f::kA, b::CommandId{1}, 1,
      b::PlayCardCommand{b::CardInstanceId{1}, {}}};
  const auto update = core.submit(f::kA, command);
  Require(update.frame && !update.stopped && !core.snapshot().pendingChoice &&
              core.snapshot().players[0].hand.size() == expected,
          "automatic selection resolves without waiting");
  const auto snap = core.snapshot();
  if (id == kRandom) {
    Require(snap.players[0].piles.exhaust == 1 &&
                snap.players[0].piles.discard == 1,
            "one random exhaust");
    Require(
        std::any_of(snap.players[0].hand.begin(), snap.players[0].hand.end(),
                    [](const auto& c) { return c.definition == f::kDraw; }),
        "non-matching definition not exhausted");
  } else if (id == kAll) {
    Require(snap.players[0].piles.discard == 4,
            "all other hand cards discarded");
  } else {
    Require(snap.players[0].piles.discard == 1 &&
                snap.players[0].combatant.block == 3,
            "empty whitelist skips move but later effect executes");
  }
  const auto duplicate = core.submit(f::kA, command);
  Require(!duplicate.frame && !duplicate.stopped &&
              core.snapshot().stamp.version == snap.stamp.version,
          "replay no second automatic selection");
}

/***************************************************************************
  函数名称：MakeState
  功    能：构造直接规则测试的最小合法双人值状态。
  输入参数：无。
  返 回 值：独立BattleState。
  说    明：同定义双实例、结算区实例和队友实例均可区分。
 ***************************************************************************/
b::BattleState MakeState() {
  b::BattleState state;
  state.phase = b::BattlePhase::PlayerAction;
  b::PlayerState a;
  a.player = f::kA;
  a.entity = b::EntityId{1};
  a.hp = a.maxHp = 50;
  a.piles.hand = {b::CardInstanceId{2}, b::CardInstanceId{1},
                  b::CardInstanceId{3}};
  a.piles.resolving = {b::CardInstanceId{4}};
  a.effectRandom.seed(2026);
  b::PlayerState partner;
  partner.player = f::kB;
  partner.entity = b::EntityId{2};
  partner.hp = partner.maxHp = 50;
  partner.piles.hand = {b::CardInstanceId{5}};
  b::EnemyState enemy;
  enemy.entity = b::EntityId{3};
  enemy.hp = enemy.maxHp = 40;
  state.players = {a, partner};
  state.enemies = {enemy};
  state.cardInstances = {{b::CardInstanceId{1}, f::kStrike, f::kA, false},
                         {b::CardInstanceId{2}, f::kStrike, f::kA, true},
                         {b::CardInstanceId{3}, f::kDraw, f::kA, false},
                         {b::CardInstanceId{4}, kAll, f::kA, false},
                         {b::CardInstanceId{5}, f::kStrike, f::kB, false}};
  return state;
}

/***************************************************************************
  函数名称：CheckAtomicAndRandom
  功    能：检验真实自动选择的顺序、计数、随机流隔离及空候选。
  输入参数：无。
  返 回 值：无。
  说    明：直接读核心值状态只用于测试，生产调用由行为执行器完成。
 ***************************************************************************/
void CheckAtomicAndRandom() {
  auto state = MakeState();
  auto repeat = state;
  b::AutomaticCardSelectionSpec spec;
  spec.allowedDefinitions = std::vector<b::CardDefinitionId>{f::kStrike};
  const auto shuffle = state.players[0].shuffleRandom;
  const auto partner_random = state.players[1].effectRandom;
  const auto enemy_random = state.enemyDecisionRandom;
  Require(b::ApplyAutomaticCardSelection(state, f::kA, spec) ==
                  b::ChoiceMoveResult::Moved &&
              b::ApplyAutomaticCardSelection(repeat, f::kA, spec) ==
                  b::ChoiceMoveResult::Moved,
          "random selection applied");
  auto& owner = state.players[0];
  Require(owner.piles.exhaust.size() == 1 &&
              owner.piles.exhaust == repeat.players[0].piles.exhaust &&
              owner.lastSelection &&
              owner.lastSelection->cards == owner.piles.exhaust &&
              owner.roundHistory.cardsExhausted == 1 &&
              owner.shuffleRandom == shuffle &&
              state.players[1].effectRandom == partner_random &&
              state.enemyDecisionRandom == enemy_random,
          "deterministic and isolated RNG, actual result");
  spec.allowedDefinitions = std::vector<b::CardDefinitionId>{};
  const auto random = owner.effectRandom;
  Require(
      b::ApplyAutomaticCardSelection(state, f::kA, spec) ==
              b::ChoiceMoveResult::Moved &&
          owner.effectRandom == random && owner.lastSelection->cards.empty(),
      "empty candidate does not advance random or retain previous selection");
  spec.allowedDefinitions.reset();
  spec.mode = b::CardSelectionMode::All;
  spec.destination = b::CardZone::Discard;
  const auto original_hand = owner.piles.hand;
  Require(b::ApplyAutomaticCardSelection(state, f::kA, spec) ==
                  b::ChoiceMoveResult::Moved &&
              owner.piles.hand.empty() &&
              owner.piles.discard == original_hand &&
              owner.lastSelection->cards == original_hand &&
              owner.roundHistory.cardsDiscarded == original_hand.size() &&
              owner.piles.resolving ==
                  std::vector<b::CardInstanceId>{b::CardInstanceId{4}} &&
              state.players[1].piles.hand.size() == 1 &&
              owner.effectRandom == random,
          "all hand in order, no RNG, no resolving or partner mutation");
  // 仅选择一个候选不消耗 RNG，也不移动。
  spec.domain = b::TargetDomain::OwnExhaust;
  spec.mode = b::CardSelectionMode::RandomOne;
  spec.destination.reset();
  Require(b::ApplyAutomaticCardSelection(state, f::kA, spec) ==
                  b::ChoiceMoveResult::Moved &&
              owner.effectRandom == random && owner.piles.exhaust.size() == 1 &&
              owner.lastSelection->cards == owner.piles.exhaust &&
              !owner.lastSelection->destination,
          "single candidate select only");
  spec.mode = b::CardSelectionMode::All;
  spec.destination = b::CardZone::Hand;
  Require(!b::ValidAutomaticCardSelection(spec),
          "all into hand intentionally unsupported");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：检查筛选后的选择候选与实例身份。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckFilteredSelection();
    CheckAutomaticPublic(kRandom, 2);
    CheckAutomaticPublic(kAll, 0);
    CheckAutomaticPublic(kNoMatch, 3);
    CheckAtomicAndRandom();
    std::cout << "[PASS] P8 M2 filter, select only, random and batch\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
