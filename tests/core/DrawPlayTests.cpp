/***************************************************************************
  文件名称：DrawPlayTests.cpp
  功    能：用正式 P1 出牌入口验证抽牌卡和攻击抽牌组合的完整链。
  调用关系：TestMain.cpp 调用 runDrawPlayTests。
  说    明：需要实际 P1 PlayCardSystem；不在替身参考工程中运行。
 ***************************************************************************/
#include <cstdint>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using battle::ActionExecutor;
using battle::BattlePhase;
using battle::BattleState;
using battle::CardDefinition;
using battle::CardDefinitionId;
using battle::CardInstanceId;
using battle::DealDamageSpec;
using battle::DrawCardsSpec;
using battle::DrawSystem;
using battle::EnemyState;
using battle::EntityId;
using battle::PlayCardResult;
using battle::PlayCardSystem;
using battle::PlayerId;
using battle::PlayerState;
using battle::PrimitiveEffectSpec;
using battle::TargetBinding;
using battle::TargetDomain;

constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kEnemy{201};
constexpr CardInstanceId kPlayed{99};
constexpr CardDefinitionId kDefinition{1};

/***************************************************************************
  函数名称：MakeBattle
  功    能：构造两名玩家及一个敌人，复现 action-flow.md 的抽牌案例。
  输入参数：无。
  返 回 值：A 手牌 9、抽牌堆 1、弃牌堆 4；B 手牌 1；敌人 40 HP。
  说    明：实例 ID 唯一；A 手牌包含待使用的牌 99。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  PlayerState a;
  a.player = kA;
  a.entity = EntityId{101};
  a.hp = a.maxHp = 50;
  a.energy = 3;
  a.piles.hand.push_back(kPlayed);
  state.cardInstances.push_back({kPlayed, kDefinition, kA, false});
  for (std::uint64_t i = 10; i < 18; ++i) {
    const CardInstanceId id{i};
    a.piles.hand.push_back(id);
    state.cardInstances.push_back({id, kDefinition, kA, false});
  }
  a.piles.draw.push_back(CardInstanceId{1});
  state.cardInstances.push_back({CardInstanceId{1}, kDefinition, kA, false});
  for (std::uint64_t i = 2; i < 6; ++i) {
    const CardInstanceId id{i};
    a.piles.discard.push_back(id);
    state.cardInstances.push_back({id, kDefinition, kA, false});
  }
  PlayerState b;
  b.player = kB;
  b.entity = EntityId{102};
  b.hp = b.maxHp = 50;
  b.energy = 3;
  b.piles.hand.push_back(CardInstanceId{100});
  state.cardInstances.push_back({CardInstanceId{100}, kDefinition, kB, false});
  DrawSystem::SeedShuffleRandom(a, 2026, 0);
  DrawSystem::SeedShuffleRandom(b, 2026, 1);
  state.players = {a, b};
  EnemyState enemy;
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = 40;
  state.enemies.push_back(enemy);
  return state;
}

/***************************************************************************
  函数名称：MakeDrawCard
  功    能：生成 1 费抽 3 张的测试牌。
  输入参数：attack：是否在抽牌前增加 6 点伤害效果。
  返 回 值：对应目标规则和效果的静态定义。
  说    明：不加入 B 的正式内容库，仅供自动化测试。
 ***************************************************************************/
CardDefinition MakeDrawCard(bool attack) {
  CardDefinition card;
  card.id = kDefinition;
  card.base.energyCost = 1;
  if (attack) {
    card.base.playTargets = {TargetDomain::LivingEnemies, 1, 1};
    card.base.effects.push_back(PrimitiveEffectSpec{
        TargetBinding::CommandTargets, DealDamageSpec{6}});
  } else {
    card.base.playTargets = {TargetDomain::None, 0, 0};
  }
  card.base.effects.push_back(PrimitiveEffectSpec{
      TargetBinding::Actor, DrawCardsSpec{3}});
  return card;
}

}  // namespace

/***************************************************************************
  函数名称：runDrawPlayTests
  功    能：验证正式出牌入口的抽牌、消耗与终局取消。
  输入参数：无。
  返 回 值：全部检查通过时 true。
  说    明：由实际项目的 P1 PlayCardSystem 执行；每个场景独立。
 ***************************************************************************/
bool runDrawPlayTests() {
  bool passed = true;
  {
    auto state = MakeBattle();
    const auto card = MakeDrawCard(false);
    const auto partner = state.players[1];
    ActionExecutor executor(state);
    const auto result = PlayCardSystem::TryPlay(executor, kA, kPlayed, card, {});
    const auto& a = state.players[0];
    passed = check(result == PlayCardResult::Resolved && a.energy == 2 &&
                       a.piles.hand.size() == 10 && a.piles.draw.size() == 2 &&
                       a.piles.resolving.empty() && a.piles.discard.size() == 2 &&
                       a.piles.discard.back() == kPlayed && a.roundHistory.extraDrawn == 2 &&
                       state.cardInstances.size() == 15 &&
                       state.players[1].piles.hand == partner.piles.hand &&
                       state.players[1].energy == partner.energy &&
                       state.players[1].shuffleRandom == partner.shuffleRandom,
                   "Play draw: overflow reaches discard before the played card") && passed;
  }
  {
    auto state = MakeBattle();
    auto card = MakeDrawCard(true);
    card.base.exhaustOnPlay = true;
    ActionExecutor executor(state);
    const auto result = PlayCardSystem::TryPlay(executor, kA, kPlayed, card,
                                                {kEnemy});
    const auto& a = state.players[0];
    passed = check(result == PlayCardResult::Resolved && a.energy == 2 &&
                       state.enemies[0].hp == 34 && a.piles.hand.size() == 10 &&
                       a.piles.draw.size() == 2 && a.piles.discard.size() == 1 &&
                       a.roundHistory.extraDrawn == 2 &&
                       a.piles.exhaust == std::vector<CardInstanceId>{kPlayed},
                   "Play draw: attack and draw target binding, then exhaust") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].hp = 1;
    state.players[0].hp = 40;
    auto card = MakeDrawCard(true);
    card.base.effects.push_back(PrimitiveEffectSpec{TargetBinding::Actor, battle::HealSpec{5}});
    const auto before = state.players[0];
    ActionExecutor executor(state);
    const auto result = PlayCardSystem::TryPlay(executor, kA, kPlayed, card,
                                                {kEnemy});
    const auto& a = state.players[0];
    passed = check(result == PlayCardResult::VictoryLocked &&
                       state.phase == BattlePhase::VictorySettlement &&
                       a.hp == before.hp && a.piles.hand.size() == 8 &&
                       a.piles.draw == before.piles.draw &&
                       a.piles.discard.size() == 5 &&
                       a.piles.discard.back() == kPlayed &&
                       a.shuffleRandom == before.shuffleRandom,
                   "Play draw: victory lock cancels later draw, healing, and RNG") &&
             passed;
  }
  return passed;
}

}  // namespace cts::test
