/***************************************************************************
  文件名称：CardFight.h
  功    能：提供卡牌测试共用的战斗环境和操作辅助函数。
  调用关系：多组卡牌测试使用本文件的辅助函数，调用 BattleSystem 和卡牌目录。
  说    明：以固定种子构造可复现的战斗，核对卡牌及其效果。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_TESTS_CARDFIGHT_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_TESTS_CARDFIGHT_H_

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
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/PlayerState.h"

namespace cts::content::card_test {
using namespace cts::battle;
using namespace cts::content;
/***************************************************************************
  类型名称：Deck
  功    能：为牌组定义类型别名。
  说    明：对应 std::vector<DeckEntry>，用于测试中的牌组。
 ***************************************************************************/
using Deck = std::vector<DeckEntry>;
constexpr PlayerId kPlayer{1};
constexpr std::uint64_t kSeed = 578;
/***************************************************************************
  函数名称：I
  功    能：将局部编号转换为战士卡池中的定义编号。
  输入参数：number：池内编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId I(std::uint16_t number) {
  return CardId(CardPool::Ironclad, number);
}
/***************************************************************************
  函数名称：S
  功    能：将局部编号转换为猎手卡池中的定义编号。
  输入参数：number：池内编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId S(std::uint16_t number) {
  return CardId(CardPool::Silent, number);
}
constexpr auto kBlade = CardId(CardPool::Special, 2);

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
inline void Check(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}
/***************************************************************************
  函数名称：Stacks
  功    能：查询指定状态的层数。
  输入参数：target：效果作用的目标；id：状态类型编号。
  返 回 值：该状态的层数。
  说    明：供牌战斗相关用例使用。
 ***************************************************************************/
inline int Stacks(const CombatantView& target, StatusTypeId id) {
  for (const auto& status : target.statuses)
    if (status.type == id) return status.stacks;
  return 0;
}
/***************************************************************************
  函数名称：Has
  功    能：检查是否存在。
  输入参数：cards：参与处理的卡牌集合；id：卡牌实例编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：供牌战斗相关用例使用。
 ***************************************************************************/
inline bool Has(const std::vector<CardView>& cards, CardInstanceId id) {
  return std::any_of(cards.begin(), cards.end(),
                     [id](const auto& card) { return card.id == id; });
}

// 只替换角色、敌人和意图；两种形态、选择、归堆、重放及触发均由正式战斗入口处理。
/***************************************************************************
  类型名称：Registry
  功    能：保存注册表相关的角色、敌人、行为。
  说    明：继承 CardRegistry, IEnemyPolicy，
            实现 findCharacter、findEnemy、findEnemyPolicy。
 ***************************************************************************/
struct Registry : CardRegistry, IEnemyPolicy {
  CharacterDefinition hero{CharacterDefinitionId{1}, 100, 10, 1, {}, {}};
  EnemyDefinition enemy{EnemyDefinitionId{1}, 500, EnemyPolicyId{1}, {}};
  std::vector<EffectSpec> actions;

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
    return {1, EnemyTargetPolicy::Fixed, {}, actions};
  }
};

// 借同一洗牌函数排好入场清单，不跳过开局洗牌和固有排序，不修改已开场的状态。
/***************************************************************************
  函数名称：OrderedDeck
  功    能：取得有序牌组。
  输入参数：order：顺序；rest：休息。
  返 回 值：牌组。
  说    明：处理过程中调用 DrawSystem::SeedShuffleRandom、DrawSystem::ShuffleInitialDeck、probe.piles.draw.rbegin。
 ***************************************************************************/
inline Deck OrderedDeck(Deck order, const Deck& rest) {
  order.insert(order.end(), rest.begin(), rest.end());
  PlayerState probe;
  for (std::size_t i = 0; i < order.size(); ++i) {
    probe.piles.draw.push_back(static_cast<CardInstanceId>(i));
  }
  DrawSystem::SeedShuffleRandom(probe, kSeed, 0);
  DrawSystem::ShuffleInitialDeck(probe);
  Deck deck(order.size());
  auto top = probe.piles.draw.rbegin();
  for (const auto& entry : order)
    deck[static_cast<std::size_t>(*top++)] = entry;
  return deck;
}

/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的注册表、战斗、状态帧。
  说    明：通过 Player、Hero、Enemy 提供相关操作。
 ***************************************************************************/
