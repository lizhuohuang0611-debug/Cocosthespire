/***************************************************************************
  文件名称：CardTests.cpp
  功    能：验证牌相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 ActionExecutor、CardCostSystem、ContentAssembly 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/ContentAssembly.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "Content/BattleContent.h"
#include "Content/CardCatalog.h"
#include "Content/Monsters.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr auto Ironclad = CardPool::Ironclad;
constexpr auto Silent = CardPool::Silent;
constexpr auto Ronin = CardPool::Ronin;
constexpr auto Colorless = CardPool::Colorless;
constexpr PlayerId kA{1}, kB{2};
constexpr EntityId kActor{101}, kAlly{102}, kEnemy{201};
constexpr EntityId kDead{405}, kSelected{33}, kLast{109};
constexpr CardInstanceId kCard{1};
constexpr auto kSkill = CardId(Colorless, 24);   // 优秀直觉
constexpr auto kAttack = CardId(Colorless, 27);  // 迅捷打击
constexpr auto kShiv = CardId(CardPool::Special, 2);
constexpr auto kCoin = CardId(CardPool::Special, 3);
constexpr auto kTemptation = CardId(CardPool::Special, 6);
constexpr auto kSample = CardId(Colorless, 48);
constexpr auto kDiscovery = CardId(Colorless, 2);
constexpr auto kThrash = CardId(Ironclad, 307);

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool ok, std::string_view message) {
  if (!ok) throw std::runtime_error(std::string(message));
}

/***************************************************************************
  函数名称：Card
  功    能：获取牌信息。
  输入参数：pool：可选条目的候选池；name：卡牌的显示名称。
  返 回 值：卡牌目录条目的引用。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
const CardInfo& Card(CardPool pool, std::string_view name) {
  for (const auto& card : CardCatalog()) {
    if (card.pool == pool && card.name == name) return card;
  }
  throw std::runtime_error("目录中缺少：" + std::string(name));
}

// 只提供无钩子的角色和不行动的敌人；卡牌和动态规则全部走正式注册表。
/***************************************************************************
  类型名称：Registry
  功    能：保存注册表相关的角色、敌人。
  说    明：继承 CardRegistry, IEnemyPolicy，
            实现 findCharacter、findEnemy、findEnemyPolicy。
 ***************************************************************************/
struct Registry : CardRegistry, IEnemyPolicy {
  CharacterDefinition hero{kIroncladCharacter, 100, 20, 1, {}, {}};
  EnemyDefinition enemy{EnemyDefinitionId{1}, 500, EnemyPolicyId{1}};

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
const Registry registry{};

/***************************************************************************
  函数名称：ContainsCard
  功    能：包含牌。
  输入参数：pile：目标牌区。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：供牌相关用例使用。
 ***************************************************************************/
bool ContainsCard(const std::vector<CardInstanceId>& pile) {
  return std::find(pile.begin(), pile.end(), kCard) != pile.end();
}

/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的升级、状态、执行器。
  说    明：通过 Actor、Check、Apply 提供相关操作。
 ***************************************************************************/
struct Fight {
  const CardInfo& card;
  bool upgraded;
  BattleState state;
  ActionExecutor executor{state};
  std::optional<TurnManager> turns;

  /***************************************************************************
    函数名称：Actor
    功    能：取得施放者。
    输入参数：无。
    返 回 值：玩家状态的引用。
    说    明：由 Fight 提供，使用当前实例的状态。
   ***************************************************************************/
  PlayerState& Actor() { return state.players[0]; }
  /***************************************************************************
    函数名称：Check
    功    能：核对测试条件并报告失败信息。
    输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
    返 回 值：无。
    说    明：断言失败时抛出异常，由测试入口报告失败。
   ***************************************************************************/
  void Check(bool ok, std::string_view message) const {
    if (!ok)
      throw std::runtime_error(std::string(card.name) +
                               (upgraded ? "+：" : "：") +
                               std::string(message));
  }

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收信息、升级、手牌。
    输入参数：info：目录条目；up：是否使用升级形态；hand：当前手牌，默认为 {}；draw：抽牌；
              discard：弃牌，默认为 {}。
    返 回 值：无。
    说    明：由 Fight 提供，使用当前实例的状态。
   ***************************************************************************/
  Fight(const CardInfo& info, bool up,
        const std::vector<CardDefinitionId>& hand = {},
        const std::vector<CardDefinitionId>& draw =
            std::vector<CardDefinitionId>(12, kAttack),
        const std::vector<CardDefinitionId>& discard = {})
      : Fight(registry, info, up, {kEnemy}, hand, draw, discard) {}

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收内容、信息、升级。
    输入参数：content：提供可信定义和规则的内容库；info：目录条目；up：是否使用升级形态；enemies：敌人；
              hand：当前手牌，默认为 {}；draw：抽牌，默认为 {}；discard：弃牌，默认为 {}。
    返 回 值：无。
    说    明：处理过程中调用 DrawSystem::SeedShuffleRandom、add、ContentAssembly::Build。
   ***************************************************************************/
  Fight(const Registry& content, const CardInfo& info, bool up,
        const std::vector<EntityId>& enemies,
        const std::vector<CardDefinitionId>& hand = {},
        const std::vector<CardDefinitionId>& draw = {},
        const std::vector<CardDefinitionId>& discard = {})
      : card(info), upgraded(up) {
    PlayerState a;
    a.player = kA;
    a.entity = kActor;
    a.hp = a.maxHp = content.hero.baseMaxHp;
    PlayerState b = a;
    b.player = kB;
    b.entity = kAlly;
    DrawSystem::SeedShuffleRandom(a, 42, 0);
    DrawSystem::SeedShuffleRandom(b, 42, 1);
    std::vector<EnemyContentBinding> bindings;
    for (auto id : enemies) {
      auto& enemy = state.enemies.emplace_back();
      enemy.entity = id;
      enemy.maxHp = content.enemy.maxHp;
      enemy.hp = id == kDead ? 0 : enemy.maxHp;
      bindings.push_back({id, content.enemy.id});
    }

    // 首轮从堆顶抽到被测牌，其余抽牌有足够库存。队友始终各有一张技能和攻击。
    state.cardInstances.push_back({kCard, card.id, kA, up});
    auto add = [&](PlayerId owner, auto& pile, CardDefinitionId definition) {
      const auto id =
          static_cast<CardInstanceId>(state.cardInstances.size() + 1);
      state.cardInstances.push_back({id, definition, owner, false});
      pile.push_back(id);
    };
    for (auto id : hand) add(kA, a.piles.hand, id);
    for (auto id : draw) add(kA, a.piles.draw, id);
    for (auto id : discard) add(kA, a.piles.discard, id);
    a.piles.draw.push_back(kCard);
    add(kB, b.piles.hand, kSkill);
    add(kB, b.piles.draw, kAttack);
    a.potionCharacter = b.potionCharacter = content.hero.id;
    state.players = {a, b};
    state.nextCardInstanceId = state.cardInstances.size() + 1;
    state.content = &content;

    auto config = ContentAssembly::Build(
        state, content, {{kA, content.hero.id, {}}, {kB, content.hero.id, {}}},
        bindings, 42);
    Check(config.has_value() == card.CanPlayForm(up),
          "装配结果与该形态的发布状态不符");
    if (!config) return;
    if (enemies.size() > 1) state.events.Enable(content);
    turns.emplace(executor, std::move(*config));
    Check(turns->StartFirstRound() == TurnResult::Advanced &&
              ContainsCard(Actor().piles.hand) &&
              state.players[1].piles.hand.size() == 2,
          "首轮开场失败");
  }

