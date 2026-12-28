/***************************************************************************
  文件名称：BattleSystemTests.cpp
  功    能：验证战斗系统相关的行为和边界条件。
  调用关系：TestMain调用runBattleSystemTests；不访问BattleState。
  说    明：内容注册表是测试输入；底层所有系统均使用正式项目实现。
 ***************************************************************************/
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <stdexcept>
#include <vector>

#include "Core/Contracts/BattleSystem.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using namespace battle;  // 仅限本测试的匿名命名空间。
constexpr PlayerId kA{11};
constexpr PlayerId kB{22};
constexpr BattleId kBattle{77};
constexpr CharacterDefinitionId kCharacter{1};
constexpr EnemyDefinitionId kEnemy{1};
constexpr EnemyPolicyId kPolicy{1};
constexpr RelicDefinitionId kRelic{1};
constexpr CardDefinitionId kStrike{1};
constexpr CardDefinitionId kDefend{2};
constexpr CardDefinitionId kChoice{3};
constexpr CardDefinitionId kBurn{4};
constexpr CardDefinitionId kKill{5};

/***************************************************************************
  类型名称：TestPolicy
  功    能：提供确定性敌人攻击，便于检查轮次和实际伤害。
  说    明：invalid模拟可信策略运行时返回非法规格。
 ***************************************************************************/
class TestPolicy final : public IEnemyPolicy {
 public:
  int damage = 6;
  bool invalid = false;
  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：未命名参数：用于规划的只读敌方决策视图；未命名参数：由核心提供的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
   ***************************************************************************/
  EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const override {
    return {1,
            EnemyTargetPolicy::LowestHp,
            {},
            {PrimitiveEffectSpec{TargetBinding::IntentTargets,
                                 DealDamageSpec{invalid ? -1 : damage}}}};
  }
};

/***************************************************************************
  类型名称：TestRegistry
  功    能：给真实战斗系统提供五种测试牌、角色、遗物、敌人及策略。
  说    明：测试内容不是B的正式卡库；内容地址在测试期间保持有效。
 ***************************************************************************/
class TestRegistry final : public ContentRegistry {
 public:
  CharacterDefinition character{};
  EnemyDefinition enemy{};
  RelicDefinition relic{};
  std::vector<CardDefinition> cards;
  TestPolicy policy;
  /***************************************************************************
    函数名称：TestRegistry
    功    能：建立默认卡牌与轮初配置。
    输入参数：无。
    返 回 值：无。
    说    明：普通攻击1费，升级攻击0费；选择牌抽两张后选一张消耗。
   ***************************************************************************/
  TestRegistry() {
    character.id = kCharacter;
    character.baseMaxHp = 50;
    character.baseEnergy = 3;
    character.drawPerTurn = 5;
    character.starterDeck = {{kDefend, false}};
    enemy = {kEnemy, 40, kPolicy};
    relic.id = kRelic;
    relic.hooks = {
        {HookPoint::TurnStarting,
         0,
         {PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{2}}}}};
    CardDefinition strike{};
    strike.id = kStrike;
    strike.base.energyCost = 1;
    strike.base.playTargets = {TargetDomain::LivingEnemies, 1, 1};
    strike.base.effects = {
        PrimitiveEffectSpec{TargetBinding::CommandTargets, DealDamageSpec{6}}};
    strike.upgraded = strike.base;
    strike.upgraded->energyCost = 0;
    CardDefinition defend{};
    defend.id = kDefend;
    defend.base.energyCost = 1;
    defend.base.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{5}}};
    CardDefinition choice = defend;
    choice.id = kChoice;
    choice.base.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, DrawCardsSpec{2}},
        PrimitiveEffectSpec{TargetBinding::Actor,
                            RequestChoiceSpec{{TargetDomain::OwnHand, 1, 1}}},
        PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                            MoveChosenCardsSpec{CardZone::Exhaust}},
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{5}}};
    CardDefinition burn = defend;
    burn.id = kBurn;
    burn.base.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, PayHpSpec{2}}};
    CardDefinition kill = strike;
    kill.id = kKill;
    kill.upgraded.reset();
    kill.base.effects = {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                             DealDamageSpec{100}}};
    cards = {strike, defend, choice, burn, kill};
  }
  /***************************************************************************
    函数名称：findCard
    功    能：按定义编号查找牌。
    输入参数：id：卡牌定义编号。
    返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
    说    明：遇到不满足条件的输入时提前返回 nullptr。
   ***************************************************************************/
  const CardDefinition* findCard(CardDefinitionId id) const override {
    for (const auto& card : cards)
      if (card.id == id) return &card;
    return nullptr;
  }
  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：id：待定位的角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findCharacter 接口。
   ***************************************************************************/
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    return id == kCharacter ? &character : nullptr;
  }
  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：id：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findRelic 接口。
   ***************************************************************************/
  const RelicDefinition* findRelic(RelicDefinitionId id) const override {
    return id == kRelic ? &relic : nullptr;
  }
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：id：待定位的敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return id == kEnemy ? &enemy : nullptr;
  }
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：id：待定位的敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findEnemyPolicy 接口。
   ***************************************************************************/
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return id == kPolicy ? &policy : nullptr;
  }
  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：未命名参数：内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：以 nullptr 为依据。
   ***************************************************************************/
  const IContentRule* findRule(ContentRuleId) const override { return nullptr; }
};