struct Fight {
  Registry registry;
  BattleSystem battle{registry};
  BattleFrame frame{};
  ClientSequence sequence = 0;

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收手牌、休息、能量。
    输入参数：hand：当前手牌；rest：休息，默认为 {}；energy：能量，默认为 10；enemies：敌人，
              默认为 1；actions：待执行的行为序列，默认为 {}；enemyHp：敌人生命值，
              默认为 500；hp：当前生命值，默认为 100；secondPhaseHp：第二阶段生命值，
              默认为 0；monster：怪物，默认为 MonsterMechanic::None。
    返 回 值：无。
    说    明：处理过程中调用 battle.start、OrderedDeck、Check。
   ***************************************************************************/
  Fight(const Deck& hand, const Deck& rest = {}, int energy = 10,
        std::size_t enemies = 1, std::vector<EffectSpec> actions = {},
        int enemyHp = 500, int hp = 100, int secondPhaseHp = 0,
        MonsterMechanic monster = MonsterMechanic::None) {
    if (secondPhaseHp) registry.enemy.secondPhaseHp = secondPhaseHp;
    registry.enemy.monster = monster;
    registry.hero.baseEnergy = energy;
    registry.hero.drawPerTurn = static_cast<std::uint32_t>(hand.size());
    registry.enemy.maxHp = enemyHp;
    registry.actions = std::move(actions);
    auto start = battle.start(
        {BattleId{1},
         kSeed,
         {{kPlayer, registry.hero.id, hp, 100, OrderedDeck(hand, rest), {}}},
         std::vector<EnemyDefinitionId>(enemies, registry.enemy.id)});
    Check(!start.error && !start.update.stopped && start.update.frame,
          "战斗装配失败，首牌：" +
              std::string(FindCardInfo(hand.front().definition)->name));
    frame = std::move(*start.update.frame);
    Check(Player().hand.size() == hand.size(), "首轮抽牌数错误");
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
    输入参数：index：目标索引，默认为 0。
    返 回 值：参战实体的公开属性的引用。
    说    明：以 frame.snapshot.enemies.at(index).combatant 为依据。
   ***************************************************************************/
  const CombatantView& Enemy(std::size_t index = 0) const {
    return frame.snapshot.enemies.at(index).combatant;
  }
  /***************************************************************************
    函数名称：Card
    功    能：获取牌信息。
    输入参数：id：卡牌定义编号。
    返 回 值：供界面读取的卡牌视图。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  CardView Card(CardDefinitionId id) const {
    for (const auto& card : Player().hand)
      if (card.definition == id) return card;
    throw std::runtime_error("手里缺少：" +
                             std::string(FindCardInfo(id)->name));
  }
  /***************************************************************************
    函数名称：Damage
    功    能：获取伤害信息。
    输入参数：index：目标索引，默认为 0。
    返 回 值：伤害。
    说    明：以 Enemy(index).maxHp - Enemy(index).hp 为依据。
   ***************************************************************************/
  int Damage(std::size_t index = 0) const {
    return Enemy(index).maxHp - Enemy(index).hp;
  }
  /***************************************************************************
    函数名称：Hits
    功    能：获取命中信息。
    输入参数：无。
    返 回 值：命中。
    说    明：处理过程中调用 Hero。
   ***************************************************************************/
  int Hits() const {
    int hits = 0;
    for (const auto& event : frame.events) {
      const auto* d = std::get_if<DamageAppliedEvent>(&event.data);
      if (d && d->kind == DamageKind::Attack && d->source == Hero().id) ++hits;
    }
    return hits;
  }
  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：command：待提交的战斗操作；action：待执行的行为；expected：预期结果，
              默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 battle.submit、Check。
   ***************************************************************************/
  void Submit(BattleCommand command, const std::string& action,
              CommandState expected = CommandState::Resolved) {
    ++sequence;
    auto update = battle.submit(
        kPlayer, {frame.snapshot.stamp, kPlayer, CommandId{sequence}, sequence,
                  std::move(command)});
    Check(!update.stopped && !update.results.empty() &&
              update.results.front().state == expected,
          action + "：战斗命令回执错误");
    if (expected == CommandState::Rejected) {
      Check(update.results.front().error == CommandError::InvalidTarget &&
                !update.frame,
            action + "：非法目标应被无损拒绝");
      return;
    }
    Check(update.frame.has_value(), action + "：没有战斗帧");
    frame = std::move(*update.frame);
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：id：卡牌定义编号；target：效果作用的目标，默认为 -1；wait：是否等待，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 Card、FindCardInfo、Enemy。
   ***************************************************************************/
  void Play(CardDefinitionId id, int target = -1, bool wait = false) {
    const auto card = Card(id);
    const auto& info = *FindCardInfo(id);
    const auto label = std::string(info.name) + (card.upgraded ? "+" : "");
    PlayCardCommand cmd{card.id, {}};
    if (target >= 0)
      cmd.targets.push_back(Enemy(static_cast<std::size_t>(target)).id);
    Submit(cmd, label,
           wait ? CommandState::WaitingForInput : CommandState::Resolved);
    Check(frame.snapshot.pendingChoice.has_value() == wait,
          label + "：选择时机错误");
    if (info.kind == CardKind::Power) {
      for (auto zone : {CardZone::Hand, CardZone::Draw, CardZone::Discard,
                        CardZone::Exhaust}) {
        Check(!Has(battle.pileCards(kPlayer, zone), card.id),
              label + "：能力牌应直接离场");
      }
    }
  }
  /***************************************************************************
    函数名称：Choose
    功    能：向被测流程提交选择结果。
    输入参数：id：卡牌实例编号。
    返 回 值：无。
    说    明：处理过程中调用 Check、Has、Submit。
   ***************************************************************************/
  void Choose(CardInstanceId id) {
    const auto& choice = frame.snapshot.pendingChoice.value();
    Check(choice.rule.domain == TargetDomain::OwnHand &&
              choice.rule.minCount == 1 && choice.rule.maxCount == 1 &&
              Has(choice.cardOptions, id),
          "选牌范围错误");
    Submit(ChooseCardsCommand{choice.request, {id}}, "选牌");
    Check(!frame.snapshot.pendingChoice, "不应出现第二次选择");
  }
  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Submit、Check。
   ***************************************************************************/
  void Next() {
    const auto before = frame.snapshot.stamp.round;
    Submit(EndTurnCommand{}, "结束回合");
    Check(frame.snapshot.outcome || frame.snapshot.stamp.round == before + 1,
          "未推进到下一轮");
  }
};

}  // namespace cts::content::card_test
#endif
