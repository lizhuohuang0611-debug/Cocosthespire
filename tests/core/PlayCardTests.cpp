/***************************************************************************
  文件名称：PlayCardTests.cpp
  功    能：验证真实出牌、普通拒绝、烧血死亡及终局取消。
  调用关系：TestMain 调用 runPlayCardTests；测试使用临时内容定义。
  说    明：不依赖 B 的卡库、UI 或网络，所有场景互相独立。
 ***************************************************************************/
#include <cstddef>
#include <memory>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using battle::ActionExecutor;
using battle::ActionFaultCode;
using battle::BattleOutcome;
using battle::BattlePhase;
using battle::BattleState;
using battle::CardDefinition;
using battle::CardDefinitionId;
using battle::CardInstanceId;
using battle::DamageAction;
using battle::DealDamageSpec;
using battle::EnemyState;
using battle::EntityId;
using battle::ExecutorState;
using battle::GainBlockSpec;
using battle::PayHpSpec;
using battle::PlayCardResult;
using battle::PlayCardSystem;
using battle::PlayerId;
using battle::PlayerState;
using battle::PrimitiveEffectSpec;
using battle::TargetBinding;
using battle::TargetDomain;
constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kActor{101};
constexpr EntityId kEnemy{201};
constexpr CardInstanceId kCard{11};
constexpr CardInstanceId kPartnerCard{21};
constexpr CardDefinitionId kStrike{1};

/***************************************************************************
  函数名称：MakeBattle
  功    能：构造双人测试战斗。
  输入参数：无。
  返 回 值：初始战斗数据。
  说    明：A/B 各有一张牌、3 能量；敌人 40 HP，3 格挡。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  PlayerState a;
  a.player = kA;
  a.entity = kActor;
  a.hp = a.maxHp = 50;
  a.energy = 3;
  a.piles.hand = {kCard};
  PlayerState b = a;
  b.player = kB;
  b.entity = EntityId{102};
  b.piles.hand = {kPartnerCard};
  state.players = {a, b};
  EnemyState enemy;
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = 40;
  enemy.block = 3;
  state.enemies = {enemy};
  state.cardInstances = {{kCard, kStrike, kA, false},
                         {kPartnerCard, kStrike, kB, false}};
  return state;
}

/***************************************************************************
  函数名称：MakeStrike
  功    能：构造普通及升级打击。
  输入参数：无。
  返 回 值：1 费、6/9 伤害的定义。
  说    明：是测试数据而非正式卡库。
 ***************************************************************************/
CardDefinition MakeStrike() {
  CardDefinition card;
  card.id = kStrike;
  card.base.energyCost = 1;
  card.base.playTargets = {TargetDomain::LivingEnemies, 1, 1};
  card.base.effects = {PrimitiveEffectSpec{
      TargetBinding::CommandTargets, DealDamageSpec{6}}};
  card.upgraded = card.base;
  card.upgraded->effects = {PrimitiveEffectSpec{
      TargetBinding::CommandTargets, DealDamageSpec{9}}};
  return card;
}

/***************************************************************************
  函数名称：MakeBurnStrike
  功    能：生成先烧血再攻击的测试牌。
  输入参数：amount：烧血量。
  返 回 值：组合两个有序效果的卡牌定义。
  说    明：先执行 HpCost 才能验证施放者死亡是否取消后续攻击。
 ***************************************************************************/
CardDefinition MakeBurnStrike(int amount) {
  auto card = MakeStrike();
  card.base.effects.insert(card.base.effects.begin(),
                           PrimitiveEffectSpec{TargetBinding::Actor,
                                               PayHpSpec{amount}});
  return card;
}

/***************************************************************************
  函数名称：Unchanged
  功    能：比较拒绝前后的关键状态。
  输入参数：a/b：两份战斗数据。
  返 回 值：测试涉及的全部状态相同则为 true。
  说    明：逐个比较玩家、敌人、牌区、实例身份及阶段；不依赖 C++20 比较。
 ***************************************************************************/