/***************************************************************************
  函数名称：MakeSetup
  功    能：创建有重复、升级卡的可信入场记录。
  输入参数：dual：是否双人，默认为 true。
  返 回 值：入场配置。
  说    明：最大HP使用冒险输入，不强行改为角色基础值。
 ***************************************************************************/
BattleSetup MakeSetup(bool dual = true) {
  BattleSetup setup{kBattle, 2026, {}, {kEnemy}};
  setup.players.push_back(
      {kA,
       kCharacter,
       40,
       60,
       {{kStrike, false}, {kStrike, true}, {kDefend, false}},
       {kRelic}});
  if (dual)
    setup.players.push_back({kB, kCharacter, 50, 50, {{kDefend, false}}, {}});
  return setup;
}

/***************************************************************************
  函数名称：Envelope
  功    能：建立携带指定序号的命令信封。
  输入参数：stamp：观察到的战斗标记；player：玩家身份；id：待定位的64 位无符号整数；seq：客户端序号参数；
            command：待提交的战斗操作。
  返 回 值：命令及其序号。
  说    明：测试显式控制每个序号与ID，便于模拟重传和乱序。
 ***************************************************************************/
CommandEnvelope Envelope(BattleViewStamp stamp, PlayerId player,
                         std::uint64_t id, ClientSequence seq,
                         BattleCommand command) {
  return {stamp, player, CommandId{id}, seq, std::move(command)};
}

/***************************************************************************
  函数名称：FindCard
  功    能：按定义和升级形态找公开手牌。
  输入参数：player：玩家席位标识；definition：卡牌定义编号；upgraded：是否使用升级形态，
            默认为 false。
  返 回 值：卡牌实例ID；找不到则抛出。
  说    明：测试使用快照而不是内部实例表。
 ***************************************************************************/
CardInstanceId FindCard(const PlayerView& player, CardDefinitionId definition,
                        bool upgraded = false) {
  for (const auto& card : player.hand) {
    if (card.definition == definition && card.upgraded == upgraded)
      return card.id;
  }
  throw std::logic_error("Expected test card not in hand");
}

/***************************************************************************
  函数名称：IsRejected
  功    能：验证规则拒绝不携带新的状态帧。
  输入参数：update：本次处理产生的战斗更新；error：错误信息的输出位置；next：下一条命令的预期序号；
            ordered：期望回执字段。
  返 回 值：全部符合为true。
  说    明：用于同时检查状态、序号和HostOrder占用规则。
 ***************************************************************************/
bool IsRejected(const BattleUpdate& update, CommandError error,
                ClientSequence next, bool ordered) {
  return update.results.size() == 1 && !update.frame && !update.stopped &&
         update.results[0].state == CommandState::Rejected &&
         update.results[0].error == error &&
         update.results[0].nextExpectedSequence == next &&
         update.results[0].order.has_value() == ordered;
}
}  // namespace

