/***************************************************************************
  文件名称：CardFoundationTests.cpp
  功    能：验证静态卡牌数据、实例、牌区移动及效果解析。
  调用关系：由 TestMain.cpp 的 runCardFoundationTests 调用。
  说    明：本文件只编入测试目标；测试卡为临时样例，不是 B 的正式卡库。
 ***************************************************************************/

#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/EffectResolver.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {

using battle::ActionContext;
using battle::ActionExecutor;
using battle::ActionFault;
using battle::ActionFaultCode;
using battle::BattleState;
using battle::CardDefinition;
using battle::CardDefinitionId;
using battle::CardInstanceId;
using battle::CardMoveResult;
using battle::CardPileSystem;
using battle::CardZone;
using battle::DealDamageSpec;
using battle::EffectResolver;
using battle::EffectSpec;
using battle::EntityId;
using battle::ExecutorState;
using battle::GameAction;
using battle::PlayerId;
using battle::PrimitiveEffectSpec;
using battle::TargetBinding;
using battle::TargetDomain;

constexpr PlayerId kPlayer{1};
constexpr PlayerId kPartner{2};
constexpr EntityId kActor{101};
constexpr EntityId kEnemy{201};
constexpr CardDefinitionId kStrike{1};
constexpr CardInstanceId kFirst{11};
constexpr CardInstanceId kSecond{12};
constexpr CardInstanceId kOther{21};

/***************************************************************************
  函数名称：MakeStrike
  功    能：构造临时的打击卡定义。
  输入参数：无。
  返 回 值：普通形态 1 费 6 伤，升级 1 费 9 伤。
  说    明：测试定义在本文件内，不污染正式内容库。
 ***************************************************************************/
CardDefinition MakeStrike() {
  CardDefinition card;
  card.id = kStrike;
  card.displayName = "Strike";
  card.base.energyCost = 1;
  card.base.playTargets = {TargetDomain::LivingEnemies, 1, 1};
  card.base.effects.push_back(
      PrimitiveEffectSpec{TargetBinding::CommandTargets, DealDamageSpec{6}});
  card.upgraded = card.base;
  card.upgraded->effects[0] =
      PrimitiveEffectSpec{TargetBinding::CommandTargets, DealDamageSpec{9}};
  return card;
}

/***************************************************************************
  函数名称：MakeBattle
  功    能：构造两名玩家、一个敌人及三张卡牌实例。
  输入参数：无。
  返 回 值：独立的 BattleState 值对象。
  说    明：两个同定义实例归玩家一，第三个实例归队友。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.phase = battle::BattlePhase::PlayerAction;
  battle::PlayerState first;
  first.player = kPlayer;
  first.entity = kActor;
  first.hp = first.maxHp = 50;
  first.energy = 3;
  first.piles.hand = {kFirst, kSecond};
  battle::PlayerState partner = first;
  partner.player = kPartner;
  partner.entity = EntityId{102};
  partner.piles.hand = {kOther};
  state.players = {first, partner};
  battle::EnemyState enemy;
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = 40;
  state.enemies.push_back(enemy);
  state.cardInstances = {{kFirst, kStrike, kPlayer, false},
                         {kSecond, kStrike, kPlayer, true},
                         {kOther, kStrike, kPartner, false}};
  return state;
}

/***************************************************************************
  类型名称：EffectChainProbe
  功    能：将解析生成的行为登记进 P0.3 的后续计划。
  说    明：只用于测试；不扣能量、不移牌，不等价于 PlayCardAction。
 ***************************************************************************/
class EffectChainProbe final : public GameAction {
 public:
  /***************************************************************************
    函数名称：EffectChainProbe::EffectChainProbe
    功    能：接管已经解析的行为序列。
    输入参数：actions：行为所有权。
    返 回 值：无（构造函数）。
    说    明：move 转移 vector 中所有 unique_ptr。
   ***************************************************************************/
  explicit EffectChainProbe(std::vector<std::unique_ptr<GameAction>> actions)
      : actions_(std::move(actions)) {}