  /***************************************************************************
    函数名称：Apply
    功    能：向测试对象应用指定变化。
    输入参数：target：实体编号；type：状态类型编号；stacks：本次涉及的状态层数。
    返 回 值：无。
    说    明：处理过程中调用 Check、StatusSystem::Apply。
   ***************************************************************************/
  void Apply(EntityId target, StatusTypeId type, int stacks) {
    if (stacks)
      Check(StatusSystem::Apply(state, kActor, target, type, stacks) ==
                StatusResult::Changed,
            "状态准备失败");
  }
  /***************************************************************************
    函数名称：ExpectStatus
    功    能：预期状态。
    输入参数：target：实体编号；type：状态类型编号；stacks：本次涉及的状态层数。
    返 回 值：无。
    说    明：处理过程中调用 Check、StatusSystem::Stacks。
   ***************************************************************************/
  void ExpectStatus(EntityId target, StatusTypeId type, int stacks) const {
    Check(StatusSystem::Stacks(state, target, type) == stacks, "状态层数不符");
  }
  /***************************************************************************
    函数名称：ExpectDamage
    功    能：预期伤害。
    输入参数：expected：预期结果。
    返 回 值：无。
    说    明：处理过程中调用 Check。
   ***************************************************************************/
  void ExpectDamage(int expected) const {
    const int actual = registry.enemy.maxHp - state.enemies[0].hp;
    Check(actual == expected, "预期伤害 " + std::to_string(expected) +
                                  "，实际 " + std::to_string(actual));
  }
  /***************************************************************************
    类型名称：Pile
    功    能：为牌堆定义类型别名。
    说    明：对应 std::vector<CardInstanceId>，用于测试中的牌堆。
   ***************************************************************************/
  using Pile = std::vector<CardInstanceId>;
  // 在出牌前记录期望候选；测试夹具首轮仅抽到被测牌，抽牌堆末端为堆顶。
  /***************************************************************************
    函数名称：ExpectedHand
    功    能：取得预期手牌。
    输入参数：drawn：已抽到的牌，默认为 0。
    返 回 值：牌堆。
    说    明：处理过程中调用 Actor、Check、hand.pop_back。
   ***************************************************************************/
  Pile ExpectedHand(std::size_t drawn = 0) {
    auto hand = Actor().piles.hand;
    const auto& draw = Actor().piles.draw;
    Check(!hand.empty() && hand.back() == kCard && drawn <= draw.size(),
          "选牌场景准备错误");
    hand.pop_back();
    hand.insert(hand.end(), draw.rbegin(), draw.rbegin() + drawn);
    return hand;
  }
  /***************************************************************************
    函数名称：Instance
    功    能：查找指定席位的卡牌实例。
    输入参数：id：卡牌实例编号。
    返 回 值：卡牌实例的引用。
    说    明：处理过程中调用 Check。
   ***************************************************************************/
  const CardInstance& Instance(CardInstanceId id) const {
    const auto it =
        std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                     [id](const auto& instance) { return instance.id == id; });
    Check(it != state.cardInstances.end(), "缺少牌实例");
    return *it;
  }
  /***************************************************************************
    类型名称：Allowed
    功    能：为允许定义类型别名。
    说    明：对应 std::optional<std::vector<CardDefinitionId>>，
              用于测试中的允许。
   ***************************************************************************/
  using Allowed = std::optional<std::vector<CardDefinitionId>>;
  /***************************************************************************
    函数名称：Eligible
    功    能：取得符合条件。
    输入参数：pile：目标牌区；allowed：允许。
    返 回 值：牌堆。
    说    明：由 Fight 提供，使用当前实例的状态。
   ***************************************************************************/
  Pile Eligible(Pile pile, const Allowed& allowed) const {
    if (allowed) {
      pile.erase(std::remove_if(pile.begin(), pile.end(),
                                [&](auto id) {
                                  return std::find(allowed->begin(),
                                                   allowed->end(),
                                                   Instance(id).definition) ==
                                         allowed->end();
                                }),
                 pile.end());
    }
    return pile;
  }
  /***************************************************************************
    函数名称：Options
    功    能：获取选项信息。
    输入参数：source：目标范围；allowed：允许。
    返 回 值：牌堆。
    说    明：处理过程中调用 Actor、Eligible、Check。
   ***************************************************************************/
  Pile Options(TargetDomain source, const Allowed& allowed) {
    const auto& piles = Actor().piles;
    if (source == TargetDomain::OwnHand) return Eligible(piles.hand, allowed);
    if (source == TargetDomain::OwnDiscard)
      return Eligible(piles.discard, allowed);
    if (source == TargetDomain::OwnExhaust)
      return Eligible(piles.exhaust, allowed);
    Check(source == TargetDomain::OwnDraw, "不是本人的选牌域");
    auto ids = Eligible(piles.draw, allowed);
    std::sort(ids.begin(), ids.end());  // 候选只公开实例，不泄露堆顶顺序。
    return ids;
  }
  /***************************************************************************
    函数名称：Choose
    功    能：向被测流程提交选择结果。
    输入参数：result：上一步的处理结果；cost：本次所需的费用；options：本次操作的可选设置；
              selected：已选中的条目；maxCount：最大数量，默认为 1；source：目标范围，
              默认为 TargetDomain::OwnHand；allowed：允许，
              默认为 std::nullopt；minimum：可选数量参数，默认为 {}。
    返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
    说    明：处理过程中调用 executor.pendingChoice、Actor、minimum.value_or。
   ***************************************************************************/
  PlayCardResult Choose(PlayCardResult result, int cost, const Pile& options,
                        const Pile& selected, std::size_t maxCount = 1,
                        TargetDomain source = TargetDomain::OwnHand,
                        const Allowed& allowed = std::nullopt,
                        std::optional<std::size_t> minimum = {}) {
    const auto pending = executor.pendingChoice();
    const auto before = Actor().piles;
    const auto minCount = minimum.value_or(maxCount == 1 ? 1 : 0);
    const auto eligible = Options(source, allowed);
    if (card.id == kSample) {
      auto sorted = options;
      std::sort(sorted.begin(), sorted.end());
      Check(source == TargetDomain::OwnDraw &&
                options.size() == std::min<std::size_t>(3, eligible.size()) &&
                std::adjacent_find(sorted.begin(), sorted.end()) ==
                    sorted.end() &&
                std::includes(eligible.begin(), eligible.end(), sorted.begin(),
                              sorted.end()),
            "探寻打击只能展示本人抽牌堆中至多三个不同的实际实例");
    } else {
      Check(options == eligible, "候选必须覆盖全部合格实例且顺序正确");
    }
    Check(result == PlayCardResult::WaitingForChoice && pending &&
              !options.empty() && pending->battle == state.stamp.battle &&
              pending->owner == kA && pending->rule.domain == source &&
              pending->rule.maxCount == maxCount &&
              pending->rule.minCount == minCount &&
              pending->options ==
                  std::vector<ChoiceOption>(options.begin(), options.end()),
          "等待时的候选或选择张数错误");
    const auto allyHand = state.players[1].piles.hand;
    const auto random = Actor().effectRandom;
    const auto checkWaiting = [&] {
      const auto current = executor.pendingChoice();
      const auto& piles = Actor().piles;
      Check(!executor.canBegin() &&
                Actor().energy == registry.hero.baseEnergy - cost &&
                piles.hand == before.hand && piles.draw == before.draw &&
                piles.discard == before.discard &&
                piles.exhaust == before.exhaust &&
                piles.resolving == Pile{kCard} &&
                state.players[1].piles.hand == allyHand &&
                Actor().effectRandom == random && current &&
                current->request == pending->request &&
                current->options == pending->options,
            "等待时应只扣费一次，拒绝回应不能改变牌区、请求或重抽候选");
    };
    checkWaiting();
    const auto reply = [&](PlayerId owner,
                           const std::vector<ChoiceOption>& values) {
      return turns->ResumePlay(pending->battle, pending->request, owner,
                               values);
    };
    Check(reply(kB, {options.back()}).reply == ChoiceReplyResult::WrongOwner &&
              reply(kA, {allyHand.front()}).reply ==
                  ChoiceReplyResult::InvalidOption &&
              reply(kA, {kCard}).reply == ChoiceReplyResult::InvalidOption,
          "不可代选、选择队友牌或正在结算的牌");
    if (minCount) {
      Check(reply(kA, {}).reply == ChoiceReplyResult::InvalidCount,
            "不能跳过必选项");
    }
    if (maxCount > 1) {
      Check(reply(kA, {options.back(), options.back()}).reply ==
                ChoiceReplyResult::DuplicateOption,
            "不能重复选择同一实例");
    }
    if (options.size() > maxCount) {
      const std::vector<ChoiceOption> tooMany(options.begin(),
                                              options.begin() + maxCount + 1);
      Check(reply(kA, tooMany).reply == ChoiceReplyResult::InvalidCount,
            "不能超过选择上限");
    }
    const auto& other =
        source == TargetDomain::OwnHand ? before.discard : before.hand;
    if (!other.empty()) {
      Check(reply(kA, {other.back()}).reply == ChoiceReplyResult::InvalidOption,
            "不能选择其它牌区的实例");
    }
    if (allowed || card.id == kSample) {
      for (auto id : Options(source, std::nullopt)) {
        if (std::find(options.begin(), options.end(), id) == options.end()) {
          Check(reply(kA, {id}).reply == ChoiceReplyResult::InvalidOption,
                "不能选择同牌区中被过滤的实例");
          break;
        }
      }
    }
    checkWaiting();
    const std::vector<ChoiceOption> values(selected.begin(), selected.end());
    const auto resumed = reply(kA, values);
    const auto next = executor.pendingChoice();
    Check(resumed.reply == ChoiceReplyResult::Accepted && resumed.play &&
              next.has_value() ==
                  (*resumed.play == PlayCardResult::WaitingForChoice) &&
              (!next || next->request != pending->request) &&
              state.players[1].piles.hand == allyHand &&
              reply(kA, values).reply == (next ? ChoiceReplyResult::WrongRequest
                                               : ChoiceReplyResult::NoPending),
          "请求只能恢复一次，连续选择须使用新请求");
    return *resumed.play;
  }
  /***************************************************************************
    函数名称：CheckResolved
    功    能：验证结算完成的行为。
    输入参数：result：上一步的处理结果；cost：本次所需的费用；discard：弃牌；exhaust：消耗；
              gained：获得，默认为 0；initialEnergy：初始能量，
              默认为 registry.hero.baseEnergy。
    返 回 值：无。
    说    明：处理过程中调用 Check、executor.canBegin、executor.lastFault。
   ***************************************************************************/
  void CheckResolved(PlayCardResult result, int cost, const Pile& discard,
                     const Pile& exhaust, int gained = 0,
                     int initialEnergy = registry.hero.baseEnergy) {
    Check(result == PlayCardResult::Resolved && executor.canBegin() &&
              !executor.lastFault(),
          "出牌未正常结算");
    Check(Actor().energy == initialEnergy - cost + gained, "扣费或回能错误");
    const auto& piles = Actor().piles;
    Check(!ContainsCard(piles.hand) && !ContainsCard(piles.draw) &&
              piles.resolving.empty() && piles.discard == discard &&
              piles.exhaust == exhaust,
          "离手、归堆或移牌顺序错误");
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：targets：按选择顺序提供的目标集合；cost：本次所需的费用；exhaust：是否消耗，
              默认为 false；gained：获得，默认为 0；overflow：溢出，默认为 {}。
    返 回 值：无。
    说    明：处理过程中调用 Actor、ExpectedHand、Check。
   ***************************************************************************/
  void Play(const std::vector<EntityId>& targets, int cost,
            bool exhaust = false, int gained = 0, const Pile& overflow = {}) {
    const auto& form =
        upgraded ? card.playable->upgraded.value() : card.playable->base;
    const auto before = Actor().piles;
    const auto unplayed = ExpectedHand();
    const auto ally = state.players[1].piles;
    const auto initialEnergy = Actor().energy;
    const auto random = Actor().effectRandom;
    const auto next = state.nextCardInstanceId;
    Pile discarded, exhausted;
    const auto& effects = form.effects;
    auto result = turns.value().TryPlay(kA, kCard, targets);
    for (std::size_t i = 0; i < effects.size(); ++i) {
      const auto* spec = std::get_if<PrimitiveEffectSpec>(&effects[i]);
      if (!spec) continue;
      if (const auto* request = std::get_if<RequestChoiceSpec>(&spec->effect)) {
        const auto& rule = request->rule;
        const auto& move = std::get<MoveChosenCardsSpec>(
            std::get<PrimitiveEffectSpec>(effects.at(++i)).effect);
        if (result != PlayCardResult::WaitingForChoice) {
          Check(
              (rule.domain == TargetDomain::OwnHand &&
               Eligible(unplayed, request->allowedDefinitions).empty()) ||
                  (rule.domain == TargetDomain::OwnDiscard &&
                   before.discard.empty()) ||
                  (rule.domain == TargetDomain::OwnDraw &&
                   Eligible(before.draw, request->allowedDefinitions).empty()),
              "存在候选却跳过了选牌");
          continue;
        }
        const auto options = Options(rule.domain, request->allowedDefinitions);
        Check(!options.empty(), "选牌请求没有候选");
        const auto chosen = options.back();
        const auto held = Actor().piles.hand;
        result =
            Choose(result, cost, options, {chosen}, rule.maxCount, rule.domain,
                   request->allowedDefinitions, rule.minCount);
        const auto& piles = Actor().piles;
        if (move.selectOnly) {
          Check(rule.domain == TargetDomain::OwnHand,
                "仅选手牌不能来自其它牌区");
          const auto& selected = Instance(chosen);
          if (card.id == CardId(Colorless, 23)) {
            auto expectedDraw = before.draw;
            expectedDraw.insert(expectedDraw.begin(), chosen);
            auto remaining = held;
            remaining.erase(
                std::find(remaining.begin(), remaining.end(), chosen));
            Check(piles.draw == expectedDraw && piles.hand == remaining &&
                      selected.costChanges.size() == 1 &&
                      selected.costChanges.front().change ==
                          CardChange::CostFree &&
                      selected.costChanges.front().duration ==
                          ChangeDuration::NextPlay,
                  "预谋应只将选中实例置底并使其下次打出前免费");
          } else {
            Check(piles.hand == held, "只选不移的效果不应改变手牌顺序");
            if (card.id == CardId(Ironclad, 114)) {
              Check(selected.upgraded, "武装应原位升级选中的牌");
            } else if (card.id == CardId(Silent, 220)) {
              Check(selected.slyTurn &&
                        FindCardInfo(selected.definition)->kind ==
                            CardKind::Skill &&
                        Actor().block >= (upgraded ? 10 : 7),
                    "手上技法应获得格挡，仅授予选中的技能本轮奇巧");
            } else {
              Check(card.id == CardId(Silent, 312) && !selected.upgraded &&
                        state.nextCardInstanceId == next,
                    "夜魇应在下轮才生成副本");
            }
          }
        } else if (move.destination == CardZone::Draw) {
          Check(!piles.draw.empty() && piles.draw.back() == chosen,
                "未置于抽牌堆顶部");
        } else if (move.destination == CardZone::Hand) {
          Check(!piles.hand.empty() && piles.hand.back() == chosen &&
                    !Actor().roundHistory.extraDrawn,
                "检索应把选中实例移到手牌，不计作抽牌");
        } else {
          (move.destination == CardZone::Discard ? discarded : exhausted)
              .push_back(chosen);
        }
      } else if (const auto* attacks =
                     std::get_if<RepeatedAttackSpec>(&spec->effect);
                 attacks && attacks->source == RepeatSource::ConsumeAttack) {
        Pile candidates;
        for (const auto id : unplayed) {
          if (FindCardInfo(Instance(id).definition)->kind == CardKind::Attack)
            candidates.push_back(id);
        }
        const auto& consumed = Actor().piles.exhaust;
        Check(card.id == kThrash && result == PlayCardResult::Resolved &&
                  consumed.size() == (candidates.empty() ? 0u : 1u) &&
                  (consumed.empty() ||
                   std::find(candidates.begin(), candidates.end(),
                             consumed.front()) != candidates.end()) &&
                  (Actor().effectRandom != random) == (candidates.size() > 1),
              "痛殴只能自动消耗一张合格攻击，不应等待输入");
        exhausted = consumed;
      } else if (const auto* pick =
                     std::get_if<AutomaticCardSelectionSpec>(&spec->effect)) {
        Check(pick->domain == TargetDomain::OwnHand &&
                  result == PlayCardResult::Resolved,
              "自动选牌不应挂起请求");
        const auto& held = unplayed;
        auto options = Eligible(held, pick->allowedDefinitions);
        if (pick->mode == CardSelectionMode::RandomOne) {
          const auto& moved = Actor().piles.exhaust;
          Check(pick->destination == CardZone::Exhaust &&
                    moved.size() == (options.empty() ? 0u : 1u) &&
                    (moved.empty() ||
                     std::find(options.begin(), options.end(), moved.front()) !=
                         options.end()) &&
                    (Actor().effectRandom != random) == (options.size() > 1),
                "随机消耗的候选、数量或随机流错误");
          options = moved;
        }
        if (pick->destination == CardZone::Discard)
          discarded = options;
        else if (pick->destination == CardZone::Exhaust)
          exhausted = options;
        else {
          Check(!pick->destination && Actor().piles.hand == held,
                "仅选择不得移牌");
          Check(card.id == CardId(Ironclad, 315),
                "新增自动只选不移效果须验证实际结果");
          for (auto id : options) {
            Check(Instance(id).definition == CardId(CardPool::Special, 1) &&
                      Instance(id).upgraded == upgraded,
                  "原始力量应原位变化为对应形态的巨石");
          }
        }
      } else if (const auto* operation =
                     std::get_if<PileOperationSpec>(&spec->effect);
                 operation &&
                 operation->operation == PileOperation::SampleDraw) {
        Check(card.id == kSample && Actor().piles.draw == before.draw &&
                  Actor().piles.hand == unplayed,
              "探寻打击回复前不应移牌");
        if (before.draw.empty()) {
          Check(result == PlayCardResult::Resolved &&
                    !executor.pendingChoice() && Actor().effectRandom == random,
                "空堆不应挂起或消耗随机数");
          continue;
        }
        const auto pending = executor.pendingChoice();
        Check(pending && !pending->options.empty() &&
                  (before.draw.size() <= 3 || Actor().effectRandom != random),
              "探寻打击应从抽牌堆随机取样后再等待选择");
        Pile options;
        for (const auto& option : pending->options)
          options.push_back(std::get<CardInstanceId>(option));
        const auto chosen = options.back();
        result =
            Choose(result, cost, options, {chosen}, 1, TargetDomain::OwnDraw);
        auto draw = before.draw;
        draw.erase(std::find(draw.begin(), draw.end(), chosen));
        auto hand = unplayed;
        hand.push_back(chosen);
        Check(Actor().piles.draw == draw && Actor().piles.hand == hand &&
                  !Actor().roundHistory.extraDrawn,
              "仅选中实例应加入手牌，其余抽牌堆顺序不变，不计抽牌");
      } else if (const auto* operation =
                     std::get_if<ColorlessOperationSpec>(&spec->effect);
                 operation &&
                 operation->operation == ColorlessOperation::Discover) {
        const auto pending = executor.pendingChoice();
        Check(card.id == kDiscovery &&
                  result == PlayCardResult::WaitingForChoice && pending &&
                  pending->owner == kA &&
                  pending->battle == state.stamp.battle &&
                  pending->rule.domain == TargetDomain::GeneratedCards &&
                  pending->rule.minCount == 1 && pending->rule.maxCount == 1 &&
                  pending->options.size() == 3 &&
                  pending->generatedOptions.size() == 3 &&
                  Actor().piles.hand == unplayed &&
                  Actor().piles.draw == before.draw &&
                  Actor().piles.discard == before.discard &&
                  Actor().piles.exhaust == before.exhaust &&
                  Actor().piles.resolving == Pile{kCard} &&
                  state.nextCardInstanceId == next &&
                  Actor().energy == initialEnergy - cost &&
                  Actor().effectRandom != random,
              "发现应在只扣费一次后展示三个虚拟候选，不提前造牌或移动牌");
        std::set<CardDefinitionId> definitions;
        std::set<CardInstanceId> options;
        for (std::size_t n = 0; n < pending->generatedOptions.size(); ++n) {
          const auto& option = pending->generatedOptions[n];
          const auto* info = FindCardInfo(option.definition);
          Check(info && info->pool == Ironclad &&
                    info->IsCharacterReward(true) &&
                    definitions.insert(option.definition).second &&
                    options.insert(option.id).second && !option.upgraded &&
                    option.energyCost == 0 &&
                    pending->options[n] == ChoiceOption{option.id} &&
                    std::none_of(state.cardInstances.begin(),
                                 state.cardInstances.end(),
                                 [&](const auto& instance) {
                                   return instance.id == option.id;
                                 }),
                "发现只能展示不同的合格角色牌且候选不得占用实际实例");
        }
        const auto& chosen = pending->generatedOptions.back();
        const auto reply = [&](PlayerId owner,
                               std::vector<ChoiceOption> values) {
          return turns->ResumePlay(pending->battle, pending->request, owner,
                                   values);
        };
        const auto sampled = Actor().effectRandom;
        Check(
            reply(kB, {chosen.id}).reply == ChoiceReplyResult::WrongOwner &&
                reply(kA, {kCard}).reply == ChoiceReplyResult::InvalidOption &&
                reply(kA, {}).reply == ChoiceReplyResult::InvalidCount,
            "发现不得代选、选择真实实例或跳过");
        const auto stillPending = executor.pendingChoice();
        Check(stillPending && stillPending->request == pending->request &&
                  stillPending->options == pending->options &&
                  Actor().effectRandom == sampled &&
                  Actor().energy == initialEnergy - cost &&
                  state.nextCardInstanceId == next,
              "非法发现回应不应修改请求、重抽或造牌");
        const auto resumed = reply(kA, {chosen.id});
        const auto created = static_cast<CardInstanceId>(next);
        auto hand = unplayed;
        hand.push_back(created);
        const auto& instance = Instance(created);
        Check(
            resumed.reply == ChoiceReplyResult::Accepted && resumed.play &&
                reply(kA, {chosen.id}).reply == ChoiceReplyResult::NoPending &&
                Actor().piles.hand == hand &&
                state.nextCardInstanceId == next + 1 &&
                instance.definition == chosen.definition &&
                instance.owner == kA && !instance.upgraded &&
                instance.costChanges.size() == 1 &&
                instance.costChanges.front().change == CardChange::CostFree &&
                instance.costChanges.front().duration == ChangeDuration::Turn,
            "发现只能生成一次所选的基础牌，本回合免费");
        result = *resumed.play;
      } else if (const auto* autoPlay =
                     std::get_if<AutoPlaySpec>(&spec->effect)) {
        const std::size_t count = autoPlay->count + (autoPlay->useX ? cost : 0);
        Check(count <= before.draw.size() &&
                  Actor().piles.draw.size() == before.draw.size() - count &&
                  Actor().roundHistory.cardsPlayed == 1 + count &&
                  !Actor().roundHistory.extraDrawn,
              "自动打出应按顺序逐张结算，不计抽牌");
        auto& destination = autoPlay->exhaust ? exhausted : discarded;
        destination.assign(before.draw.rbegin(), before.draw.rbegin() + count);
      }
    }
    if (card.id == CardId(Colorless, 35) || card.id == CardId(Colorless, 56)) {
      const bool rare = card.id == CardId(Colorless, 56);
      Pile candidates;
      for (auto it = before.draw.rbegin(); it != before.draw.rend(); ++it) {
        const auto* info = FindCardInfo(Instance(*it).definition);
        if (rare ? info->rarity == Rarity::Rare
                 : info->kind == CardKind::Attack)
          candidates.push_back(*it);
      }
      const auto& piles = Actor().piles;
      const auto count =
          rare ? candidates.size()
               : std::min<std::size_t>(candidates.size(), upgraded ? 4 : 3);
      Check(
          result == PlayCardResult::Resolved &&
              !Actor().roundHistory.extraDrawn &&
              piles.hand.size() == unplayed.size() + count &&
              std::equal(unplayed.begin(), unplayed.end(), piles.hand.begin()),
          "自动检索张数或原手牌错误");
      auto draw = before.draw;
      for (std::size_t i = 0; i < count; ++i) {
        const auto id = piles.hand[unplayed.size() + i];
        const auto pos = std::find(draw.begin(), draw.end(), id);
        Check(pos != draw.end() &&
                  (rare ? candidates[i] == id
                        : std::find(candidates.begin(), candidates.end(), id) !=
                              candidates.end()),
              "自动检索不能重复选牌、错选牌型或改变稀有牌次序");
        draw.erase(pos);
      }
      Check(piles.draw == draw && (Actor().effectRandom != random) ==
                                      (!rare && candidates.size() > 1),
            "自动检索不应打乱余牌，只有随机检索才应推进效果随机流");
    }
    // 本人副本先进入弃牌堆，结算中的原牌最后归堆；两席位不能共享实例。
    if (card.id == CardId(Ironclad, 101) || card.id == CardId(Ronin, 120) ||
        card.id == CardId(Ironclad, 401)) {
      const auto copy = static_cast<CardInstanceId>(next);
      Check(Instance(copy).owner == kA &&
                Instance(copy).definition == card.id &&
                Instance(copy).upgraded == upgraded,
            "副本归属或形态错误");
      discarded.push_back(copy);
    }
    discarded.insert(discarded.end(), overflow.begin(), overflow.end());
    const bool power = card.kind == CardKind::Power;
    if (!power) (exhaust ? exhausted : discarded).push_back(kCard);
    CheckResolved(result, cost, discarded, exhausted, gained, initialEnergy);
    Check(std::count_if(state.cardInstances.begin(), state.cardInstances.end(),
                        [](const auto& c) { return c.id == kCard; }) ==
              (power ? 0 : 1),
          "能力应删除实例，其他牌应保留唯一实例");
    const auto& partner = state.players[1].piles;
    auto expected = ally;
    if (card.id == CardId(Silent, 401) || card.id == CardId(Ironclad, 401)) {
      const bool shivs = card.pool == Silent;
      const auto count = shivs ? 2u : 1u;
      for (unsigned i = 0; i < count; ++i) {
        const auto id = static_cast<CardInstanceId>(next + count + i);
        const auto& copy = Instance(id);
        Check(copy.owner == kB &&
                  copy.definition ==
                      (shivs ? CardId(CardPool::Special, 2) : card.id) &&
                  copy.upgraded == (!shivs && upgraded),
              "队友生成的牌归属或形态错误");
        (shivs ? expected.hand : expected.discard).push_back(id);
      }
    }
    Check(partner.hand == expected.hand && partner.draw == expected.draw &&
              partner.discard == expected.discard &&
              partner.exhaust == expected.exhaust && partner.resolving.empty(),
          "队友牌区变化错误");
  }
  /***************************************************************************
    函数名称：ExpectRetain
    功    能：预期保留。
    输入参数：retain：是否保留；ethereal：是否虚无，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 Check、turns->EndTurn、ContainsCard。
   ***************************************************************************/
  void ExpectRetain(bool retain, bool ethereal = false) {
    Check(turns.value().EndTurn(kA) == TurnResult::Applied &&
              turns->EndTurn(kB) == TurnResult::Advanced &&
              state.stamp.round == 2 &&
              ContainsCard(Actor().piles.hand) == retain &&
              ContainsCard(Actor().piles.discard) == (!retain && !ethereal) &&
              ContainsCard(Actor().piles.exhaust) == ethereal,
          "跨回合保留或虚无消耗错误");
  }
};

/***************************************************************************
  函数名称：CheckForms
  功    能：验证形态的行为。
  输入参数：card：卡牌目录条目。
  返 回 值：无。
  说    明：处理过程中调用 registry.findCard、Require、card.CanPlayForm。
 ***************************************************************************/
void CheckForms(const CardInfo& card) {
  const auto* def = registry.findCard(card.id);
  Require((def != nullptr) == card.playable.has_value(),
          "注册表和目录发布状态不一致");
  const auto kind = card.kind == CardKind::Attack  ? CardClass::Attack
                    : card.kind == CardKind::Skill ? CardClass::Skill
                    : card.kind == CardKind::Power ? CardClass::Power
                                                   : CardClass::Other;
  for (bool up : {false, true}) {
    const bool published = card.CanPlayForm(up);
    Require(published == (def && (!up || def->upgraded.has_value())),
            "形态可用性与注册表不符");
    if (!published) {
      Fight rejected(card, up);  // 未发布形态同样实际请求装配，必须被拒绝。
      continue;
    }
    const auto& form = up ? def->upgraded.value() : def->base;
    const auto cost = up ? card.upgradedCost : card.baseCost;
    const bool finale = card.id == CardId(Silent, 302);
    const bool search =
        card.id == CardId(Colorless, 14) || card.id == CardId(Colorless, 15);
    const bool innate =
        card.id == CardId(Silent, 201) || card.id == CardId(Silent, 301) ||
        card.id == CardId(Silent, 501) || card.id == CardId(Ronin, 218) ||
        card.id == CardId(Colorless, 3) || card.id == CardId(Colorless, 8) ||
        (up &&
         (card.id == CardId(Silent, 232) || card.id == CardId(Silent, 318) ||
          card.id == CardId(Ironclad, 231) ||
          card.id == CardId(Ironclad, 317) || card.id == CardId(Ronin, 309) ||
          card.id == CardId(Silent, 235) || card.id == CardId(Colorless, 60)));
    const bool melt = card.id == CardId(CardPool::Special, 4);
    const bool ethereal =
        melt || card.id == CardId(Ronin, 118) || card.id == CardId(Ronin, 601);
    const bool midnight = card.id == CardId(Ironclad, 404);
    const auto reduction =
        card.id == CardId(Ironclad, 211) ? CostReduction::AttacksThisRound
        : card.id == CardId(Silent, 207) ? CostReduction::SkillsThisRound
        : midnight                       ? CostReduction::TeamExhausted
                                         : CostReduction::None;
    std::vector<CardDefinitionId> stock(12, kAttack);
    if (search) stock = {kSkill, kAttack, kSkill, kAttack};
    if (card.id == CardId(Colorless, 35))
      stock = {kAttack, kSkill, kAttack, kAttack, kSkill, kAttack, kAttack};
    if (card.id == CardId(Colorless, 56))
      stock = {card.id, kSkill, CardId(Ironclad, 311), kAttack, card.id};
    if (finale) stock.clear();
    Fight game(card, up, {}, stock);
    game.Check(
        def->id == card.id && def->displayName == card.name &&
            form.cardClass == kind && cost &&
            form.energyCost == std::max(0, *cost) &&
            form.xCost == (cost == kXCost) &&
            form.unplayable == (cost == kUnplayable) &&
            form.reduction == reduction && form.innate == innate &&
            form.ethereal == ethereal && (!midnight || *cost == 12) &&
            form.playFromExhaustAtEnd == (card.id == CardId(Ironclad, 207)) &&
            form.playCondition ==
                (finale ? PlayCondition::OwnDrawEmpty : PlayCondition::None) &&
            (form.unplayable || card.id == kCoin || !form.effects.empty()),
        "牌型、关键词、费用或效果不符");
    const bool enemy = form.playTargets.domain == TargetDomain::LivingEnemies;
    const bool ally =
        form.playTargets.domain == TargetDomain::OtherLivingPlayers;
    const bool targetsAlly =
        card.id == CardId(Ironclad, 402) || card.id == CardId(Ironclad, 403) ||
        card.id == CardId(Silent, 402) || card.id == CardId(Silent, 403);
    const bool teamAttack = card.id == CardId(Ironclad, 401) || midnight ||
                            card.id == CardId(Silent, 404);
    const bool teamSelf = card.id == CardId(Silent, 401) ||
                          card.id == CardId(Ironclad, 405) ||
                          card.id == CardId(Silent, 405);
    game.Check(
        (targetsAlly || teamAttack || teamSelf) == card.multiplayerOnly &&
            ally == targetsAlly && (!teamAttack || enemy) &&
            (!teamSelf || !enemy) &&
            (enemy || ally || form.playTargets.domain == TargetDomain::None) &&
            form.playTargets.minCount == (enemy || ally) &&
            form.playTargets.maxCount == (enemy || ally),
        "目标域或多人限定标记不符");
    std::vector<EntityId> targets;
    if (enemy) targets.push_back(kEnemy);
    if (ally) targets.push_back(kAlly);
    const auto checkForbidden = [&](Fight& fight) {
      const auto before = fight.Actor().piles;
      const auto rng = fight.Actor().effectRandom;
      const auto energy = fight.Actor().energy;
      const auto allyHand = fight.state.players[1].piles.hand;
      const auto next = fight.state.nextCardInstanceId;
      for (int attempt = 0; attempt < 2; ++attempt) {
        fight.Check(
            fight.turns->TryPlay(kA, kCard, targets) ==
                    PlayCardResult::ConditionNotMet &&
                fight.executor.canBegin() && !fight.executor.pendingChoice() &&
                !fight.executor.lastFault() && fight.Actor().energy == energy &&
                !fight.Actor().battleHistory.cardsPlayed &&
                fight.Actor().piles.hand == before.hand &&
                fight.Actor().piles.draw == before.draw &&
                fight.Actor().piles.discard.empty() &&
                fight.Actor().piles.exhaust.empty() &&
                fight.Actor().piles.resolving.empty() &&
                fight.Actor().effectRandom == rng &&
                fight.state.players[1].piles.hand == allyHand &&
                fight.state.nextCardInstanceId == next,
            "禁打或前置条件未满足时应无损拒绝");
      }
      fight.ExpectDamage(0);
    };
    Fight active(
        card, up,
        {kAttack,
         card.id == CardId(Colorless, 23) ? CardId(Ironclad, 2) : kSkill},
        stock);
    if (form.unplayable) {
      const int bonus = card.id == CardId(Ronin, 222) ? (up ? 2 : 1) : 0;
      const int damage =
          melt || card.id == CardId(CardPool::Special, 5) ? 2 : 0;
      game.Check(form.energyOnDraw == bonus && form.endTurnDamage == damage &&
                     form.endTurnVulnerable == (melt ? 1 : 0) &&
                     game.Actor().energy == registry.hero.baseEnergy + bonus,
                 "禁打牌的抽取回能或回合末伤害错误");
      active.Actor().block = 1;
      for (auto* fight : {&game, &active}) {
        checkForbidden(*fight);
        const int loss = std::max(0, damage - fight->Actor().block);
        fight->ExpectRetain(false, ethereal);
        fight->ExpectStatus(kActor, kVulnerableStatus, melt ? 1 : 0);
        fight->ExpectStatus(kAlly, kVulnerableStatus, 0);
        fight->Check(fight->Actor().hp == registry.hero.baseMaxHp - loss &&
                         fight->state.players[1].hp == registry.hero.baseMaxHp,
                     "状态牌伤害未按本人格挡结算");
      }
      continue;
    }
    if (finale) {
      Fight blocked(card, up);
      checkForbidden(blocked);
    }
    const std::vector<EntityId> invalid{enemy ? kAlly : kEnemy};
    const auto initialEnergy = game.Actor().energy;
    game.Check(game.turns->TryPlay(kA, kCard, invalid) ==
                       PlayCardResult::InvalidTarget &&
                   game.Actor().energy == initialEnergy &&
                   ContainsCard(game.Actor().piles.hand),
               "非法目标未被无损拒绝");
    if (ally)
      game.Check(game.turns->TryPlay(kA, kCard, {kActor}) ==
                     PlayCardResult::InvalidTarget,
                 "仅队友牌不允许选择本人");
    active.Actor().block = 11;
    active.Apply(kActor, kStrengthStatus, 2);
    active.Apply(kEnemy, kVulnerableStatus, 3);
    active.Apply(kEnemy, kPoisonStatus, 4);
    for (auto* fight : {&game, &active}) {
      const bool empty = fight == &game;
      // 首个场景有三点 X，第二个场景验证零能量仍可打出（包括升级的 X+1）。
      if (form.xCost) fight->Actor().energy = empty ? 3 : 0;
      const int paid = form.xCost ? fight->Actor().energy : *cost;
      fight->Check(CardCostSystem::Quote(fight->Actor(), fight->Instance(kCard),
                                         form, &fight->state) == paid,
                   "出牌前实际报价错误");
      // 这里独立核算数值，不从被测效果反推预期。灵光一现默认抽到零费牌。
      int gain = 0;
      if (card.id == CardId(Ironclad, 216) || card.id == CardId(Colorless, 43))
        gain = up ? 3 : 2;
      if (card.id == CardId(Ironclad, 223)) gain = up ? 4 : 3;
      if (card.id == CardId(Ironclad, 313)) gain = 2;
      if (card.id == CardId(Silent, 305) || card.id == CardId(Silent, 227))
        gain = up ? 2 : 1;
      if (card.id == CardId(Ronin, 118) ||
          (card.id == CardId(Ronin, 113) && !empty))
        gain = 1;
      if (card.id == CardId(Ronin, 312)) gain = up ? 6 : 5;
      if (card.id == CardId(Colorless, 46) && empty) gain = up ? 3 : 2;
      Fight::Pile overflow;
      if (!empty && card.id == CardId(Ironclad, 208)) {
        const auto& draw = fight->Actor().piles.draw;
        overflow.push_back(
            draw[draw.size() - 9]);  // 两张原有手牌，实抽八张，第九张溢出。
      }
      fight->Play(targets, paid, form.exhaustOnPlay, gain, overflow);
      if (card.id == CardId(Colorless, 63)) {
        int modified = 0;
        for (const auto& instance : fight->state.cardInstances) {
          if (!instance.replay) continue;
          const auto& draw = fight->Actor().piles.draw;
          fight->Check(instance.replay == (up ? 3 : 2) &&
                           instance.owner == kA &&
                           std::find(draw.begin(), draw.end(), instance.id) !=
                               draw.end(),
                       "随机重放只能修改本人抽牌堆内合格实例");
          ++modified;
        }
        fight->Check(modified == 1, "未掘宝石必须恰好修改一张牌");
      }
      if (search) {
        const auto wanted = card.id == CardId(Colorless, 14) ? kSkill : kAttack;
        fight->Check(
            fight->Actor().piles.hand.size() == (empty ? 1u : 3u) &&
                fight->Instance(fight->Actor().piles.hand.back()).definition ==
                    wanted &&
                fight->Actor().piles.draw.size() == stock.size() - 1,
            "检索错误牌型或多移了实例");
      }
    }
    if (finale) game.ExpectDamage(up ? 75 : 60);
    if (midnight) game.ExpectDamage(up ? 72 : 60);
    if (card.id == kThrash) {
      game.ExpectDamage(up ? 12 : 8);
      active.ExpectDamage(up ? 24 : 18);
      active.Check(active.Instance(kCard).attackGrowth == 7 &&
                       game.Instance(kCard).attackGrowth == 0,
                   "痛殴只应在两段伤害完成后吸收被消耗攻击的基础伤害");
    }
    if (card.id == CardId(Silent, 227))
      game.Check(*cost == 3, "战术大师手动打出应先支付3费");
    if (card.id == CardId(Ironclad, 207)) {
      game.Check(!form.exhaustOnPlay &&
                     game.Actor().piles.discard == Fight::Pile{kCard},
                 "彼岸咆哮手动打出应进入弃牌堆");
    }
    if (card.id == CardId(Ronin, 309)) {
      game.ExpectStatus(kActor, kRandomAimStatus, 1);
      game.ExpectStatus(kAlly, kRandomAimStatus, 0);
      for (int round = 2; round <= 3; ++round) {
        game.Check(game.turns->EndTurn(kA) == TurnResult::Applied &&
                       game.turns->EndTurn(kB) == TurnResult::Advanced &&
                       game.state.stamp.round == round &&
                       game.Actor().energy == registry.hero.baseEnergy + 1 &&
                       game.state.players[1].energy == registry.hero.baseEnergy,
                   "目中无人应仅在本人轮初额外回1能");
      }
    }
    if (form.ethereal) {
      Fight held(card, up);
      held.Check(held.turns->EndTurn(kA) == TurnResult::Applied &&
                     held.turns->EndTurn(kB) == TurnResult::Advanced &&
                     held.Actor().piles.exhaust == Fight::Pile{kCard} &&
                     held.Actor().piles.discard.empty() &&
                     !ContainsCard(held.Actor().piles.hand),
                 "虚无牌未打出时应在回合结束消耗");
    }
    if (form.xCost) {
      if (card.id == CardId(Ironclad, 214))
        game.ExpectDamage(3 * (up ? 8 : 5));
      else if (card.id == CardId(Silent, 210))
        game.ExpectDamage(3 * (up ? 11 : 8));
      else if (card.id == CardId(Colorless, 54))
        game.ExpectDamage(3 * (up ? 14 : 10));
      else if (card.id == CardId(Ronin, 303)) {
        game.ExpectDamage(6 * (up ? 4 : 3));
        game.ExpectStatus(kEnemy, kRendStatus, up ? 4 : 3);
        active.ExpectStatus(kEnemy, kRendStatus, up ? 1 : 0);
      } else if (card.id == CardId(Silent, 311)) {
        game.ExpectStatus(kEnemy, kStrengthStatus, up ? -4 : -3);
        game.ExpectStatus(kEnemy, kWeakStatus, up ? 4 : 3);
        active.ExpectStatus(kEnemy, kStrengthStatus, up ? -1 : 0);
        active.ExpectStatus(kEnemy, kWeakStatus, up ? 1 : 0);
      } else {
        game.Check(card.id == CardId(Ironclad, 309),
                   "新增 X 费牌需核对实际结算次数");
        game.ExpectDamage(7 * (up ? 4 : 3));
      }
      // 零费场景已加两点力量和易伤，只有升级后的额外段能造成伤害。
      active.ExpectDamage(up && card.id == CardId(Ronin, 303)      ? 12
                          : up && card.id == CardId(Ironclad, 309) ? 13
                                                                   : 0);
    }
  }
}

/***************************************************************************
  类型名称：Copies
  功    能：为副本定义类型别名。
  说    明：对应 std::map<std::string_view, int>，用于测试中的副本。
 ***************************************************************************/
using Copies = std::map<std::string_view, int>;
/***************************************************************************
  函数名称：CheckDeck
  功    能：验证牌组的行为。
  输入参数：pool：可选条目的候选池；expected：预期结果；blocked：受阻。
  返 回 值：无。
  说    明：处理过程中调用 StarterDeck、FindCardInfo、Require。
 ***************************************************************************/
void CheckDeck(CardPool pool, const Copies& expected, const Copies& blocked) {
  BattleState state;
  auto& player = state.players.emplace_back();
  player.player = kA;
  player.entity = kActor;
  player.hp = player.maxHp = registry.hero.baseMaxHp;
  auto& enemy = state.enemies.emplace_back();
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = registry.enemy.maxHp;

  Copies actual, missing;
  for (const auto& entry : StarterDeck(pool)) {
    const auto* card = FindCardInfo(entry.definition);
    Require(card && card->pool == pool && card->rarity == Rarity::Basic &&
                !entry.upgraded,
            "初始牌组含错误条目");
    ++actual[card->name];
    if (!registry.findCard(entry.definition)) ++missing[card->name];
    const auto id = static_cast<CardInstanceId>(state.cardInstances.size() + 1);
    state.cardInstances.push_back({id, entry.definition, kA, entry.upgraded});
    player.piles.draw.push_back(id);
  }
  Require(actual == expected && missing == blocked,
          "初始牌组副本数或受阻牌错误");
  state.nextCardInstanceId = state.cardInstances.size() + 1;
  state.content = &registry;
  const auto config =
      ContentAssembly::Build(state, registry, {{kA, registry.hero.id, {}}},
                             {{kEnemy, registry.enemy.id}}, 42);
  Require(config.has_value() == blocked.empty(), "整副初始牌组装配结果错误");
  if (config)
    Require(config->cards.size() == expected.size(), "装配未按定义去重");
}

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardCatalog、Require、FindCardInfo。
 ***************************************************************************/
void CheckCatalog() {
  std::set<CardDefinitionId> ids;
  std::map<CardPool, int> total, solo, duo, playable;
  int definitions = 0, forms = 0, registered = 0, registeredForms = 0;
  for (const auto& card : CardCatalog()) {
    Require(ids.insert(card.id).second && FindCardInfo(card.id) == &card,
            "ID 重复或查找错误");
    const auto number = static_cast<std::uint16_t>(card.id);
    Require(number && card.id == CardId(card.pool, number), "ID 与所属池不符");
    ++total[card.pool];
    if (card.IsCharacterReward(false)) ++solo[card.pool];
    if (card.IsCharacterReward(true)) ++duo[card.pool];
    const bool special = card.pool == CardPool::Special ||
                         card.pool == CardPool::Event ||
                         (card.pool == Ronin && card.name == "佯攻");
    Require((card.rarity == Rarity::Special) == special, "特殊牌归属错误");
    CheckForms(card);
    const bool baseOnly = card.pool == CardPool::Event ||
                          (card.pool == CardPool::Special && number >= 3);
    Require(card.CanPlayForm(false) && card.CanPlayForm(true) == !baseOnly &&
                card.upgradedCost.has_value() == !baseOnly,
            "所有定义均需发布基础形态；仅事件牌和六张特殊牌不可升级");
    const auto* published = BattleContent().findCard(card.id);
    Require(
        bool(published) == card.CanPlayForm(false) &&
            bool(published && published->upgraded) == card.CanPlayForm(true),
        "正式战斗注册表遗漏或多发布形态");
    if (published) {
      ++registered;
      registeredForms += 1 + published->upgraded.has_value();
    }
    if (card.CanPlayForm(false)) {
      ++playable[card.pool];
      ++definitions;
    }
    forms += card.CanPlayForm(false) + card.CanPlayForm(true);
  }
  Require(total.size() == 6 && total[Ironclad] == 90 && total[Silent] == 91 &&
              total[Ronin] == 64 && total[Colorless] == 58 &&
              total[CardPool::Special] == 8 && total[CardPool::Event] == 6,
          "设计卡池数量错误");
  // 305 种双形态；六张特殊牌和六张事件牌各只有一种形态。
  constexpr int expectedDefinitions = 317;
  constexpr int expectedForms = 622;
  const auto checkChoice = [&](CardPool pool, std::uint16_t number,
                               std::string_view name, CardKind kind, int cost) {
    const auto& card = Card(pool, name);
    Require(card.id == CardId(pool, number) && card.kind == kind &&
                card.baseCost == cost && card.upgradedCost == cost &&
                card.CanPlayForm(false) && card.CanPlayForm(true),
            "选牌效果卡身份、费用或发布状态错误");
  };
  checkChoice(Ironclad, 217, "燃烧契约", CardKind::Skill, 1);
  checkChoice(Ironclad, 308, "烙印", CardKind::Skill, 0);
  checkChoice(Silent, 4, "生存者", CardKind::Skill, 1);
  checkChoice(Silent, 102, "投掷匕首", CardKind::Attack, 1);
  checkChoice(Silent, 118, "早有准备", CardKind::Skill, 0);
  checkChoice(Silent, 212, "杂技", CardKind::Skill, 1);
  checkChoice(Colorless, 10, "净化", CardKind::Skill, 0);
  checkChoice(Ironclad, 105, "头槌", CardKind::Attack, 1);
  checkChoice(Ronin, 4, "预备", CardKind::Skill, 1);
  checkChoice(Ronin, 105, "燕返", CardKind::Attack, 1);
  checkChoice(Colorless, 18, "深谋远虑", CardKind::Skill, 0);
  checkChoice(Ronin, 113, "见切", CardKind::Skill, 1);
  checkChoice(Ronin, 119, "纳刀", CardKind::Skill, 1);
  checkChoice(Silent, 222, "隐秘匕首", CardKind::Skill, 0);
  checkChoice(Colorless, 14, "秘密技法", CardKind::Skill, 0);
  checkChoice(Colorless, 15, "秘密武器", CardKind::Skill, 0);
  checkChoice(Colorless, 23, "预谋", CardKind::Skill, 0);
  checkChoice(Colorless, 48, "探寻打击", CardKind::Attack, 1);
  checkChoice(Silent, 220, "手上技法", CardKind::Skill, 1);
  Require(CardCatalog().size() == expectedDefinitions && playable == total &&
              definitions == expectedDefinitions && forms == expectedForms &&
              definitions == registered && forms == registeredForms,
          "发布范围变化或正式注册表与目录不一致");
  std::cout << "[PASS] " << definitions << " 个卡牌定义的 " << forms
            << " 个形态均通过双人装配与出牌测试\n";
  Require(solo.size() == 3 && solo[Ironclad] == 80 && solo[Silent] == 80 &&
              solo[Ronin] == 59,
          "单人常规奖励池错误");
  Require(duo.size() == 3 && duo[Ironclad] == 85 && duo[Silent] == 85 &&
              duo[Ronin] == 59,
          "双人常规奖励池错误");
  const std::set<int> gaps{11, 19, 26, 29, 30, 32, 34, 37, 42, 57};
  for (std::uint16_t i = 1; i <= 82; ++i) {
    const auto id = CardId(Colorless, i);
    const bool present = i <= 68 && !gaps.count(i);
    Require((FindCardInfo(id) != nullptr) == present &&
                (present || !registry.findCard(id)),
            "无色牌编号或空号错误");
  }
  for (auto name :
       {"巨石", "小刀", "金币", "熔化金属", "灼伤", "诱惑", "铃铛的诅咒"}) {
    Card(CardPool::Special, name);
  }
  const auto& rhythm = Card(Ronin, "节律");
  const auto& volley = Card(Colorless, "连射");
  Require(rhythm.CanPlayForm(true) && rhythm.playable->base.unplayable &&
              rhythm.playable->upgraded->unplayable &&
              volley.CanPlayForm(true) && volley.playable->base.xCost &&
              volley.playable->upgraded->xCost,
          "节律和连射应发布两种形态，但不能当作固定费用牌");
  const auto bellCurse = CardId(CardPool::Special, 7);
  const auto* curse = registry.findCard(bellCurse);
  const auto unknown = CardId(Colorless, 69);
  Require(curse && curse->base.unplayable && curse->base.deckBound &&
              !curse->upgraded && !NextCardUpgrade({bellCurse, false}) &&
              !registry.findCard(unknown) && !NextCardUpgrade({unknown, false}),
          "不可升级的诅咒或未知编号不得升级");
  CheckDeck(Ironclad, {{"打击", 5}, {"防御", 4}, {"痛击", 1}}, {});
  CheckDeck(Silent, {{"打击", 5}, {"防御", 5}, {"中和", 1}, {"生存者", 1}}, {});
  CheckDeck(Ronin, {{"打击", 4}, {"防御", 4}, {"凝神", 1}, {"预备", 1}}, {});
  Require(Card(Ronin, "凝神").id == CardId(Ronin, 3) &&
              Card(Colorless, "发现").CanPlayForm(true) &&
              Card(Colorless, "黑暗镣铐").CanPlayForm(true) &&
              !NextCardUpgrade({kTemptation, false}) &&
              !NextCardUpgrade({CardId(CardPool::Special, 3), false}),
          "初始牌编号或升级形态错误");
}

/***************************************************************************
  函数名称：CheckPlunder
  功    能：验证掠夺的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 Card、stop.Play、stop.ExpectDamage。
 ***************************************************************************/
void CheckPlunder(bool up) {
  const auto& card = Card(Ironclad, "劫掠");
  Fight stop(card, up, {}, {kAttack, kSkill, kAttack, kAttack});
  stop.Play({kEnemy}, 1);
  stop.ExpectDamage(up ? 9 : 6);
  stop.Check(stop.Actor().piles.hand.size() == 3 &&
                 stop.Actor().piles.draw.size() == 1,
             "应在抽到首张非攻击牌后停止");

  Fight refill(card, up, {}, {kAttack}, {kSkill});
  refill.Play({kEnemy}, 1);
  refill.Check(refill.Actor().piles.hand.size() == 2 &&
                   refill.Actor().piles.draw.empty(),
               "连续抽取应能跨越洗牌");

  Fight full(card, up, {kAttack, kSkill});
  const auto& draw = full.Actor().piles.draw;
  const auto overflow = draw[draw.size() - 9];
  full.state.events.Enable(registry);
  full.Play({kEnemy}, 1, false, 0, {overflow});
  const auto events = full.state.events.BuildBatch(full.state.stamp);
  const auto moved =
      std::count_if(events.begin(), events.end(), [&](const auto& event) {
        const auto* move = std::get_if<CardMovedEvent>(&event.data);
        return move && move->player == kA && move->card.id == overflow &&
               move->from == CardZone::Draw && move->to == CardZone::Discard;
      });
  full.Check(full.Actor().piles.hand.size() == 10 && draw.size() == 3 &&
                 moved == 1 && full.Actor().roundHistory.extraDrawn == 8 &&
                 full.Actor().lastDrawn.empty(),
             "攻击牌连抽在首次溢出后停止，不把入弃牌堆的攻击牌算作实抽");

  Fight empty(card, up, {kAttack}, {});
  empty.Play({kEnemy}, 1);
  empty.Check(empty.Actor().piles.hand.size() == 1,
              "空堆时不应抽回正在结算的牌");
}

/***************************************************************************
  函数名称：CheckTopChoices
  功    能：验证堆顶选择的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、FindCardInfo、game.ExpectedHand。
 ***************************************************************************/
void CheckTopChoices(bool up) {
  for (auto id : {CardId(Ronin, 4), CardId(Ronin, 105), CardId(Colorless, 18),
                  CardId(Ironclad, 105)}) {
    const bool foresight = id == CardId(Colorless, 18);
    const bool retrieve = id == CardId(Ironclad, 105);
    const bool attack = retrieve || id == CardId(Ronin, 105);
    const int cost = foresight ? 0 : 1;
    const std::vector<EntityId> targets =
        attack ? std::vector<EntityId>{kEnemy} : std::vector<EntityId>{};
    const auto& card = *FindCardInfo(id);
    Fight game(card, up, {kSkill, kAttack}, {kSkill, kAttack, kSkill},
               {kAttack, kSkill});
    auto hand = game.ExpectedHand(foresight ? 2 : 0);
    auto draw = game.Actor().piles.draw;
    if (foresight) draw.resize(draw.size() - 2);
    auto discard = game.Actor().piles.discard;
    auto& options = retrieve ? discard : hand;
    const auto chosen = foresight ? options.back() : options.front();
    auto result = game.turns->TryPlay(kA, kCard, targets);
    game.ExpectDamage(retrieve ? (up ? 12 : 9) : attack ? (up ? 10 : 6) : 0);
    game.Check(
        game.Actor().block == (id == CardId(Ronin, 4) ? (up ? 10 : 7) : 0) &&
            game.Actor().piles.draw == draw,
        "请求选牌前应完成格挡、攻击或抽牌");
    result = game.Choose(
        result, cost, options, {chosen}, 1,
        retrieve ? TargetDomain::OwnDiscard : TargetDomain::OwnHand);
    options.erase(std::find(options.begin(), options.end(), chosen));
    draw.push_back(chosen);
    Fight::Pile exhausted;
    (foresight && !up ? exhausted : discard).push_back(kCard);
    game.CheckResolved(result, cost, discard, exhausted);
    game.Check(
        game.Actor().piles.hand == hand && game.Actor().piles.draw == draw &&
            game.Actor().roundHistory.extraDrawn == (foresight ? 2 : 0) &&
            !game.Actor().roundHistory.cardsDiscarded,
        "置顶不能改变其它实例、计作抽牌或弃牌");
    game.Check(game.turns->EndTurn(kA) == TurnResult::Applied &&
                   game.turns->EndTurn(kB) == TurnResult::Advanced &&
                   game.Actor().piles.hand == Fight::Pile{chosen},
               "下一轮应抽回置顶的同一实例");
    Fight empty(card, up, {}, {});
    empty.Play(targets, cost, foresight && !up);
    if (id == CardId(Ronin, 4))
      empty.Check(empty.Actor().block == (up ? 10 : 7), "无牌仍获格挡");
  }
}

/***************************************************************************
  函数名称：CheckIroncladChoices
  功    能：验证战士选择的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 Card、game.Actor、game.Apply。
 ***************************************************************************/
void CheckIroncladChoices(bool up) {
  const auto& brand = Card(Ironclad, "烙印");
  for (int count : {0, 2}) {
    Fight game(brand, up, std::vector<CardDefinitionId>(count, kSkill));
    game.Actor().block = 6;
    game.Apply(kActor, kStrengthStatus, 3);
    auto remaining = game.ExpectedHand();
    auto result = game.turns->TryPlay(kA, kCard, {});
    Fight::Pile exhausted;
    if (!remaining.empty()) {
      game.Check(game.Actor().hp == 99 && game.Actor().block == 6,
                 "选择前应穿过格挡失去 1 生命");
      game.ExpectStatus(kActor, kStrengthStatus, 3);
      exhausted.push_back(remaining.front());
      result = game.Choose(result, 0, remaining, exhausted);
      remaining.erase(remaining.begin());
    }
    game.CheckResolved(result, 0, {kCard}, exhausted);
    game.Check(game.Actor().hp == 99 && game.Actor().block == 6 &&
                   game.Actor().piles.hand == remaining,
               "失血或消耗手牌错误");
    game.ExpectStatus(kActor, kStrengthStatus, up ? 5 : 4);
  }
  Fight lethal(brand, up, {kSkill});
  lethal.Actor().hp = 1;
  lethal.Check(
      lethal.turns->TryPlay(kA, kCard, {}) == PlayCardResult::ActorDied &&
          !lethal.executor.pendingChoice(),
      "失血致死不应继续要求选牌");

  const auto& pact = Card(Ironclad, "燃烧契约");
  for (int count : {0, 2, 9}) {
    Fight game(pact, up, std::vector<CardDefinitionId>(count, kSkill));
    const auto hand = game.ExpectedHand();
    // 满手打出再消耗一张后只有两格；升级版第三张直接进入弃牌堆。
    const std::size_t requested = up ? 3 : 2;
    const auto drawn = count == 9 ? 2u : requested;
    const auto& draw = game.Actor().piles.draw;
    Fight::Pile discarded(draw.rbegin() + drawn, draw.rbegin() + requested);
    auto remaining = game.ExpectedHand(drawn);
    auto result = game.turns->TryPlay(kA, kCard, {});
    Fight::Pile exhausted;
    if (!hand.empty()) {
      game.Check(game.Actor().piles.draw.size() == 12, "选择消耗前不能抽牌");
      exhausted.push_back(hand.front());
      result = game.Choose(result, 1, hand, exhausted);
      remaining.erase(remaining.begin());
    }
    discarded.push_back(kCard);
    game.CheckResolved(result, 1, discarded, exhausted);
    game.Check(game.Actor().piles.hand == remaining &&
                   game.Actor().piles.draw.size() == 12 - requested &&
                   game.Actor().roundHistory.extraDrawn == drawn &&
                   game.Actor().roundHistory.cardsDiscarded == 0,
               "消耗后应实抽至上限，其余直接入弃牌堆");
  }
}

/***************************************************************************
  函数名称：CheckCoin
  功    能：验证金币的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Card、Require、drawn.Check。
 ***************************************************************************/
void CheckCoin() {
  const auto& coin = Card(CardPool::Special, "金币");
  Require(coin.id == kCoin && coin.baseCost == 2, "金币必须是固定 2 费");
  Fight drawn(coin, false, {}, {});
  drawn.Check(drawn.Actor().energy == registry.hero.baseEnergy + 1,
              "正常实抽金币应回 1 能");
  drawn.Actor().energy = 1;
  drawn.Check(drawn.turns->TryPlay(kA, kCard, {}) ==
                      PlayCardResult::InsufficientEnergy &&
                  drawn.Actor().energy == 1 &&
                  drawn.Actor().piles.hand == Fight::Pile{kCard},
              "只有 1 能不能打出金币");
  drawn.Actor().energy = 2;
  drawn.Play({}, 2, true);  // 实付两能并消耗原实例，不返能也不抽牌。
  drawn.Check(drawn.Actor().piles.hand.empty() &&
                  !drawn.Actor().roundHistory.extraDrawn,
              "打出金币不应抽牌");

  // 满手打出战略大师后只空出一格：第一枚金币进手，第二枚溢出进弃牌堆。
  Fight full(Card(Colorless, "战略大师"), false,
             std::vector<CardDefinitionId>(9, kSkill), {kAttack, kCoin, kCoin});
  full.state.events.Enable(registry);
  const auto draw = full.Actor().piles.draw;
  const auto hand = full.ExpectedHand(1);
  full.Play({}, 0, true, 1, {draw[1], draw[0]});
  std::vector<CardInstanceId> actuallyDrawn;
  for (const auto& event : full.state.events.BuildBatch(full.state.stamp)) {
    if (const auto* entry = std::get_if<CardDrawnEvent>(&event.data);
        entry && entry->player == kA) {
      actuallyDrawn.push_back(entry->card.id);
    }
  }
  full.Check(full.Actor().piles.hand == hand &&
                 full.Actor().piles.draw.empty() &&
                 full.Actor().roundHistory.extraDrawn == 1 &&
                 actuallyDrawn == Fight::Pile{draw.back()},
             "仅进手的金币计作实抽并回能，溢出的金币不触发");
}

/***************************************************************************
  函数名称：CheckResources
  功    能：验证资源的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、FindCardInfo、game.Actor。
 ***************************************************************************/
void CheckResources(bool up) {
  for (auto id : {CardId(Ironclad, 216), CardId(Ironclad, 313)}) {
    const bool offering = id == CardId(Ironclad, 313);
    const int loss = offering ? 6 : 3;
    Fight game(*FindCardInfo(id), up);
    game.Actor().block = 9;
    game.Play({}, 0, offering, !offering && up ? 3 : 2);
    game.Check(
        game.Actor().hp == 100 - loss && game.Actor().block == 9 &&
            game.Actor().piles.hand.size() == (offering ? (up ? 5u : 3u) : 0u),
        "付血不受格挡影响，祭品应在回能后抽牌");
    Fight lethal(game.card, up);
    lethal.Actor().hp = loss;
    lethal.Check(
        lethal.turns->TryPlay(kA, kCard, {}) == PlayCardResult::ActorDied &&
            lethal.Actor().energy == registry.hero.baseEnergy &&
            !lethal.Actor().roundHistory.extraDrawn,
        "致死付血不得执行回能与抽牌");
  }
  Fight ritual(Card(Ironclad, "被遗忘的仪式"), up);
  ritual.Actor().energy = 0;
  ritual.Check(ritual.turns->TryPlay(kA, kCard, {}) ==
                       PlayCardResult::InsufficientEnergy &&
                   ritual.Actor().energy == 0 &&
                   ContainsCard(ritual.Actor().piles.hand),
               "不能预支本牌的回能");
  ritual.Actor().energy = registry.hero.baseEnergy;
  ritual.Play({}, 1, true, up ? 4 : 3);
  Fight(Card(Colorless, "生产制造"), up).Play({}, 0, true, up ? 3 : 2);
  Fight adrenaline(Card(Silent, "肾上腺素"), up);
  adrenaline.Play({}, 0, true, up ? 2 : 1);
  adrenaline.Check(adrenaline.Actor().piles.hand.size() == 2,
                   "肾上腺素应抽两张");
  Fight anxious(Card(Colorless, "心神不宁"), up);
  anxious.Play({}, 0, false, up ? 3 : 2);
  anxious.Check(anxious.Actor().piles.hand.size() == (up ? 3u : 2u),
                "空手应回能并抽牌");
  Fight held(anxious.card, up, {kSkill});
  held.Play({}, 0);
  held.Check(held.Actor().piles.hand.size() == 1, "离手后非空不得触发");
  Fight(anxious.card, up).ExpectRetain(true);

  for (int hp : {70, 98}) {
    Fight poison(Card(Ronin, "饮鸩止渴"), up);
    poison.Actor().hp = hp;
    poison.Apply(kActor, kPoisonStatus, 2);
    poison.Play({}, 1, true);
    poison.Check(poison.Actor().hp == std::min(100, hp + (up ? 9 : 7)),
                 "治疗量或生命上限错误");
    poison.ExpectStatus(kActor, kPoisonStatus, 7);
    poison.ExpectStatus(kAlly, kPoisonStatus, 0);
    Fight heal(Card(Ironclad, "时候未到"), up);
    heal.Actor().hp = hp;
    heal.Play({}, 2, true);
    heal.Check(heal.Actor().hp == std::min(100, hp + (up ? 13 : 10)),
               "治疗量或生命上限错误");
  }
  const auto& spark = Card(Ronin, "灵光一现");
  Fight actual(spark, up, {CardId(Ironclad, 202)},
               {CardId(Ironclad, 202), kSkill, CardId(Ronin, 4)});
  actual.Play({}, 2, false, up ? 4 : 1);
  actual.Check(actual.Actor().roundHistory.extraDrawn == (up ? 3 : 2),
               "灵光一现实抽张数错误");
  Fight full(spark, up, std::vector<CardDefinitionId>(9, kSkill),
             {CardId(Ironclad, 202), CardId(Ronin, 4)});
  const auto overflow = full.Actor().piles.draw.front();
  const auto result = full.turns->TryPlay(kA, kCard, {});
  full.CheckResolved(result, 2, {overflow, kCard}, {}, 1);
  full.Check(full.Actor().piles.draw.empty() &&
                 full.Actor().piles.hand.size() == CardPiles::kMaxHandSize &&
                 full.Actor().roundHistory.extraDrawn == 1 &&
                 full.Actor().roundHistory.cardsDiscarded == 0,
             "满手溢出直接入弃牌堆，不计入实抽费用或弃牌次数");
  Fight(spark, up, {CardId(Ironclad, 202)}, {}).Play({}, 2);
}

/***************************************************************************
  函数名称：CheckIronclad
  功    能：验证战士的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CheckIroncladChoices、Card、manual.Play。
 ***************************************************************************/
void CheckIronclad(bool up) {
  CheckIroncladChoices(up);
  const auto& roar = Card(Ironclad, "彼岸咆哮");
  const auto damage = up ? 24 : 18;
  Fight manual(roar, up);
  manual.Play({}, 3);
  manual.ExpectDamage(damage);
  manual.Check(manual.turns->EndTurn(kA) == TurnResult::Applied &&
                   manual.turns->EndTurn(kB) == TurnResult::Advanced &&
                   manual.Actor().piles.discard == Fight::Pile{kCard} &&
                   manual.Actor().battleHistory.cardsPlayed == 1,
               "彼岸咆哮从手牌打出进入弃牌堆，不能在轮末再次触发");
  manual.ExpectDamage(damage);
  Fight automatic(Card(Ironclad, "燃烧契约"), false, {roar.id});
  automatic.state.cardInstances[1].upgraded = up;
  automatic.Play({}, 1);
  automatic.Check(
      automatic.Actor().piles.exhaust == Fight::Pile{CardInstanceId{2}} &&
          automatic.turns->EndTurn(kA) == TurnResult::Applied,
      "彼岸咆哮应由燃烧契约实际消耗");
  automatic.ExpectDamage(0);
  automatic.Check(automatic.turns->EndTurn(kB) == TurnResult::Advanced &&
                      automatic.Actor().battleHistory.cardsPlayed == 2 &&
                      automatic.Actor().piles.resolving.empty() &&
                      automatic.Actor().piles.exhaust.empty() &&
                      ContainsCard(automatic.Actor().piles.discard) &&
                      std::count(automatic.Actor().piles.discard.begin(),
                                 automatic.Actor().piles.discard.end(),
                                 CardInstanceId{2}) == 1,
                  "轮末应从消耗堆自动打出同一实例一次，打完进入弃牌堆");
  automatic.ExpectDamage(damage);
  automatic.Check(automatic.turns->EndTurn(kA) == TurnResult::Applied &&
                      automatic.turns->EndTurn(kB) == TurnResult::Advanced &&
                      automatic.Actor().battleHistory.cardsPlayed == 2,
                  "已离开消耗堆的彼岸咆哮下一轮不应再次打出");
  automatic.ExpectDamage(damage);
  CheckPlunder(up);
  for (int vulnerable : {0, 3}) {
    Fight dominate(Card(Ironclad, "主宰"), up);
    dominate.Apply(kActor, kStrengthStatus, 2);
    dominate.Apply(kEnemy, kVulnerableStatus, vulnerable);
    dominate.Play({kEnemy}, 1, true);
    const int total = vulnerable + (up ? 2 : 1);
    dominate.ExpectStatus(kEnemy, kVulnerableStatus, total);
    dominate.ExpectStatus(kActor, kStrengthStatus, 2 + total);

    Fight dismantle(Card(Ironclad, "拆卸"), up);
    dismantle.Apply(kEnemy, kVulnerableStatus, vulnerable);
    dismantle.Play({kEnemy}, 1);
    dismantle.ExpectDamage(vulnerable ? (up ? 30 : 24) : (up ? 10 : 8));

    Fight fist(Card(Ironclad, "熔融之拳"), up);
    fist.Apply(kEnemy, kVulnerableStatus, vulnerable);
    fist.Play({kEnemy}, 1, true);
    fist.ExpectDamage(vulnerable ? (up ? 21 : 15) : (up ? 14 : 10));
    fist.ExpectStatus(kEnemy, kVulnerableStatus, 2 * vulnerable);

    Fight bully(Card(Ironclad, "欺凌"), up);
    bully.Apply(kEnemy, kVulnerableStatus, vulnerable);
    bully.Play({kEnemy}, 0);
    bully.ExpectDamage(vulnerable ? (up ? 19 : 15)
                                  : 4);  // (4 + 层数 × 2/3) 再乘易伤
  }
  Fight twoHits(Card(Ironclad, "拆卸"), up);
  twoHits.Apply(kActor, kStrengthStatus, 1);
  twoHits.Apply(kEnemy, kVulnerableStatus, 1);
  twoHits.Play({kEnemy}, 1);
  twoHits.ExpectDamage(2 * (up ? 16 : 13));  // 每段独立加力量、乘易伤、取整。

  for (int block : {0, 13}) {
    Fight slam(Card(Ironclad, "全身撞击"), up);
    slam.Actor().block = block;
    slam.Play({kEnemy}, up ? 0 : 1);
    slam.ExpectDamage(block);
    slam.Check(slam.Actor().block == block, "格挡不应改变");
  }
  for (int strength : {0, 3}) {
    Fight guard(Card(Ironclad, "跃跃欲试"), up);
    guard.Apply(kActor, kStrengthStatus, strength);
    guard.Play({}, 3);
    guard.Check(
        guard.Actor().block == (up ? 16 + 8 * strength : 15 + 5 * strength),
        "格挡错误");

    Fight twin(Card(Ironclad, "双重打击"), up);
    twin.Apply(kActor, kStrengthStatus, strength);
    twin.Play({kEnemy}, 1);
    twin.ExpectDamage(2 * ((up ? 7 : 5) + strength));
  }
  Fight blood(Card(Ironclad, "御血术"), up);
  blood.Actor().block = 6;
  blood.Play({kEnemy}, 1);
  blood.Check(blood.Actor().hp == 98 && blood.Actor().block == 6,
              "自损应穿过格挡");
  blood.ExpectDamage(up ? 20 : 15);

  Fight lethal(blood.card, up);
  lethal.Actor().hp = 2;
  lethal.Check(lethal.turns.value().TryPlay(kA, kCard, {kEnemy}) ==
                       PlayCardResult::ActorDied &&
                   lethal.Actor().hp == 0,
               "自损致死应取消后续攻击");
  lethal.ExpectDamage(0);
}

/***************************************************************************
  函数名称：CheckSilentChoices
  功    能：验证猎手选择的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 Card、game.Actor、game.ExpectedHand。
 ***************************************************************************/
void CheckSilentChoices(bool up) {
  for (int count : {0, 1, 2}) {
    Fight game(Card(Silent, "生存者"), up,
               std::vector<CardDefinitionId>(count, kSkill));
    game.Actor().block = 5;
    auto hand = game.ExpectedHand();
    auto result = game.turns->TryPlay(kA, kCard, {});
    game.Check(game.Actor().block == (up ? 16 : 13), "选择前应已获得格挡");
    Fight::Pile discard;
    if (!hand.empty()) {
      discard.push_back(hand.back());
      result = game.Choose(result, 1, hand, discard);
      hand.pop_back();
    }
    discard.push_back(kCard);
    game.CheckResolved(result, 1, discard, {});
    game.Check(
        game.Actor().block == (up ? 16 : 13) && game.Actor().piles.hand == hand,
        "格挡或剩余手牌错误");
  }

  const auto drawDiscard = [&](std::string_view name, int cost, int damage,
                               std::size_t draws, std::size_t discards) {
    const auto& card = Card(Silent, name);
    std::vector<EntityId> targets;
    if (damage) targets.push_back(kEnemy);
    // 常规抽牌、满手打出时溢出入弃、仅一张可抽、抽空但有手牌、完全空牌。
    for (const auto [held, stock] :
         {std::pair{2, 6}, {9, 6}, {0, 1}, {1, 0}, {0, 0}}) {
      Fight game(card, up, std::vector<CardDefinitionId>(held, kSkill),
                 std::vector<CardDefinitionId>(stock, kAttack));
      const auto& draw = game.Actor().piles.draw;
      const auto spent = std::min(draws, draw.size());
      const auto drawn = std::min(spent, CardPiles::kMaxHandSize - held);
      const auto drawLeft = draw.size() - spent;
      Fight::Pile discard(draw.rbegin() + drawn, draw.rbegin() + spent);
      auto hand = game.ExpectedHand(drawn);
      const auto handDiscards = std::min(discards, hand.size());
      auto result = game.turns->TryPlay(kA, kCard, targets);
      game.ExpectDamage(damage);
      for (std::size_t i = 0; i < handDiscards; ++i) {
        game.Check(game.Actor().piles.discard == discard &&
                       game.Actor().piles.draw.size() == drawLeft,
                   "选择弃置前应已完成实抽和溢出移牌，上一张弃牌应已入堆");
        const auto chosen = hand.back();  // 可以选刚抽入的牌。
        result = game.Choose(result, cost, hand, {chosen});
        hand.pop_back();
        discard.push_back(chosen);
      }
      discard.push_back(kCard);
      game.CheckResolved(result, cost, discard, {});
      game.ExpectDamage(damage);
      game.Check(game.Actor().piles.hand == hand &&
                     game.Actor().piles.draw.size() == drawLeft &&
                     game.Actor().roundHistory.extraDrawn == drawn &&
                     game.Actor().roundHistory.cardsDiscarded == handDiscards,
                 "上限溢出不计实抽或从手牌弃置");
    }
  };
  drawDiscard("投掷匕首", 1, up ? 12 : 9, 1, 1);
  drawDiscard("早有准备", 0, 0, up ? 2 : 1, up ? 2 : 1);
  drawDiscard("杂技", 1, 0, up ? 4 : 3, 1);
}

/***************************************************************************
  函数名称：CheckSilent
  功    能：验证猎手的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CheckSilentChoices、Card、CardId。
 ***************************************************************************/
void CheckSilent(bool up) {
  CheckSilentChoices(up);
  Fight trick(Card(Silent, "手上技法"), up,
              {CardId(Silent, 315), kAttack, kSkill});
  trick.Play({}, 1);
  const auto block = up ? 10 : 7;
  trick.Check(trick.Actor().block == block &&
                  trick.turns->TryPlay(kA, CardInstanceId{2}, {}) ==
                      PlayCardResult::Resolved &&
                  trick.Actor().battleHistory.cardsPlayed == 3 &&
                  trick.Actor().block == block + 6 &&
                  trick.Actor().energy == registry.hero.baseEnergy - 2 &&
                  trick.Actor().piles.hand.empty(),
              "手上技法赋予的奇巧应由主动弃牌触发一次");
  trick.ExpectDamage(0);
  Fight trap(registry, Card(Silent, "刀刃陷阱"), up, {kEnemy, kSelected},
             {kShiv, kShiv, CardId(Colorless, 12)});
  const auto knives = trap.ExpectedHand();
  const auto wanted = Fight::Pile{knives[2], knives[0], knives[1]};
  trap.Check(
      trap.turns->TryPlay(kA, knives[2], {}) == PlayCardResult::Resolved &&
          trap.turns->TryPlay(kA, knives[0], {kEnemy}) ==
              PlayCardResult::Resolved &&
          trap.turns->TryPlay(kA, knives[1], {kEnemy}) ==
              PlayCardResult::Resolved &&
          trap.Actor().piles.exhaust == wanted,
      "刀刃陷阱夹具须先实际消耗两张小刀与一张非小刀");
  trap.state.events.Discard();
  const auto resultTrap = trap.turns->TryPlay(kA, kCard, {kSelected});
  trap.CheckResolved(resultTrap, 2, {kCard}, wanted);
  trap.ExpectDamage(8);
  trap.Check(trap.state.enemies[1].hp == 500 - 2 * (up ? 6 : 4),
             "自动小刀只能命中所指定的另一名敌人");
  std::vector<CardInstanceId> playedShivs;
  for (const auto& event : trap.state.events.BuildBatch(trap.state.stamp)) {
    const auto* played = std::get_if<CardPlayedEvent>(&event.data);
    if (!played || played->card.id == kCard) continue;
    trap.Check(played->player == kA && played->card.definition == kShiv &&
                   played->card.upgraded == up && played->card.energyCost == 0,
               "自动小刀应先按形态升级且不重复扣费");
    playedShivs.push_back(played->card.id);
  }
  trap.Check(playedShivs == Fight::Pile{knives[0], knives[1]},
             "自动小刀必须按原消耗顺序逐张打一遍");

  const auto& tactician = Card(Silent, "战术大师");
  Fight sly(Card(Silent, "生存者"), false, {tactician.id});
  sly.state.cardInstances[1].upgraded = up;
  sly.Play({}, 1, false, up ? 2 : 1);
  sly.Check(sly.Actor().roundHistory.cardsPlayed == 2 &&
                sly.Actor().roundHistory.cardsDiscarded == 1 &&
                sly.Actor().block == 8,
            "主动弃置战术大师应免费打出一次，归堆不再触发");
  Fight idle(tactician, up);
  idle.ExpectRetain(false);
  idle.Check(!idle.Actor().battleHistory.cardsPlayed &&
                 idle.Actor().energy == registry.hero.baseEnergy,
             "轮末自动弃牌不得触发奇巧");

  Fight nightmare(Card(Silent, "夜魇"), up, {kSkill});
  nightmare.state.cardInstances[1].upgraded = true;
  const auto selected = nightmare.ExpectedHand();
  auto result = nightmare.turns->TryPlay(kA, kCard, {});
  result = nightmare.Choose(result, up ? 2 : 3, selected, selected);
  nightmare.CheckResolved(result, up ? 2 : 3, {}, {kCard});
  nightmare.Check(nightmare.Actor().piles.hand == selected &&
                      nightmare.turns->EndTurn(kA) == TurnResult::Applied &&
                      nightmare.turns->EndTurn(kB) == TurnResult::Advanced &&
                      nightmare.state.stamp.round == 2,
                  "夜魇应原位保留所选实例到本轮结束，下一轮才生成副本");
  const auto& copies = nightmare.Actor().piles.hand;
  nightmare.Check(copies.size() == 4 &&
                      nightmare.Actor().piles.discard == selected &&
                      nightmare.Actor().roundHistory.normalDrawn == 1 &&
                      !nightmare.Actor().roundHistory.extraDrawn,
                  "夜魇应生成三张独立副本，不搬移原件或计入抽牌");
  std::set<CardInstanceId> copyIds;
  for (const auto id : copies) {
    if (nightmare.Instance(id).definition != kSkill) continue;
    nightmare.Check(id != selected.front() && nightmare.Instance(id).upgraded &&
                        nightmare.Instance(id).owner == kA &&
                        copyIds.insert(id).second,
                    "夜魇副本必须继承所选卡面且不共享实例");
  }
  nightmare.Check(copyIds.size() == 3, "夜魇副本数量错误");
  Fight noSkill(Card(Silent, "飞镖"), up, {kAttack});
  noSkill.Apply(kActor, kStrengthStatus,
                2);  // 无技能是零段，不能用 0 点攻击代替。
  noSkill.Play({kEnemy}, 1);
  noSkill.ExpectDamage(0);
  for (int strength : {0, 2}) {
    Fight darts(noSkill.card, up, {kSkill, kAttack, kSkill});
    darts.Apply(kActor, kStrengthStatus, strength);
    darts.Play({kEnemy}, 1);
    darts.ExpectDamage(
        2 * ((up ? 7 : 5) + strength));  // 同名副本逐段享受力量，不计队友。
  }
  for (int count : {0, 3, 9}) {
    std::vector<CardDefinitionId> hand(count, kSkill);
    if (!hand.empty()) hand.front() = kAttack;
    Fight cut(Card(Silent, "精确切击"), up, hand);
    cut.Play({kEnemy}, 0);
    cut.ExpectDamage(std::max(0, (up ? 16 : 13) - 2 * count));
  }
  for (int poison : {0, 4}) {
    Fight bubbles(Card(Silent, "咕嘟冒泡"), up);
    bubbles.Apply(kEnemy, kPoisonStatus, poison);
    bubbles.Play({kEnemy}, 1);
    bubbles.ExpectStatus(kEnemy, kPoisonStatus,
                         poison ? poison + (up ? 12 : 9) : 0);
  }
  Fight(Card(Silent, "蛇咬"), up).ExpectRetain(true);
}

/***************************************************************************
  函数名称：CheckPurify
  功    能：验证净化的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 Card、Fight、game.ExpectedHand。
 ***************************************************************************/
void CheckPurify(bool up) {
  const auto& card = Card(Colorless, "净化");
  Fight(card, up).ExpectRetain(true);
  const int limit = up ? 5 : 3;
  for (int count : {0, 2, limit}) {
    Fight game(card, up, std::vector<CardDefinitionId>(limit + 1, kSkill));
    auto hand = game.ExpectedHand();
    // 按与候选相反的顺序提交；被选牌依次消耗，本牌最后消耗。
    Fight::Pile exhausted(hand.rbegin(), hand.rbegin() + count);
    auto result = game.turns->TryPlay(kA, kCard, {});
    result = game.Choose(result, 0, hand, exhausted, limit);
    exhausted.push_back(kCard);
    game.CheckResolved(result, 0, {}, exhausted);
    hand.resize(hand.size() - count);
    game.Check(game.Actor().piles.hand == hand,
               "应只消耗本人选中的牌，允许不选");
  }
}

/***************************************************************************
  函数名称：CheckTemptation
  功    能：验证诱惑的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Card、Require、unused.ExpectRetain。
 ***************************************************************************/
void CheckTemptation() {
  const auto& card = Card(CardPool::Special, "诱惑");
  Require(card.id == kTemptation && card.kind == CardKind::Status &&
              card.baseCost == 0 && card.playable &&
              card.playable->base.cardClass == CardClass::Other &&
              card.playable->base.retain && !card.playable->base.ethereal &&
              card.playable->base.exhaustOnPlay &&
              card.playable->base.battleOnly &&
              card.playable->base.afterDrawGeneration &&
              !card.playable->base.unplayable,
          "诱惑应为零费、消耗、可打出且仅限战斗的保留状态牌");
  Fight unused(card, false);
  unused.ExpectRetain(true);
  unused.ExpectStatus(kActor, kPetrifyStatus, 0);
  unused.Check(unused.Actor().piles.exhaust.empty(),
               "没打出的诱惑应留手而非消耗");
  Fight game(card, false);
  const auto hand = game.ExpectedHand(3);
  game.Play({}, 0, true);
  game.Check(game.Actor().piles.hand == hand &&
                 game.Actor().roundHistory.extraDrawn == 3 &&
                 game.Actor().roundHistory.cardsPlayed == 1 &&
                 !game.Actor().roundHistory.skillsPlayed &&
                 !game.Actor().battleHistory.skillsPlayed,
             "诱惑应免费实抽三张并消耗，但不计为技能");
  game.ExpectStatus(kActor, kPetrifyStatus, 1);
  game.ExpectStatus(kAlly, kPetrifyStatus, 0);
  game.Check(game.turns->EndTurn(kA) == TurnResult::Applied &&
                 game.turns->EndTurn(kB) == TurnResult::Advanced &&
                 game.Actor().piles.hand.empty() &&
                 game.Actor().piles.draw.size() == 9 &&
                 game.state.players[1].piles.hand.size() == 1,
             "石化只扣本人下轮常规抽牌，最低为零");
  game.ExpectStatus(kActor, kPetrifyStatus, 1);
}

/***************************************************************************
  函数名称：CheckColorless
  功    能：验证无色牌的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CheckPurify、CardId、Card。
 ***************************************************************************/
void CheckColorless(bool up) {
  CheckPurify(up);
  const auto x = CardId(Colorless, 54);
  const auto unplayable = CardId(CardPool::Special, 5);
  const auto defend = CardId(Ironclad, 2);
  for (auto other : {x, unplayable}) {
    Fight plan(Card(Colorless, "预谋"), up, {other, defend}, {kAttack});
    const auto options = plan.ExpectedHand();
    const Fight::Pile selected =
        up ? Fight::Pile{options.back(), options.front()}
           : Fight::Pile{options.front()};
    auto result = plan.turns->TryPlay(kA, kCard, {});
    result = plan.Choose(result, 0, options, selected,
                         up ? CardPiles::kMaxHandSize : 1);
    plan.CheckResolved(result, 0, {kCard}, {});
    auto expected = Fight::Pile(selected.rbegin(), selected.rend());
    expected.push_back(CardInstanceId{4});
    plan.Check(plan.Actor().piles.draw == expected &&
                   plan.Instance(options.front()).costChanges.empty(),
               "预谋应按所选顺序置底，不能修改X费或禁打牌的报价");
    if (!up) continue;
    const auto id = options.back();
    const auto& form = registry.findCard(defend)->base;
    plan.Check(
        CardCostSystem::Quote(plan.Actor(), plan.Instance(id), form,
                              &plan.state) == 0 &&
            plan.turns->EndTurn(kA) == TurnResult::Applied &&
            plan.turns->EndTurn(kB) == TurnResult::Advanced &&
            plan.Actor().piles.hand == Fight::Pile{CardInstanceId{4}} &&
            plan.turns->EndTurn(kA) == TurnResult::Applied &&
            plan.turns->EndTurn(kB) == TurnResult::Advanced &&
            plan.Actor().piles.hand == Fight::Pile{id} &&
            plan.turns->TryPlay(kA, id, {}) == PlayCardResult::Resolved &&
            plan.Actor().energy == registry.hero.baseEnergy &&
            CardCostSystem::Quote(plan.Actor(), plan.Instance(id), form,
                                  &plan.state) == 1,
        "置底的固定费用牌跨轮免费一次，打出后恢复报价");
  }
  for (int count : {0, 1, 2, 3, 6}) {
    Fight sample(Card(Colorless, "探寻打击"), up, {kSkill},
                 std::vector<CardDefinitionId>(count, kAttack));
    sample.Play({kEnemy}, 1);
    sample.ExpectDamage(up ? 12 : 9);
    sample.Check(sample.Actor().piles.hand.size() == (count ? 2u : 1u),
                 "样本不足三张时也应按库存检索");
  }
  for (auto other : {kAttack, kSkill}) {
    Fight impatient(Card(Colorless, "急躁"), up, {other});
    impatient.Play({}, 0);
    const auto drawn = other == kAttack ? 0u : (up ? 3u : 2u);
    impatient.Check(impatient.Actor().piles.hand.size() == 1 + drawn,
                    "条件抽牌错误");
  }
  Fight plain(Card(Colorless, "撕碎"), up);
  plain.Play({kEnemy}, 1);
  plain.ExpectDamage(up ? 12 : 10);
  Fight rend(plain.card, up);
  rend.Apply(kEnemy, kStrengthStatus, 2);
  rend.Apply(kEnemy, kPoisonStatus, 5);
  rend.Apply(kEnemy, kWeakStatus, 4);
  rend.Apply(kEnemy, kVulnerableStatus, 3);
  rend.Play({kEnemy}, 1);
  rend.ExpectDamage(
      up ? 54 : 37);  // 三种减益，不数层数和力量；易伤再乘 1.5 向下取整。

  Fight fill(Card(Colorless, "潦草急就"), up, {kSkill, kAttack});
  fill.Play({}, 1, true);
  fill.Check(fill.Actor().piles.hand.size() == 10 &&
                 fill.Actor().piles.draw.size() == 4,
             "未准确抽至手牌上限");
  Fight(fill.card, up).ExpectRetain(up);
}

/***************************************************************************
  函数名称：CheckMissingUpgrade
  功    能：验证缺失升级的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、blind.CanPlayForm、missing.Check。
 ***************************************************************************/
void CheckMissingUpgrade() {
  // 仅测试注册表中的副本缺少升级定义，正式目录仍发布两种形态。
  /***************************************************************************
    类型名称：BaseOnlyRegistry
    功    能：保存基础值仅注册表相关的blind。
    说    明：继承 Registry，实现 findCard。
   ***************************************************************************/
  struct BaseOnlyRegistry final : Registry {
    CardInfo blind = Card(Colorless, "致盲");
    /***************************************************************************
      函数名称：BaseOnlyRegistry
      功    能：初始化 BaseOnlyRegistry 对象。
      输入参数：无。
      返 回 值：无。
      说    明：重置相应的临时状态。
     ***************************************************************************/
    BaseOnlyRegistry() { blind.playable.value().upgraded.reset(); }
    /***************************************************************************
      函数名称：findCard
      功    能：按定义编号查找牌。
      输入参数：id：卡牌定义编号。
      返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
      说    明：处理过程中调用 Registry::findCard。
     ***************************************************************************/
    const CardDefinition* findCard(CardDefinitionId id) const override {
      return id == blind.id ? &blind.playable.value() : Registry::findCard(id);
    }
  } content;
  const auto& blind = content.blind;
  Require(blind.upgradedCost == 0 && blind.CanPlayForm(false) &&
              !blind.CanPlayForm(true),
          "有升级费用但缺少升级定义时只能发布基础形态");
  Fight missing(content, blind, true, {kEnemy});
  missing.Check(!missing.turns, "缺失升级形态的实例不应通过装配");

  // 装配拒绝之外，直接验证出牌入口也不能把缺失的升级回退为基础形态。
  Fight base(content, blind, false, {kEnemy});
  base.state.cardInstances.front().upgraded = true;
  const auto result = PlayCardSystem::TryPlay(
      base.executor, kA, kCard, blind.playable.value(), {kEnemy}, &content);
  base.Check(result == PlayCardResult::InvalidContent &&
                 ContainsCard(base.Actor().piles.hand) &&
                 base.Actor().energy == content.hero.baseEnergy,
             "缺失的升级形态未被无损拒绝");
  base.ExpectStatus(kEnemy, kWeakStatus, 0);
  base.state.cardInstances.front().upgraded = false;
  base.Play({kEnemy}, 0);
  base.ExpectStatus(kEnemy, kWeakStatus, 2);
}

// 站位与 ID 大小无关；阵亡敌人夹在活敌人之间，手选目标也不是首个敌人。
/***************************************************************************
  类型名称：GroupFight
  功    能：组织分组战斗的敌人、预期敌人。
  说    明：继承 Fight，实现 Enemy、ExpectEnemy、PlayChecked。
 ***************************************************************************/
struct GroupFight : Fight {
  /***************************************************************************
    函数名称：GroupFight
    功    能：初始化 GroupFight 对象，接收候选池、名称、升级。
    输入参数：pool：可选条目的候选池；name：卡牌的显示名称；up：是否使用升级形态。
    返 回 值：无。
    说    明：处理过程中调用 Check、Enemy。
   ***************************************************************************/
  GroupFight(CardPool pool, std::string_view name, bool up)
      : Fight(registry, Card(pool, name), up,
              {kEnemy, kDead, kSelected, kLast}) {
    Check(turns.has_value(), "缺少群体测试所需的形态");
    Enemy(kDead).block = 9;
    state.players[1].block = 7;
  }

