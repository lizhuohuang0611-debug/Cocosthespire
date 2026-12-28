/***************************************************************************
  文件名称：PileCardsTests.cpp
  功    能：验证牌堆卡牌相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 CardCostSystem、CardMutationSystem、CardPileSystem 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/PileOperations.h"
#include "Content/CardDescriptions.h"
#include "Core/Contracts/BattleSystem.h"
#include "Model/BattleState.h"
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
/***************************************************************************
  类型名称：Ids
  功    能：为编号集合定义类型别名。
  说    明：对应 std::vector<CardInstanceId>，用于测试中的编号集合。
 ***************************************************************************/
using Ids = std::vector<CardInstanceId>;
constexpr PlayerId kPlayer{1};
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
constexpr auto kScabbard = CardId(CardPool::Ronin, 205);
constexpr auto kBurn = CardId(CardPool::Special, 5);
constexpr auto kRock = CardId(CardPool::Special, 1);
constexpr auto kWait = CommandState::WaitingForInput;
constexpr auto kReject = CommandState::Rejected;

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
  函数名称：Form
  功    能：取得卡牌形态。
  输入参数：id：卡牌定义编号；up：是否使用升级形态。
  返 回 值：对应形态的费用和效果配置的引用。
  说    明：处理过程中调用 FindCardInfo、Check、card->CanPlayForm。
 ***************************************************************************/
const CardForm& Form(CardDefinitionId id, bool up) {
  const auto* card = FindCardInfo(id);
  Check(card && card->CanPlayForm(up),
        "卡牌形态缺失：" + std::to_string(static_cast<unsigned>(id)));
  return up ? *card->playable->upgraded : card->playable->base;
}

/***************************************************************************
  函数名称：Has
  功    能：检查是否存在。
  输入参数：pile：目标牌区；id：卡牌实例编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：供牌堆卡牌相关用例使用。
 ***************************************************************************/
bool Has(const std::vector<CardView>& pile, CardInstanceId id) {
  return std::any_of(pile.begin(), pile.end(),
                     [id](const auto& card) { return card.id == id; });
}

// 只换角色和敌方意图；牌、费用、抽洗、触发及等待均走实际战斗链。
/***************************************************************************
  类型名称：Registry
  功    能：保存注册表相关的角色、敌人。
  说    明：继承 CardRegistry, IEnemyPolicy，
            实现 findCharacter、findEnemy、findEnemyPolicy。
 ***************************************************************************/
struct Registry final : CardRegistry, IEnemyPolicy {
  CharacterDefinition hero{CharacterDefinitionId{1}, 100, 10, 1, {}, {}};
  EnemyDefinition enemy{EnemyDefinitionId{1}, 500, EnemyPolicyId{1}, {}};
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
    return {1, EnemyTargetPolicy::Fixed, {}, {}};
  }
};

/***************************************************************************
  函数名称：Ordered
  功    能：获取有序信息。
  输入参数：hand：当前手牌；stock：库存；seed：用于复现随机序列的种子。
  返 回 值：牌组。
  说    明：处理过程中调用 DrawSystem::SeedShuffleRandom、DrawSystem::ShuffleInitialDeck、probe.piles.draw.rbegin。
 ***************************************************************************/
Deck Ordered(Deck hand, const Deck& stock, std::uint64_t seed) {
  hand.insert(hand.end(), stock.begin(), stock.end());
  PlayerState probe;
  for (std::size_t i = 0; i < hand.size(); ++i)
    probe.piles.draw.push_back(static_cast<CardInstanceId>(i));
  DrawSystem::SeedShuffleRandom(probe, seed, 0);
  DrawSystem::ShuffleInitialDeck(probe);
  Deck deck(hand.size());
  auto top = probe.piles.draw.rbegin();
  for (const auto& card : hand)
    deck.at(static_cast<std::size_t>(*top++)) = card;
  return deck;
}

/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的注册表、战斗、序号。
  说    明：通过 Player、Enemy、Damage 提供相关操作。
 ***************************************************************************/