bool Unchanged(const BattleState& a, const BattleState& b) {
  if (a.phase != b.phase || a.outcome != b.outcome ||
      a.players.size() != b.players.size() ||
      a.enemies.size() != b.enemies.size() ||
      a.cardInstances.size() != b.cardInstances.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.players.size(); ++i) {
    const auto& x = a.players[i];
    const auto& y = b.players[i];
    if (x.player != y.player || x.entity != y.entity || x.hp != y.hp ||
        x.maxHp != y.maxHp || x.block != y.block || x.energy != y.energy ||
        x.ready != y.ready || x.piles.hand != y.piles.hand ||
        x.piles.draw != y.piles.draw || x.piles.resolving != y.piles.resolving ||
        x.piles.discard != y.piles.discard || x.piles.exhaust != y.piles.exhaust) {
      return false;
    }
  }
  for (std::size_t i = 0; i < a.enemies.size(); ++i) {
    const auto& x = a.enemies[i];
    const auto& y = b.enemies[i];
    if (x.entity != y.entity || x.hp != y.hp || x.maxHp != y.maxHp ||
        x.block != y.block) {
      return false;
    }
  }
  for (std::size_t i = 0; i < a.cardInstances.size(); ++i) {
    const auto& x = a.cardInstances[i];
    const auto& y = b.cardInstances[i];
    if (x.id != y.id || x.definition != y.definition || x.owner != y.owner ||
        x.upgraded != y.upgraded) {
      return false;
    }
  }
  return a.stamp.battle == b.stamp.battle && a.stamp.round == b.stamp.round &&
         a.stamp.version == b.stamp.version;
}

/***************************************************************************
  函数名称：Rejects
  功    能：验证拒绝不会消耗资源或让执行器故障。
  输入参数：state：场景副本；player/card/definition/targets：操作；expected：预期。
  返 回 值：结果、状态及执行器均符合预期时为 true。
  说    明：使用副本让每个拒绝测试独立。
 ***************************************************************************/
bool Rejects(BattleState state, PlayerId player, CardInstanceId card,
             const CardDefinition& definition,
             const std::vector<EntityId>& targets, PlayCardResult expected) {
  const auto before = state;
  ActionExecutor executor(state);
  return PlayCardSystem::TryPlay(executor, player, card, definition, targets) ==
             expected && Unchanged(before, state) && executor.canBegin();
}
}  // namespace

/***************************************************************************
  函数名称：runPlayCardTests
  功    能：依次运行完整出牌的测试场景。
  输入参数：无。
  返 回 值：所有检查通过时为 true。
  说    明：每次 check 都先执行，再累计 passed，避免短路跳过后续测试。
 ***************************************************************************/