  /***************************************************************************
    函数名称：Enemy
    功    能：获取敌人信息。
    输入参数：id：实体编号。
    返 回 值：敌人状态的引用。
    说    明：以 *enemy 为依据。
   ***************************************************************************/
  EnemyState& Enemy(EntityId id) {
    auto* enemy = state.findEnemy(id);
    Check(enemy != nullptr, "敌人站位丢失");
    return *enemy;
  }
  /***************************************************************************
    函数名称：ExpectEnemy
    功    能：预期敌人。
    输入参数：id：实体编号；lost：丢失；block：格挡值，默认为 0；weak：虚弱，默认为 0；
              vulnerable：易伤，默认为 0。
    返 回 值：无。
    说    明：处理过程中调用 Enemy、Check、ExpectStatus。
   ***************************************************************************/
  void ExpectEnemy(EntityId id, int lost, int block = 0, int weak = 0,
                   int vulnerable = 0) {
    const auto& enemy = Enemy(id);
    Check(enemy.hp == enemy.maxHp - lost && enemy.block == block,
          "敌人 " + std::to_string(static_cast<unsigned>(id)) +
              " 扣血或格挡错误");
    ExpectStatus(id, kWeakStatus, weak);
    ExpectStatus(id, kVulnerableStatus, vulnerable);
  }
  /***************************************************************************
    函数名称：PlayChecked
    功    能：出牌已检查。
    输入参数：targets：按选择顺序提供的目标集合；cost：本次所需的费用；exhaust：是否消耗，
              默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 StatusSystem::Stacks、state.events.Discard、reject。
   ***************************************************************************/
  void PlayChecked(const std::vector<EntityId>& targets, int cost,
                   bool exhaust = false) {
    const auto weak = StatusSystem::Stacks(state, kActor, kWeakStatus);
    state.events.Discard();  // 忽略开场与初始状态准备事件。
    const auto reject = [&](const std::vector<EntityId>& invalid) {
      Check(
          turns->TryPlay(kA, kCard, invalid) == PlayCardResult::InvalidTarget &&
              executor.canBegin() &&
              Actor().energy == registry.hero.baseEnergy &&
              Actor().piles.hand == Pile{kCard} &&
              Actor().piles.resolving.empty(),
          "非法目标未被无损拒绝");
    };
    if (targets.empty())
      reject({kSelected});
    else
      reject({});
    reject({kAlly});
    reject({kDead});
    reject({EntityId{999}});
    reject({kEnemy, kLast});
    Check(state.events.BuildBatch(state.stamp).empty(),
          "非法目标不应产生战斗事件");
    Play(targets, cost, exhaust);
    const auto& ally = state.players[1];
    const auto& dead = Enemy(kDead);
    Check(ally.hp == ally.maxHp && ally.block == 7 && ally.statuses.empty() &&
              Actor().hp == Actor().maxHp && Actor().block == 0 &&
              StatusSystem::Stacks(state, kActor, kWeakStatus) == weak,
          "敌方效果波及了玩家");
    ExpectStatus(kActor, kVulnerableStatus, 0);
    Check(dead.hp == 0 && dead.block == 9 && dead.statuses.empty(),
          "群体效果波及了已死亡敌人");
  }
  // 仅凭最终生命无法区分先单体再群攻与反序，核对核心实际提交的逐段事件。
  /***************************************************************************
    函数名称：ExpectOrder
    功    能：预期顺序。
    输入参数：hits：命中；weakened：实体编号列表参数，默认为 {}。
    返 回 值：无。
    说    明：处理过程中调用 state.events.BuildBatch、Check。
   ***************************************************************************/
  void ExpectOrder(const std::vector<std::pair<EntityId, int>>& hits,
                   const std::vector<EntityId>& weakened = {}) const {
    std::vector<std::pair<EntityId, int>> damage;
    std::vector<EntityId> weak;
    for (const auto& event : state.events.BuildBatch(state.stamp)) {
      if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data)) {
        Check(weak.empty() && hit->source == kActor &&
                  hit->kind == DamageKind::Attack,
              "应先完成全部普通攻击再施加虚弱");
        damage.emplace_back(hit->target, hit->blockAbsorbed + hit->hpLost);
      } else if (const auto* status =
                     std::get_if<StatusChangedEvent>(&event.data)) {
        Check(status->status == kWeakStatus, "出现非预期状态效果");
        weak.push_back(status->target);
      }
    }
    Check(damage == hits && weak == weakened,
          "各段伤害、站位顺序或存活目标错误");
  }
};

