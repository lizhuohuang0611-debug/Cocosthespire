/***************************************************************************
  文件名称：AdvancedCardsTests.cpp
  功    能：验证高级卡牌相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 DrawSystem、CardDescriptions、AdvancedCards 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Systems/DrawSystem.h"
#include "Content/CardDescriptions.h"
#include "Content/Cards/AdvancedCards.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/PlayerState.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
/***************************************************************************
  类型名称：Deck
  功    能：为牌组定义类型别名。
  说    明：对应 std::vector<DeckEntry>，用于测试中的牌组。
 ***************************************************************************/
using Deck = std::vector<DeckEntry>;
constexpr PlayerId kPlayer{1};
constexpr std::uint64_t kSeed = 2718;
/***************************************************************************
  函数名称：R
  功    能：将局部编号转换为浪人卡池中的定义编号。
  输入参数：n：卡池内的局部编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId R(std::uint16_t n) {
  return CardId(CardPool::Ronin, n);
}
/***************************************************************************
  函数名称：C
  功    能：将局部编号转换为无色牌卡池中的定义编号。
  输入参数：n：卡池内的局部编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId C(std::uint16_t n) {
  return CardId(CardPool::Colorless, n);
}
constexpr auto kMetal = CardId(CardPool::Special, 4);
constexpr auto kBurn = CardId(CardPool::Special, 5);

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：Stacks
  功    能：查询指定状态的层数。
  输入参数：target：效果作用的目标；type：状态类型编号。
  返 回 值：该状态的层数。
  说    明：供高级卡牌相关用例使用。
 ***************************************************************************/
int Stacks(const CombatantView& target, StatusTypeId type) {
  for (const auto& status : target.statuses)
    if (status.type == type) return status.stacks;
  return 0;
}

// 仅配置无钩子的角色和固定敌人意图，不重写卡牌、状态、触发或抽牌规则。
/***************************************************************************
  类型名称：Registry
  功    能：保存注册表相关的角色、敌人、攻击。
  说    明：继承 CardRegistry, IEnemyPolicy，
            实现 findCharacter、findEnemy、findEnemyPolicy。
 ***************************************************************************/
struct Registry final : CardRegistry, IEnemyPolicy {
  CharacterDefinition hero{CharacterDefinitionId{1}, 100, 10, 1, {}, {}};
  EnemyDefinition enemy{EnemyDefinitionId{1}, 500, EnemyPolicyId{1}, {}};
  int attack = 0;

  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：id：待定位的角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findCharacter 接口。
   ***************************************************************************/
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    return id == hero.id ? &hero : nullptr;
  }
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：id：待定位的敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return id == enemy.id ? &enemy : nullptr;
  }
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：id：待定位的敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findEnemyPolicy 接口。
   ***************************************************************************/
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return id == enemy.policy ? this : nullptr;
  }
  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：未命名参数：用于规划的只读敌方决策视图；未命名参数：由核心提供的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
   ***************************************************************************/
  EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const override {
    EnemyPlan plan{1, EnemyTargetPolicy::Fixed, {}, {}};
    if (attack)
      plan.effects.emplace_back(PrimitiveEffectSpec{
          TargetBinding::IntentTargets, DealDamageSpec{attack}});
    return plan;
  }
};

// 用正式洗牌函数求入场清单的排列，开战后只提交公开命令并读取权威帧。
/***************************************************************************
  函数名称：StartingDeck
  功    能：计算牌组中的开始牌组。
  输入参数：order：顺序；stock：库存。
  返 回 值：牌组。
  说    明：处理过程中调用 DrawSystem::SeedShuffleRandom、DrawSystem::ShuffleInitialDeck、indices.piles.draw.rbegin。
 ***************************************************************************/
Deck StartingDeck(Deck order, const Deck& stock) {
  order.insert(order.end(), stock.begin(), stock.end());
  PlayerState indices;
  for (std::size_t i = 0; i < order.size(); ++i) {
    indices.piles.draw.push_back(static_cast<CardInstanceId>(i));
  }
  DrawSystem::SeedShuffleRandom(indices, kSeed, 0);
  DrawSystem::ShuffleInitialDeck(indices);
  Deck deck(order.size());
  auto top = indices.piles.draw.rbegin();
  for (const auto& entry : order)
    deck[static_cast<std::size_t>(*top++)] = entry;
  return deck;
}

/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的注册表、核心、状态帧。
  说    明：通过 Player、Hero、Enemy 提供相关操作。
 ***************************************************************************/