/***************************************************************************
  函数名称：runBattleSystemTests
  功    能：执行战斗系统测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：每个场景独立创建注册表和房主；所有断言都执行。
 ***************************************************************************/
bool runBattleSystemTests() {
  bool passed = true;
  {
    TestRegistry registry;
    BattleSystem core(registry);
    bool threw = false;
    try {
      (void)core.snapshot();
    } catch (const std::logic_error&) {
      threw = true;
    }
    passed = check(threw, "P5: no snapshot before first frame") && passed;
    auto invalid = MakeSetup();
    invalid.players[1].player = kA;
    passed = check(core.start(invalid).error == SetupError::InvalidParticipants,
                   "P5: rejects duplicate seat") &&
             passed;
    invalid = MakeSetup();
    invalid.players[0].hp = 61;
    passed = check(core.start(invalid).error == SetupError::InvalidStats,
                   "P5: rejects invalid entry HP") &&
             passed;
    invalid = MakeSetup();
    invalid.encounter.clear();
    passed = check(core.start(invalid).error == SetupError::InvalidEncounter,
                   "P5: rejects empty encounter") &&
             passed;
    invalid = MakeSetup();
    invalid.players[0].permanentDeck = {{CardDefinitionId{999}, false}};
    passed = check(core.start(invalid).error == SetupError::InvalidContent,
                   "P5: rejects unknown permanent card") &&
             passed;
    invalid = MakeSetup();
    invalid.players[0].permanentDeck = {{kDefend, true}};
    passed = check(core.start(invalid).error == SetupError::InvalidContent,
                   "P5: rejects missing upgraded form") &&
             passed;
    invalid = MakeSetup();
    invalid.players[0].relics = {RelicDefinitionId{999}};
    passed = check(core.start(invalid).error == SetupError::InvalidContent,
                   "P5: rejects unknown relic before start") &&
             passed;
    const auto start = core.start(MakeSetup());
    passed = check(!start.error && start.update.frame && !start.update.stopped,
                   "P5: valid setup produces initial frame") &&
             passed;
    if (!start.update.frame) return false;
    auto snap = core.snapshot();
    passed =
        check(snap.stamp.battle == kBattle && snap.stamp.round == 1 &&
                  snap.stamp.version == 1 &&
                  snap.phase == BattlePhase::PlayerAction &&
                  snap.players.size() == 2 && snap.enemies.size() == 1 &&
                  snap.players[0].combatant.hp == 40 &&
                  snap.players[0].combatant.maxHp == 60 &&
                  snap.players[0].combatant.block == 2 &&
                  snap.players[0].energy == 3 &&
                  snap.players[0].hand.size() == 3 &&
                  snap.players[1].hand.size() == 1 && snap.enemies[0].intent &&
                  !snap.pendingChoice && !snap.outcome,
              "P5: real start builds decks, first round, relic and intent") &&
        passed;
    const auto normal = FindCard(snap.players[0], kStrike);
    const auto upgraded = FindCard(snap.players[0], kStrike, true);
    const auto enemy = snap.enemies[0].combatant.id;
    const auto bcard = FindCard(snap.players[1], kDefend);
    passed =
        check(normal != upgraded && normal != bcard && upgraded != bcard &&
                  std::any_of(snap.players[0].hand.begin(),
                              snap.players[0].hand.end(),
                              [upgraded](const auto& c) {
                                return c.id == upgraded && c.energyCost == 0;
                              }),
              "P5: distinct instance IDs and upgraded displayed cost") &&
        passed;
    snap.players[0].energy = 999;
    passed = check(core.snapshot().players[0].energy == 3,
                   "P5: snapshot is independent value data") &&
             passed;
    BattleSystem repeat(registry);
    const auto second = repeat.start(MakeSetup());
    bool same = second.update.frame.has_value();
    if (same) {
      const auto hand = repeat.snapshot().players[0].hand;
      const auto original = core.snapshot().players[0].hand;
      same = hand.size() == original.size();
      for (std::size_t i = 0; same && i < hand.size(); ++i) {
        same = hand[i].id == original[i].id;
      }
    }
    passed = check(same, "P5: seed reproduces initial shuffle") && passed;
    auto other = MakeSetup();
    other.battle = BattleId{78};
    passed = check(core.start(other).error == SetupError::InvalidParticipants &&
                       core.snapshot().stamp.battle == kBattle,
                   "P5: active battle cannot be overwritten") &&
             passed;
    const auto stamp = core.snapshot().stamp;
    auto cmd = Envelope(stamp, kA, 1, 1, PlayCardCommand{normal, {enemy}});
    auto wrong = cmd;
    wrong.observed.battle = BattleId{99};
    passed = check(IsRejected(core.submit(kA, wrong), CommandError::WrongBattle,
                              0, false),
                   "P5: wrong battle rejected before sequence") &&
             passed;
    passed =
        check(IsRejected(core.submit(kB, cmd), CommandError::WrongPlayer, 0,
                         false),
              "P5: claimed player cannot impersonate authenticated seat") &&
        passed;
    auto gap = cmd;
    gap.clientSequence = 2;
    passed = check(IsRejected(core.submit(kA, gap), CommandError::SequenceGap,
                              1, false),
                   "P5: sequence gap does not consume order") &&
             passed;
    auto play = core.submit(kA, cmd);
    passed =
        check(play.frame && play.results.size() == 1 &&
                  play.results[0].state == CommandState::Resolved &&
                  play.results[0].order == 1 &&
                  play.results[0].nextExpectedSequence == 2 &&
                  core.snapshot().players[0].energy == 2 &&
                  core.snapshot().enemies[0].combatant.hp == 34 &&
                  core.snapshot().stamp.version == 2,
              "P5: actual public play changes shared enemy and own energy") &&
        passed;
    auto dup = core.submit(kA, cmd);
    passed = check(!dup.frame && dup.results[0].order == 1 &&
                       dup.results[0].state == CommandState::Resolved &&
                       core.snapshot().stamp.version == 2 &&
                       core.snapshot().enemies[0].combatant.hp == 34,
                   "P5: exact retry returns cached receipt without damage") &&
             passed;
    auto conflict = cmd;
    conflict.command = EndTurnCommand{};
    passed = check(IsRejected(core.submit(kA, conflict),
                              CommandError::CommandIdConflict, 2, false),
                   "P5: same ID with different payload conflicts") &&
             passed;
    passed =
        check(IsRejected(
                  core.submit(kA, Envelope(stamp, kA, 9, 1, EndTurnCommand{})),
                  CommandError::StaleSequence, 2, false),
              "P5: unknown stale sequence rejected") &&
        passed;
    auto invalid_owner = Envelope(stamp, kA, 2, 2, PlayCardCommand{bcard, {}});
    const auto owner = core.submit(kA, invalid_owner);
    passed =
        check(IsRejected(owner, CommandError::CardNotInHand, 3, true) &&
                  owner.results[0].order == 2 &&
                  core.snapshot().stamp.version == 2,
              "P5: wrong card owner consumes sequence but no new version") &&
        passed;
    passed = check(IsRejected(core.submit(kA, invalid_owner),
                              CommandError::CardNotInHand, 3, true),
                   "P5: rejected ordered command is also cached") &&
             passed;
    auto future = stamp;
    future.version = 999;
    passed =
        check(IsRejected(
                  core.submit(kA, Envelope(future, kA, 3, 3, EndTurnCommand{})),
                  CommandError::FutureVersion, 4, true),
              "P5: future version rejected after admission") &&
        passed;
    auto bplay =
        core.submit(kB, Envelope(stamp, kB, 1, 1, PlayCardCommand{bcard, {}}));
    passed =
        check(
            bplay.frame && bplay.results[0].order == 4 &&
                core.snapshot().players[1].combatant.block == 5 &&
                core.snapshot().players[1].energy == 2,
            "P5: same-round old version and seat-local command ID accepted") &&
        passed;
    const auto ready_a =
        core.submit(kA, Envelope(stamp, kA, 4, 4, EndTurnCommand{}));
    passed = check(ready_a.frame && core.snapshot().players[0].ready &&
                       !core.snapshot().players[1].ready &&
                       core.snapshot().stamp.round == 1,
                   "P5: first Ready keeps same round") &&
             passed;
    const auto cancel =
        core.submit(kA, Envelope(stamp, kA, 5, 5, CancelEndTurnCommand{}));
    passed = check(cancel.frame && !core.snapshot().players[0].ready,
                   "P5: public cancel changes only ready") &&
             passed;
    const auto r1 =
        core.submit(kA, Envelope(stamp, kA, 6, 6, EndTurnCommand{}));
    const auto r2 =
        core.submit(kB, Envelope(stamp, kB, 2, 2, EndTurnCommand{}));
    passed = check(r1.frame && r2.frame && core.snapshot().stamp.round == 2 &&
                       !core.snapshot().players[0].ready &&
                       core.snapshot().players[0].energy == 3,
                   "P5: final Ready advances real full round") &&
             passed;
    passed = check(IsRejected(core.submit(kA, Envelope(stamp, kA, 7, 7,
                                                       CancelEndTurnCommand{})),
                              CommandError::WrongRound, 8, true),
                   "P5: old round cancel cannot affect next round") &&
             passed;
    passed =
        check(r2.frame && !r2.frame->events.empty() &&
                  core.snapshot().lastEvent == r2.frame->events.back().sequence,
              "P5B: round frame publishes actual events") &&
        passed;
  }
  {
    TestRegistry registry;
    BattleSystem core(registry);
    auto setup = MakeSetup();
    setup.players[0].permanentDeck = {{kChoice, false}, {kDefend, false}};
    setup.players[0].relics.clear();
    const auto start = core.start(setup);
    if (!start.update.frame) return false;
    auto snap = core.snapshot();
    const auto original =
        Envelope(snap.stamp, kA, 1, 1,
                 PlayCardCommand{FindCard(snap.players[0], kChoice), {}});
    auto wait = core.submit(kA, original);
    passed =
        check(wait.frame &&
                  wait.results[0].state == CommandState::WaitingForInput &&
                  core.snapshot().pendingChoice &&
                  core.snapshot().players[0].energy == 2 &&
                  core.snapshot().players[0].combatant.block == 0,
              "P5: choice wait publishes partial state and original receipt") &&
        passed;
    snap = core.snapshot();
    if (!snap.pendingChoice || snap.pendingChoice->options.empty())
      return false;
    const auto request = snap.pendingChoice->request;
    const auto selected =
        std::get<CardInstanceId>(snap.pendingChoice->options[0]);
    passed = check(wait.results[0].pendingChoice == request &&
                       snap.pendingChoice->owner == kA,
                   "P5: snapshot choice and receipt share request identity") &&
             passed;
    passed = check(IsRejected(core.submit(kB, Envelope(snap.stamp, kB, 1, 1,
                                                       EndTurnCommand{})),
                              CommandError::WaitingForChoice, 2, true),
                   "P5: other seat ordinary command blocked while waiting") &&
             passed;
    passed =
        check(IsRejected(core.submit(kB, Envelope(snap.stamp, kB, 2, 2,
                                                  ChooseCardsCommand{
                                                      request, {selected}})),
                         CommandError::InvalidChoice, 3, true) &&
                  core.snapshot().pendingChoice->request == request,
              "P5: wrong seat choice preserves pending request") &&
        passed;
    passed =
        check(IsRejected(
                  core.submit(kA, Envelope(snap.stamp, kA, 2, 2,
                                           ChooseCardsCommand{request, {}})),
                  CommandError::InvalidChoice, 3, true),
              "P5: invalid choice is ordered but does not publish") &&
        passed;
    const auto reply =
        Envelope(snap.stamp, kA, 3, 3, ChooseCardsCommand{request, {selected}});
    auto done = core.submit(kA, reply);
    passed =
        check(
            done.frame && done.results.size() == 2 &&
                done.results[0].key.id == CommandId{3} &&
                done.results[0].state == CommandState::Resolved &&
                done.results[1].key.id == CommandId{1} &&
                done.results[1].state == CommandState::Resolved &&
                done.results[1].order == wait.results[0].order &&
                !done.results[1].pendingChoice &&
                !core.snapshot().pendingChoice &&
                core.snapshot().players[0].piles.exhaust == 1 &&
                core.snapshot().players[0].combatant.block == 5 &&
                core.snapshot().players[0].energy == 2,
            "P5: legal reply resolves itself and original play exactly once") &&
        passed;
    auto old = core.submit(kA, original);
    passed =
        check(!old.frame && old.results[0].state == CommandState::Resolved &&
                  old.results[0].version == core.snapshot().stamp.version &&
                  !core.submit(kA, reply).frame,
              "P5: original retry returns latest resolved receipt") &&
        passed;
  }
  {
    TestRegistry registry;
    BattleSystem core(registry);
    auto setup = MakeSetup(false);
    setup.players[0].permanentDeck = {{kChoice, false}, {kDefend, false}};
    auto start = core.start(setup);
    if (!start.update.frame) return false;
    auto snap = core.snapshot();
    const auto cmd =
        Envelope(snap.stamp, kA, 1, 1,
                 PlayCardCommand{FindCard(snap.players[0], kChoice), {}});
    auto wait = core.submit(kA, cmd);
    if (!wait.frame || !core.snapshot().pendingChoice) return false;
    passed =
        check(
            !core.abort(BattleId{99}, BattleStopReason::RoomAborted).stopped &&
                core.snapshot().pendingChoice,
            "P5: abort of wrong battle has no effect") &&
        passed;
    auto abort = core.abort(kBattle, BattleStopReason::RoomAborted);
    passed =
        check(
            abort.stopped == BattleStopReason::RoomAborted && abort.frame &&
                !abort.frame->snapshot.pendingChoice &&
                !abort.frame->snapshot.outcome && abort.results.size() == 1 &&
                abort.results[0].state == CommandState::Interrupted &&
                core.submit(kA, cmd).results[0].state ==
                    CommandState::Interrupted,
            "P5: room abort interrupts original and does not invent defeat") &&
        passed;
    passed = check(core.start(setup).error == SetupError::InvalidParticipants,
                   "P5: cannot reuse BattleId after abort") &&
             passed;
    setup.battle = BattleId{78};
    auto restart = core.start(setup);
    passed = check(restart.update.frame && core.snapshot().stamp.version == 1 &&
                       core.snapshot().stamp.battle == BattleId{78},
                   "P5: new battle starts a new version and identity") &&
             passed;
  }
  {
    TestRegistry registry;
    BattleSystem core(registry);
    auto setup = MakeSetup();
    setup.players[0].hp = 2;
    setup.players[0].maxHp = 80;
    setup.players[0].permanentDeck = {
        {kBurn, false}, {kStrike, true}, {kStrike, true}};
    setup.players[1].permanentDeck = {{kKill, false}};
    auto start = core.start(setup);
    if (!start.update.frame) return false;
    auto snap = core.snapshot();
    auto death = core.submit(
        kA, Envelope(snap.stamp, kA, 1, 1,
                     PlayCardCommand{FindCard(snap.players[0], kBurn), {}}));
    passed =
        check(death.frame && core.snapshot().players[0].combatant.hp == 0 &&
                  core.snapshot().players[0].hand.empty() &&
                  !core.snapshot().outcome,
              "P5: dead partner remains dead until victory") &&
        passed;
    snap = core.snapshot();
    auto win = core.submit(
        kB, Envelope(snap.stamp, kB, 1, 1,
                     PlayCardCommand{FindCard(snap.players[1], kKill),
                                     {snap.enemies[0].combatant.id}}));
    passed =
        check(
            win.frame && core.snapshot().phase == BattlePhase::Victory &&
                core.snapshot().outcome == BattleOutcome::Victory &&
                core.snapshot().players[0].combatant.hp == 1 &&
                core.snapshot().players[0].combatant.maxHp == 80 &&
                core.snapshot().players[0].hand.empty() &&
                setup.players[0].permanentDeck.size() == 3 &&
                setup.players[0].permanentDeck[1].upgraded &&
                setup.players[0].permanentDeck[2].upgraded,
            "P5: terminal victory revives partner and leaves entry deck untouched") &&
        passed;
    passed =
        check(IsRejected(core.submit(kB, Envelope(core.snapshot().stamp, kB, 2,
                                                  2, EndTurnCommand{})),
                         CommandError::BattleClosed, 3, true),
              "P5: completed victory rejects ordinary command") &&
        passed;
  }
  {
    TestRegistry registry;
    BattleSystem core(registry);
    auto setup = MakeSetup(false);
    setup.players[0].hp = 1;
    setup.players[0].permanentDeck = {{kBurn, false}};
    auto start = core.start(setup);
    if (!start.update.frame) return false;
    const auto snap = core.snapshot();
    const auto result = core.submit(
        kA, Envelope(snap.stamp, kA, 1, 1,
                     PlayCardCommand{FindCard(snap.players[0], kBurn), {}}));
    passed =
        check(result.frame && core.snapshot().phase == BattlePhase::Defeat &&
                  core.snapshot().outcome == BattleOutcome::Defeat &&
                  core.snapshot().players[0].combatant.hp == 0,
              "P5: single seat death is defeat, no revival") &&
        passed;
  }
  {
    TestRegistry registry;
    registry.policy.invalid = true;
    BattleSystem core(registry);
    auto start = core.start(MakeSetup());
    passed =
        check(
            !start.error &&
                start.update.stopped == BattleStopReason::InternalFault &&
                !start.update.frame,
            "P5: runtime policy fault is technical stop, not invalid game outcome") &&
        passed;
  }
  {
    TestRegistry registry;
    BattleSystem core(registry);
    auto setup = MakeSetup(false);
    setup.players[0].permanentDeck.clear();
    const auto start = core.start(setup);
    passed =
        check(start.update.frame && core.snapshot().players[0].hand.empty() &&
                  core.snapshot().players[0].piles.draw == 0,
              "P5: empty permanent deck is not replaced with starter deck") &&
        passed;
  }
  {
    TestRegistry registry;
    registry.cards[0].base.energyCost = 4;
    BattleSystem core(registry);
    const auto start = core.start(MakeSetup(false));
    if (!start.update.frame) return false;
    const auto snap = core.snapshot();
    const auto strike = FindCard(snap.players[0], kStrike);
    const auto upgraded = FindCard(snap.players[0], kStrike, true);
    passed =
        check(
            IsRejected(
                core.submit(
                    kA, Envelope(snap.stamp, kA, 1, 1,
                                 PlayCardCommand{
                                     strike, {snap.enemies[0].combatant.id}})),
                CommandError::InsufficientEnergy, 2, true),
            "P5: insufficient energy consumes order without frame") &&
        passed;
    passed =
        check(IsRejected(core.submit(
                             kA, Envelope(snap.stamp, kA, 2, 2,
                                          PlayCardCommand{
                                              upgraded,
                                              {snap.players[0].combatant.id}})),
                         CommandError::InvalidTarget, 3, true),
              "P5: invalid target leaves version and state unchanged") &&
        passed;
    passed = check(core.snapshot().stamp.version == 1 &&
                       core.snapshot().players[0].energy == 3,
                   "P5: rejected play does not deduct energy") &&
             passed;
  }
  {
    TestRegistry registry;
    // 同一张牌的连续两个选择共享原始命令；第一次回应完成后仍保留原链。
    registry.cards[2].base.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor,
                            RequestChoiceSpec{{TargetDomain::OwnHand, 1, 1}}},
        PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                            MoveChosenCardsSpec{CardZone::Exhaust}},
        PrimitiveEffectSpec{TargetBinding::Actor,
                            RequestChoiceSpec{{TargetDomain::OwnHand, 1, 1}}},
        PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                            MoveChosenCardsSpec{CardZone::Discard}},
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{5}}};
    auto setup = MakeSetup(false);
    setup.players[0].relics.clear();
    setup.players[0].permanentDeck = {
        {kChoice, false}, {kDefend, false}, {kDefend, false}};
    BattleSystem core(registry);
    if (!core.start(setup).update.frame) return false;
    auto snap = core.snapshot();
    auto original =
        Envelope(snap.stamp, kA, 1, 1,
                 PlayCardCommand{FindCard(snap.players[0], kChoice), {}});
    const auto first = core.submit(kA, original);
    snap = core.snapshot();
    if (!snap.pendingChoice || snap.pendingChoice->options.empty())
      return false;
    const auto req1 = snap.pendingChoice->request;
    const auto card1 = std::get<CardInstanceId>(snap.pendingChoice->options[0]);
    const auto next = core.submit(
        kA, Envelope(snap.stamp, kA, 2, 2, ChooseCardsCommand{req1, {card1}}));
    snap = core.snapshot();
    passed =
        check(
            first.frame && next.frame && next.results.size() == 2 &&
                next.results[0].state == CommandState::Resolved &&
                next.results[1].state == CommandState::WaitingForInput &&
                snap.pendingChoice && snap.pendingChoice->request != req1 &&
                next.results[1].pendingChoice == snap.pendingChoice->request &&
                core.submit(kA, original).results[0].pendingChoice ==
                    snap.pendingChoice->request,
            "P5: second wait updates cached original request ID") &&
        passed;
    if (!snap.pendingChoice || snap.pendingChoice->options.empty())
      return false;
    const auto req2 = snap.pendingChoice->request;
    const auto card2 = std::get<CardInstanceId>(snap.pendingChoice->options[0]);
    passed =
        check(IsRejected(
                  core.submit(kA, Envelope(snap.stamp, kA, 3, 3,
                                           ChooseCardsCommand{req1, {card2}})),
                  CommandError::InvalidChoice, 4, true),
              "P5: old request cannot finish second wait") &&
        passed;
    const auto final = core.submit(
        kA, Envelope(snap.stamp, kA, 4, 4, ChooseCardsCommand{req2, {card2}}));
    passed = check(final.frame && final.results.size() == 2 &&
                       final.results[1].state == CommandState::Resolved &&
                       core.snapshot().players[0].combatant.block == 5 &&
                       core.snapshot().players[0].energy == 2 &&
                       !core.snapshot().pendingChoice,
                   "P5: two legal choices complete one original command") &&
             passed;
  }
  {
    TestRegistry registry;
    // 选择后有两个非负格挡效果；第二个在运行时溢出，必须技术中止。
    registry.cards[2].base.effects.push_back(PrimitiveEffectSpec{
        TargetBinding::Actor, GainBlockSpec{std::numeric_limits<int>::max()}});
    auto setup = MakeSetup(false);
    setup.players[0].relics.clear();
    setup.players[0].permanentDeck = {{kChoice, false}, {kDefend, false}};
    BattleSystem core(registry);
    if (!core.start(setup).update.frame) return false;
    auto snap = core.snapshot();
    const auto original =
        Envelope(snap.stamp, kA, 1, 1,
                 PlayCardCommand{FindCard(snap.players[0], kChoice), {}});
    const auto wait = core.submit(kA, original);
    snap = core.snapshot();
    if (!wait.frame || !snap.pendingChoice ||
        snap.pendingChoice->options.empty())
      return false;
    const auto reply = Envelope(
        snap.stamp, kA, 2, 2,
        ChooseCardsCommand{
            snap.pendingChoice->request,
            {std::get<CardInstanceId>(snap.pendingChoice->options[0])}});
    const auto stopped = core.submit(kA, reply);
    passed =
        check(
            stopped.stopped == BattleStopReason::InternalFault &&
                !stopped.frame && stopped.results.size() == 2 &&
                stopped.results[0].state == CommandState::Interrupted &&
                stopped.results[1].state == CommandState::Interrupted &&
                core.snapshot().stamp.version == snap.stamp.version &&
                core.submit(kA, original).results[0].state ==
                    CommandState::Interrupted,
            "P5: resume fault interrupts both commands and preserves last good frame") &&
        passed;
  }
  return passed;
}
}  // namespace cts::test