/***************************************************************************
  函数名称：CheckPlayers
  功    能：验证玩家的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 Card、CardId、team.Play。
 ***************************************************************************/
void CheckPlayers(bool up) {
  for (auto name : {"调制", "夹击"}) {
    const auto& card = Card(Silent, name);
    const bool poison = card.id == CardId(Silent, 402);
    Fight team(registry, card, up, {kEnemy, kSelected}, {kAttack});
    if (poison)
      team.Play({kAlly}, 0);
    else
      team.Play({kSelected}, up ? 1 : 2);
    team.Check(team.turns->TryPlay(kA, CardInstanceId{2}, {kSelected}) ==
                       PlayCardResult::Resolved &&
                   team.state.enemies[1].hp == 493,
               "队友攻击增益不应作用于施放者");
    team.ExpectStatus(kSelected, kPoisonStatus, 0);
    const auto allyAttack = team.state.players[1].piles.hand.back();
    team.Check(team.turns->TryPlay(kB, allyAttack, {kSelected}) ==
                       PlayCardResult::Resolved &&
                   team.state.enemies[1].hp == 493 - (poison ? 7 : 14),
               "队友实际攻击伤害不符");
    team.ExpectStatus(kSelected, kPoisonStatus, poison ? (up ? 4 : 3) : 0);
    team.ExpectStatus(kEnemy, kPoisonStatus, 0);
    team.ExpectDamage(0);
  }
  Fight blaze(Card(Ironclad, "炽焰"), up);
  blaze.Play({kAlly}, 2);
  blaze.ExpectStatus(kActor, kStrengthStatus, 0);
  blaze.ExpectStatus(kAlly, kStrengthStatus, up ? 7 : 5);
  Fight shield(Card(Ironclad, "恶魔护盾"), up);
  shield.Actor().block = 15;
  shield.state.players[1].block = 2;
  shield.Apply(kAlly, kDexterityStatus, 6);
  shield.Play({kAlly}, 0, !up);
  shield.Check(shield.Actor().hp == 99 && shield.Actor().block == 15 &&
                   shield.state.players[1].block == 17,
               "队友获得直接格挡，不扣施放者格挡且不读队友敏捷");
  Fight fade(Card(Silent, "消影"), up);
  fade.Play({kAlly}, 0);
  fade.ExpectStatus(kActor, kTemporaryDexterityStatus, 0);
  fade.ExpectStatus(kAlly, kTemporaryDexterityStatus, up ? 9 : 6);
  Fight(fade.card, up).ExpectRetain(true);
  Fight noAlly(shield.card, up);
  auto& dead = noAlly.state.players[1];
  dead.hp = 0;
  dead.ready = true;
  dead.piles = {};
  auto& instances = noAlly.state.cardInstances;
  instances.erase(
      std::remove_if(instances.begin(), instances.end(),
                     [](const auto& card) { return card.owner == kB; }),
      instances.end());
  noAlly.Check(noAlly.turns->TryPlay(kA, kCard, {kAlly}) ==
                       PlayCardResult::InvalidTarget &&
                   noAlly.Actor().hp == 100,
               "阵亡队友不是合法目标，不能付血");
}