struct Fight {
  Registry registry;
  BattleSystem core{registry};
  BattleFrame frame{};
  ClientSequence sequence = 0;

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收首个、库存、能量。
    输入参数：first：首个条目；stock：库存，默认为 {}；energy：能量，默认为 10；enemies：敌人，
              默认为 1；attack：当前攻击，默认为 0；enemyHp：敌人生命值，默认为 500。
    返 回 值：无。
    说    明：处理过程中调用 core.start、StartingDeck、Check。
   ***************************************************************************/
  Fight(const Deck& first, const Deck& stock = {}, int energy = 10,
        std::size_t enemies = 1, int attack = 0, int enemyHp = 500) {
    registry.hero.drawPerTurn = static_cast<std::uint32_t>(first.size());
    registry.hero.baseEnergy = energy;
    registry.enemy.maxHp = enemyHp;
    registry.attack = attack;
    auto start = core.start(
        {BattleId{1},
         kSeed,
         {{kPlayer,
           registry.hero.id,
           100,
           100,
           StartingDeck(first, stock),
           {}}},
         std::vector<EnemyDefinitionId>(enemies, registry.enemy.id)});
    Check(!start.error && !start.update.stopped && start.update.frame,
          "开战失败，首牌为" +
              std::string(FindCardInfo(first.front().definition)->name));
    frame = std::move(*start.update.frame);
    Check(Player().hand.size() == first.size(), "首轮抽牌数量不符");
  }