bool runPlayCardTests() {
  bool passed = true;
  const auto strike = MakeStrike();
  {
    auto state = MakeBattle();
    ActionExecutor executor(state);
    const auto result = PlayCardSystem::TryPlay(executor, kA, kCard, strike,
                                                {kEnemy});
    passed = check(result == PlayCardResult::Resolved &&
                       state.players[0].energy == 2 &&
                       state.enemies[0].hp == 37 &&
                       state.enemies[0].block == 0 &&
                       state.players[0].piles.hand.empty() &&
                       state.players[0].piles.resolving.empty() &&
                       state.players[0].piles.discard ==
                           std::vector<CardInstanceId>{kCard} &&
                       state.cardInstances.size() == 2 &&
                       state.players[1].energy == 3 &&
                       state.players[1].piles.hand ==
                           std::vector<CardInstanceId>{kPartnerCard},
                   "Play: full strike with cost, block, discard and isolation") &&
             passed;
    const auto before = state;
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, strike,
                                           {kEnemy}) ==
                       PlayCardResult::CardNotInHand &&
                       Unchanged(before, state),
                   "Play: repeated use of discarded card rejected") && passed;
    passed = check(PlayCardSystem::TryPlay(executor, kB, kPartnerCard, strike,
                                           {kEnemy}) ==
                       PlayCardResult::Resolved &&
                       state.enemies[0].hp == 31 &&
                       state.players[1].energy == 2,
                   "Play: partner can attack shared enemy") && passed;
  }
  {
    auto state = MakeBattle();
    state.cardInstances[0].upgraded = true;
    auto card = strike;
    card.upgraded->exhaustOnPlay = true;
    ActionExecutor executor(state);
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, card,
                                           {kEnemy}) ==
                       PlayCardResult::Resolved && state.enemies[0].hp == 34 &&
                       state.players[0].piles.exhaust ==
                           std::vector<CardInstanceId>{kCard} &&
                       state.players[0].piles.discard.empty(),
                   "Play: upgraded damage and exhaust") && passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].energy = 0;
    passed = check(Rejects(state, kA, kCard, strike, {kEnemy},
                           PlayCardResult::InsufficientEnergy),
                   "Reject: insufficient energy") && passed;
    state.players[0].energy = 3;
    state.players[0].ready = true;
    passed = check(Rejects(state, kA, kCard, strike, {kEnemy},
                           PlayCardResult::AlreadyReady), "Reject: ready") &&
             passed;
    state.players[0].ready = false;
    state.phase = BattlePhase::EnemyAction;
    passed = check(Rejects(state, kA, kCard, strike, {kEnemy},
                           PlayCardResult::WrongPhase),
                   "Reject: wrong phase") &&
             passed;
    state.phase = BattlePhase::PlayerAction;
    passed = check(Rejects(state, kA, kPartnerCard, strike, {kEnemy},
                           PlayCardResult::WrongOwner),
                   "Reject: partner card") &&
             passed;
    passed = check(Rejects(state, kA, CardInstanceId{99}, strike, {kEnemy},
                           PlayCardResult::UnknownCard),
                   "Reject: missing card") &&
             passed;
    passed = check(Rejects(state, PlayerId{99}, kCard, strike, {kEnemy},
                           PlayCardResult::UnknownPlayer),
                   "Reject: missing player") &&
             passed;
    passed = check(Rejects(state, kA, kCard, strike, {},
                           PlayCardResult::InvalidTarget),
                   "Reject: missing target") &&
             passed;
    passed = check(Rejects(state, kA, kCard, strike, {kActor},
                           PlayCardResult::InvalidTarget),
                   "Reject: friendly target") &&
             passed;
    state.enemies[0].hp = 0;
    passed = check(Rejects(state, kA, kCard, strike, {kEnemy},
                           PlayCardResult::InvalidTarget),
                   "Reject: dead target") &&
             passed;
    state.enemies[0].hp = 40;
    state.players[0].hp = 0;
    passed = check(Rejects(state, kA, kCard, strike, {kEnemy},
                           PlayCardResult::PlayerDead),
                   "Reject: dead player") &&
             passed;
  }
  {
    auto state = MakeBattle();
    auto bad = strike;
    bad.base.effects.push_back(PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                                   GainBlockSpec{5}});
    passed = check(Rejects(state, kA, kCard, bad, {kEnemy},
                           PlayCardResult::InvalidContent),
                   "Reject: invalid later effect binding has no side effects") &&
             passed;
    bad = strike;
    bad.id = CardDefinitionId{99};
    passed = check(Rejects(state, kA, kCard, bad, {kEnemy},
                           PlayCardResult::InvalidContent),
                   "Reject: wrong definition") &&
             passed;
    state.cardInstances[0].upgraded = true;
    bad = strike;
    bad.upgraded.reset();
    passed = check(Rejects(state, kA, kCard, bad, {kEnemy},
                           PlayCardResult::InvalidContent),
                   "Reject: missing upgrade") &&
             passed;
  }
  {
    auto state = MakeBattle();
    ActionExecutor executor(state);
    executor.begin(std::make_unique<DamageAction>(kActor, kEnemy, 1));
    const auto before = state;
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, strike,
                                           {kEnemy}) == PlayCardResult::Busy &&
                       Unchanged(before, state) &&
                       executor.runUntilBlocked() == ExecutorState::Idle,
                   "Reject: busy does not replace pending root") && passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].piles.discard.push_back(kCard);  // 故意破坏唯一归属。
    ActionExecutor executor(state);
    const auto before = state;
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, strike,
                                           {kEnemy}) ==
                       PlayCardResult::InternalFault &&
                       Unchanged(before, state) &&
                       executor.lastFault() == ActionFaultCode::StateInvariant,
                   "Fault: corrupt membership stops executor before cost") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].block = 10;
    ActionExecutor executor(state);
    const auto burn = MakeBurnStrike(2);
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, burn,
                                           {kEnemy}) ==
                       PlayCardResult::Resolved && state.players[0].hp == 48 &&
                       state.players[0].block == 10 &&
                       state.enemies[0].hp == 37,
                   "Play: nonlethal HP cost bypasses block before attack") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].hp = 2;
    state.players[0].piles.draw.push_back(CardInstanceId{12});
    state.cardInstances.push_back({CardInstanceId{12}, kStrike, kA, false});
    ActionExecutor executor(state);
    const auto burn = MakeBurnStrike(2);
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, burn,
                                           {kEnemy}) ==
                       PlayCardResult::ActorDied && state.players[0].hp == 0 &&
                       state.players[0].ready &&
                       state.players[0].piles.hand.empty() &&
                       state.players[0].piles.draw.empty() &&
                       state.players[0].piles.resolving.empty() &&
                       state.cardInstances.size() == 1 &&
                       state.enemies[0].hp == 40 &&
                       state.enemies[0].block == 3 &&
                       state.phase == BattlePhase::PlayerAction &&
                       !executor.lastFault(),
                   "Death: caster death clears own cards and cancels attack") &&
             passed;
    passed = check(PlayCardSystem::TryPlay(executor, kB, kPartnerCard, strike,
                                           {kEnemy}) ==
                       PlayCardResult::Resolved &&
                       state.enemies[0].hp == 37,
                   "Death: surviving teammate still plays") && passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].hp = 2;
    state.players.pop_back();
    state.cardInstances.pop_back();
    ActionExecutor executor(state);
    const auto burn = MakeBurnStrike(2);
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, burn,
                                           {kEnemy}) ==
                       PlayCardResult::Defeat &&
                       state.phase == BattlePhase::Defeat &&
                       state.outcome == BattleOutcome::Defeat &&
                       state.enemies[0].hp == 40 &&
                       state.cardInstances.empty() &&
                       !executor.lastFault(),
                   "Death: all players dead locks defeat") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].hp = 2;
    auto card = strike;
    // 第二个效果是烧血；胜利锁定后它必须被丢弃，不能继续扣玩家血。
    card.base.effects.push_back(PrimitiveEffectSpec{TargetBinding::Actor,
                                                    PayHpSpec{10}});
    ActionExecutor executor(state);
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, card,
                                           {kEnemy}) ==
                       PlayCardResult::VictoryLocked &&
                       state.enemies[0].hp == 0 &&
                       state.players[0].hp == 50 && !state.outcome &&
                       state.phase == BattlePhase::VictorySettlement &&
                       state.players[0].piles.resolving.empty() &&
                       state.players[0].piles.discard ==
                       std::vector<CardInstanceId>{kCard} &&
                       !executor.lastFault(),
                   "Victory: cancels later effect, only terminal card cleanup") &&
             passed;
    const auto before = state;
    passed = check(PlayCardSystem::TryPlay(executor, kB, kPartnerCard, strike,
                                           {kEnemy}) ==
                       PlayCardResult::BattleClosed &&
                       Unchanged(before, state),
                   "Victory: new play rejected") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].hp = 2;
    EnemyState other = state.enemies[0];
    other.entity = EntityId{202};
    other.hp = 40;
    state.enemies.push_back(other);
    auto card = strike;
    card.base.effects.push_back(PrimitiveEffectSpec{TargetBinding::Actor,
                                                    PayHpSpec{2}});
    ActionExecutor executor(state);
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, card,
                                           {kEnemy}) ==
                       PlayCardResult::Resolved && state.enemies[0].hp == 0 &&
                       state.enemies[1].hp == 40 && state.players[0].hp == 48 &&
                       state.phase == BattlePhase::PlayerAction,
                   "Death: nonfinal enemy death preserves remaining effects") &&
             passed;
  }
  {
    auto state = MakeBattle();
    auto card = strike;
    card.base.energyCost = 0;
    card.base.playTargets = {TargetDomain::None, 0, 0};
    card.base.effects = {PrimitiveEffectSpec{TargetBinding::Actor,
                                            PayHpSpec{2}}};
    ActionExecutor executor(state);
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, card, {}) ==
                       PlayCardResult::Resolved &&
                       state.players[0].energy == 3 &&
                       state.players[0].hp == 48 && state.enemies[0].hp == 40,
                   "Play: zero-cost self effect needs no target") && passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].hp = 2;
    // 另一名玩家已经退场，因此最后存活者烧血死亡应锁定失败。
    state.players[1].hp = 0;
    state.players[1].ready = true;
    state.players[1].piles.hand.clear();
    state.cardInstances.pop_back();
    ActionExecutor executor(state);
    const auto burn = MakeBurnStrike(2);
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, burn,
                                           {kEnemy}) ==
                       PlayCardResult::Defeat &&
                       state.outcome == BattleOutcome::Defeat &&
                       state.enemies[0].hp == 40 && state.cardInstances.empty(),
                   "Death: last living player in coop locks defeat") && passed;
  }
  {
    auto state = MakeBattle();
    state.cardInstances.push_back(state.cardInstances.front());
    const auto before = state;
    ActionExecutor executor(state);
    passed = check(PlayCardSystem::TryPlay(executor, kA, kCard, strike,
                                           {kEnemy}) ==
                       PlayCardResult::InternalFault &&
                       Unchanged(before, state) &&
                       executor.lastFault() == ActionFaultCode::StateInvariant,
                   "Fault: duplicate instance stops before enqueue") && passed;
  }
  return passed;
}

}  // namespace cts::test