/***************************************************************************
  函数名称：CheckTemporaryStats
  功    能：验证临时统计的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 Card、CardId、strike.Apply。
 ***************************************************************************/
void CheckTemporaryStats(bool up) {
  Fight strike(Card(Ironclad, "预备打击"), up, {CardId(Ironclad, 221)});
  strike.Apply(kActor, kStrengthStatus, 2);
  strike.Play({kEnemy}, 1);
  strike.ExpectDamage(up ? 11 : 9);
  strike.ExpectStatus(kActor, kTemporaryStrengthStatus, up ? 4 : 3);
  strike.Check(strike.turns->TryPlay(kA, CardInstanceId{2}, {}) ==
                       PlayCardResult::Resolved &&
                   strike.Actor().block == (up ? 45 : 40),
               "跃跃欲试应合计永久与临时力量");
  Fight wrist(Card(Ronin, "手腕打击"), up);
  wrist.Apply(kEnemy, kStrengthStatus, 1);
  wrist.Play({kEnemy}, 1);
  wrist.ExpectDamage(up ? 8 : 6);
  wrist.ExpectStatus(kEnemy, kTemporaryStrengthStatus, up ? -3 : -2);
  Fight mangle(Card(Ironclad, "凌虐"), up);
  mangle.Play({kEnemy}, 3);
  mangle.ExpectDamage(up ? 26 : 20);
  mangle.ExpectStatus(kEnemy, kTemporaryStrengthStatus, up ? -15 : -10);
  Fight anticipate(Card(Silent, "预判"), up, {kSkill});
  anticipate.Play({}, 0);
  anticipate.ExpectStatus(kActor, kTemporaryDexterityStatus, up ? 4 : 2);
  anticipate.Check(anticipate.turns->TryPlay(kA, CardInstanceId{2}, {}) ==
                           PlayCardResult::Resolved &&
                       anticipate.Actor().block == (up ? 10 : 8),
                   "预判应实际增加技能格挡");
  GroupFight shackles(Colorless, "黑暗镣铐", up);
  shackles.Apply(kSelected, kStrengthStatus, 3);
  shackles.PlayChecked({kSelected}, 0, true);
  shackles.ExpectStatus(kSelected, kTemporaryStrengthStatus, up ? -15 : -9);
  for (auto id : {kEnemy, kLast})
    shackles.ExpectStatus(id, kTemporaryStrengthStatus, 0);
  for (Fight* fight :
       std::vector<Fight*>{&strike, &wrist, &mangle, &anticipate, &shackles}) {
    fight->Check(fight->turns->EndTurn(kA) == TurnResult::Applied &&
                     fight->turns->EndTurn(kB) == TurnResult::Advanced,
                 "临时属性到期推进失败");
    fight->ExpectStatus(kActor, kTemporaryStrengthStatus, 0);
    fight->ExpectStatus(kActor, kTemporaryDexterityStatus, 0);
    fight->ExpectStatus(kEnemy, kTemporaryStrengthStatus, 0);
  }
  shackles.ExpectStatus(kSelected, kTemporaryStrengthStatus, 0);
  shackles.ExpectStatus(kSelected, kStrengthStatus, 3);
  strike.ExpectStatus(kActor, kStrengthStatus, 2);
  wrist.ExpectStatus(kEnemy, kStrengthStatus, 1);
  GroupFight wail(Silent, "尖啸", up);
  wail.Apply(kSelected, kArtifactStatus, 1);
  wail.PlayChecked({}, 1, true);
  wail.ExpectStatus(kSelected, kArtifactStatus, 0);
  wail.ExpectStatus(kSelected, kTemporaryStrengthStatus, 0);
  for (auto id : {kEnemy, kLast})
    wail.ExpectStatus(id, kTemporaryStrengthStatus, up ? -8 : -6);
}