struct Fight {
  Registry registry;
  BattleSystem battle{registry};
  ClientSequence sequence = 0;
  BattleFrame frame{};

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收手牌、库存、种子。
    输入参数：hand：当前手牌；stock：库存，默认为 {}；seed：用于复现随机序列的种子，默认为 173；
              duo：是否双人，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 Ordered、I、battle.start。
   ***************************************************************************/
  Fight(const Deck& hand, const Deck& stock = {}, std::uint64_t seed = 173,
        bool duo = false) {
    registry.hero.drawPerTurn = static_cast<std::uint32_t>(hand.size());
    BattleSetup setup{
        BattleId{1},
        seed,
        {{kPlayer, registry.hero.id, 100, 100, Ordered(hand, stock, seed), {}}},
        {registry.enemy.id}};
    if (duo)
      setup.players.push_back(
          {PlayerId{2}, registry.hero.id, 100, 100, {{I(1)}, {I(2)}}, {}});
    auto start = battle.start(setup);
    Check(!start.error && !start.update.stopped && start.update.frame,
          "开战失败：" +
              std::string(FindCardInfo(hand.front().definition)->name));
    frame = std::move(*start.update.frame);
    Check(Player().hand.size() == hand.size(), "首轮抽牌错误");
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
    输入参数：无。
    返 回 值：参战实体的公开属性的引用。
    说    明：以 frame.snapshot.enemies.at(0).combatant 为依据。
   ***************************************************************************/
  const CombatantView& Enemy() const {
    return frame.snapshot.enemies.at(0).combatant;
  }
  /***************************************************************************
    函数名称：Damage
    功    能：获取伤害信息。
    输入参数：无。
    返 回 值：伤害。
    说    明：以 Enemy().maxHp - Enemy().hp 为依据。
   ***************************************************************************/
  int Damage() const { return Enemy().maxHp - Enemy().hp; }
  /***************************************************************************
    函数名称：Pile
    功    能：获取牌堆信息。
    输入参数：zone：指定的牌区。
    返 回 值：卡牌控件列表。
    说    明：处理过程中调用 battle.pileCards。
   ***************************************************************************/
  std::vector<CardView> Pile(CardZone zone) const {
    return battle.pileCards(kPlayer, zone);
  }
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
    throw std::runtime_error("手中缺少：" +
                             std::string(FindCardInfo(id)->name));
  }
  /***************************************************************************
    函数名称：Draws
    功    能：计算数量中的抽牌。
    输入参数：无。
    返 回 值：抽牌。
    说    明：由 Fight 提供，使用当前实例的状态。
   ***************************************************************************/
  std::size_t Draws() const {
    return std::count_if(
        frame.events.begin(), frame.events.end(), [](const auto& event) {
          return std::holds_alternative<CardDrawnEvent>(event.data);
        });
  }
  /***************************************************************************
    函数名称：Send
    功    能：发送测试消息。
    输入参数：command：待提交的战斗操作；label：用于定位测试用例的提示文本；expected：预期结果，
              默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 battle.submit、Check、battle.snapshot。
   ***************************************************************************/
  void Send(BattleCommand command, const std::string& label,
            CommandState expected = CommandState::Resolved) {
    ++sequence;
    auto update = battle.submit(
        kPlayer, {frame.snapshot.stamp, kPlayer, CommandId{sequence}, sequence,
                  std::move(command)});
    Check(!update.stopped && !update.results.empty() &&
              update.results.front().state == expected,
          label + "：战斗回执错误");
    if (expected == kReject) {
      Check(!update.frame &&
                frame.snapshot.stamp.version == battle.snapshot().stamp.version,
            label + "：拒绝不应推进版本");
      return;
    }
    Check(update.frame.has_value(), label + "：未发布战斗帧");
    frame = std::move(*update.frame);
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：id：卡牌定义编号；expected：预期结果，默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 Hand、Form、Enemy。
   ***************************************************************************/
  void Play(CardDefinitionId id,
            CommandState expected = CommandState::Resolved) {
    const auto card = Hand(id);
    PlayCardCommand play{card.id, {}};
    if (Form(id, card.upgraded).playTargets.domain ==
        TargetDomain::LivingEnemies)
      play.targets.push_back(Enemy().id);
    Send(play, std::string(FindCardInfo(id)->name), expected);
    Check(frame.snapshot.pendingChoice.has_value() == (expected == kWait),
          "选择时机错误");
  }
  /***************************************************************************
    函数名称：Choose
    功    能：向被测流程提交选择结果。
    输入参数：ids：待处理的标识集合；expected：预期结果，默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 Send。
   ***************************************************************************/
  void Choose(Ids ids, CommandState expected = CommandState::Resolved) {
    Send(ChooseCardsCommand{frame.snapshot.pendingChoice.value().request,
                            std::move(ids)},
         "选牌", expected);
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
  函数名称：CheckBellCurse
  功    能：验证铃铛诅咒的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Check、Form。
 ***************************************************************************/
void CheckBellCurse() {
  constexpr auto curse = CardId(CardPool::Special, 7);
  constexpr auto otherCurse = CardId(CardPool::Special, 8);
  Check(Form(curse, false).deckBound && Form(curse, false).unplayable &&
            !NextCardUpgrade({curse}) &&
            !FindCardInfo(curse)->CanPlayForm(true),
        "铃铛诅咒不可打出或升级");
  Fight random({{I(120)}, {curse}, {otherCurse}});
  const auto bellId = random.Hand(curse).id;
  const auto otherId = random.Hand(otherCurse).id;
  random.Play(curse, kReject);
  random.Play(I(120));
  Check(Has(random.Pile(CardZone::Hand), bellId) &&
            Has(random.Pile(CardZone::Exhaust), otherId),
        "随机消耗必须跳过铃铛并可正常消耗残留诅咒");
  random.Next();
  Check(Has(random.Pile(CardZone::Hand), bellId),
        "铃铛应当能够正常弃置、洗回和重抽");

  Fight choose({{I(120), true}, {curse}, {I(2)}});
  const auto discard = choose.Hand(I(2)).id;
  const auto locked = choose.Hand(curse).id;
  choose.Play(I(120), kWait);
  Check(choose.frame.snapshot.pendingChoice->cardOptions.size() == 1,
        "不应列出不可消耗候选");
  choose.Choose({locked}, kReject);
  choose.Choose({discard});
  Check(Has(choose.Pile(CardZone::Hand), locked) &&
            Has(choose.Pile(CardZone::Exhaust), discard),
        "明确选择消耗不可绕过铃铛保护");

  Fight all({{I(303)}, {curse}, {I(2)}, {otherCurse}});
  const auto protectedId = all.Hand(curse).id;
  all.Play(I(303));
  Check(all.Player().hand.size() == 1 && all.Hand(curse).id == protectedId &&
            all.Player().piles.exhaust == 3 && all.Damage() == 14,
        "全手消耗和后续伤害都只计实际消耗");
  Fight none({{I(120), true}, {curse}});
  none.Play(I(120));
  Check(none.Player().piles.exhaust == 0 && none.Player().hand.size() == 1,
        "只有铃铛时无合法候选，应继续结算");

  Fight top({{kScabbard}}, {{curse}});
  top.Play(kScabbard);
  Check(top.Player().hand.empty() && top.Player().piles.draw == 1,
        "切鞘不得生成铃铛副本");
  Fight nightmare({{S(312), true}, {curse}});
  nightmare.Play(S(312));
  nightmare.Next();
  Check(nightmare.Player().hand.size() == 1 &&
            nightmare.Hand(curse).id != CardInstanceId{},
        "夜魇不得复制铃铛");

  Registry registry;
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  state.content = &registry;
  auto& player = state.players.emplace_back();
  player.player = kPlayer;
  player.hp = player.maxHp = 50;
  constexpr CardInstanceId original{1};
  player.piles.hand = {original};
  player.lastSelection =
      CardSelectionRecord{CardZone::Hand, std::nullopt, {original}};
  state.cardInstances.push_back({original, curse, kPlayer, false});
  state.nextCardInstanceId = 2;
  Check(CardPileSystem::Move(state, kPlayer, original, CardZone::Hand,
                             CardZone::Exhaust) ==
                CardMoveResult::CannotExhaust &&
            CardMutationSystem::Transform(state, registry, kPlayer,
                                          {{I(1), false}}) &&
            !CardMutationSystem::ReplaceInPiles(state, registry, kPlayer, curse,
                                                I(1), 1) &&
            !CardMutationSystem::ReplaceInPiles(state, registry, kPlayer, I(1),
                                                curse) &&
            CardMutationSystem::Copy(state, registry, kPlayer,
                                     {CardCopySource::LastSelection}) &&
            !ValidTransform({{curse, false}}, registry) &&
            !ValidGeneration({{{curse, false}}}, registry) &&
            state.cardInstances.size() == 1 &&
            state.cardInstances.front().definition == curse &&
            player.piles.hand == Ids{original},
        "底层操作不能消耗、复制、变化或移除铃铛");
}

/***************************************************************************
  函数名称：CheckInkCopies
  功    能：验证墨水副本的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、S、C。
 ***************************************************************************/
void CheckInkCopies() {
  constexpr auto shiv = CardId(CardPool::Special, 2);
  Fight game({{S(306)}, {C(23), true}, {kScabbard}, {S(312), true}});
  game.Play(S(306));
  const auto ink = game.Hand(shiv);
  game.Play(C(23), kWait);
  game.Choose({ink.id});
  game.Play(kScabbard);
  const auto topCopy = game.Player().hand.back();
  Check(ink.inky && topCopy.inky && topCopy.definition == shiv &&
            topCopy.id != ink.id &&
            game.Pile(CardZone::Draw).back().id == ink.id,
        "切鞘应保留墨迹和堆顶原牌");
  game.Play(S(312), kWait);
  game.Choose({topCopy.id});
  game.Next();
  const auto& hand = game.Player().hand;
  Check(std::count_if(hand.begin(), hand.end(),
                      [&](const auto& card) {
                        return card.definition == shiv &&
                               card.id > topCopy.id && card.inky;
                      }) == 3,
        "夜魇应按选定副本的墨迹生成三张独立小刀");
}

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、I、S。
 ***************************************************************************/
void CheckCatalog(bool up) {
  for (const auto id :
       {C(23), C(35), C(48), C(56), kScabbard, I(317), I(224), S(312)}) {
    const auto& form = Form(id, up);
    const auto* info = FindCardInfo(id);
    const auto text = DescribeCard(id, up);
    const auto prompt = DescribeCardChoice(id, up);
    Check(
        !text.empty() && !form.effects.empty() &&
            (up ? info->upgradedCost : info->baseCost) == form.energyCost &&
            form.innate == (id == I(317) && up) &&
            form.retain == (id == C(56) && up) &&
            form.exhaustOnPlay ==
                (id == C(35) || id == C(56) || id == S(312) || id == I(224)) &&
            (!prompt.empty()) == (id == C(23) || id == C(48) || id == S(312)) &&
            text.find(prompt) != std::string::npos &&
            DescribeCardChoice(id, up, 1).empty(),
        std::string(info->name) + "：形态、说明或选择提示错误");
  }
}

/***************************************************************************
  函数名称：CheckBottom
  功    能：验证底部的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、I、game.Hand。
 ***************************************************************************/
void CheckBottom(bool up) {
  Deck hand{{C(23), up}, {I(202)}};
  if (up) hand.insert(hand.end(), {{I(214)}, {kBurn}, {I(2)}});
  Fight game(hand, {{C(24)}});
  const auto hammer = game.Hand(I(202)).id;
  Ids selected{hammer};
  if (up)
    selected.insert(selected.end(), {game.Hand(I(2)).id, game.Hand(kBurn).id,
                                     game.Hand(I(214)).id});
  game.Play(C(23), kWait);
  const auto choice = game.frame.snapshot.pendingChoice.value();
  Check(choice.rule.domain == TargetDomain::OwnHand &&
            choice.rule.minCount == (up ? 0 : 1) &&
            choice.rule.maxCount == (up ? CardPiles::kMaxHandSize : 1) &&
            choice.cardOptions.size() == selected.size(),
        "预谋选择数量或范围错误");
  if (!up)
    game.Choose({}, kReject);
  else
    game.Choose({hammer, hammer}, kReject);
  game.Choose(selected);
  Check(game.Player().hand.empty() &&
            game.Player().piles.draw == selected.size() + 1 && !game.Draws(),
        "置底不应消耗、弃置或抽牌");
  game.Next();
  Check(game.Player().hand.at(0).definition == C(24), "预谋不应打乱原抽牌堆");
  for (std::size_t i = 0; i < selected.size(); ++i)
    Check(game.Player().hand.at(i + 1).id == selected[i],
          "置底后应按选择顺序抽到原实例");
  if (up) {
    Check(!game.Hand(I(2)).energyCost && game.Hand(I(214)).energyCost == 10,
          "预谋不应把 X 费改成零费");
    game.Play(kBurn, kReject);
  }
  Check(!game.Hand(I(202)).energyCost, "预谋的免费应跨轮");
  game.Play(I(202));
  const auto discard = game.Pile(CardZone::Discard);
  Check(game.Damage() == 32 && game.Player().energy == 10 &&
            std::any_of(discard.begin(), discard.end(),
                        [hammer](const auto& c) {
                          return c.id == hammer && c.energyCost == 3;
                        }),
        "预谋仅免除下次实际支付");
  if (up) {
    Fight zero({{C(23), true}, {I(202)}});
    zero.Play(C(23), kWait);
    zero.Choose({});
    Check(zero.Hand(I(202)).energyCost == 3 && !zero.Player().piles.draw,
          "预谋+应允许选零张");
  }
}

/***************************************************************************
  函数名称：CheckFetch
  功    能：验证读取的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、C、violence.Pile。
 ***************************************************************************/
void CheckFetch(bool up) {
  Deck full(10, {I(2)});
  full.front() = {C(35), up};
  const auto count = up ? 4u : 3u;
  Fight violence(
      full, {{C(24)}, {I(1)}, {I(1)}, {I(1)}, {C(27)}, {I(1)}, {I(1)}, {C(4)}});
  const auto before = violence.Pile(CardZone::Draw);
  violence.Play(C(35));
  std::set<CardInstanceId> moved;
  for (const auto& event : violence.frame.events) {
    const auto* move = std::get_if<CardMovedEvent>(&event.data);
    if (!move || move->from != CardZone::Draw) continue;
    const auto destination = moved.empty() ? CardZone::Hand : CardZone::Discard;
    Check(move->to == destination && Has(before, move->card.id) &&
              moved.insert(move->card.id).second &&
              FindCardInfo(move->card.definition)->kind == CardKind::Attack,
          "暴力需按实例无放回取攻击，溢出转弃");
  }
  Check(moved.size() == count && !violence.Draws() &&
            violence.Player().piles.exhaust == 1 &&
            violence.Player().piles.discard == count - 1 &&
            violence.Player().hand.size() == 10,
        "暴力检索张数或手满归堆错误");
  Fight shortPile({{C(35), up}}, {{C(24)}, {I(1)}, {C(4)}, {I(1)}});
  shortPile.Play(C(35));
  Check(shortPile.Player().hand.size() == 2 &&
            shortPile.Player().hand[0].id != shortPile.Player().hand[1].id,
        "不足数量时应取全，同名攻击不得去重");
  shortPile.Next();
  Check(shortPile.Hand(C(24)).definition == C(24), "未选牌的相对顺序被改变");
  shortPile.Next();
  Check(shortPile.Hand(C(4)).definition == C(4), "暴力不应洗牌");

  full.front() = {C(56), up};
  Fight chosen(full, {{C(14)},
                      {I(1)},
                      {I(315)},
                      {I(316)},
                      {C(56)},
                      {C(56), true},
                      {S(312)},
                      {I(501)}});
  chosen.Play(C(56));
  std::vector<CardDefinitionId> fetched;
  for (const auto& event : chosen.frame.events) {
    const auto* move = std::get_if<CardMovedEvent>(&event.data);
    if (move && move->from == CardZone::Draw)
      fetched.push_back(move->card.definition);
  }
  Check(fetched == std::vector<CardDefinitionId>{C(14), I(315), I(316), C(56),
                                                 C(56), S(312)} &&
            chosen.Player().hand.back().definition == C(14) &&
            chosen.Player().piles.discard == 5 &&
            chosen.Player().piles.exhaust == 1 &&
            chosen.Player().piles.draw == 2 && !chosen.Draws(),
        "天选应依次取全已发布稀有牌，不能取先古或漏掉同名实例");
  Fight keep({{C(56), up}}, {{I(2)}});
  const auto id = keep.Hand(C(56)).id;
  keep.Next();
  Check(Has(keep.Player().hand, id) == up, "仅天选+应保留");
}

/***************************************************************************
  函数名称：CheckSample
  功    能：验证采样的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、Deck、I。
 ***************************************************************************/
void CheckSample(bool up) {
  Fight game({{C(48), up}}, Deck(7, {I(1)}));
  const auto stock = game.Pile(CardZone::Draw);
  game.Play(C(48), kWait);
  const auto choice = game.frame.snapshot.pendingChoice.value();
  Check(game.Damage() == (up ? 12 : 9) &&
            choice.rule.domain == TargetDomain::OwnDraw &&
            choice.rule.minCount == 1 && choice.rule.maxCount == 1 &&
            choice.cardOptions.size() == 3 && choice.options.size() == 3 &&
            game.Player().piles.draw == 7,
        "探寻打击应先攻击再展示三张实牌");
  std::set<CardInstanceId> shown;
  for (const auto& card : choice.cardOptions)
    Check(shown.insert(card.id).second && Has(stock, card.id),
          "探寻打击候选必须是不同的真实抽牌堆实例");
  const auto hidden =
      std::find_if(stock.begin(), stock.end(),
                   [&](const auto& card) { return !shown.count(card.id); });
  Check(hidden != stock.end(), "没有未展示的同名牌");
  game.Choose({hidden->id}, kReject);
  const auto retry = game.battle.snapshot().pendingChoice.value();
  Check(choice.request == retry.request && choice.options == retry.options,
        "同名未展示牌被错误接受或重抽候选");
  const auto id = choice.cardOptions.back().id;
  game.Choose({id});
  Check(game.Hand(I(1)).id == id && game.Player().piles.draw == 6 &&
            !game.Draws() && Has(game.Pile(CardZone::Draw), hidden->id),
        "应仅移出展示中选定的实例");

  // 连环拳后补满手牌：首次检索填满空位，重放仍须提供真实选择，所选牌直接转弃。
  Deck hand(10, {I(2)});
  hand[0] = {I(314)};
  hand[1] = {S(112)};
  hand[2] = {C(48), up};
  Fight replay(hand, {{I(1)}, {I(2)}});
  replay.Play(I(314));
  replay.Play(S(112));
  replay.Play(C(48), kWait);
  const auto first = replay.frame.snapshot.pendingChoice.value();
  Check(first.options.size() == 2, "探寻打击不足三张时应展示所有候选");
  replay.Choose({first.cardOptions.at(0).id});
  const auto second = replay.frame.snapshot.pendingChoice.value();
  Check(second.options.size() == 1 && second.request != first.request &&
            replay.Player().hand.size() == 10,
        "重放应基于最新牌堆重新展示");
  const auto overflow = second.cardOptions.at(0).id;
  replay.Choose({overflow});
  Check(!replay.Player().piles.draw &&
            Has(replay.Pile(CardZone::Discard), overflow) && !replay.Draws(),
        "满手的探寻打击也应完成所选检索并转弃");
}

/***************************************************************************
  函数名称：CheckCopy
  功    能：验证复制的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、I、game.Hand。
 ***************************************************************************/
void CheckCopy(bool up) {
  Fight game({{kScabbard, up}, {C(4)}, {C(23)}, {I(202), true}});
  const auto original = game.Hand(I(202)).id;
  game.Play(C(23), kWait);
  game.Choose({original});
  game.Play(kScabbard);
  const auto copy = game.Hand(I(202));
  Check(game.Damage() == (up ? 16 : 13) && copy.id != original &&
            copy.energyCost == 3 && copy.upgraded &&
            Has(game.Pile(CardZone::Draw), original) && !game.Draws(),
        "剑鞘打击应复制堆顶形态但不继承免费");
  int acquisitions = 0;
  for (const auto& event : game.frame.events)
    if (const auto* change = std::get_if<CardChangedEvent>(&event.data)) {
      ++acquisitions;
      Check(change->kind == CardChangeKind::Acquired &&
                change->zone == CardZone::Hand && change->card.id == copy.id &&
                change->card.energyCost == copy.energyCost &&
                !change->previous &&
                (change->card.addedKeywords & kAddedExhaust),
            "堆顶副本事件应含消耗标签但不含堆顶原牌身份");
    }
  Check(acquisitions == 1, "只公布实际获得的堆顶副本");
  game.Play(I(202));
  Check(Has(game.Pile(CardZone::Exhaust), copy.id), "打出的副本未消耗");
  game.Play(C(4));
  Check(game.Hand(I(202)).id == original && !game.Hand(I(202)).energyCost,
        "复制改变了堆顶原牌");
  game.Play(I(202));
  Check(
      Has(game.Pile(CardZone::Discard), original) && game.Player().energy == 5,
      "原牌应正常归堆");
  Fight empty({{kScabbard, up}, {C(48), up}});
  empty.Play(kScabbard);
  empty.Play(C(48));
  Check(empty.Player().hand.empty() && empty.Player().piles.discard == 2,
        "空堆不应为复制或检索洗牌");

  Fight power({{kScabbard, up}}, {{C(45)}});
  const auto powerSource = power.Pile(CardZone::Draw).at(0).id;
  power.Play(kScabbard);
  const auto powerCopy = power.Hand(C(45)).id;
  power.Play(C(45));
  Check(powerCopy != powerSource &&
            Has(power.Pile(CardZone::Draw), powerSource) &&
            Has(power.Pile(CardZone::Exhaust), powerCopy),
        "能力副本也须消耗，堆顶原能力不移动");

  Deck hand(10, {I(2)});
  hand[0] = {I(314)};
  hand[1] = {S(112)};
  hand[2] = {kScabbard, up};
  Fight full(hand, {{I(202)}});
  const auto top = full.Pile(CardZone::Draw).at(0).id;
  full.Play(I(314));
  full.Play(S(112));
  full.Play(kScabbard);
  const auto overflow = full.Pile(CardZone::Discard);
  Check(full.Player().hand.size() == 10 &&
            Has(full.Pile(CardZone::Draw), top) && !full.Draws() &&
            std::count_if(overflow.begin(), overflow.end(),
                          [top](const auto& card) {
                            return card.definition == I(202) && card.id != top;
                          }) == 1,
        "重放生成的满手副本应进入弃牌堆，不移动原牌");
}

/***************************************************************************
  函数名称：CheckReturn
  功    能：验证返回的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、Check、innate.Player。
 ***************************************************************************/
void CheckReturn(bool up) {
  Fight innate({{I(2)}}, {{I(317), up}});
  Check(innate.Player().hand.front().definition == (up ? I(317) : I(2)),
        "仅好勇斗狠+固有");
  Fight game({{I(317), up}, {I(2)}, {I(1)}, {I(1)}}, Deck(8, {C(24)}));
  game.Play(I(317));
  const auto original = game.Player().hand;
  game.Next();
  const auto returned = game.Hand(I(1));
  Check(returned.upgraded && Has(original, returned.id) &&
            game.Player().hand.size() == 5 && game.Draws() == 4,
        "好勇斗狠应在常规补牌前升级返手的原攻击实例");
  const auto rest = game.Pile(CardZone::Discard);
  Check(rest.size() == 2 && !rest[0].upgraded && !rest[1].upgraded,
        "未选中的牌不应升级");
  game.Play(I(1));
  Check(game.Damage() == 9, "返手实例必须使用升级效果");
  game.Next();
  Check(game.Hand(I(1)).upgraded && game.Draws() == 4, "好勇斗狠应持续生效");

  Deck hand(10, {C(24)});
  hand[0] = {S(325)};
  hand[1] = {I(317), up};
  hand[2] = {I(1)};
  hand[3] = {S(112), true};
  Fight full(hand);
  const auto hit = full.Hand(I(1)).id;
  full.Play(S(325));
  full.Play(I(317));
  full.Play(I(1));
  full.Play(S(112));
  full.Next();
  const auto overflow = full.Pile(CardZone::Discard);
  Check(full.Player().hand.size() == 10 && overflow.size() == 1 &&
            overflow.front().id == hit && overflow.front().upgraded &&
            !full.Draws(),
        "满手返还应只升级原攻击牌并留在弃牌堆");
}

/***************************************************************************
  函数名称：CheckNightmare
  功    能：验证噩梦的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 S、I、Deck。
 ***************************************************************************/
void CheckNightmare(bool up) {
  Fight game({{S(312), up}, {I(202), up}, {I(315)}}, Deck(6, {C(24)}));
  const auto original = game.Hand(I(202)).id;
  game.Play(S(312), kWait);
  game.Choose({original});
  Check(
      game.Player().energy == (up ? 8 : 7) && game.Player().hand.size() == 2 &&
          game.Player().piles.exhaust == 1 && game.Hand(I(202)).id == original,
      "夜魇不应提前复制或移走原牌");
  game.Play(I(315));
  Check(game.Hand(kRock).id == original, "原实例应在本轮变为巨石");
  game.Next();
  std::set<CardInstanceId> copies;
  for (const auto& card : game.Player().hand) {
    if (card.definition != I(202)) continue;
    Check(card.id != original && copies.insert(card.id).second &&
              card.upgraded == up,
          "夜魇副本身份或形态错误");
  }
  Check(
      copies.size() == 3 && game.Draws() == 3 && game.Player().hand.size() == 6,
      "夜魇必须按选择时快照生成三张，不算实抽");
  game.Next();
  Check(game.Player().hand.size() == 3, "夜魇不应在第三轮重复生成");
  Deck hand(10, {C(24)});
  hand[0] = {S(325)};
  hand[1] = {S(312), up};
  hand[2] = {I(202)};
  Fight full(hand);
  full.Play(S(325));
  full.Play(S(312), kWait);
  full.Choose({full.Hand(I(202)).id});
  full.Next();
  Check(!full.Draws() && full.Player().hand.size() == 10 &&
            full.Player().piles.discard == 1 &&
            full.Pile(CardZone::Discard).at(0).definition == I(202),
        "夜魇剩余副本应转弃");
  Fight empty({{S(312), up}});
  empty.Play(S(312));
  empty.Next();
  Check(empty.Player().hand.empty(), "无候选不能沿用其他选择或复制夜魇自身");
}

// 按实际可生成攻击池找能覆盖指定边界的战斗种子，不在战斗内替换池或修改随机流。
/***************************************************************************
  函数名称：SeedFor
  功    能：取得种子对应。
  输入参数：pool：可选条目的候选池；id：卡牌定义编号。
  返 回 值：种子对应。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
std::uint64_t SeedFor(const std::vector<CardDefinitionId>& pool,
                      CardDefinitionId id) {
  Check(!pool.empty(), "地狱之刃缺少攻击池");
  for (std::uint64_t seed = 1; seed <= 4096; ++seed) {
    PlayerState probe;
    DrawSystem::SeedShuffleRandom(probe, seed, 0);
    if (pool[card_detail::RandomIndex(probe.effectRandom, pool.size())] == id)
      return seed;
  }
  throw std::runtime_error("无法覆盖指定的随机攻击");
}

/***************************************************************************
  函数名称：CheckBlade
  功    能：验证刀刃的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 Form、I、CardCatalog。
 ***************************************************************************/
void CheckBlade(bool up) {
  const auto& effect =
      std::get<PrimitiveEffectSpec>(Form(I(224), up).effects.at(0));
  const auto& spec = std::get<PileOperationSpec>(effect.effect);
  std::vector<CardDefinitionId> solo, duo, multiplayer;
  for (const auto& card : CardCatalog()) {
    if (card.pool != CardPool::Ironclad || card.kind != CardKind::Attack ||
        card.id == I(302) || card.id == I(312) ||
        !card.IsCharacterReward(true) || !card.CanPlayForm(false))
      continue;
    duo.push_back(card.id);
    (card.multiplayerOnly ? multiplayer : solo).push_back(card.id);
  }
  Check(spec.allowed == duo && spec.multiplayer == multiplayer &&
            !multiplayer.empty(),
        "战士攻击生成池不符");
  Fight game({{I(224), up}, {I(202)}, {S(325)}}, Deck(3, {C(24)}),
             SeedFor(solo, I(202)));
  const auto original = game.Hand(I(202)).id;
  game.Play(S(325));
  game.Play(I(224));
  const auto generated = game.Player().hand.back();
  Check(generated.id != original && generated.definition == I(202) &&
            !generated.energyCost && !generated.upgraded &&
            game.Hand(I(202)).energyCost == 3 && !game.Draws() &&
            game.Player().piles.exhaust == 1 &&
            game.Player().energy == (up ? 8 : 7),
        "地狱之刃仅应免除新生成的普通版攻击费用");
  game.Next();
  Check(std::any_of(game.Player().hand.begin(), game.Player().hand.end(),
                    [&](const auto& card) {
                      return card.id == generated.id && card.energyCost == 3;
                    }),
        "保留的地狱之刃产物下轮应恢复费用");

  Fight x({{I(224), up}}, {}, SeedFor(solo, I(214)));
  x.Play(I(224));
  const int energy = x.Player().energy;
  Check(!x.Hand(I(214)).energyCost, "地狱之刃生成的旋风斩也应免费");
  x.Play(I(214));
  Check(x.Player().energy == energy && x.Damage() == energy * 5,
        "免费 X 攻击应锁定当前能量而不支付");

  const auto seed = SeedFor(duo, I(401));
  Fight together({{I(224), up}}, {}, seed, true);
  together.Play(I(224));
  Check(together.Hand(I(401)).definition == I(401) &&
            together.frame.snapshot.players.at(1).hand.size() == 1,
        "多人限定牌应仅在双人池，且只给施放者生成");
  Fight alone({{I(224), up}}, {}, seed);
  alone.Play(I(224));
  Check(!FindCardInfo(alone.Player().hand.back().definition)->multiplayerOnly,
        "单人不能生成多人限定牌");

  Deck hand(10, {I(2)});
  hand[0] = {S(308), true};
  hand[1] = {S(112)};
  hand[2] = {I(224), up};
  Fight full(hand, {}, SeedFor(solo, I(202)));
  full.Play(S(308));
  full.Play(S(112));
  const auto oldDiscard = full.Pile(CardZone::Discard);
  full.Play(I(224));
  const auto overflow = full.Pile(CardZone::Discard);
  Check(full.Player().hand.size() == 10 &&
            overflow.size() == oldDiscard.size() + 1 &&
            std::count_if(overflow.begin(), overflow.end(),
                          [&](const auto& card) {
                            return !Has(oldDiscard, card.id) &&
                                   !card.energyCost &&
                                   FindCardInfo(card.definition)->kind ==
                                       CardKind::Attack;
                          }) == 1 &&
            !full.Draws(),
        "地狱之刃满手时仅把新产物放到弃牌堆，仍享本轮免费");
}

/***************************************************************************
  函数名称：CheckInvalidSpecs
  功    能：验证无效规格的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 reject、I。
 ***************************************************************************/
void CheckInvalidSpecs() {
  /***************************************************************************
    类型名称：Op
    功    能：为操作定义类型别名。
    说    明：对应 PileOperation，用于测试中的操作。
   ***************************************************************************/
  using Op = PileOperation;
  const Registry registry;
  const auto reject = [&](const PileOperationSpec& spec) {
    Check(!MakePileOperation(EntityId{1}, spec, registry),
          "异常牌堆规格应在扣费前拒绝");
  };
  reject({static_cast<Op>(255), 1});
  reject({Op::Bottom, 0, {I(1)}});
  reject({Op::FetchRare, 0, {CardDefinitionId{}}});
  reject({Op::FetchAttacks, -1});
  reject({Op::SampleDraw, 0});
  reject({Op::Nightmare, 129});
  reject({Op::CopyTop, 2});
  reject({Op::GenerateAttack, 1});
  reject({Op::GenerateAttack, 1, {I(202), I(202)}});
  reject({Op::GenerateAttack, 1, {I(202), I(224)}});
  reject({Op::GenerateAttack, 1, {I(201), I(202)}, {I(401)}});
  reject({Op::GenerateAttack, 1, {I(401)}, {I(401)}});
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行牌堆卡牌相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckInvalidSpecs();
    CheckBellCurse();
    CheckInkCopies();
    for (const bool up : {false, true}) {
      CheckCatalog(up);
      CheckBottom(up);
      CheckFetch(up);
      CheckSample(up);
      CheckCopy(up);
      CheckReturn(up);
      CheckNightmare(up);
      CheckBlade(up);
    }
    std::cout << "[PASS] Eight pile cards, base and upgraded\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
