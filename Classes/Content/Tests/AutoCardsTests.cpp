/***************************************************************************
  文件名称：AutoCardsTests.cpp
  功    能：验证自动卡牌相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 DrawSystem、CardDescriptions、BattleSystem 中的声明。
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
constexpr std::uint64_t kSeed = 578;
/***************************************************************************
  函数名称：I
  功    能：将局部编号转换为战士卡池中的定义编号。
  输入参数：n：卡池内的局部编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId I(std::uint16_t n) {
  return CardId(CardPool::Ironclad, n);
}
/***************************************************************************
  函数名称：S
  功    能：将局部编号转换为猎手卡池中的定义编号。
  输入参数：n：卡池内的局部编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId S(std::uint16_t n) {
  return CardId(CardPool::Silent, n);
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
constexpr auto kShiv = CardId(CardPool::Special, 2);
constexpr auto kWait = CommandState::WaitingForInput;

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

// 逆排入场清单，使正式开局洗牌后按给定顺序抽牌，不写入战斗内部状态。
/***************************************************************************
  函数名称：Ordered
  功    能：获取有序信息。
  输入参数：hand：当前手牌；draw：抽牌。
  返 回 值：牌组。
  说    明：处理过程中调用 DrawSystem::SeedShuffleRandom、DrawSystem::ShuffleInitialDeck、probe.piles.draw.rbegin。
 ***************************************************************************/
Deck Ordered(Deck hand, const Deck& draw) {
  hand.insert(hand.end(), draw.begin(), draw.end());
  PlayerState probe;
  for (std::size_t i = 0; i < hand.size(); ++i)
    probe.piles.draw.push_back(CardInstanceId{i});
  DrawSystem::SeedShuffleRandom(probe, kSeed, 0);
  DrawSystem::ShuffleInitialDeck(probe);
  Deck deck(hand.size());
  auto position = probe.piles.draw.rbegin();
  for (const auto& entry : hand)
    deck[static_cast<std::size_t>(*position++)] = entry;
  return deck;
}

/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的注册表、战斗、状态帧。
  说    明：通过 Player、Enemy、Damage 提供相关操作。
 ***************************************************************************/