/***************************************************************************
  函数名称：CheckP6Targets
  功    能：验证P6目标集合的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 slash.Enemy、slash.PlayChecked、slash.ExpectOrder。
 ***************************************************************************/
void CheckP6Targets(bool up) {
  const int damage = up ? 11 : 8;
  GroupFight slash(Colorless, "万向斩", up);
  slash.Enemy(kSelected).hp = damage;
  slash.PlayChecked({kSelected}, 0);
  slash.ExpectOrder({{kSelected, damage}, {kEnemy, damage}, {kLast, damage}});
  GroupFight survive(Colorless, "万向斩", up);
  survive.PlayChecked({kLast}, 0);
  survive.ExpectOrder({{kLast, damage}, {kEnemy, damage}, {kSelected, damage}});

  GroupFight sword(Ironclad, "飞剑回旋镖", up);
  for (auto id : {kEnemy, kSelected, kLast}) sword.Enemy(id).hp = 3;
  // 留一名高生命敌人，避免全灭中止，多次选择不能重复攻击已死目标。
  sword.Enemy(kLast).hp = 100;
  sword.PlayChecked({}, 1);
  const int segments = up ? 4 : 3;
  sword.Check(sword.Enemy(kEnemy).hp + sword.Enemy(kSelected).hp +
                      sword.Enemy(kLast).hp ==
                  106 - segments * 3,
              "每段应重新选择存活敌人");
  GroupFight flask(Silent, "弹跳药瓶", up);
  GroupFight replay(Silent, "弹跳药瓶", up);
  flask.PlayChecked({}, 2);
  replay.PlayChecked({}, 2);
  int total = 0;
  for (auto id : {kEnemy, kSelected, kLast}) {
    const int count =
        StatusSystem::Stacks(flask.state, id, kPoisonStatus).value();
    replay.ExpectStatus(id, kPoisonStatus, count);
    flask.Check(count % 3 == 0, "每段应恰给三层毒");
    total += count;
  }
  flask.Check(total == 3 * segments, "随机施毒段数错误");
}