  /***************************************************************************
    函数名称：EffectChainProbe::advance
    功    能：登记效果子行为。
    输入参数：context：当前执行环境；恢复输入未使用。
    返 回 值：StepCompleted。
    说    明：执行器按依赖顺序运行子行为，不在本函数直接执行伤害。
   ***************************************************************************/
  battle::StepResult advance(ActionContext& context,
                             const battle::ResumeInput&) override {
    for (auto& action : actions_) {
      context.scheduleFollowUp(std::move(action));
    }
    return battle::StepCompleted{};
  }

 private:
  std::vector<std::unique_ptr<GameAction>> actions_;
};

/***************************************************************************
  函数名称：IsInvalidEffect
  功    能：检查解析是否返回预期错误。
  输入参数：result：解析结果。
  返 回 值：若为 InvalidEffect 则 true。
  说    明：get_if 类型不匹配返回空指针。
 ***************************************************************************/
bool IsInvalidEffect(const battle::EffectResolution& result) {
  const auto* fault = std::get_if<ActionFault>(&result);
  return fault && fault->code == ActionFaultCode::InvalidEffect;
}

}  // namespace

/***************************************************************************
  函数名称：runCardFoundationTests
  功    能：逐项执行 P1 前半阶段检查。
  输入参数：无。
  返 回 值：全部通过时 true，否则 false。
  说    明：每组用独立状态；先调用 check 再与旧结果合并，避免短路漏测。
 ***************************************************************************/