  /***************************************************************************
    函数名称：Player
    功    能：计算玩家视图中的玩家。
    输入参数：无。
    返 回 值：玩家视图的引用。
    说    明：以 frame.snapshot.players.at(0) 为依据。
   ***************************************************************************/
  const PlayerView& Player() const { return frame.snapshot.players.at(0); }
  /***************************************************************************
    函数名称：Hero
    功    能：获取角色信息。
    输入参数：无。
    返 回 值：参战实体的公开属性的引用。
    说    明：以 Player().combatant 为依据。
   ***************************************************************************/
  const CombatantView& Hero() const { return Player().combatant; }
  /***************************************************************************
    函数名称：Enemy
    功    能：获取敌人信息。
    输入参数：i：数量参数，默认为 0。
    返 回 值：参战实体的公开属性的引用。
    说    明：以 frame.snapshot.enemies.at(i).combatant 为依据。
   ***************************************************************************/
  const CombatantView& Enemy(std::size_t i = 0) const {
    return frame.snapshot.enemies.at(i).combatant;
  }
  /***************************************************************************
    函数名称：Damage
    功    能：获取伤害信息。
    输入参数：i：数量参数，默认为 0。
    返 回 值：伤害。
    说    明：以 Enemy(i).maxHp - Enemy(i).hp 为依据。
   ***************************************************************************/
  int Damage(std::size_t i = 0) const { return Enemy(i).maxHp - Enemy(i).hp; }
  /***************************************************************************
    函数名称：Focus
    功    能：获取专注信息。
    输入参数：无。
    返 回 值：专注。
    说    明：处理过程中调用 Stacks、Hero。
   ***************************************************************************/
  int Focus() const { return Stacks(Hero(), kFocusStatus); }
  /***************************************************************************
    函数名称：Hand
    功    能：获取手牌信息。
    输入参数：id：卡牌定义编号。
    返 回 值：供界面读取的卡牌视图。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  CardView Hand(CardDefinitionId id) const {
    for (const auto& card : Player().hand)
      if (card.definition == id) return card;
    throw std::runtime_error("手中缺少" + std::string(FindCardInfo(id)->name));
  }
  /***************************************************************************
    函数名称：In
    功    能：中的。
    输入参数：zone：指定的牌区；id：卡牌实例编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 core.pileCards。
   ***************************************************************************/
  bool In(CardZone zone, CardInstanceId id) const {
    for (const auto& card : core.pileCards(kPlayer, zone))
      if (card.id == id) return true;
    return false;
  }
  /***************************************************************************
    函数名称：Events
    功    能：获取事件信息。
    输入参数：无。
    返 回 值：事件。
    说    明：由 Fight 提供，使用当前实例的状态。
   ***************************************************************************/
  template <typename T>
  int Events() const {
    return static_cast<int>(std::count_if(
        frame.events.begin(), frame.events.end(), [](const auto& event) {
          return std::holds_alternative<T>(event.data);
        }));
  }
  /***************************************************************************
    函数名称：Send
    功    能：发送测试消息。
    输入参数：command：待提交的战斗操作；label：用于定位测试用例的提示文本；expected：预期结果，
              默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 core.submit、Check、core.snapshot。
   ***************************************************************************/
  void Send(BattleCommand command, const std::string& label,
            CommandState expected = CommandState::Resolved) {
    ++sequence;
    auto update = core.submit(
        kPlayer, {frame.snapshot.stamp, kPlayer, CommandId{sequence}, sequence,
                  std::move(command)});
    Check(!update.stopped && !update.results.empty() &&
              update.results.front().state == expected,
          label + "：战斗命令未得到预期回执");
    if (expected == CommandState::Rejected) {
      Check(!update.frame &&
                core.snapshot().stamp.version == frame.snapshot.stamp.version,
            label + "：拒绝不能推进版本");
      return;
    }
    Check(update.frame.has_value(), label + "：未发布战斗帧");
    frame = std::move(*update.frame);
    Check(frame.snapshot.pendingChoice.has_value() ==
              (expected == CommandState::WaitingForInput),
          label + "：选牌时机错误");
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：id：卡牌定义编号；target：效果作用的目标，默认为 -1；expected：预期结果，
              默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 Hand、Enemy、Send。
   ***************************************************************************/
  void Play(CardDefinitionId id, int target = -1,
            CommandState expected = CommandState::Resolved) {
    const auto card = Hand(id);
    PlayCardCommand cmd{card.id, {}};
    if (target >= 0)
      cmd.targets.push_back(Enemy(static_cast<std::size_t>(target)).id);
    Send(cmd, std::string(FindCardInfo(id)->name) + (card.upgraded ? "+" : ""),
         expected);
  }
  /***************************************************************************
    函数名称：Choose
    功    能：向被测流程提交选择结果。
    输入参数：source：目标范围；id：卡牌实例编号。
    返 回 值：无。
    说    明：处理过程中调用 Check、Send。
   ***************************************************************************/
  void Choose(TargetDomain source, CardInstanceId id) {
    const auto& choice = frame.snapshot.pendingChoice.value();
    Check(choice.owner == kPlayer && choice.rule.domain == source &&
              choice.rule.minCount == 1 && choice.rule.maxCount == 1 &&
              std::any_of(choice.cardOptions.begin(), choice.cardOptions.end(),
                          [id](const auto& item) { return item.id == id; }),
          "选牌域或候选不符");
    Send(ChooseCardsCommand{choice.request, {id}}, "回应选牌");
  }
  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Send。
   ***************************************************************************/
  void Next() { Send(EndTurnCommand{}, "结束回合"); }
};

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Check、cards::DescribeAdvanced。
 ***************************************************************************/
void CheckCatalog() {
  // 先调用扩展接口，说明不依赖已经完成的目录构建。
  const auto warrior = CardId(CardPool::Ironclad, 114);
  Check(!cards::DescribeAdvanced(R(204), true).empty() &&
            !cards::AdvancedChoice(warrior, false, 0).empty() &&
            cards::AdvancedChoice(warrior, false, 1).empty() &&
            !cards::DescribeAdvanced(C(2), false).empty() &&
            !cards::AdvancedChoice(C(2), false, 0).empty() &&
            cards::DescribeAdvanced(R(1), true).empty() &&
            cards::AdvancedChoice(C(50), false, 0).empty(),
        "扩展说明或战猎选牌分派错误");
  for (const auto id :
       {R(117), R(118), R(204), R(208), R(209), R(210), R(211), R(214), R(219),
        R(220), R(222), R(223), R(224), R(225), R(226), R(301), R(302), R(303),
        R(311), R(312), R(601), C(9),   C(13),  C(16),  C(17),  C(21),  C(22),
        C(25),  C(36),  C(38),  C(39),  C(44),  C(45),  C(47),  C(50),  C(51),
        C(54),  C(58),  C(63),  C(67),  kMetal, kBurn}) {
    const auto* info = FindCardInfo(id);
    const bool status = id == kMetal || id == kBurn;
    Check(
        info && info->CanPlayForm(false) && info->CanPlayForm(true) == !status,
        "扩展形态缺失或多余");
    for (const bool up : {false, true}) {
      const auto text = cards::DescribeAdvanced(id, up);
      if (up && status) {
        Check(text.empty() && !info->upgradedCost, "状态牌不能凭空升级");
        continue;
      }
      const auto& form = up ? *info->playable->upgraded : info->playable->base;
      const bool x = id == R(303) || id == C(54),
                 unplayable = status || id == R(222);
      const auto cost = up ? info->upgradedCost : info->baseCost;
      Check(cost && form.xCost == x && form.unplayable == unplayable &&
                form.energyCost >= 0 &&
                form.energyCost == (x || unplayable ? 0 : *cost) &&
                (!x || *cost == kXCost) &&
                (!unplayable || *cost == kUnplayable),
            "扩展费用标记错误");
      Check(!text.empty() && DescribeCard(id, up) == text &&
                (text.find("虚无。") != std::string::npos) == form.ethereal &&
                (text.find("不可打出。") != std::string::npos) == unplayable &&
                (text.find("保留。") != std::string::npos) == form.retain &&
                (text.find("本牌消耗。") != std::string::npos) ==
                    form.exhaustOnPlay,
            std::string(info->name) + "：说明和形态不符");
    }
  }
}

/***************************************************************************
  函数名称：CheckFocus
  功    能：验证专注的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 R、Deck、C。
 ***************************************************************************/
void CheckFocus(bool up) {
  Fight guard({{R(117), up}, {R(211), up}, {R(3)}}, Deck(6, {C(24)}), 3, 1, 13);
  guard.Play(R(3));
  guard.Play(R(211));
  guard.Play(R(117));
  Check(guard.Hero().block == (up ? 7 : 5), "斗笠格挡应获得 5/7 点格挡");
  guard.Next();
  Check(guard.Hero().hp == (up ? 94 : 92) && guard.Focus() == 2 &&
            Stacks(guard.Enemy(), kRendStatus) == (up ? 2 : 1),
        "斗笠格挡和不动心须覆盖本轮敌人攻击");
  guard.Next();
  Check(
      guard.Focus() == 0 && Stacks(guard.Enemy(), kRendStatus) == (up ? 1 : 0),
      "敌人攻击响应不应延续到下轮，但已有撕裂按正常规则衰减");

  Fight stance({{R(226), up}, {R(3)}, {R(210), up}},
               {{R(3)}, {C(24)}, {C(24)}});
  stance.Play(R(226));
  stance.Play(R(3));
  stance.Play(R(210));
  Check(stance.Focus() == (up ? 6 : 4) && stance.Hero().block == (up ? 8 : 6),
        "居合倍数错误，或化神为盾按专注点数而非获得次数触发");
  stance.Next();
  Check(stance.Focus() == 0, "居合未在回合结束时清空专注");
  stance.Play(R(3));
  stance.Next();
  Check(stance.Focus() == 2, "居合不能每回合清空专注");

  Fight flash({{R(3)}, {R(302), up}, {R(302), up}});
  flash.Play(R(3));
  flash.Play(R(302), 0);
  Check(flash.Damage() == (up ? 20 : 14) &&
            flash.Events<DamageAppliedEvent>() == 2 && flash.Focus() == 0,
        "一闪须在所有攻击段之后消耗专注");
  flash.Play(R(302), 0);
  Check(flash.Events<DamageAppliedEvent>() == 0, "无专注时不能虚构攻击段");

  for (int x : {0, 2}) {
    Fight storm({{R(3), true}, {R(303), up}}, {}, x);
    storm.Play(R(3));
    storm.Play(R(303), 0);
    const int hits = x + (up ? 1 : 0);
    Check(storm.Player().energy == 0 &&
              storm.Events<DamageAppliedEvent>() == hits &&
              storm.Damage() == (hits ? 8 + (hits - 1) * 10 : 0) &&
              Stacks(storm.Enemy(), kRendStatus) == hits,
          "劈砍风暴须在每段造成伤害后再施加撕裂");
  }
  Fight salt({{R(104)}, {R(104)}, {R(208), up}}, {}, 3, 3);
  salt.Play(R(104), 0);
  salt.Play(R(104), 2);
  salt.Play(R(208));
  for (std::size_t i = 0; i < 3; ++i) {
    Check(salt.Damage(i) == (i == 1 ? 0
                             : up   ? 20
                                    : 17) &&
              Stacks(salt.Enemy(i), kWeakStatus) == (i == 1 ? 0
                                                     : up   ? 3
                                                            : 2),
          "撒盐应只命中撕裂目标");
  }

  Fight threshold({{R(224), up}, {R(305)}},
                  {{R(305), up}, {C(24)}, {C(24)}, {C(24)}, {C(24)}});
  threshold.Play(R(224));
  if (!up) threshold.Play(R(305));
  threshold.Next();
  Check(threshold.Events<CardDrawnEvent>() == 2, "聚神不应在阈值以下抽牌");
  threshold.Play(R(305));
  threshold.Next();
  Check(threshold.Focus() == (up ? 7 : 10) &&
            threshold.Events<CardDrawnEvent>() == 3,
        "聚神的专注阈值应包含等号");
}

/***************************************************************************
  函数名称：CheckRoninHand
  功    能：验证浪人手牌的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 R、Deck、C。
 ***************************************************************************/
void CheckRoninHand(bool up) {
  Fight feints({{R(311), up}, {R(204), up}, {R(214), up}}, Deck(8, {C(24)}));
  feints.Play(R(311));
  feints.Play(R(204), 0);
  Check(feints.Damage() == (up ? 13 : 10) && feints.Focus() == 1 &&
            feints.Hand(R(601)).upgraded == up,
        "威胁生成形态或渐入佳境攻击时机错误");
  feints.Play(R(214));
  Check(feints.Player().hand.size() == 3 && feints.Hero().block == 3 &&
            feints.Focus() == 1 && feints.Events<CardDrawnEvent>() == 0,
        "红鲱鱼应先生成两张牌，再按手牌数给盾");
  for (const auto& card : feints.Player().hand) {
    Check(card.definition == R(601) && card.upgraded == up,
          "生成了错误的佯攻形态");
  }
  feints.Play(R(601));
  Check(feints.Hero().block == (up ? 13 : 11) &&
            feints.Events<CardDrawnEvent>() == (up ? 2 : 1) &&
            feints.Player().piles.exhaust == 1,
        "佯攻效果不符");
  feints.Next();
  Check(feints.Player().piles.exhaust == 3, "未打出的佯攻应因虚无而消耗");

  Fight breath({{R(118), up}, {R(118), up}}, Deck(2, {C(24)}));
  const auto played = breath.Hand(R(118)).id;
  breath.Play(R(118));
  Check(breath.Player().energy == 11 &&
            breath.In(up ? CardZone::Discard : CardZone::Exhaust, played),
        "回气升级只应移除打出时的消耗");
  breath.Next();
  Check(breath.Player().piles.exhaust == (up ? 1u : 2u), "回气升级仍有虚无");

  Fight forget({{R(223), up}, {C(24)}}, Deck(6, {C(27)}));
  forget.Play(R(223));
  Check(
      !forget.Player().hand.empty() &&
          std::all_of(forget.Player().hand.begin(), forget.Player().hand.end(),
                      [](const auto& card) {
                        return card.addedKeywords == kAddedEthereal &&
                               card.replay == 0;
                      }),
      "遗忘赋予的虚无应投影到实际手牌");
  forget.Next();
  Check(forget.Player().piles.exhaust == (up ? 4u : 3u),
        "遗忘应让原手牌和新抽入的牌都获得虚无");

  Deck stock(12, {C(24)});
  stock.front() = {R(222), up};
  Fight draw({{R(219), up}, {R(220), up}, {C(24)}}, stock);
  draw.Play(R(219));
  draw.Play(R(220));
  Check(draw.Focus() == (up ? 3 : 2) && draw.Player().energy == (up ? 12 : 10),
        "头脑风暴与节律应按实抽响应");
  draw.Play(R(222), -1, CommandState::Rejected);
  draw.Next();
  Check(draw.Events<CardDrawnEvent>() == 1 && draw.Focus() == (up ? 3 : 2),
        "随机应变少抽或头脑风暴过期错误");
  draw.Next();
  Check(draw.Events<CardDrawnEvent>() == 3, "随机应变只减少下一轮正常抽牌");

  Fight memory({{R(225), up}, {R(222), up}}, Deck(2, {C(27)}));
  const auto rhythm = memory.Hand(R(222)).id;
  memory.Play(R(225));
  memory.Next();
  Check(memory.Hand(R(222)).id == rhythm && memory.Player().energy == 10 &&
            memory.Events<CardDrawnEvent>() == 2,
        "似曾相识返回原实例，不触发节律或额外抽牌");

  Fight drink({{R(312), up}}, Deck(6, {C(27)}));
  drink.Play(R(312));
  Check(drink.Player().energy == (up ? 14 : 13) &&
            drink.Events<CardDrawnEvent>() == (up ? 4 : 3) &&
            Stacks(drink.Hero(), kVulnerableStatus) == 0,
        "一醉方休即时回能、抽牌或易伤时机错误");
  drink.Next();
  Check(Stacks(drink.Hero(), kVulnerableStatus) == 2, "一醉方休轮初未施加易伤");
}

/***************************************************************************
  函数名称：CheckKill
  功    能：验证击杀的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 R、C、kill.Play。
 ***************************************************************************/
void CheckKill(bool up) {
  const int damage = up ? 25 : 20;
  for (bool lethal : {false, true}) {
    Fight kill({{R(301), up}, {C(27)}}, {}, 2, 1, 0, damage + (lethal ? 0 : 1));
    kill.Play(R(301), 0);
    if (!lethal) {
      Check(kill.Player().piles.exhaust == 1 && kill.Enemy().hp == 1,
            "势如破竹伤害或消耗错误");
      kill.Play(C(27), 0);
    }
    const auto reward = kill.core.killReward(kPlayer);
    Check(kill.frame.snapshot.outcome == BattleOutcome::Victory &&
              reward.nextEnergy == (lethal ? 1 : 0) &&
              reward.nextDraw == (lethal ? (up ? 2 : 1) : 0),
          "势如破竹只能给本牌实际击杀记账");
  }
}

/***************************************************************************
  函数名称：CheckAutomaticPlay
  功    能：验证自动出牌的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 R、C、dream.Hand。
 ***************************************************************************/
void CheckAutomaticPlay(bool up) {
  // 第一张子牌要求选手牌置顶。回应后第二张必须读取新堆顶，而非预先抓两张。
  Fight dream({{R(209), up}, {C(51), up}}, {{R(4)}, {C(27)}, {C(27)}});
  const auto axe = dream.Hand(C(51)).id;
  dream.Play(R(209), -1, CommandState::WaitingForInput);
  dream.Choose(TargetDomain::OwnHand, axe);
  Check(dream.Damage() == (up ? 14 : 11) &&
            dream.Player().energy == (up ? 9 : 8) && dream.Hero().block == 7 &&
            dream.In(CardZone::Exhaust, axe) &&
            dream.Player().piles.exhaust == 2,
        "醉生梦死的子牌恢复、费用或强制消耗错误");
  dream.Next();
  Check(dream.In(CardZone::Exhaust, axe), "已被消耗的无休手斧不能返回");

  Fight chaos({{C(13), up}}, {{R(222)}, {R(303), true}}, 3);
  chaos.Play(C(13));
  chaos.Next();
  Check(chaos.Hand(R(222)).energyCost == 0 && chaos.Player().energy == 4 &&
            chaos.Damage() == 30 && Stacks(chaos.Enemy(), kRendStatus) == 5 &&
            chaos.Events<CardPlayedEvent>() == 1 &&
            chaos.Events<CardDrawnEvent>() == 1,
        "乱战应在正常抽牌后免费自动打出，X读取当前能量");

  Fight replay({{C(63), up}, {C(4)}}, {{C(54), up}}, 4, 2);
  replay.Play(C(63));
  const auto expected_replays = up ? 3 : 2;
  const auto draw_pile = replay.core.pileCards(kPlayer, CardZone::Draw);
  Check(draw_pile.size() == 1 && draw_pile.front().replay == expected_replays &&
            replay.Hand(C(4)).replay == 0,
        "未掘宝石只标记被选中的牌堆实例");
  replay.Play(C(4));
  Check(replay.Hand(C(54)).replay == expected_replays &&
            replay.Events<CardDrawnEvent>() == 1,
        "抽入手牌后应显示原实例的重放次数");
  replay.Play(C(54));
  const int plays = up ? 4 : 3;
  Check(replay.Player().energy == 0 &&
            replay.Events<CardPlayedEvent>() == plays &&
            replay.Events<DamageAppliedEvent>() == 3 * plays &&
            replay.Player().piles.discard == 3 &&
            replay.Damage() + replay.Damage(1) == 3 * plays * (up ? 14 : 10),
        "未掘宝石重放连射应沿用X、逐段随机选敌、仅支付和归堆一次");
}

/***************************************************************************
  函数名称：CheckTiming
  功    能：验证触发时机的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、Deck、interval.Play。
 ***************************************************************************/
void CheckTiming(bool up) {
  Fight interval(
      {{C(16), up}, {C(24)}, {C(24)}, {C(24)}, {C(24)}, {C(24)}, {C(24)}},
      Deck(7, {C(24)}), 3, 2);
  interval.Play(C(16));
  const auto damage = up ? 14 : 10;
  for (int round = 0; round < 2; ++round) {
    if (round) interval.Next();
    for (int i = 0; i < 6; ++i) {
      interval.Play(C(24));
      const int expected = damage * (round + (i >= 4 ? 1 : 0));
      Check(interval.Damage() == expected && interval.Damage(1) == expected,
            "神气制胜应从后续出牌开始每五张触发，跨回合清零");
    }
  }

  Fight delayed({{C(17), up}, {C(67), up}}, Deck(8, {C(27)}), 5, 2);
  delayed.Play(C(17));
  delayed.Play(C(67));
  int total = 0;
  for (int end = 1; end <= 4; ++end) {
    delayed.Next();
    total += (up ? 10 : 5) + 5 * (end - 1);
    if (end == 3) total += up ? 50 : 40;
    Check(delayed.Damage() == total && delayed.Damage(1) == total,
          "炸弹的第三次轮末或滚石的跨轮递增错误");
  }

  Fight automation({{C(36), up}, {C(68)}, {C(24)}}, Deck(15, {C(27)}));
  automation.Play(C(36));
  automation.Play(C(68));
  Check(automation.Events<CardDrawnEvent>() == 9 &&
            automation.Events<EnergyGainedEvent>() == 0,
        "自动化不能计算登记前或满手后未抽入的牌");
  automation.Next();
  Check(automation.Player().energy == 11 &&
            automation.Events<EnergyGainedEvent>() == 1,
        "自动化应跨回合累计十张实抽");

  Fight shuffle({{C(50), up}, {C(24)}, {C(21), up}}, Deck(2, {C(27)}));
  const auto selected = shuffle.Hand(C(24)).id;
  shuffle.Play(C(50));
  shuffle.Play(C(24));
  shuffle.Play(C(21), -1, CommandState::WaitingForInput);
  Check(shuffle.Events<PileReshuffledEvent>() == 1 &&
            shuffle.Events<CardDrawnEvent>() == 0 &&
            shuffle.Player().piles.draw == 3,
        "深呼吸应先混洗，再由计策暂停选牌");
  shuffle.Choose(TargetDomain::OwnDraw, selected);
  Check(shuffle.Hand(C(24)).id == selected &&
            shuffle.Events<CardDrawnEvent>() == (up ? 2 : 1) &&
            shuffle.Player().hand.size() == (up ? 3u : 2u),
        "计策检索不能替代深呼吸的实抽");

  // 黑暗之拥引发洗牌和计策。计策检索的牌不能替换重振精神刚消耗的手牌记录。
  const auto embrace = CardId(CardPool::Ironclad, 320);
  const auto grit = CardId(CardPool::Ironclad, 226);
  Fight nested({{C(50), up}, {embrace}, {C(27)}, {grit, up}, {R(2)}});
  const auto retrieve = nested.Hand(C(27)).id;
  nested.Play(C(50));
  nested.Play(embrace);
  nested.Play(C(27), 0);
  nested.Play(grit, -1, CommandState::WaitingForInput);
  nested.Choose(TargetDomain::OwnDraw, retrieve);
  Check(nested.Hero().block == (up ? 7 : 5) &&
            nested.Player().piles.exhaust == 1 &&
            nested.Hand(C(27)).id == retrieve,
        "计策插入的检索不能覆盖外层消耗计数");

  Fight returning({{C(51), up}, {C(58), up}}, Deck(4, {C(27)}));
  const auto axe = returning.Hand(C(51)).id, mace = returning.Hand(C(58)).id;
  returning.Play(C(51), 0);
  returning.Play(C(58), 0);
  returning.Next();
  Check(returning.Damage() == (up ? 18 : 14) &&
            returning.Hand(C(51)).id == axe &&
            returning.Hand(C(58)).id == mace &&
            returning.Events<CardDrawnEvent>() == 2,
        "无休手斧和流星锤应在下轮直接返回原实例");
  returning.Next();
  Check(returning.In(CardZone::Discard, axe) &&
            returning.In(CardZone::Discard, mace),
        "返手不应重复触发");

  // 用头槌将手斧置顶。返手应找到原实例，且不占用下一次常规抽牌。
  const auto headbutt = CardId(CardPool::Ironclad, 105);
  Fight top({{C(51), up}, {headbutt}}, Deck(2, {C(27)}));
  const auto returned = top.Hand(C(51)).id;
  top.Play(C(51), 0);
  top.Play(headbutt, 0, CommandState::WaitingForInput);
  top.Choose(TargetDomain::OwnDiscard, returned);
  top.Next();
  Check(top.Hand(C(51)).id == returned && top.Player().hand.size() == 3 &&
            top.Events<CardDrawnEvent>() == 2,
        "已置顶的无休手斧应返手而非消耗正常抽牌次数");

  for (const auto id : {C(51), C(58)}) {
    const auto dance = CardId(CardPool::Silent, 112);
    Deck first{{id, up}, {headbutt}, {C(38)}, {dance, true}};
    first.resize(10, {C(27)});
    Fight full(first, Deck(10, {C(27)}));
    const auto original = full.Hand(id).id;
    full.Play(id, 0);
    full.Play(headbutt, 0, CommandState::WaitingForInput);
    full.Choose(TargetDomain::OwnDiscard, original);
    full.Play(C(38));
    full.Play(dance);
    Check(full.Player().hand.size() == 10 && full.In(CardZone::Draw, original),
          "满手返还测试前置条件错误");
    full.Next();
    Check(full.Player().hand.size() == 10 &&
              full.In(CardZone::Discard, original) &&
              !full.In(CardZone::Draw, original) &&
              full.Events<CardDrawnEvent>() == 0,
          "满手应将置顶原实例转弃，而非抽牌或留在抽牌堆");
  }
}

/***************************************************************************
  函数名称：CheckCostsAndBlock
  功    能：验证费用与格挡的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、R、Deck。
 ***************************************************************************/
void CheckCostsAndBlock(bool up) {
  Fight cap({{C(22), up}, {C(38)}, {C(17)}, {C(54)}, {R(222)}},
            Deck(5, {C(27)}));
  cap.Play(C(22));
  Check(cap.Hand(C(17)).energyCost == 1 && cap.Hand(C(38)).energyCost == 1 &&
            cap.Hand(C(54)).energyCost == 11,
        "开悟只封顶高费固定费用手牌");
  cap.Play(C(38));
  cap.Next();
  Check(cap.Hand(C(17)).energyCost == (up ? 1 : 2),
        "开悟基础版与升级版的跨轮时效错误");

  Fight madness({{C(25), up}, {C(17)}, {R(303)}, {C(27)}, {kBurn}});
  madness.Play(C(25));
  Check(madness.Hand(C(17)).energyCost == 0 &&
            madness.Player().energy == (up ? 10 : 9) &&
            madness.Hand(R(303)).energyCost == madness.Player().energy &&
            madness.Player().piles.exhaust == 1,
        "疯狂应只命中正费用固定费用牌");

  Fight noBlock({{C(9), up}, {C(24)}}, Deck(4, {C(24)}));
  noBlock.Play(C(9));
  noBlock.Play(C(24));
  Check(noBlock.Hero().block == (up ? 40 : 30),
        "应急按钮须先加盾再禁用卡牌格挡");
  noBlock.Next();
  noBlock.Play(C(24));
  Check(noBlock.Hero().block == 0, "应急按钮下回合仍应生效");
  noBlock.Next();
  noBlock.Play(C(24));
  Check(noBlock.Hero().block == 6, "应急按钮不应持续到第三回合");

  Fight record({{C(44), up}, {C(24)}, {R(2)}}, Deck(6, {C(27)}));
  record.Play(C(24));
  record.Play(C(44));
  record.Play(R(2));
  record.Next();
  Check(record.Hero().block == 6 &&
            record.Player().piles.exhaust == (up ? 0u : 1u),
        "延伸应记录结算时的格挡，升级移除消耗");
  record.Next();
  Check(record.Hero().block == 0, "延伸只能返还一次格挡");

  Fight defend({{C(39), up}, {R(2)}, {C(52)}, {C(24)}, {C(45), up}, {C(27)}});
  defend.Play(C(39));
  defend.Play(R(2));
  defend.Play(C(52));
  defend.Play(C(24));
  const int block = 5 + 11 + 6 + 2 * (up ? 6 : 4);
  Check(defend.Hero().block == block, "勒紧只应响应基础防御和究极防御");
  defend.Play(C(45));
  defend.Play(C(27), 0);
  Check(defend.Damage() == (up ? 9 : 8) &&
            Stacks(defend.Hero(), kDexterityStatus) == (up ? 2 : 1),
        "非凡技艺应同时增加力量和敏捷");
}

/***************************************************************************
  函数名称：CheckStatusCards
  功    能：验证状态卡牌的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、Deck、burn.Hand。
 ***************************************************************************/
void CheckStatusCards(bool up) {
  for (bool block : {false, true}) {
    const auto keep = block ? C(38) : C(47);
    Fight burn({{keep, up}, {kMetal}, {kBurn}}, Deck(6, {C(24)}));
    const auto metal = burn.Hand(kMetal).id, fire = burn.Hand(kBurn).id;
    burn.Play(kMetal, -1, CommandState::Rejected);
    burn.Play(kBurn, -1, CommandState::Rejected);
    burn.Play(keep, block ? -1 : 0);
    Check(block ? burn.Hero().block == (up ? 16 : 13)
                : burn.Damage() == (up ? 16 : 12),
          "均衡或箭雨的即时效果错误");
    burn.Next();
    Check(burn.Hero().hp == (block ? 100 : 96) &&
              burn.In(CardZone::Exhaust, metal) &&
              !burn.In(CardZone::Hand, metal) &&
              !burn.In(CardZone::Discard, metal) &&
              burn.Hand(kBurn).id == fire &&
              Stacks(burn.Hero(), kVulnerableStatus) == 1 &&
              burn.Events<DamageAppliedEvent>() == 2,
          "保留不跳过逐张可格挡伤害；熔化金属仍施加易伤并消耗，灼伤仍留手");
    burn.Next();
    Check(burn.Hero().hp == (block ? 98 : 94) &&
              burn.In(CardZone::Exhaust, metal) &&
              burn.In(CardZone::Discard, fire) &&
              Stacks(burn.Hero(), kVulnerableStatus) == 0 &&
              burn.Events<DamageAppliedEvent>() == 1,
          "下一轮仅灼伤再造成 2 点伤害并进入弃牌堆，旧易伤正常衰减");
  }
  Fight melt({{kMetal}, {kMetal}}, Deck(6, {C(24)}), 10, 1, 8);
  const auto firstMetal = melt.Player().hand[0].id;
  const auto secondMetal = melt.Player().hand[1].id;
  melt.Next();
  Check(
      melt.Hero().hp == 84 && Stacks(melt.Hero(), kVulnerableStatus) == 2 &&
          melt.In(CardZone::Exhaust, firstMetal) &&
          melt.In(CardZone::Exhaust, secondMetal),
      "两张熔化金属各造成 2 点伤害、各加一层易伤并消耗，当轮敌方 8 点攻击增至 12");
  int metalHits = 0, exhausts = 0;
  for (const auto& event : melt.frame.events) {
    if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
        hit && hit->target == melt.Hero().id &&
        hit->kind == DamageKind::NonAttack) {
      Check(hit->hpLost == 2 && !exhausts, "熔化金属应先逐张扣血，再清理手牌");
      ++metalHits;
    }
    if (const auto* move = std::get_if<CardMovedEvent>(&event.data);
        move && move->to == CardZone::Exhaust &&
        (move->card.id == firstMetal || move->card.id == secondMetal)) {
      Check(move->from == CardZone::Hand && metalHits == 2,
            "末伤害应发生在虚无消耗前");
      ++exhausts;
    }
  }
  Check(metalHits == 2 && exhausts == 2, "缺少熔化金属的伤害或消耗事件");
  melt.Next();
  Check(melt.Hero().hp == 72 && Stacks(melt.Hero(), kVulnerableStatus) == 1,
        "没有留手的熔化金属就不再结算末伤或新增易伤");
  melt.Next();
  Check(melt.Hero().hp == 64 && !Stacks(melt.Hero(), kVulnerableStatus),
        "旧易伤按常规衰减，不能无限延续");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行高级卡牌相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckCatalog();
    for (const bool up : {false, true}) {
      CheckFocus(up);
      CheckRoninHand(up);
      CheckKill(up);
      CheckAutomaticPlay(up);
      CheckTiming(up);
      CheckCostsAndBlock(up);
      CheckStatusCards(up);
    }
    std::cout << "[PASS] Advanced Ronin, colorless and dragon cards\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
