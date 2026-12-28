/***************************************************************************
  文件名称：TestContent.h
  功    能：提供测试所需的战斗内容。
  调用关系：LocalBattleView 引用本文件的声明，
            主要使用 BattleApi、GameTypes、StatusIds 中的声明。
  说    明：使用 BattleApi、GameTypes 定义的类型表达接口适配数据。
 ***************************************************************************/
#pragma once

// 正式内容注册表完成前的独立测试装配（对应 toC.md 的「测试角色及敌人配置」）。
// 卡牌名称与数值对齐 Classes/Mock/MockContent.cpp 的角色/奖励池，保证角色选择界面、
// 牌组界面与实际战斗用的是同一套牌。B 的正式注册表就绪后删除本文件。

#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Common/BattleApi.h"
#include "Common/GameTypes.h"
#include "Core/Contracts/StatusIds.h"

namespace cocosthespire::integration {

inline constexpr battle::PlayerId kLocalPlayer{1};
inline constexpr battle::BattleId kDemoBattle{1};
inline constexpr battle::CharacterDefinitionId kTestCharacter{1};
inline constexpr battle::EnemyDefinitionId kTestEnemy{1};
inline constexpr battle::EnemyPolicyId kTestPolicy{1};

// 与 MockContent 的卡牌一一对应。
/***************************************************************************
  类型名称：TestCard
  功    能：区分测试牌的取值。
  说    明：取值包括 kStrike、kDefend、kBash、kSurvivor、kCleave 等。
 ***************************************************************************/
enum class TestCard : std::uint32_t {
  kStrike = 1,
  kDefend = 2,
  kBash = 3,
  kSurvivor = 4,
  kCleave = 5,
  kIronWall = 6,
  kInflame = 7,
  kBashPlus = 8,
  kPoisonStab = 9,
  kDash = 10,
  kTwinStrike = 11,
  kShrug = 12
};

/***************************************************************************
  类型名称：TestCardSpec
  功    能：定义测试卡牌的展示资料及行为类型。
  说    明：按类型和目标规则构造测试用牌面，编号用于定位定义。
 ***************************************************************************/
struct TestCardSpec {
  std::uint32_t id;
  const char* name;
  const char* description;
  CardType type;
  TargetType target;
};

// 攻击牌基础伤害（与描述文字一致），供界面按力量加成显示绿字。
/***************************************************************************
  函数名称：TestCardDamage
  功    能：测试牌伤害。
  输入参数：id：待定位的32 位无符号整数。
  返 回 值：测试牌伤害。
  说    明：用于接口适配中的提供测试所需的战斗内容。
 ***************************************************************************/
inline int TestCardDamage(std::uint32_t id) {
  switch (id) {
    case 1:
      return 6;  // 打击
    case 3:
      return 8;  // 重击
    case 5:
      return 8;  // 顺劈斩
    case 8:
      return 10;  // 重击+
    case 9:
      return 4;  // 毒刃
    case 11:
      return 5;  // 双重打击
    default:
      return 0;
  }
}

/***************************************************************************
  函数名称：TestCardSpecs
  功    能：测试牌规格。
  输入参数：无。
  返 回 值：测试牌规格列表的引用。
  说    明：用于接口适配中的提供测试所需的战斗内容。
 ***************************************************************************/
inline const std::vector<TestCardSpec>& TestCardSpecs() {
  static const std::vector<TestCardSpec> specs = {
      {1, "打击", "造成 6 点伤害。", CardType::kAttack,
       TargetType::kSingleEnemy},
      {2, "防御", "获得 5 点护盾。", CardType::kSkill, TargetType::kSelf},
      {3, "重击", "造成 8 点伤害，施加 2 层易伤。", CardType::kAttack,
       TargetType::kSingleEnemy},
      {4, "生存者", "获得 8 点护盾。", CardType::kSkill, TargetType::kSelf},
      {5, "顺劈斩", "对所有敌人造成 8 点伤害。", CardType::kAttack,
       TargetType::kAllEnemies},
      {6, "铁壁", "获得 12 点护盾。", CardType::kSkill, TargetType::kSelf},
      {7, "燃烧", "获得 2 点力量。", CardType::kPower, TargetType::kSelf},
      {8, "重击+", "造成 10 点伤害，施加 3 层易伤。", CardType::kAttack,
       TargetType::kSingleEnemy},
      {9, "毒刃", "造成 4 点伤害，施加 3 层中毒。", CardType::kAttack,
       TargetType::kSingleEnemy},
      {10, "疾跑", "获得 8 点护盾，抽 2 张牌。", CardType::kSkill,
       TargetType::kSelf},
      {11, "双重打击", "造成 5 点伤害两次。", CardType::kAttack,
       TargetType::kSingleEnemy},
      {12, "耸肩", "获得 8 点护盾，抽 1 张牌。", CardType::kSkill,
       TargetType::kSelf},
  };
  return specs;
}

/***************************************************************************
  函数名称：FindTestCardSpec
  功    能：查找测试牌规格。
  输入参数：id：卡牌定义编号。
  返 回 值：测试牌规格指针，未找到时返回 nullptr。
  说    明：处理过程中调用 TestCardSpecs。
 ***************************************************************************/
inline const TestCardSpec* FindTestCardSpec(battle::CardDefinitionId id) {
  for (const auto& spec : TestCardSpecs()) {
    if (spec.id == static_cast<std::uint32_t>(id)) {
      return &spec;
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：FindTestCardId
  功    能：查找测试牌编号。
  输入参数：name：标识对象的名称。
  返 回 值：查找测试牌编号。
  说    明：处理过程中调用 TestCardSpecs。
 ***************************************************************************/
inline std::uint32_t FindTestCardId(const std::string& name) {
  for (const auto& spec : TestCardSpecs()) {
    if (name == spec.name) {
      return spec.id;
    }
  }
  return 1;  // 未知卡牌退回“打击”，避免整场无法开始。
}

// 固定伤害攻击，按最低 HP 选择目标。正式敌人策略由 B 提供。
/***************************************************************************
  类型名称：TestPolicy
  功    能：保存测试策略相关的伤害。
  说    明：继承 battle::IEnemyPolicy，实现 plan。
 ***************************************************************************/
class TestPolicy final : public battle::IEnemyPolicy {
 public:
  /***************************************************************************
    函数名称：TestPolicy
    功    能：初始化 TestPolicy 对象，接收伤害。
    输入参数：damage：本次伤害。
    返 回 值：无。
    说    明：由 TestPolicy 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit TestPolicy(int damage) : damage_(damage) {}

  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：未命名参数：用于规划的只读敌方决策视图；未命名参数：由核心提供的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
   ***************************************************************************/
  battle::EnemyPlan plan(const battle::EnemyDecisionView&,
                         battle::DecisionRandom&) const override {
    return {1,
            battle::EnemyTargetPolicy::LowestHp,
            {},
            {battle::PrimitiveEffectSpec{battle::TargetBinding::IntentTargets,
                                         battle::DealDamageSpec{damage_}}}};
  }

 private:
  int damage_;
};

// 与 A 的 tests/core/EventTestRegistry.h 同构的最小可信内容库。
/***************************************************************************
  类型名称：TestRegistry
  功    能：保存测试注册表相关的角色、敌人、policies。
  说    明：继承 battle::ContentRegistry，
            实现 findCard、findCharacter、findRelic。
 ***************************************************************************/
class TestRegistry final : public battle::ContentRegistry {
 public:
  /***************************************************************************
    函数名称：TestRegistry
    功    能：初始化 TestRegistry 对象。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 make_attack、make_block。
   ***************************************************************************/
  TestRegistry() {
    character_.id = kTestCharacter;
    character_.baseMaxHp = 80;
    character_.baseEnergy = 3;
    character_.drawPerTurn = 5;
    // 弱怪 / 强怪 / 精英 / 阶段 Boss / 巨龙（占位数值）。
    enemies_ = {
        {battle::EnemyDefinitionId{1}, 24, battle::EnemyPolicyId{1}},
        {battle::EnemyDefinitionId{2}, 34, battle::EnemyPolicyId{2}},
        {battle::EnemyDefinitionId{3}, 55, battle::EnemyPolicyId{3}},
        {battle::EnemyDefinitionId{4}, 80, battle::EnemyPolicyId{4}},
        {battle::EnemyDefinitionId{5}, 120, battle::EnemyPolicyId{5}},
    };
    policies_.emplace_back(5);
    policies_.emplace_back(8);
    policies_.emplace_back(10);
    policies_.emplace_back(12);
    policies_.emplace_back(14);

    using battle::ApplyStatusSpec;
    using battle::CardDefinition;
    using battle::CardDefinitionId;
    using battle::DealDamageSpec;
    using battle::DrawCardsSpec;
    using battle::GainBlockSpec;
    using battle::PrimitiveEffectSpec;
    using battle::TargetBinding;

    const auto make_attack = [](std::uint32_t id, int damage, int cost = 1) {
      CardDefinition card{};
      card.id = CardDefinitionId{id};
      card.base.energyCost = cost;
      card.base.playTargets = {battle::TargetDomain::LivingEnemies, 1, 1};
      card.base.effects = {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                               DealDamageSpec{damage}}};
      return card;
    };
    const auto make_block = [](std::uint32_t id, int block, int cost = 1) {
      CardDefinition card{};
      card.id = CardDefinitionId{id};
      card.base.energyCost = cost;
      card.base.effects = {
          PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{block}}};
      return card;
    };

    cards_.push_back(make_attack(1, 6));
    cards_.push_back(make_block(2, 5));

    CardDefinition bash = make_attack(3, 8, 2);
    bash.base.effects.push_back(
        PrimitiveEffectSpec{TargetBinding::CommandTargets,
                            ApplyStatusSpec{battle::kVulnerableStatus, 2}});
    cards_.push_back(bash);

    cards_.push_back(make_block(4, 8));

    // 测试敌人只有一个，顺劈斩按单体处理。
    cards_.push_back(make_attack(5, 8));

    cards_.push_back(make_block(6, 12));

    CardDefinition inflame{};
    inflame.id = CardDefinitionId{7};
    inflame.base.energyCost = 1;
    inflame.base.effects = {PrimitiveEffectSpec{
        TargetBinding::Actor, ApplyStatusSpec{battle::kStrengthStatus, 2}}};
    cards_.push_back(inflame);

    CardDefinition bash_plus = make_attack(8, 10, 2);
    bash_plus.base.effects.push_back(
        PrimitiveEffectSpec{TargetBinding::CommandTargets,
                            ApplyStatusSpec{battle::kVulnerableStatus, 3}});
    cards_.push_back(bash_plus);

    CardDefinition poison_stab = make_attack(9, 4);
    poison_stab.base.effects.push_back(
        PrimitiveEffectSpec{TargetBinding::CommandTargets,
                            ApplyStatusSpec{battle::kPoisonStatus, 3}});
    cards_.push_back(poison_stab);

    CardDefinition dash = make_block(10, 8);
    dash.base.effects.push_back(
        PrimitiveEffectSpec{TargetBinding::Actor, DrawCardsSpec{2}});
    cards_.push_back(dash);

    CardDefinition twin = make_attack(11, 5);
    twin.base.effects.push_back(
        PrimitiveEffectSpec{TargetBinding::CommandTargets, DealDamageSpec{5}});
    cards_.push_back(twin);

    CardDefinition shrug = make_block(12, 8);
    shrug.base.effects.push_back(
        PrimitiveEffectSpec{TargetBinding::Actor, DrawCardsSpec{1}});
    cards_.push_back(shrug);
  }

  /***************************************************************************
    函数名称：findCard
    功    能：按定义编号查找牌。
    输入参数：id：卡牌定义编号。
    返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
    说    明：遇到不满足条件的输入时提前返回 nullptr。
   ***************************************************************************/
  const battle::CardDefinition* findCard(
      battle::CardDefinitionId id) const override {
    for (const auto& card : cards_) {
      if (card.id == id) {
        return &card;
      }
    }
    return nullptr;
  }

  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：id：待定位的角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findCharacter 接口。
   ***************************************************************************/
  const battle::CharacterDefinition* findCharacter(
      battle::CharacterDefinitionId id) const override {
    return id == kTestCharacter ? &character_ : nullptr;
  }

  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：未命名参数：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：以 nullptr 为依据。
   ***************************************************************************/
  const battle::RelicDefinition* findRelic(
      battle::RelicDefinitionId) const override {
    return nullptr;
  }

  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：id：待定位的敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const battle::EnemyDefinition* findEnemy(
      battle::EnemyDefinitionId id) const override {
    for (const auto& enemy : enemies_) {
      if (enemy.id == id) {
        return &enemy;
      }
    }
    return nullptr;
  }

  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：id：待定位的敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findEnemyPolicy 接口。
   ***************************************************************************/
  const battle::IEnemyPolicy* findEnemyPolicy(
      battle::EnemyPolicyId id) const override {
    const auto index = static_cast<std::size_t>(id);
    return index >= 1 && index <= policies_.size() ? &policies_[index - 1]
                                                   : nullptr;
  }

  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：未命名参数：内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：以 nullptr 为依据。
   ***************************************************************************/
  const battle::IContentRule* findRule(battle::ContentRuleId) const override {
    return nullptr;
  }

 private:
  battle::CharacterDefinition character_{};
  std::vector<battle::EnemyDefinition> enemies_;
  std::vector<TestPolicy> policies_;
  std::vector<battle::CardDefinition> cards_;
};

// 用界面选定的牌组构造入场记录，保证战斗内牌组与角色选择/奖励界面一致。
// 遭遇按《地图生成系统设计》：前 4 层或前两场普通战斗必为弱怪；之后按层数概率抽强怪。
/***************************************************************************
  函数名称：MakeSetupFromDeck
  功    能：构造入场配置来源牌组。
  输入参数：deck：玩家永久牌组；hp：当前生命值；max_hp：生命上限；node_type：地图节点类型；act：行动；
            floor：地图楼层；normal_battles：常规战斗。
  返 回 值：入场配置。
  说    明：处理过程中调用 FindTestCardId。
 ***************************************************************************/
inline battle::BattleSetup MakeSetupFromDeck(const std::vector<CardData>& deck,
                                             int hp, int max_hp,
                                             NodeType node_type, int act,
                                             int floor, int normal_battles) {
  battle::BattleSetup setup;
  setup.battle = kDemoBattle;
  setup.seed = 2026;

  battle::PlayerSetup player;
  player.player = kLocalPlayer;
  player.character = kTestCharacter;
  player.maxHp = std::max(1, max_hp);
  player.hp = std::clamp(hp, 1, player.maxHp);
  for (const auto& card : deck) {
    player.permanentDeck.push_back(
        {battle::CardDefinitionId{FindTestCardId(card.name)}, card.upgraded});
  }
  if (player.permanentDeck.empty()) {
    for (int i = 0; i < 5; ++i) {
      player.permanentDeck.push_back({battle::CardDefinitionId{1}, false});
    }
  }
  setup.players.push_back(player);

  std::uint32_t enemy = 1;  // 弱怪
  if (node_type == NodeType::kBoss) {
    enemy = act >= 3 ? 5 : 4;  // 巨龙 / 阶段 Boss
  } else if (node_type == NodeType::kElite) {
    enemy = 3;
  } else {
    const bool protected_weak = floor <= 4 || normal_battles < 2;
    int strong_chance = 0;
    switch (floor) {
      case 6:
        strong_chance = 50;
        break;
      case 7:
        strong_chance = 60;
        break;
      case 8:
        strong_chance = 70;
        break;
      case 9:
        strong_chance = 80;
        break;
      default:
        strong_chance = 50;
        break;
    }
    const int roll = static_cast<int>(
        (setup.seed + floor * 131 + normal_battles * 17) % 100);
    enemy = (!protected_weak && roll < strong_chance) ? 2 : 1;
  }
  setup.encounter.push_back(battle::EnemyDefinitionId{enemy});
  return setup;
}

/***************************************************************************
  函数名称：SharedTestRegistry
  功    能：取得共享测试注册表。
  输入参数：无。
  返 回 值：测试注册表的引用。
  说    明：以 registry 为依据。
 ***************************************************************************/
inline TestRegistry& SharedTestRegistry() {
  static TestRegistry registry;
  return registry;
}

}  // namespace cocosthespire::integration