bool runCardFoundationTests() {
  bool passed = true;
  const auto strike = MakeStrike();
  passed = check(strike.base.energyCost == 1 && strike.upgraded &&
                     strike.base.playTargets.minCount == 1,
                 "Card: definition and optional upgrade") &&
           passed;
  {
    auto state = MakeBattle();
    passed = check(state.cardInstances[0].definition ==
                           state.cardInstances[1].definition &&
                       state.cardInstances[0].id != state.cardInstances[1].id &&
                       !state.cardInstances[0].upgraded &&
                       state.cardInstances[1].upgraded,
                   "Card: same definition, independent instances") &&
             passed;
    auto moved = CardPileSystem::Move(state, kPlayer, kFirst, CardZone::Hand,
                                      CardZone::Resolving);
    passed = check(moved == CardMoveResult::Moved &&
                       state.players[0].piles.hand ==
                           std::vector<CardInstanceId>{kSecond} &&
                       state.players[0].piles.resolving ==
                           std::vector<CardInstanceId>{kFirst} &&
                       state.players[1].piles.hand ==
                           std::vector<CardInstanceId>{kOther},
                   "Pile: hand to resolving, partner unchanged") &&
             passed;
    moved = CardPileSystem::Move(state, kPlayer, kFirst, CardZone::Resolving,
                                 CardZone::Discard);
    passed = check(moved == CardMoveResult::Moved &&
                       state.players[0].piles.resolving.empty() &&
                       state.players[0].piles.discard.back() == kFirst &&
                       state.cardInstances.size() == 3 &&
                       state.cardInstances[0].owner == kPlayer,
                   "Pile: discard preserves identity and owner") &&
             passed;
    passed = check(CardPileSystem::Move(state, kPartner, kSecond,
                                        CardZone::Hand, CardZone::Discard) ==
                       CardMoveResult::WrongOwner,
                   "Pile: rejects cross-player move") &&
             passed;
    passed = check(CardPileSystem::Move(state, kPlayer, kFirst, CardZone::Hand,
                                        CardZone::Discard) ==
                       CardMoveResult::NotInSource,
                   "Pile: rejects wrong source") &&
             passed;
    passed = check(CardPileSystem::Move(state, kPlayer, CardInstanceId{999},
                                        CardZone::Hand, CardZone::Discard) ==
                       CardMoveResult::UnknownCard,
                   "Pile: rejects missing instance") &&
             passed;
    passed = check(CardPileSystem::Move(state, PlayerId{999}, kFirst,
                                        CardZone::Discard, CardZone::Hand) ==
                       CardMoveResult::UnknownPlayer,
                   "Pile: rejects missing player") &&
             passed;
    passed = check(CardPileSystem::Move(state, kPlayer, kFirst,
                                        CardZone::Discard, CardZone::Discard) ==
                       CardMoveResult::InvalidZone,
                   "Pile: rejects identical zones") &&
             passed;
    state.players[1].piles.draw.push_back(kFirst);
    passed = check(CardPileSystem::Move(state, kPlayer, kFirst,
                                        CardZone::Discard, CardZone::Hand) ==
                           CardMoveResult::DuplicateMembership &&
                       state.players[0].piles.discard.size() == 1,
                   "Pile: detects duplicate membership without mutation") &&
             passed;
  }
  {
    auto state = MakeBattle();
    // 构造十张合法手牌，不使用同一 ID 凑数。
    for (unsigned i = 0; i < 8; ++i) {
      CardInstanceId id{100 + i};
      state.cardInstances.push_back({id, kStrike, kPlayer, false});
      state.players[0].piles.hand.push_back(id);
    }
    const CardInstanceId drawn{500};
    state.cardInstances.push_back({drawn, kStrike, kPlayer, false});
    state.players[0].piles.draw.push_back(drawn);
    passed = check(CardPileSystem::Move(state, kPlayer, drawn, CardZone::Draw,
                                        CardZone::Hand) ==
                           CardMoveResult::HandFull &&
                       state.players[0].piles.draw.back() == drawn &&
                       state.players[0].piles.hand.size() == 10,
                   "Pile: full hand preserves draw pile") &&
             passed;
  }
  {
    auto state = MakeBattle();
    auto result =
        EffectResolver::Resolve(strike.base.effects, kActor, {kEnemy});
    auto* actions =
        std::get_if<std::vector<std::unique_ptr<GameAction>>>(&result);
    passed = check(actions && actions->size() == 1 && state.enemies[0].hp == 40,
                   "Effect: resolution creates action without damage") &&
             passed;
    if (actions) {
      ActionExecutor executor(state);
      executor.begin(std::make_unique<EffectChainProbe>(std::move(*actions)));
      passed =
          check(executor.runUntilBlocked() == ExecutorState::Idle &&
                    state.enemies[0].hp == 34 && state.players[0].energy == 3,
                "Effect: actual executor applies six damage") &&
          passed;
    }
    auto upgrade =
        EffectResolver::Resolve(strike.upgraded->effects, kActor, {kEnemy});
    auto* upgraded_actions =
        std::get_if<std::vector<std::unique_ptr<GameAction>>>(&upgrade);
    if (upgraded_actions) {
      ActionExecutor executor(state);
      executor.begin(
          std::make_unique<EffectChainProbe>(std::move(*upgraded_actions)));
      passed = check(executor.runUntilBlocked() == ExecutorState::Idle &&
                         state.enemies[0].hp == 25,
                     "Effect: upgraded definition produces nine damage") &&
               passed;
    } else {
      passed = check(false, "Effect: upgraded definition resolves") && passed;
    }
    passed = check(IsInvalidEffect(EffectResolver::Resolve(strike.base.effects,
                                                           kActor, {})),
                   "Effect: rejects missing command target") &&
             passed;
    const std::vector<EffectSpec> unsupported = {PrimitiveEffectSpec{
        TargetBinding::CommandTargets, battle::DrawCardsSpec{2}}};
    passed = check(IsInvalidEffect(
                       EffectResolver::Resolve(unsupported, kActor, {kEnemy})),
                   "Effect: unsupported spec faults explicitly") &&
             passed;
    auto invalid = strike.base.effects;
    invalid.push_back(
        PrimitiveEffectSpec{TargetBinding::CommandTargets, DealDamageSpec{-1}});
    passed = check(IsInvalidEffect(
                       EffectResolver::Resolve(invalid, kActor, {kEnemy})) &&
                       state.enemies[0].hp == 25,
                   "Effect: invalid later spec does not execute prefix") &&
             passed;
  }
  return passed;
}

}  // namespace cts::test