/***************************************************************************
  函数名称：CheckGroupSkills
  功    能：验证分组技能的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 game.Enemy、game.PlayChecked、game.ExpectEnemy。
 ***************************************************************************/
void CheckGroupSkills(bool up) {
  for (const auto& [name, status] :
       {std::pair{"致盲", kWeakStatus}, {"绊倒", kVulnerableStatus}}) {
    GroupFight game(Colorless, name, up);
    game.Enemy(kSelected).block = 6;
    if (up)
      game.PlayChecked({}, 0);
    else
      game.PlayChecked({kSelected}, 0);
    for (auto id : {kEnemy, kSelected, kLast}) {
      const int stacks = up || id == kSelected ? 2 : 0;
      game.ExpectEnemy(id, 0, id == kSelected ? 6 : 0,
                       status == kWeakStatus ? stacks : 0,
                       status == kVulnerableStatus ? stacks : 0);
    }
  }
  GroupFight wave(Colorless, "震荡波", up);
  wave.Apply(kEnemy, kWeakStatus, 1);
  wave.Apply(kLast, kVulnerableStatus, 2);
  wave.Enemy(kSelected).block = 8;
  wave.PlayChecked({}, 2, true);
  const int stacks = up ? 5 : 3;
  wave.ExpectEnemy(kEnemy, 0, 0, stacks + 1, stacks);
  wave.ExpectEnemy(kSelected, 0, 8, stacks, stacks);
  wave.ExpectEnemy(kLast, 0, 0, stacks, stacks + 2);
}

/***************************************************************************
  函数名称：CheckGroupAttacks
  功    能：验证分组攻击的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 slash.Enemy、slash.PlayChecked、slash.ExpectOrder。
 ***************************************************************************/
void CheckGroupAttacks(bool up) {
  const int echo = up ? 13 : 10;
  for (int waves : {1, 2}) {
    GroupFight slash(Silent, "回响斩击", up);
    slash.Enemy(kEnemy).hp = echo;
    slash.Enemy(kSelected).hp = waves * echo;
    slash.PlayChecked({}, 1);
    std::vector<std::pair<EntityId, int>> hits{
        {kEnemy, echo}, {kSelected, echo}, {kLast, echo}};
    if (waves == 2) hits.emplace_back(kSelected, echo);
    hits.emplace_back(kLast, echo);
    hits.emplace_back(kLast, echo);
    slash.ExpectOrder(hits);  // 首轮双杀与追加轮再杀均只多结算两轮。
    slash.ExpectEnemy(kLast, 3 * echo);
  }
  GroupFight fan(Silent, "刀扇", up);
  fan.Play({}, 2);
  fan.ExpectStatus(kActor, kFanStatus, 1);
  fan.ExpectStatus(kAlly, kFanStatus, 0);
  const auto knives = fan.Actor().piles.hand;
  fan.Check(knives.size() == (up ? 5u : 4u), "刀扇应生成4/5张小刀");
  for (auto id : knives) {
    const auto& knife = fan.Instance(id);
    fan.Check(knife.owner == kA && knife.definition == kShiv && !knife.upgraded,
              "刀扇只能生成本人普通小刀");
  }
  fan.state.events.Discard();
  const auto rng = fan.Actor().effectRandom;
  fan.Check(fan.turns->TryPlay(kA, knives.front(), {kSelected}) ==
                    PlayCardResult::InvalidTarget &&
                fan.turns->TryPlay(kA, knives.front(), {}) ==
                    PlayCardResult::Resolved &&
                fan.Actor().piles.exhaust == Fight::Pile{knives.front()} &&
                fan.Actor().effectRandom == rng,
            "刀扇下的小刀无须选敌且不应消耗随机数");
  fan.ExpectOrder({{kEnemy, 4}, {kSelected, 4}, {kLast, 4}});

  GroupFight rush(Ironclad, "突破", up);
  rush.Actor().block = 10;
  rush.Play({}, 1);
  rush.Check(
      rush.Actor().hp == rush.Actor().maxHp - 1 && rush.Actor().block == 10,
      "突破先付生命，不消耗格挡");
  GroupFight lethalCost(Ironclad, "突破", up);
  lethalCost.Actor().hp = 1;
  lethalCost.Check(
      lethalCost.turns->TryPlay(kA, kCard, {}) == PlayCardResult::ActorDied,
      "突破付血致死时不能继续群攻");
  GroupFight thunder(Ironclad, "闪电霹雳", up);
  thunder.PlayChecked({}, 1);
  GroupFight fire(Ironclad, "焚烧", up);
  fire.Apply(kActor, kStrengthStatus, 1);
  fire.PlayChecked({}, 1);
  GroupFight daggers(Silent, "匕首雨", up);
  daggers.Apply(kActor, kStrengthStatus, 2);
  daggers.PlayChecked({}, 1);
  GroupFight mist(Silent, "迷雾", up);
  mist.PlayChecked({}, 2);
  for (auto id : {kEnemy, kSelected, kLast}) {
    rush.ExpectEnemy(id, up ? 13 : 9);
    lethalCost.ExpectEnemy(id, 0);
    thunder.ExpectEnemy(id, up ? 7 : 4, 0, 0, 1);
    fire.ExpectEnemy(id, 3 * (up ? 5 : 4));
    daggers.ExpectEnemy(id, 2 * (up ? 8 : 6));
    mist.ExpectEnemy(id, 0, 0, up ? 2 : 1);
    mist.ExpectStatus(id, kPoisonStatus, up ? 6 : 4);
  }
  const int hit = up ? 6 : 4, splash = up ? 4 : 3, weak = up ? 2 : 1;
  GroupFight cut(Ronin, "斗笠切击", up);
  cut.Enemy(kEnemy).block = 9;
  cut.Enemy(kSelected).hp = hit;
  cut.Apply(kLast, kWeakStatus, 2);
  cut.PlayChecked({}, 1);
  cut.ExpectEnemy(kEnemy, 0, 9 - hit, weak);  // 全挡也应受到虚弱。
  cut.Check(
      cut.Enemy(kSelected).hp == 0 && cut.Enemy(kSelected).statuses.empty(),
      "伤害致死的目标不应再被施加虚弱");
  cut.ExpectEnemy(kLast, hit, 0, 2 + weak);

  GroupFight chain(Ronin, "连环斩击", up);
  chain.PlayChecked({kSelected}, 1);
  chain.ExpectEnemy(kEnemy, splash);
  chain.ExpectEnemy(kSelected, hit + splash);
  chain.ExpectEnemy(kLast, splash);

  GroupFight lethal(Ronin, "连环斩击", up);
  lethal.Enemy(kSelected).hp = hit;
  lethal.PlayChecked({kSelected}, 1);
  lethal.Check(lethal.Enemy(kSelected).hp == 0, "首段应击杀指定敌人");
  lethal.ExpectEnemy(kEnemy, splash);
  lethal.ExpectEnemy(kLast, splash);
  cut.ExpectOrder({{kEnemy, hit}, {kSelected, hit}, {kLast, hit}},
                  {kEnemy, kLast});
  chain.ExpectOrder({{kSelected, hit},
                     {kEnemy, splash},
                     {kSelected, splash},
                     {kLast, splash}});
  lethal.ExpectOrder({{kSelected, hit}, {kEnemy, splash}, {kLast, splash}});

  // 每段先加力量，再合并虚弱和各目标的易伤并向下取整，格挡由每个目标独立承担。
  GroupFight modified(Ronin, "连环斩击", up);
  modified.Apply(kActor, kStrengthStatus, 2);
  modified.Apply(kActor, kWeakStatus, 1);
  modified.Apply(kSelected, kVulnerableStatus, 1);
  modified.Apply(kLast, kVulnerableStatus, 2);
  modified.Enemy(kSelected).block = 8;
  modified.Enemy(kLast).block = 10;
  modified.PlayChecked({kSelected}, 1);
  modified.ExpectEnemy(kEnemy, up ? 4 : 3);
  modified.ExpectEnemy(kSelected, (up ? 9 + 6 : 6 + 5) - 8, 0, 0, 1);
  modified.ExpectEnemy(kLast, 0, 10 - (up ? 6 : 5), 0, 2);

  GroupFight single(Colorless, "迅捷打击", up);
  single.PlayChecked({kSelected}, 0);
  single.ExpectEnemy(kEnemy, 0);
  single.ExpectEnemy(kSelected, up ? 10 : 7);
  single.ExpectEnemy(kLast, 0);
}

/***************************************************************************
  函数名称：CheckHistoryCards
  功    能：验证历史卡牌的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 Card、alone.Play、alone.ExpectDamage。
 ***************************************************************************/
void CheckHistoryCards(bool up) {
  const auto& perfect = Card(Ironclad, "完美打击");
  Fight alone(perfect, up, {}, {});
  alone.Play({kEnemy}, 2);
  alone.ExpectDamage(up ? 9 : 8);
  const auto strike = CardId(Ironclad, 1);
  Fight mixed(
      perfect, up, {strike, strike, kSkill}, {CardId(Ironclad, 109), kSkill},
      {CardId(Colorless, 53), CardId(Ironclad, 113), CardId(Ironclad, 103)});
  auto& piles = mixed.Actor().piles;
  piles.exhaust.push_back(piles.hand.front());
  piles.hand.erase(piles.hand.begin());
  auto expected = piles.discard;
  expected.push_back(kCard);
  const auto result = mixed.turns->TryPlay(kA, kCard, {kEnemy});
  mixed.CheckResolved(result, 2, expected, {CardInstanceId{2}});
  mixed.ExpectDamage(6 + 6 * (up ? 3 : 2));

  const auto& memento = Card(Silent, "铭记死亡");
  Fight zero(memento, up);
  zero.Play({kEnemy}, 1);
  zero.ExpectDamage(up ? 11 : 9);
  Fight discard(Card(Silent, "早有准备"), true, {memento.id},
                {kSkill, kAttack});
  discard.state.cardInstances.at(1).upgraded = up;
  discard.Play({}, 0);
  discard.Check(discard.Actor().roundHistory.cardsDiscarded == 2 &&
                    discard.Actor().piles.discard.size() == 3 &&
                    discard.turns->TryPlay(kA, CardInstanceId{2}, {kEnemy}) ==
                        PlayCardResult::Resolved,
                "主动弃两张与出牌归堆必须分开");
  discard.ExpectDamage(up ? 21 : 17);

  const auto& murder = Card(Silent, "谋杀");
  Fight first(murder, up);
  first.Play({kEnemy}, up ? 2 : 3);
  first.ExpectDamage(2);  // 首轮实际抽到本牌，队友的抽牌不算。
  Fight unpaid(murder, up);
  const auto energy = up ? 1 : 2;
  unpaid.Actor().energy = energy;
  unpaid.Check(unpaid.turns->TryPlay(kA, kCard, {kEnemy}) ==
                       PlayCardResult::InsufficientEnergy &&
                   unpaid.Actor().energy == energy &&
                   ContainsCard(unpaid.Actor().piles.hand) &&
                   !unpaid.Actor().battleHistory.cardsPlayed,
               "费用不足不得改变实例、能量或出牌历史");
  unpaid.ExpectDamage(0);

  // 首轮抽后空翻，额外抽两张；次轮正常抽到谋杀。只打指定目标。
  Fight draw(registry, Card(Silent, "后空翻"), false, {kEnemy, kLast}, {},
             {murder.id, kAttack, kSkill});
  draw.state.cardInstances.at(1).upgraded = up;
  draw.Play({}, 1);
  draw.Check(draw.turns->EndTurn(kA) == TurnResult::Applied &&
                 draw.turns->EndTurn(kB) == TurnResult::Advanced &&
                 draw.Actor().battleHistory.normalDrawn == 2 &&
                 draw.Actor().battleHistory.extraDrawn == 2 &&
                 draw.turns->TryPlay(kA, CardInstanceId{2}, {kLast}) ==
                     PlayCardResult::Resolved &&
                 draw.Actor().energy == 20 - (up ? 2 : 3) &&
                 draw.state.enemies[1].hp == 495,
             "谋杀应合计本人跨轮实抽，升级仅降费");
  draw.ExpectDamage(0);

  // 只有一张库存时，抽二只计实际入手的一张。
  Fight shortDraw(Card(Silent, "后空翻"), false, {}, {murder.id});
  shortDraw.state.cardInstances.at(1).upgraded = up;
  shortDraw.Play({}, 1);
  shortDraw.Check(shortDraw.turns->TryPlay(kA, CardInstanceId{2}, {kEnemy}) ==
                      PlayCardResult::Resolved,
                  "少抽后的谋杀未能打出");
  shortDraw.ExpectDamage(3);

  const auto& spite = Card(Ironclad, "怨恨");
  const auto& eye = Card(Ironclad, "邪眼");
  // 祭品同时付血、消耗；同一轮打出两张牌，检验按段加成。
  Fight game(Card(Ironclad, "祭品"), false, {}, {eye.id, spite.id, kSkill});
  game.state.cardInstances.at(1).upgraded = up;
  game.state.cardInstances.at(2).upgraded = up;
  game.Play({}, 0, true, 2);
  game.Apply(kActor, kStrengthStatus, 2);
  game.Apply(kActor, kDexterityStatus, 1);
  game.Check(game.turns->TryPlay(kA, CardInstanceId{3}, {kEnemy}) ==
                     PlayCardResult::Resolved &&
                 game.turns->TryPlay(kA, CardInstanceId{2}, {}) ==
                     PlayCardResult::Resolved &&
                 game.Actor().block == 2 * (up ? 12 : 9),
             "邪眼应分两段获得格挡");
  game.ExpectDamage((up ? 3 : 2) * 7);

  // 上一轮的付血与消耗仍在整场历史里，不能使本轮的两种条件成立。
  for (const auto id : {spite.id, eye.id}) {
    Fight reset(Card(Ironclad, "祭品"), false, {},
                {id, kSkill, kSkill, kSkill});
    reset.state.cardInstances.at(1).upgraded = up;
    reset.Play({}, 0, true, 2);
    const auto targets = id == spite.id ? std::vector<EntityId>{kEnemy}
                                        : std::vector<EntityId>{};
    reset.Check(reset.turns->EndTurn(kA) == TurnResult::Applied &&
                    reset.turns->EndTurn(kB) == TurnResult::Advanced &&
                    reset.turns->TryPlay(kA, CardInstanceId{2}, targets) ==
                        PlayCardResult::Resolved &&
                    reset.Actor().block == (id == eye.id ? (up ? 11 : 8) : 0),
                "邪眼误计上轮消耗");
    reset.ExpectDamage(id == spite.id ? 5 : 0);
  }
}

/***************************************************************************
  函数名称：CheckP6Counters
  功    能：验证P6计数器的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CheckHistoryCards、Card、first.Play。
 ***************************************************************************/