struct Fight {
  Registry registry;
  BattleSystem battle{registry};
  BattleFrame frame{};
  ClientSequence sequence = 0;

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收手牌、抽牌、能量。
    输入参数：hand：当前手牌；draw：抽牌，默认为 {}；energy：能量，默认为 10；enemies：敌人，
              默认为 1；hp：当前生命值，默认为 500；actions：待执行的行为序列，默认为 {}。
    返 回 值：无。
    说    明：处理过程中调用 battle.start、Ordered、Check。
   ***************************************************************************/
  Fight(const Deck& hand, const Deck& draw = {}, int energy = 10,
        std::size_t enemies = 1, int hp = 500,
        std::vector<EffectSpec> actions = {}) {
    registry.hero.baseEnergy = energy;
    registry.hero.drawPerTurn = static_cast<std::uint32_t>(hand.size());
    registry.enemy.maxHp = hp;
    registry.actions = std::move(actions);
    auto start = battle.start(
        {BattleId{1},
         kSeed,
         {{kPlayer, registry.hero.id, 100, 100, Ordered(hand, draw), {}}},
         std::vector<EnemyDefinitionId>(enemies, registry.enemy.id)});
    Check(!start.error && !start.update.stopped && start.update.frame,
          "战斗未能正式开场");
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
    函数名称：Enemy
    功    能：获取敌人信息。
    输入参数：slot：目标槽位的索引，默认为 0。
    返 回 值：参战实体的公开属性的引用。
    说    明：以 frame.snapshot.enemies.at(slot).combatant 为依据。
   ***************************************************************************/
  const CombatantView& Enemy(std::size_t slot = 0) const {
    return frame.snapshot.enemies.at(slot).combatant;
  }
  /***************************************************************************
    函数名称：Damage
    功    能：获取伤害信息。
    输入参数：slot：目标槽位的索引，默认为 0。
    返 回 值：伤害。
    说    明：以 Enemy(slot).maxHp - Enemy(slot).hp 为依据。
   ***************************************************************************/
  int Damage(std::size_t slot = 0) const {
    return Enemy(slot).maxHp - Enemy(slot).hp;
  }
  /***************************************************************************
    函数名称：Block
    功    能：获取格挡信息。
    输入参数：无。
    返 回 值：格挡。
    说    明：以 Player().combatant.block 为依据。
   ***************************************************************************/
  int Block() const { return Player().combatant.block; }
  /***************************************************************************
    函数名称：Cards
    功    能：获取卡牌信息。
    输入参数：definition：卡牌定义编号。
    返 回 值：卡牌控件列表。
    说    明：处理过程中调用 Player。
   ***************************************************************************/
  std::vector<CardView> Cards(CardDefinitionId definition) const {
    std::vector<CardView> cards;
    for (const auto& card : Player().hand)
      if (card.definition == definition) cards.push_back(card);
    return cards;
  }
  /***************************************************************************
    函数名称：Card
    功    能：获取牌信息。
    输入参数：id：卡牌定义编号。
    返 回 值：对应的卡牌实例编号。
    说    明：以 Cards(id).at(0).id 为依据。
   ***************************************************************************/
  CardInstanceId Card(CardDefinitionId id) const { return Cards(id).at(0).id; }
  /***************************************************************************
    函数名称：In
    功    能：中的。
    输入参数：id：卡牌实例编号；zone：指定的牌区；upgraded：是否使用升级形态，默认为 false。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 battle.pileCards。
   ***************************************************************************/
  bool In(CardInstanceId id, CardZone zone, bool upgraded = false) const {
    const auto cards = battle.pileCards(kPlayer, zone);
    return std::any_of(cards.begin(), cards.end(), [&](const auto& card) {
      return card.id == id && card.upgraded == upgraded;
    });
  }
  /***************************************************************************
    函数名称：Events
    功    能：获取事件信息。
    输入参数：无。
    返 回 值：E列表。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  template <typename E>
  std::vector<E> Events() const {
    std::vector<E> result;
    for (const auto& event : frame.events) {
      if (const auto* data = std::get_if<E>(&event.data))
        result.push_back(*data);
    }
    return result;
  }
  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：command：待提交的战斗操作；expected：预期结果，
              默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 battle.submit、Check。
   ***************************************************************************/
  void Submit(BattleCommand command,
              CommandState expected = CommandState::Resolved) {
    ++sequence;
    auto update = battle.submit(
        kPlayer, {frame.snapshot.stamp, kPlayer, CommandId{sequence}, sequence,
                  std::move(command)});
    Check(!update.stopped && !update.results.empty() &&
              update.results.front().state == expected,
          "战斗命令回执错误（命令序号 " + std::to_string(sequence) + "）");
    if (expected == CommandState::Rejected) {
      Check(update.results.front().error == CommandError::InvalidChoice &&
                !update.frame,
            "非法选牌未被无损拒绝");
      return;
    }
    Check(update.frame.has_value(), "没有战斗帧");
    frame = std::move(*update.frame);
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：id：卡牌定义编号；target：效果作用的目标，默认为 -1；expected：预期结果，
              默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 Card、Enemy、Submit。
   ***************************************************************************/
  void Play(CardDefinitionId id, int target = -1,
            CommandState expected = CommandState::Resolved) {
    PlayCardCommand cmd{Card(id), {}};
    if (target >= 0)
      cmd.targets.push_back(Enemy(static_cast<std::size_t>(target)).id);
    Submit(cmd, expected);
  }
  /***************************************************************************
    函数名称：Choose
    功    能：向被测流程提交选择结果。
    输入参数：ids：待处理的标识集合；expected：预期结果，默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 Submit。
   ***************************************************************************/
  void Choose(std::vector<CardInstanceId> ids,
              CommandState expected = CommandState::Resolved) {
    Submit(ChooseCardsCommand{frame.snapshot.pendingChoice.value().request,
                              std::move(ids)},
           expected);
  }
  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Submit、Check。
   ***************************************************************************/
  void Next() {
    const auto round = frame.snapshot.stamp.round;
    Submit(EndTurnCommand{});
    Check(frame.snapshot.outcome || frame.snapshot.stamp.round == round + 1,
          "未推进到下一轮");
  }
};

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、C。
 ***************************************************************************/
void CheckCatalog(bool up) {
  for (auto id : {I(207), I(233), I(322), S(103), S(107), S(120), S(220),
                  S(225), S(227), S(310), S(317), S(321), C(65)}) {
    const auto* info = FindCardInfo(id);
    Check(info && info->CanPlayForm(up), "自动出牌批次缺少形态");
    const auto& form = up ? *info->playable->upgraded : info->playable->base;
    const auto text = DescribeCard(id, up);
    const auto prompt = DescribeCardChoice(id, up);
    const bool sly = id == S(103) || id == S(107) || id == S(120) ||
                     id == S(225) || id == S(227) || id == S(317);
    Check(!form.effects.empty() &&
              form.energyCost == (up ? info->upgradedCost : info->baseCost) &&
              form.sly == sly && (text.find("奇巧。") == 0) == sly &&
              form.playFromExhaustAtEnd == (id == I(207)) && !text.empty(),
          std::string(info->name));
    Check((!prompt.empty()) == (id == S(220)) &&
              text.find(prompt) != std::string::npos &&
              DescribeCardChoice(id, up, 1).empty(),
          "卡面选择提示不同步");
  }
}

/***************************************************************************
  函数名称：SlyFaces
  功    能：狡猾牌面。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 S、Deck、I。
 ***************************************************************************/
void SlyFaces(bool up) {
  for (const auto id : {S(103), S(107), S(120), S(225), S(227)}) {
    Fight game({{S(4)}, {id, up}}, Deck(4, {I(2)}), 1, 2);
    const auto original = game.Card(id);
    game.Play(S(4), -1, kWait);
    game.Choose({original});
    const auto plays = game.Events<CardPlayedEvent>();
    Check(plays.size() == 1 && plays[0].card.id == original &&
              plays[0].card.energyCost == 0 &&
              game.In(original, CardZone::Discard, up),
          "奇巧未免费打出原实例，或归堆再次触发奇巧");
    Check(game.Block() == 8 + (id == S(120) ? (up ? 9 : 6) : 0),
          "触不可及格挡错误");
    const auto total = game.Damage() + game.Damage(1);
    Check(total == (id == S(103)   ? (up ? 18 : 14)
                    : id == S(107) ? (up ? 15 : 12)
                                   : 0),
          "奇巧群攻或随机攻击次数错误");
    Check(game.Player().hand.size() == (id == S(225) ? (up ? 3u : 2u) : 0u) &&
              game.Player().energy == (id == S(227) ? (up ? 2 : 1) : 0),
          "奇巧抽牌或回能错误");
  }

  Fight cleanup({{S(120), up}}, {{I(2)}}, 2);
  cleanup.Next();
  Check(!cleanup.Block() && cleanup.Events<CardPlayedEvent>().empty(),
        "轮末清手不应触发奇巧");
  Fight normal({{S(120), up}}, {}, 2);
  normal.Play(S(120));
  Check(normal.Block() == (up ? 9 : 6) && normal.Player().energy == 0 &&
            normal.Events<CardPlayedEvent>().size() == 1,
        "直接出牌仍要付费，也不能触发奇巧");
}

/***************************************************************************
  函数名称：SlyGrant
  功    能：狡猾赋予。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 S、I、trick.Cards。
 ***************************************************************************/
void SlyGrant(bool up) {
  Fight trick({{S(220), up}, {S(4)}, {I(2), true}, {I(2)}, {I(1)}});
  const auto selected = trick.Cards(I(2)).at(0).id;
  const auto other = trick.Cards(I(2)).at(1).id;
  trick.Play(S(220), -1, kWait);
  const auto& choice = trick.frame.snapshot.pendingChoice.value();
  Check(choice.rule.domain == TargetDomain::OwnHand &&
            choice.cardOptions.size() == 3 &&
            std::none_of(
                choice.cardOptions.begin(), choice.cardOptions.end(),
                [](const auto& card) { return card.definition == I(1); }),
        "技能白名单错误");
  trick.Choose({trick.Card(I(1))}, CommandState::Rejected);
  trick.Choose({selected});
  Check(trick.In(selected, CardZone::Hand, true) &&
            trick.In(other, CardZone::Hand),
        "选牌不应移动实例");
  trick.Play(S(4), -1, kWait);
  trick.Choose({selected});
  Check(trick.Block() == (up ? 10 : 7) + 8 + 8 &&
            trick.In(selected, CardZone::Discard, true) &&
            trick.In(other, CardZone::Hand) && trick.Player().energy == 8,
        "临时奇巧只影响所选实例");

  Fight expires({{S(220), up}, {C(38)}, {I(2)}, {S(4)}}, Deck(4, {I(1)}));
  const auto temporary = expires.Card(I(2));
  expires.Play(S(220), -1, kWait);
  expires.Choose({temporary});
  expires.Play(C(38));
  expires.Next();
  expires.Play(S(4), -1, kWait);
  expires.Choose({temporary});
  Check(expires.Block() == 8 && expires.Events<CardPlayedEvent>().empty(),
        "临时奇巧不能跨轮");

  Fight planning({{S(321), up}, {I(2)}, {I(2)}, {S(4)}, {S(4)}});
  const auto marked = planning.Cards(I(2)).at(0).id;
  const auto unmarked = planning.Cards(I(2)).at(1).id;
  planning.Play(S(321));
  planning.Play(I(2));
  planning.Next();
  planning.Play(S(4), -1, kWait);
  planning.Choose({unmarked});
  Check(planning.Block() == 8 && planning.Events<CardPlayedEvent>().empty(),
        "未打出的同名牌不能继承奇巧");
  planning.Play(S(4), -1, kWait);
  planning.Choose({marked});
  Check(planning.Block() == 21 && planning.Player().energy == 8 &&
            planning.In(marked, CardZone::Discard),
        "谋划专家未跨轮保存真实打出的技能实例");
}

/***************************************************************************
  函数名称：Thorns
  功    能：荆棘。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 S、I、game.Play。
 ***************************************************************************/
void Thorns(bool up) {
  const PrimitiveEffectSpec attack{TargetBinding::IntentTargets,
                                   DealDamageSpec{3}};
  Fight game({{S(316)}, {S(317), up}, {I(2)}}, {}, 1, 2, 500, {attack});
  game.Play(S(316));
  const auto plays = game.Events<CardPlayedEvent>();
  Check(plays.size() == 2 && plays[1].card.definition == S(317) &&
            plays[1].card.energyCost == 0 && game.Cards(kShiv).size() == 2,
        "奇巧能力退场不应丢失父牌的实际弃牌记录");
  const auto& statuses = game.Player().combatant.statuses;
  Check(std::any_of(statuses.begin(), statuses.end(),
                    [](const auto& status) {
                      return status.type == kDexterityStatus &&
                             status.stacks == 1;
                    }),
        "奇巧磨蚀未正确安装敏捷");
  const auto damage = up ? 6 : 4;
  for (int round = 1; round <= 2; ++round) {
    game.Next();
    Check(game.Damage() == round * damage && game.Damage(1) == round * damage,
          "荆棘应跨轮反击实际攻击者");
  }
}

/***************************************************************************
  函数名称：ExhaustedAtEnd
  功    能：已消耗位于结束。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、I、Deck。
 ***************************************************************************/
void ExhaustedAtEnd(bool up) {
  Fight game({{C(10)}, {I(207), up}, {I(207), up}}, Deck(6, {I(2)}), 1, 2);
  const auto roar = game.Cards(I(207)).front().id;
  const auto untouched = game.Cards(I(207)).back().id;
  game.Play(C(10), -1, kWait);
  game.Choose({roar});
  Check(!game.Damage() && game.In(roar, CardZone::Exhaust, up),
        "消耗时不应立即打出彼岸咆哮");
  game.Next();
  const auto plays = game.Events<CardPlayedEvent>();
  const auto moves = game.Events<CardMovedEvent>();
  Check(plays.size() == 1 && plays[0].card.id == roar &&
            plays[0].card.energyCost == 0 && game.Damage() == (up ? 24 : 18) &&
            game.Damage() == game.Damage(1) &&
            std::any_of(moves.begin(), moves.end(),
                        [&](const auto& event) {
                          return event.card.id == roar &&
                                 event.from == CardZone::Exhaust &&
                                 event.to == CardZone::Resolving;
                        }) &&
            game.In(untouched, CardZone::Discard, up),
        "彼岸咆哮必须轮末从消耗堆打出原实例");
}

/***************************************************************************
  函数名称：HandAttack
  功    能：手牌攻击。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、Deck、game.Card。
 ***************************************************************************/
void HandAttack(bool up) {
  Fight game({{I(233), up}, {I(202)}, {I(2)}}, Deck(3, {I(1)}), up ? 1 : 2, 2);
  const auto attack = game.Card(I(202));
  game.Play(I(233));
  Check(game.Player().energy == 0 && !game.Damage(), "惊逃不应在安装时出牌");
  game.Next();
  const auto plays = game.Events<CardPlayedEvent>();
  Check(plays.size() == 1 && plays[0].card.id == attack &&
            plays[0].card.energyCost == 0 &&
            game.In(attack, CardZone::Discard) &&
            game.Damage() + game.Damage(1) == 32 &&
            (game.Damage() == 0 || game.Damage(1) == 0),
        "惊逃需清手前随机选原手牌攻击，不能打堆顶");

  Fight suspended({{I(233), up}, {C(48)}, {I(2)}}, Deck(4, {I(2)}));
  suspended.Play(I(233));
  suspended.Submit(EndTurnCommand{}, kWait);
  const auto& choice = suspended.frame.snapshot.pendingChoice.value();
  Check(suspended.frame.snapshot.stamp.round == 1 &&
            choice.rule.domain == TargetDomain::OwnDraw &&
            suspended.Damage() == 9,
        "惊逃的自动牌可在轮末等待选牌，不提前进入下一轮");
  suspended.Choose({choice.cardOptions.front().id});
  Check(!suspended.frame.snapshot.pendingChoice &&
            suspended.frame.snapshot.stamp.round == 2 &&
            suspended.Player().hand.size() == 3 && suspended.Damage() == 9,
        "惊逃选择回复后须接续同一次轮末清理和下一轮抽牌");
}

/***************************************************************************
  函数名称：StrikeDraw
  功    能：打击抽牌。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、C。
 ***************************************************************************/
void StrikeDraw(bool up) {
  Fight game({{I(322), up}, {S(111)}}, {{C(48), up}, {I(1)}, {I(2)}, {I(2)}},
             up ? 2 : 3);
  game.Play(I(322));
  game.Play(S(111), -1, kWait);
  const auto plays = game.Events<CardPlayedEvent>();
  const auto draws = game.Events<CardDrawnEvent>();
  const auto& choice = game.frame.snapshot.pendingChoice.value();
  auto strike =
      std::find_if(choice.cardOptions.begin(), choice.cardOptions.end(),
                   [](const auto& card) { return card.definition == I(1); });
  Check(plays.size() == 2 && plays[1].card.definition == C(48) &&
            plays[1].card.energyCost == 0 && draws.size() == 1 &&
            draws[0].card.id == plays[1].card.id &&
            choice.rule.domain == TargetDomain::OwnDraw &&
            strike != choice.cardOptions.end(),
        "地狱狂徒应打出实抽的打击原件，且能在打击的选择中挂起");
  const auto fetched = strike->id;
  const auto original = plays[1].card.id;
  game.Choose({fetched});
  Check(!game.frame.snapshot.pendingChoice &&
            game.Events<CardPlayedEvent>().empty() &&
            game.Events<CardDrawnEvent>().size() == 1 &&
            game.In(fetched, CardZone::Hand) &&
            game.In(original, CardZone::Discard, up) &&
            game.Player().hand.size() == 2 && game.Player().energy == 0 &&
            game.Damage() == (up ? 12 : 9),
        "从自动子牌恢复后应继续父抽牌；检索进手不触发地狱狂徒");

  Fight shuffle({{I(322), up}, {C(50)}, {I(2)}, {S(111)}}, {{I(109)}});
  shuffle.Play(I(322));
  shuffle.Play(C(50));
  const auto defend = shuffle.Card(I(2));
  shuffle.Play(I(2));
  shuffle.Play(S(111), -1, kWait);
  const auto shufflePlays = shuffle.Events<CardPlayedEvent>();
  Check(shufflePlays.size() == 2 && shufflePlays[1].card.definition == I(109) &&
            shuffle.Events<PileReshuffledEvent>().size() == 1 &&
            shuffle.Damage() == 9,
        "地狱狂徒的剑柄打击应在洗回后、继续抽牌前挂起");
  const auto strikeId = shufflePlays[1].card.id;
  shuffle.Choose({defend});
  Check(shuffle.frame.snapshot.pendingChoice &&
            shuffle.Events<PileReshuffledEvent>().size() == 1 &&
            shuffle.Events<CardPlayedEvent>().empty(),
        "父抽牌应在自动打击归堆后继续并发出第二次洗牌选择");
  shuffle.Choose({strikeId});
  Check(!shuffle.frame.snapshot.pendingChoice &&
            shuffle.Player().hand.size() == 2 && shuffle.Damage() == 9 &&
            shuffle.In(strikeId, CardZone::Hand),
        "洗牌检索不能再触发自动打击");
}

/***************************************************************************
  函数名称：BladeTrap
  功    能：刀刃陷阱。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、S、I。
 ***************************************************************************/
void BladeTrap(bool up) {
  for (const auto hp : {500, 4}) {
    Fight game({{C(10)}, {S(310), up}, {kShiv}, {kShiv}, {I(2)}}, {}, 2, 2, hp);
    const auto shivs = game.Cards(kShiv);
    const auto unrelated = game.Card(I(2));
    game.Play(C(10), -1, kWait);
    game.Choose({shivs[0].id, unrelated, shivs[1].id});
    game.Play(S(310), 1);
    const auto plays = game.Events<CardPlayedEvent>();
    const bool all = hp == 500;
    Check(plays.size() == (all ? 3u : 2u) && plays[1].card.id == shivs[0].id &&
              (!all || plays[2].card.id == shivs[1].id) &&
              plays[1].card.energyCost == 0 && game.Damage() == 0 &&
              game.Damage(1) == (all ? (up ? 12 : 8) : hp),
          "刀刃陷阱按原消耗堆顺序单目标结算，击杀后不改打另一敌人");
    Check(game.In(shivs[0].id, CardZone::Exhaust, up) &&
              game.In(shivs[1].id, CardZone::Exhaust, up) &&
              game.In(unrelated, CardZone::Exhaust) &&
              game.Player().energy == 0,
          "刀刃陷阱应先升级整批原小刀，小刀重新消耗且不重入批次");
  }
}

/***************************************************************************
  函数名称：Nostalgia
  功    能：怀旧。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、S、I。
 ***************************************************************************/
void Nostalgia(bool up) {
  Fight game({{C(65), up}, {S(4)}, {S(120)}, {I(2)}}, Deck(5, {I(1)}));
  const auto parent = game.Card(S(4));
  const auto child = game.Card(S(120));
  game.Play(C(65));
  game.Play(S(4), -1, kWait);
  game.Choose({child});
  Check(game.In(parent, CardZone::Draw) && game.In(child, CardZone::Discard),
        "先完成的自动子牌抢占了首次资格");
  const auto defend = game.Card(I(2));
  game.Play(I(2));
  Check(game.In(defend, CardZone::Discard), "同回合后续技能不应回到抽牌堆");
  game.Next();
  Check(game.Player().hand.front().id == parent,
        "怀旧必须真正置于本人抽牌堆顶");
  game.Play(I(1), 0);
  Check(game.Player().piles.draw == 3 && game.Player().piles.discard == 2,
        "怀旧未在下回合恢复资格");

  Fight exhaust({{C(65), up}, {S(112)}, {I(2)}});
  const auto first = exhaust.Card(S(112));
  const auto second = exhaust.Card(I(2));
  exhaust.Play(C(65));
  exhaust.Play(S(112));
  exhaust.Play(I(2));
  Check(exhaust.In(first, CardZone::Exhaust) &&
            exhaust.In(second, CardZone::Discard) &&
            exhaust.Player().piles.draw == 0,
        "首牌消耗优先，怀旧资格不应顺延");

  Fight victory({{C(65), up}, {I(1)}}, {}, 2, 1, 6);
  const auto lethal = victory.Card(I(1));
  victory.Play(C(65));
  victory.Play(I(1), 0);
  Check(victory.frame.snapshot.outcome == BattleOutcome::Victory,
        "致死攻击未正常结算胜利");
  Check(victory.In(lethal, CardZone::Discard) &&
            !victory.In(lethal, CardZone::Draw) &&
            victory.Player().hand.empty(),
        "胜利收尾应清理结算区，不应再执行怀旧置顶");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行自动卡牌相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    for (bool upgraded : {false, true}) {
      CheckCatalog(upgraded);
      SlyFaces(upgraded);
      SlyGrant(upgraded);
      Thorns(upgraded);
      ExhaustedAtEnd(upgraded);
      HandAttack(upgraded);
      StrikeDraw(upgraded);
      BladeTrap(upgraded);
      Nostalgia(upgraded);
    }
    std::cout << "[PASS] 13 zone-auto and sly cards, base and upgraded\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
