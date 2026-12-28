/***************************************************************************
  文件名称：EventTestRegistry.h
  功    能：提供事件测试所需的内容注册表。
  调用关系：BattleEventTests、BattleClientTests构造独立夹具。
  说    明：不是B的正式内容；实际动作、状态、调度和房主均由真实Core负责。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_TESTS_CORE_EVENT_TEST_REGISTRY_H_
#define COCOSTHESPIRE_TESTS_CORE_EVENT_TEST_REGISTRY_H_

#include <utility>
#include <vector>

#include "Core/Contracts/BattleProtocol.h"
#include "Core/Contracts/StatusIds.h"

namespace cts::test::event_fixture {
using namespace battle;  // 仅在测试夹具的专用命名空间内引入。
inline constexpr PlayerId kA{11};
inline constexpr PlayerId kB{22};
inline constexpr BattleId kBattle{77};
inline constexpr CharacterDefinitionId kCharacter{1};
inline constexpr EnemyDefinitionId kEnemy{1};
inline constexpr EnemyPolicyId kPolicy{1};
inline constexpr CardDefinitionId kStrike{1};
inline constexpr CardDefinitionId kDraw{2};
inline constexpr CardDefinitionId kChoice{3};
inline constexpr CardDefinitionId kBurn{4};
inline constexpr CardDefinitionId kKill{5};
inline constexpr CardDefinitionId kFault{6};

/***************************************************************************
  类型名称：Policy
  功    能：返回每轮固定基础攻击，按最低HP选择玩家。
  说    明：用于观测意图实际变化而非重复刷新。
 ***************************************************************************/
class Policy final : public IEnemyPolicy {
 public:
  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：未命名参数：用于规划的只读敌方决策视图；未命名参数：由核心提供的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
   ***************************************************************************/
  EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const override {
    return {
        1,
        EnemyTargetPolicy::LowestHp,
        {},
        {PrimitiveEffectSpec{TargetBinding::IntentTargets, DealDamageSpec{6}}}};
  }
};

/***************************************************************************
  类型名称：Registry
  功    能：提供固定卡牌定义、角色及敌人策略。
  说    明：包含跨洗牌抽牌、选择、烧血、击杀和运行时格挡溢出测试。
 ***************************************************************************/
class Registry final : public ContentRegistry {
 public:
  CharacterDefinition character{};
  EnemyDefinition enemy{kEnemy, 40, kPolicy};
  Policy policy;
  std::vector<CardDefinition> cards;

  /***************************************************************************
    函数名称：Registry
    功    能：创建事件测试所需的静态内容。
    输入参数：无。
    返 回 值：无。
    说    明：所有定义地址在本场测试中保持稳定。
   ***************************************************************************/
  Registry() {
    character.id = kCharacter;
    character.baseMaxHp = 50;
    character.baseEnergy = 3;
    character.drawPerTurn = 5;
    CardDefinition strike{};
    strike.id = kStrike;
    strike.base.energyCost = 1;
    strike.base.playTargets = {TargetDomain::LivingEnemies, 1, 1};
    strike.base.effects = {
        PrimitiveEffectSpec{TargetBinding::CommandTargets, DealDamageSpec{6}},
        PrimitiveEffectSpec{TargetBinding::CommandTargets, DealDamageSpec{4}}};
    strike.upgraded = strike.base;
    strike.upgraded->energyCost = 0;
    CardDefinition draw{};
    draw.id = kDraw;
    draw.base.energyCost = 1;
    draw.base.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, DrawCardsSpec{3}}};
    CardDefinition choice = draw;
    choice.id = kChoice;
    choice.base.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor,
                            RequestChoiceSpec{{TargetDomain::OwnHand, 1, 1}}},
        PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                            MoveChosenCardsSpec{CardZone::Exhaust}},
        PrimitiveEffectSpec{TargetBinding::Actor,
                            ApplyStatusSpec{kStrengthStatus, 2}}};
    CardDefinition burn = draw;
    burn.id = kBurn;
    burn.base.effects = {
        PrimitiveEffectSpec{TargetBinding::Actor, PayHpSpec{2}}};
    CardDefinition kill = strike;
    kill.id = kKill;
    kill.base.effects = {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                             DealDamageSpec{100}}};
    CardDefinition fault = choice;
    fault.id = kFault;
    fault.base.effects.push_back(
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{1}});
    fault.base.effects.push_back(
        PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{2147483647}});
    cards = {strike, draw, choice, burn, kill, fault};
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
    输入参数：未命名参数：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：以 nullptr 为依据。
   ***************************************************************************/
  const RelicDefinition* findRelic(RelicDefinitionId) const override {
    return nullptr;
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
  函数名称：Setup
  功    能：提供具有指定永久牌组的可信单人入场记录。
  输入参数：deck：永久牌组。
  返 回 值：入场配置。
  说    明：所有测试使用同一场种子；每个房主实例独立。
 ***************************************************************************/
inline BattleSetup Setup(std::vector<DeckEntry> deck) {
  return {
      kBattle, 2026, {{kA, kCharacter, 50, 60, std::move(deck), {}}}, {kEnemy}};
}
}  // namespace cts::test::event_fixture
#endif  // COCOSTHESPIRE_TESTS_CORE_EVENT_TEST_REGISTRY_H_