void CheckP6Counters(bool up) {
  CheckHistoryCards(up);
  Fight first(Card(Colorless, "金斧"), up);
  first.Play({kEnemy}, 1);
  first.ExpectDamage(0);
  Fight(first.card, up).ExpectRetain(up);
  // 先打多段牌，再跨轮抽到金斧；两段只算一次，不计队友和金斧本身。
  Fight chain(Card(Ironclad, "双重打击"), false, {}, {first.card.id});
  chain.state.cardInstances.at(1).upgraded = up;
  chain.Play({kEnemy}, 1);
  chain.Check(
      chain.turns->TryPlay(kB, chain.state.players[1].piles.hand.front(), {}) ==
              PlayCardResult::Resolved &&
          chain.turns->EndTurn(kA) == TurnResult::Applied &&
          chain.turns->EndTurn(kB) == TurnResult::Advanced &&
          chain.turns->TryPlay(kA, CardInstanceId{2}, {kEnemy}) ==
              PlayCardResult::Resolved &&
          chain.Actor().battleHistory.cardsPlayed == 2,
      "金斧跨轮计数错误");
  chain.ExpectDamage(11);
  for (int count : {2, 3}) {
    for (auto name : {"灰烬打击", "契约终结"}) {
      const auto& card = Card(Ironclad, name);
      const bool single = card.id == CardId(Ironclad, 201);
      Fight game(registry, card, up, {kEnemy, kLast},
                 std::vector<CardDefinitionId>(count, kSkill));
      auto& piles = game.Actor().piles;
      piles.exhaust.assign(piles.hand.begin(), piles.hand.end() - 1);
      piles.hand = {kCard};
      const auto result = single ? game.turns->TryPlay(kA, kCard, {kEnemy})
                                 : game.turns->TryPlay(kA, kCard, {});
      game.CheckResolved(result, single ? 1 : 0, {kCard}, piles.exhaust);
      const int all = !single && count >= 3 ? (up ? 24 : 18) : 0;
      game.ExpectDamage(single ? 6 + count * (up ? 4 : 3) : all);
      game.Check(game.state.enemies[1].hp == 500 - all,
                 "按本人当前消耗堆判定群体攻击");
    }
  }
  Fight mirage(registry, Card(Silent, "蜃景"), up, {kEnemy, kDead, kSelected});
  mirage.Apply(kActor, kPoisonStatus, 5);
  mirage.Apply(kAlly, kPoisonStatus, 8);
  mirage.Apply(kEnemy, kPoisonStatus, 2);
  mirage.Apply(kSelected, kPoisonStatus, 4);
  mirage.Play({}, 1, !up);
  mirage.Check(mirage.Actor().block == 6, "蜃景只能合计存活敌人的中毒");
  Fight debuffs(Card(Colorless, "撕碎"), up);
  debuffs.Apply(kEnemy, kTemporaryStrengthStatus, -4);
  debuffs.Apply(kEnemy, kDexterityStatus, -2);
  debuffs.Apply(kEnemy, kFrailStatus, 2);
  debuffs.Apply(kEnemy, kRendStatus, 3);
  debuffs.Play({kEnemy}, 1);
  debuffs.ExpectDamage(up ? 44 : 30);
  for (const auto& stock :
       std::vector<std::vector<CardDefinitionId>>{{}, {kAttack}, {kSkill}}) {
    Fight escape(Card(Silent, "逃脱计划"), up, {kSkill}, stock);
    escape.Play({}, 0);
    const bool skill = !stock.empty() && stock.front() == kSkill;
    escape.Check(escape.Actor().block == (skill ? (up ? 5 : 3) : 0) &&
                     escape.Actor().piles.hand.size() == 1 + stock.size(),
                 "应只检查本次实抽的牌");
  }
}

/***************************************************************************
  函数名称：CheckMerchantCards
  功    能：验证商人卡牌的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、FindCardInfo、Require。
 ***************************************************************************/
void CheckMerchantCards() {
  for (const int base : {11, 21}) {
    DeckEntry entry{CardId(CardPool::Event, base), false};
    for (int tier = 0; tier < 3; ++tier) {
      const auto* info = FindCardInfo(entry.definition);
      Require(info && info->id == CardId(CardPool::Event, base + tier) &&
                  !entry.upgraded,
              "事件牌升级分支或阶数错误");
      Fight card(*info, false);
      card.Play({kEnemy}, base == 11 ? 1 : 2);
      if (base == 11) {
        const int value = tier == 0 ? 7 : tier == 1 ? 10 : 14;
        card.ExpectDamage(value);
        card.Check(card.Actor().block == value, "三阶铁斩波格挡错误");
      } else {
        card.ExpectDamage(10 + 4 * tier);
        card.ExpectStatus(kEnemy, kVulnerableStatus, 2 + tier);
      }
      const auto next = NextCardUpgrade(entry);
      Require(next.has_value() == (tier < 2), "终阶必须禁止再次升级");
      if (next) entry = *next;
    }
  }
}

/***************************************************************************
  函数名称：CheckFocus
  功    能：验证专注的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 Card、CardId、combo.Play。
 ***************************************************************************/
void CheckFocus(bool up) {
  const auto& thrust = Card(Ronin, "突刺");
  Fight combo(Card(Ronin, "凝神"), up, {thrust.id, CardId(Ronin, 1)});
  combo.Play({}, up ? 0 : 1);
  combo.ExpectStatus(kActor, kFocusStatus, 2);
  combo.ExpectStatus(kActor, kStrengthStatus, 0);
  combo.Check(combo.turns->TryPlay(kA, CardInstanceId{2}, {kEnemy}) ==
                  PlayCardResult::Resolved,
              "凝神后突刺失败");
  combo.ExpectDamage(8 + 2);  // 先伤害，此时目标还没有撕裂。
  combo.ExpectStatus(kEnemy, kRendStatus, 1);
  combo.Check(combo.turns->TryPlay(kA, CardInstanceId{3}, {kEnemy}) ==
                  PlayCardResult::Resolved,
              "撕裂后的打击失败");
  combo.ExpectDamage(8 + 2 + 6 + 4);
  combo.Check(combo.turns->EndTurn(kA) == TurnResult::Applied,
              "本人结束回合失败");
  combo.ExpectStatus(kEnemy, kRendStatus, 1);
  combo.Check(combo.turns->EndTurn(kB) == TurnResult::Advanced, "专注跨轮失败");
  combo.ExpectStatus(kEnemy, kRendStatus, 0);
  combo.ExpectStatus(kActor, kFocusStatus, 2);

  /***************************************************************************
    类型名称：Attacker
    功    能：组织攻击者的计划。
    说    明：继承 Registry，实现 plan。
   ***************************************************************************/
  struct Attacker final : Registry {
    /***************************************************************************
      函数名称：plan
      功    能：根据当前战斗信息生成敌人行动计划。
      输入参数：未命名参数：用于规划的只读敌方决策视图；未命名参数：由核心提供的随机源。
      返 回 值：包含招式和目标的敌方计划。
      说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
     ***************************************************************************/
    EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const override {
      return {1,
              EnemyTargetPolicy::Fixed,
              {kActor},
              {PrimitiveEffectSpec{TargetBinding::IntentTargets,
                                   DealDamageSpec{5}}}};
    }
  } attacker;
  for (int block : {4, 5}) {
    Fight hit(attacker, combo.card, up, {kEnemy}, {CardId(Ironclad, 216)},
              {kSkill});
    hit.Play({}, up ? 0 : 1);
    hit.Check(hit.turns->TryPlay(kA, CardInstanceId{2}, {}) ==
                  PlayCardResult::Resolved,
              "放血失败");
    hit.ExpectStatus(kActor, kFocusStatus, 2);
    hit.Apply(kActor, kPoisonStatus, 1);
    hit.Actor().block = block;
    hit.Check(hit.turns->EndTurn(kA) == TurnResult::Applied &&
                  hit.turns->EndTurn(kB) == TurnResult::Advanced &&
                  hit.Actor().hp == 96 - (5 - block),
              "敌方攻击与中毒结算错误");
    hit.ExpectStatus(kActor, kFocusStatus, block == 5 ? 2 : 0);
  }

  Fight stab(thrust, up);
  stab.Play({kEnemy}, 1);
  stab.ExpectDamage(up ? 9 : 8);
  stab.ExpectStatus(kEnemy, kRendStatus, up ? 2 : 1);
  Fight drill(Card(Ronin, "钻心"), up);
  drill.Apply(kActor, kFocusStatus, 2);
  drill.Play({kEnemy}, 1);
  drill.ExpectDamage((up ? 3 : 2) * (3 + 2));
  drill.ExpectStatus(kEnemy, kRendStatus, 2);
  drill.Check(drill.turns->EndTurn(kA) == TurnResult::Applied &&
                  drill.turns->EndTurn(kB) == TurnResult::Advanced,
              "钻心跨轮失败");
  drill.ExpectStatus(kEnemy, kRendStatus, 1);
  Fight collect(Card(Ronin, "凝神打击"), up);
  collect.Apply(kEnemy, kRendStatus, 2);
  collect.Play({kEnemy}, 1);
  collect.ExpectDamage(up ? 10 : 8);
  collect.ExpectStatus(kActor, kFocusStatus, up ? 2 : 1);
  Fight parry(Card(Ronin, "招架"), up);
  parry.Play({}, 1);
  parry.Check(parry.Actor().block == (up ? 7 : 6), "招架格挡错误");
  parry.ExpectStatus(kActor, kFocusStatus, up ? 2 : 1);
  Fight dawn(Card(Ronin, "黎明"), up);
  dawn.Play({}, 2, true);
  dawn.ExpectStatus(kActor, kFocusStatus, up ? 7 : 5);
  dawn.Check(dawn.Actor().block == (up ? 25 : 20), "黎明格挡错误");
  Fight steady(Card(Ronin, "稳心"), up);
  steady.Apply(kActor, kFrailStatus, 2);
  steady.Apply(kActor, kVulnerableStatus, 3);
  steady.Play({}, 1);
  steady.ExpectStatus(kActor, kFrailStatus, up ? 0 : 1);
  steady.ExpectStatus(kActor, kVulnerableStatus, up ? 1 : 2);
  steady.Check(steady.Actor().block == (up ? 10 : 6), "稳心应先减层再获取格挡");
  Fight(Card(Ronin, "恢复"), up).ExpectRetain(true);
  for (int focus : {0, 2, 5, 22}) {
    Fight twin(Card(Ronin, "二刀流"), up);
    twin.Apply(kActor, kFocusStatus, focus);
    twin.Play({kEnemy}, 1);
    twin.ExpectDamage((up ? 9 : 6) + focus);
    twin.Check(twin.Actor().block == focus, "二刀流未按专注给格挡");
    Fight dull(Card(Ronin, "钝感"), up);
    dull.Apply(kActor, kFocusStatus, focus);
    dull.Play({}, 2);
    dull.Check(dull.Actor().block == std::max(0, (up ? 19 : 16) - focus),
               "钝感格挡错误");
    Fight drunk(Card(Ronin, "醉剑术"), up);
    drunk.Apply(kActor, kFocusStatus, focus);
    drunk.Apply(kActor, kStrengthStatus, 1);
    drunk.Play({kEnemy}, 1);
    drunk.ExpectDamage(focus ? 0 : (up ? 16 : 12));
    Fight restore(Card(Ronin, "恢复"), up);
    restore.Apply(kActor, kFocusStatus, focus);
    restore.Play({}, 1);
    restore.ExpectStatus(kActor, kFocusStatus, focus ? focus : (up ? 4 : 3));
    Fight spend(Card(Ronin, "识破"), up);
    spend.Apply(kActor, kFocusStatus, focus);
    spend.Play({}, 2);
    spend.ExpectStatus(kActor, kFocusStatus, std::max(0, focus - 3));
    spend.Check(spend.Actor().block == std::min(3, focus) * (up ? 9 : 7),
                "识破只能消耗最多三点");
    Fight convert(Card(Ronin, "聚神为力"), up);
    convert.Apply(kActor, kFocusStatus, focus);
    convert.Apply(kActor, kStrengthStatus, 1);
    convert.Play({}, up ? 1 : 2);
    convert.ExpectStatus(kActor, kFocusStatus, 0);
    convert.ExpectStatus(kActor, kStrengthStatus, 1 + focus);
  }
  for (int rend : {0, 3}) {
    Fight exploit(Card(Ronin, "落井下石"), up);
    exploit.Apply(kActor, kFocusStatus, 2);
    exploit.Apply(kEnemy, kRendStatus, rend);
    exploit.Play({kEnemy}, 1);
    const int hit = (up ? 4 : 3) + (rend ? 4 : 2);
    const auto draws = rend ? (up ? 2u : 1u) : 0u;
    exploit.ExpectDamage(2 * hit);
    exploit.Check(exploit.Actor().piles.hand.size() == draws,
                  "撕裂条件抽牌错误");

    // 阵亡目标不再参与存活状态查询；无论哪一段击杀，仍按攻击前指定目标判定。
    for (int hp : {hit, 2 * hit}) {
      Fight kill(registry, exploit.card, up, {kLast, kSelected}, {},
                 {kSkill, kAttack});
      kill.state.enemies.back().hp = hp;
      kill.Apply(kActor, kFocusStatus, 2);
      kill.Apply(kLast, kRendStatus, rend ? 0 : 1);
      kill.Apply(kSelected, kRendStatus, rend);
      const auto expected = kill.ExpectedHand(draws);
      kill.Play({kSelected}, 1);
      kill.Check(!kill.state.enemies.back().hp && !kill.state.outcome &&
                     kill.Actor().piles.hand == expected &&
                     kill.Actor().roundHistory.extraDrawn == draws,
                 "落井下石击杀非末敌时应按攻击前撕裂抽牌");
      kill.ExpectDamage(0);

      Fight last(exploit.card, up, {}, {kSkill, kAttack});
      last.state.enemies.front().hp = hp;
      last.Apply(kActor, kFocusStatus, 2);
      last.Apply(kEnemy, kRendStatus, rend);
      last.Check(last.turns->TryPlay(kA, kCard, {kEnemy}) ==
                         PlayCardResult::VictoryLocked &&
                     last.state.phase == BattlePhase::VictorySettlement &&
                     !last.state.enemies.front().hp &&
                     last.Actor().piles.hand.empty() &&
                     last.Actor().piles.draw.size() == 2 &&
                     !last.Actor().roundHistory.extraDrawn &&
                     last.Actor().piles.resolving.empty() &&
                     last.Actor().piles.discard == Fight::Pile{kCard},
                 "末敌阵亡后应只整理胜利牌，不得再抽牌");
    }
  }
  for (bool secondPhase : {false, true}) {
    GroupFight kill(Ronin, "击破", up);
    kill.Enemy(kSelected).hp = up ? 35 : 30;
    if (secondPhase) kill.Enemy(kSelected).secondPhaseHp = 55;
    kill.PlayChecked({kSelected}, 3);
    kill.ExpectStatus(kActor, kFocusStatus, secondPhase ? 0 : (up ? 6 : 5));
    kill.Check(kill.Enemy(kSelected).hp == (secondPhase ? 55 : 0),
               "转阶段不得判定为斩杀");
  }
}

/***************************************************************************
  函数名称：CheckRonin
  功    能：验证浪人的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 Card、aim.Play、aim.Actor。
 ***************************************************************************/
void CheckRonin(bool up) {
  Fight aim(registry, Card(Ronin, "目中无人"), up, {kEnemy, kDead, kSelected},
            {kAttack});
  aim.Play({}, 1);
  const auto allyAttack = aim.state.players[1].piles.hand.back();
  const auto random = aim.Actor().effectRandom;
  aim.Check(
      aim.turns->TryPlay(kB, allyAttack, {}) == PlayCardResult::InvalidTarget &&
          aim.turns->TryPlay(kA, CardInstanceId{2}, {kDead}) ==
              PlayCardResult::InvalidTarget &&
          aim.Actor().effectRandom == random &&
          aim.turns->TryPlay(kA, CardInstanceId{2}, {}) ==
              PlayCardResult::Resolved &&
          aim.Actor().effectRandom != random &&
          aim.Actor().energy == registry.hero.baseEnergy - 1,
      "目中无人应仅由本人在提交合法命令后随机选择活敌");
  aim.Check(aim.state.enemies[1].hp == 0 &&
                aim.state.enemies[0].hp + aim.state.enemies[2].hp == 993,
            "目中无人仍须只命中一名活敌");
  Fight sacrifice(Card(Ronin, "舍身"), up);
  sacrifice.Play({kEnemy}, 2);
  sacrifice.ExpectStatus(kActor, kVulnerableStatus, up ? 1 : 2);
  sacrifice.ExpectStatus(kEnemy, kVulnerableStatus, 0);
  sacrifice.ExpectDamage(up ? 28 : 25);

  Fight surprise(Card(Ronin, "突然一击"), up);
  surprise.Play({kEnemy}, 2);
  surprise.ExpectDamage(up ? 20 : 16);
  surprise.Check(surprise.Actor().piles.hand.size() == (up ? 3u : 2u),
                 "抽牌张数错误");
}
// 同一怪物定义在一场出现三次。群体牌必须按实体逐一命中，不能按定义去重或重复结算胜利。
/***************************************************************************
  函数名称：CheckBatSweep
  功    能：验证蝙蝠清扫的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 ResolveEncounter、Require、CardId。
 ***************************************************************************/
void CheckBatSweep() {
  const auto lineup = ResolveEncounter({EncounterPool::Weak, 1, 4}, 1).value();
  Require(
      lineup.size() == 3 && lineup[0] == lineup[1] && lineup[1] == lineup[2],
      "蝙蝠群阵容错误");
  for (const bool upgraded : {false, true}) {
    BattleSystem core(BattleContent());
    const DeckEntry sweep{CardId(Ironclad, 103), upgraded};
    const auto start =
        core.start({BattleId{71},
                    236,
                    {{kA, kIroncladCharacter, 80, 80, {sweep, sweep}, {}}},
                    lineup});
    Require(start.update.frame && !start.update.stopped, "蝙蝠群开场失败");
    const auto& s = start.update.frame->snapshot;
    const CommandEnvelope command{
        s.stamp, kA, CommandId{1}, 1,
        PlayCardCommand{s.players.front().hand.at(0).id, {}}};
    const auto update = core.submit(kA, command);
    Require(update.frame && !update.stopped && !core.submit(kA, command).frame,
            "群体攻击未结算或被重发");
    const auto& after = update.frame->snapshot;
    std::set<EntityId> targets;
    const int hit = upgraded ? 13 : 9;
    bool allFallen = true;
    for (std::size_t i = 0; i < after.enemies.size(); ++i) {
      const auto hp = std::max(0, s.enemies[i].combatant.hp - hit);
      Require(targets.insert(after.enemies[i].combatant.id).second &&
                  after.enemies[i].combatant.hp == hp,
              "突破没有逐个命中三只独立蝙蝠");
      allFallen &= !hp;
    }
    Require(targets.size() == 3 && after.players.front().combatant.hp == 79 &&
                (after.outcome == BattleOutcome::Victory) == allFallen,
            "突破付血或终局错误");
    if (!allFallen) {
      const auto next = core.submit(
          kA, {after.stamp, kA, CommandId{2}, 2,
               PlayCardCommand{after.players.front().hand.at(0).id, {}}});
      Require(next.frame &&
                  next.frame->snapshot.outcome == BattleOutcome::Victory &&
                  next.frame->snapshot.players.front().combatant.hp == 78,
              "第二次突破应击败全部剩余蝙蝠");
    }
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行牌相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckCatalog();
    CheckBatSweep();
    CheckMissingUpgrade();
    CheckMerchantCards();
    CheckTemptation();
    CheckCoin();
    for (bool up : {false, true}) {
      CheckTopChoices(up);
      CheckResources(up);
      CheckTemporaryStats(up);
      CheckPlayers(up);
      CheckP6Targets(up);
      CheckP6Counters(up);
      CheckFocus(up);
      CheckGroupSkills(up);
      CheckGroupAttacks(up);
      CheckIronclad(up);
      CheckSilent(up);
      CheckColorless(up);
      CheckRonin(up);
    }
    std::cout << "[PASS] " << cts::content::CardCatalog().size()
              << " 张目录牌及战斗测试\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
  } catch (...) {
    std::cerr << "[FAIL] 未知异常\n";
  }
  return 1;
}
