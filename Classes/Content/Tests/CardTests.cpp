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
#include "Battle/Systems/ContentAssembly.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "Content/CardCatalog.h"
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

void Require(bool ok, std::string_view message) {
  if (!ok) throw std::runtime_error(std::string(message));
}

const CardInfo& Card(CardPool pool, std::string_view name) {
  for (const auto& card : CardCatalog()) {
    if (card.pool == pool && card.name == name) return card;
  }
  throw std::runtime_error("目录中缺少：" + std::string(name));
}

// 只提供无钩子的角色和不行动的敌人；卡牌和动态规则全部走正式注册表。
struct Registry : CardRegistry, IEnemyPolicy {
  CharacterDefinition hero{CharacterDefinitionId{1}, 100, 20, 1, {}, {}};
  EnemyDefinition enemy{EnemyDefinitionId{1}, 500, EnemyPolicyId{1}};

  const CharacterDefinition* findCharacter(CharacterDefinitionId id) const override {
    return id == hero.id ? &hero : nullptr;
  }
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return id == enemy.id ? &enemy : nullptr;
  }
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return id == enemy.policy ? this : nullptr;
  }
  EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const override {
    return {1, EnemyTargetPolicy::Fixed, {}, {}};
  }
};
const Registry registry{};

bool ContainsCard(const std::vector<CardInstanceId>& pile) {
  return std::find(pile.begin(), pile.end(), kCard) != pile.end();
}

struct Fight {
  const CardInfo& card;
  bool upgraded;
  BattleState state;
  ActionExecutor executor{state};
  std::optional<TurnManager> turns;

  PlayerState& Actor() { return state.players[0]; }
  void Check(bool ok, std::string_view message) const {
    if (!ok) throw std::runtime_error(std::string(card.name) + (upgraded ? "+：" : "：") +
                                      std::string(message));
  }

  Fight(const CardInfo& info, bool up, const std::vector<CardDefinitionId>& hand = {},
        const std::vector<CardDefinitionId>& draw = std::vector<CardDefinitionId>(12, kAttack),
        const std::vector<CardDefinitionId>& discard = {})
      : Fight(registry, info, up, {kEnemy}, hand, draw, discard) {}

  Fight(const Registry& content, const CardInfo& info, bool up, const std::vector<EntityId>& enemies,
        const std::vector<CardDefinitionId>& hand = {}, const std::vector<CardDefinitionId>& draw = {},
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
      const auto id = static_cast<CardInstanceId>(state.cardInstances.size() + 1);
      state.cardInstances.push_back({id, definition, owner, false});
      pile.push_back(id);
    };
    for (auto id : hand) add(kA, a.piles.hand, id);
    for (auto id : draw) add(kA, a.piles.draw, id);
    for (auto id : discard) add(kA, a.piles.discard, id);
    a.piles.draw.push_back(kCard);
    add(kB, b.piles.hand, kSkill);
    add(kB, b.piles.draw, kAttack);
    state.players = {a, b};

    auto config = ContentAssembly::Build(state, content,
        {{kA, content.hero.id, {}}, {kB, content.hero.id, {}}}, bindings, 42);
    Check(config.has_value() == card.CanPlayForm(up), "装配结果与该形态的发布状态不符");
    if (!config) return;
#if defined(CTS_CONTENT_HAS_P5B)
    if (enemies.size() > 1) state.events.Enable(content);
#endif
    turns.emplace(executor, std::move(*config));
    Check(turns->StartFirstRound() == TurnResult::Advanced && ContainsCard(Actor().piles.hand) &&
          state.players[1].piles.hand.size() == 2, "首轮开场失败");
  }

  void Apply(EntityId target, StatusTypeId type, int stacks) {
    if (stacks) Check(StatusSystem::Apply(state, kActor, target, type, stacks) ==
                      StatusResult::Changed, "状态准备失败");
  }
  void ExpectStatus(EntityId target, StatusTypeId type, int stacks) const {
    Check(StatusSystem::Stacks(state, target, type) == stacks, "状态层数不符");
  }
  void ExpectDamage(int expected) const {
    const int actual = registry.enemy.maxHp - state.enemies[0].hp;
    Check(actual == expected, "预期伤害 " + std::to_string(expected) +
                              "，实际 " + std::to_string(actual));
  }
  using Pile = std::vector<CardInstanceId>;
#if defined(CTS_CONTENT_HAS_P5B)
  // 在出牌前记录期望候选；测试夹具首轮仅抽到被测牌，抽牌堆末端为堆顶。
  Pile ExpectedHand(std::size_t drawn = 0) {
    auto hand = Actor().piles.hand;
    const auto& draw = Actor().piles.draw;
    Check(!hand.empty() && hand.back() == kCard && drawn <= draw.size(), "选牌场景准备错误");
    hand.pop_back();
    hand.insert(hand.end(), draw.rbegin(), draw.rbegin() + drawn);
    return hand;
  }
  PlayCardResult Choose(PlayCardResult result, int cost, const Pile& hand,
                        const Pile& selected, std::size_t maxCount = 1) {
    const auto pending = executor.pendingChoice();
    Check(result == PlayCardResult::WaitingForChoice && pending && !hand.empty() &&
          pending->battle == state.stamp.battle && pending->owner == kA &&
          pending->rule.domain == TargetDomain::OwnHand && pending->rule.maxCount == maxCount &&
          pending->rule.minCount == (maxCount == 1 ? 1 : 0) &&
          pending->options == std::vector<ChoiceOption>(hand.begin(), hand.end()),
          "等待时的候选或选择张数错误");
    const auto before = Actor().piles;
    const auto allyHand = state.players[1].piles.hand;
    const auto checkWaiting = [&] {
      const auto& piles = Actor().piles;
      Check(!executor.canBegin() && Actor().energy == registry.hero.baseEnergy - cost &&
            piles.hand == hand && piles.draw == before.draw && piles.discard == before.discard &&
            piles.exhaust.empty() && piles.resolving == Pile{kCard} &&
            state.players[1].piles.hand == allyHand, "等待时应只扣费一次，拒绝回应不能改变牌区");
    };
    checkWaiting();
    const auto reply = [&](PlayerId owner, const std::vector<ChoiceOption>& values) {
      return turns->ResumePlay(pending->battle, pending->request, owner, values);
    };
    Check(reply(kB, {hand.back()}).reply == ChoiceReplyResult::WrongOwner &&
          reply(kA, {allyHand.front()}).reply == ChoiceReplyResult::InvalidOption &&
          reply(kA, {kCard}).reply == ChoiceReplyResult::InvalidOption,
          "不可代选、选择队友牌或正在结算的牌");
    if (maxCount == 1) {
      Check(reply(kA, {}).reply == ChoiceReplyResult::InvalidCount, "不能跳过必选项");
    } else {
      Check(reply(kA, {hand.back(), hand.back()}).reply == ChoiceReplyResult::DuplicateOption,
            "不能重复选择同一实例");
    }
    if (hand.size() > maxCount) {
      const std::vector<ChoiceOption> tooMany(hand.begin(), hand.begin() + maxCount + 1);
      Check(reply(kA, tooMany).reply == ChoiceReplyResult::InvalidCount, "不能超过选择上限");
    }
    if (!before.discard.empty()) {
      Check(reply(kA, {before.discard.back()}).reply == ChoiceReplyResult::InvalidOption,
            "不能再次选择已弃置的实例");
    }
    checkWaiting();
    const std::vector<ChoiceOption> values(selected.begin(), selected.end());
    const auto resumed = reply(kA, values);
    const auto next = executor.pendingChoice();
    Check(resumed.reply == ChoiceReplyResult::Accepted && resumed.play &&
          next.has_value() == (*resumed.play == PlayCardResult::WaitingForChoice) &&
          (!next || next->request != pending->request) && state.players[1].piles.hand == allyHand &&
          reply(kA, values).reply == (next ? ChoiceReplyResult::WrongRequest : ChoiceReplyResult::NoPending),
          "请求只能恢复一次，连续选择须使用新请求");
    return *resumed.play;
  }
#endif
  void CheckResolved(PlayCardResult result, int cost, const Pile& discard, const Pile& exhaust) {
    Check(result == PlayCardResult::Resolved && executor.canBegin() && !executor.lastFault(),
          "出牌未正常结算");
    Check(Actor().energy == registry.hero.baseEnergy - cost, "扣费错误");
    const auto& piles = Actor().piles;
    Check(!ContainsCard(piles.hand) && !ContainsCard(piles.draw) && piles.resolving.empty() &&
          piles.discard == discard && piles.exhaust == exhaust, "离手、归堆或移牌顺序错误");
  }
  void Play(const std::vector<EntityId>& targets, int cost, bool exhaust = false) {
    const auto allyHand = state.players[1].piles.hand;
    Pile discarded, exhausted;
    auto result = turns.value().TryPlay(kA, kCard, targets);
#if defined(CTS_CONTENT_HAS_P5B)
    // 目录遍历时每次选末张；各牌的确切候选、次数和数值在独立用例中验证。
    while (result == PlayCardResult::WaitingForChoice) {
      const auto hand = Actor().piles.hand;
      Check(!hand.empty() && discarded.size() + exhausted.size() < 2, "多余的选牌请求");
      const auto limit = card.id == CardId(Colorless, 10) ? (upgraded ? 5 : 3) : 1;
      result = Choose(result, cost, hand, {hand.back()}, limit);
      (card.pool == Silent ? discarded : exhausted).push_back(hand.back());
    }
#endif
    (exhaust ? exhausted : discarded).push_back(kCard);
    CheckResolved(result, cost, discarded, exhausted);
    Check(state.players[1].piles.hand == allyHand, "改变了队友手牌");
  }
  void ExpectRetain(bool retain) {
    Check(turns.value().EndTurn(kA) == TurnResult::Applied &&
          turns->EndTurn(kB) == TurnResult::Advanced && state.stamp.round == 2 &&
          ContainsCard(Actor().piles.hand) == retain &&
          ContainsCard(Actor().piles.discard) == !retain, "跨回合保留错误");
  }
};

void CheckForms(const CardInfo& card) {
  const auto* def = registry.findCard(card.id);
  Require((def != nullptr) == card.playable.has_value(), "注册表和目录发布状态不一致");
  for (bool up : {false, true}) {
    Fight game(card, up);  // 未发布形态同样实际请求装配，必须被拒绝。
    game.Check(card.CanPlayForm(up) == (def && (!up || def->upgraded.has_value())),
               "形态可用性与注册表不符");
    if (!card.CanPlayForm(up)) continue;
    const auto& form = up ? def->upgraded.value() : def->base;
    const auto cost = up ? card.upgradedCost : card.baseCost;
    game.Check(cost == form.energyCost && form.energyCost >= 0 && !form.effects.empty(),
               "无有效费用或效果");
    const bool enemy = form.playTargets.domain == TargetDomain::LivingEnemies;
    game.Check(enemy || form.playTargets.domain == TargetDomain::None, "不支持的目标类型");
    const std::vector<EntityId> invalid{enemy ? kAlly : kEnemy};
    game.Check(game.turns.value().TryPlay(kA, kCard, invalid) == PlayCardResult::InvalidTarget &&
               game.Actor().energy == registry.hero.baseEnergy && ContainsCard(game.Actor().piles.hand),
               "非法目标未被无损拒绝");
    std::vector<EntityId> targets;
    if (enemy) targets.push_back(kEnemy);
    game.Play(targets, *cost, form.exhaustOnPlay);

    Fight active(card, up, {kAttack, kSkill});
    active.Actor().block = 11;
    active.Apply(kActor, kStrengthStatus, 2);
    active.Apply(kEnemy, kVulnerableStatus, 3);
    active.Apply(kEnemy, kPoisonStatus, 4);
    active.Play(targets, *cost, form.exhaustOnPlay);
  }
}

using Copies = std::map<std::string_view, int>;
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
    Require(card && card->pool == pool && card->rarity == Rarity::Basic && !entry.upgraded,
            "初始牌组含错误条目");
    ++actual[card->name];
    if (!registry.findCard(entry.definition)) ++missing[card->name];
    const auto id = static_cast<CardInstanceId>(state.cardInstances.size() + 1);
    state.cardInstances.push_back({id, entry.definition, kA, entry.upgraded});
    player.piles.draw.push_back(id);
  }
  Require(actual == expected && missing == blocked, "初始牌组副本数或受阻牌错误");
  const auto config = ContentAssembly::Build(state, registry, {{kA, registry.hero.id, {}}},
                                             {{kEnemy, registry.enemy.id}}, 42);
  Require(config.has_value() == blocked.empty(), "整副初始牌组装配结果错误");
  if (config) Require(config->cards.size() == expected.size(), "装配未按定义去重");
}

void CheckCatalog() {
  std::set<CardDefinitionId> ids;
  std::map<CardPool, int> total, solo, duo, playable;
  int definitions = 0, forms = 0;
  for (const auto& card : CardCatalog()) {
    Require(ids.insert(card.id).second && FindCardInfo(card.id) == &card, "ID 重复或查找错误");
    const auto number = static_cast<std::uint16_t>(card.id);
    Require(number && card.id == CardId(card.pool, number), "ID 与所属池不符");
    ++total[card.pool];
    if (card.IsCharacterReward(false)) ++solo[card.pool];
    if (card.IsCharacterReward(true)) ++duo[card.pool];
    const bool special = card.pool == CardPool::Special || card.pool == CardPool::Event ||
                         (card.pool == Ronin && card.name == "佯攻");
    Require((card.rarity == Rarity::Special) == special, "特殊牌归属错误");
    CheckForms(card);
    if (card.pool == CardPool::Event) {
      Require(card.CanPlayForm(false) && !card.CanPlayForm(true), "三阶事件卡不能再叠加普通升级");
    } else {
      Require(card.CanPlayForm(false) == card.CanPlayForm(true), "常规实装牌应同时发布基础和升级形态");
    }
    if (card.CanPlayForm(false)) {
      ++playable[card.pool];
      ++definitions;
    }
    forms += card.CanPlayForm(false) + card.CanPlayForm(true);
  }
  Require(total.size() == 6 && total[Ironclad] == 90 && total[Silent] == 91 && total[Ronin] == 64 &&
          total[Colorless] == 58 && total[CardPool::Special] == 7 && total[CardPool::Event] == 6,
          "设计卡池数量错误");
#if defined(CTS_CONTENT_HAS_P5B)
  constexpr bool choicesEnabled = true;
  constexpr int expectedIronclad = 28, expectedSilent = 21, expectedColorless = 14;
  constexpr int expectedDefinitions = 73, expectedForms = 146;
#else
  constexpr bool choicesEnabled = false;
  constexpr int expectedIronclad = 26, expectedSilent = 17, expectedColorless = 13;
  constexpr int expectedDefinitions = 66, expectedForms = 132;
#endif
  const Copies blockedSilent = choicesEnabled ? Copies{} : Copies{{"生存者", 1}};
  const auto checkChoice = [&](CardPool pool, std::uint16_t number, std::string_view name,
                               CardKind kind, int cost) {
    const auto& card = Card(pool, name);
    Require(card.id == CardId(pool, number) && card.kind == kind &&
            card.baseCost == cost && card.upgradedCost == cost &&
            card.CanPlayForm(false) == choicesEnabled && card.CanPlayForm(true) == choicesEnabled,
            "选牌效果卡身份、费用或发布状态错误");
  };
  checkChoice(Ironclad, 217, "燃烧契约", CardKind::Skill, 1);
  checkChoice(Ironclad, 308, "烙印", CardKind::Skill, 0);
  checkChoice(Silent, 4, "生存者", CardKind::Skill, 1);
  checkChoice(Silent, 102, "投掷匕首", CardKind::Attack, 1);
  checkChoice(Silent, 118, "早有准备", CardKind::Skill, 0);
  checkChoice(Silent, 212, "杂技", CardKind::Skill, 1);
  checkChoice(Colorless, 10, "净化", CardKind::Skill, 0);
  Require(playable[Ironclad] == expectedIronclad && playable[Silent] == expectedSilent &&
          playable[Ronin] == 8 && playable[Colorless] == expectedColorless &&
          playable[CardPool::Special] == 2 && playable[CardPool::Event] == 6 &&
          definitions == expectedDefinitions + 6 && forms == expectedForms + 6,
          "发布形态清单变化，请核对卡牌接口缺口.md");
  std::cout << "[PASS] " << definitions << " 个卡牌定义的 " << forms << " 个形态均通过双人装配与出牌测试\n";
  Require(solo.size() == 3 && solo[Ironclad] == 80 && solo[Silent] == 80 && solo[Ronin] == 59,
          "单人常规奖励池错误");
  Require(duo.size() == 3 && duo[Ironclad] == 85 && duo[Silent] == 85 && duo[Ronin] == 59,
          "双人常规奖励池错误");
  const std::set<int> gaps{11, 19, 26, 29, 30, 32, 34, 37, 42, 57};
  for (std::uint16_t i = 1; i <= 82; ++i) {
    const auto id = CardId(Colorless, i);
    const bool present = i <= 68 && !gaps.count(i);
    Require((FindCardInfo(id) != nullptr) == present && (present || !registry.findCard(id)),
            "无色牌编号或空号错误");
  }
  for (auto name : {"巨石", "小刀", "金币", "熔化金属", "灼伤", "直视", "铃铛的诅咒"}) {
    Card(CardPool::Special, name);
  }
  Require(!Card(Ronin, "节律").playable && !Card(Colorless, "连射").playable,
          "不可打出牌或 X 费牌不应作为固定费用发布");
  CheckDeck(Ironclad, {{"打击", 5}, {"防御", 4}, {"痛击", 1}}, {});
  CheckDeck(Silent, {{"打击", 5}, {"防御", 5}, {"中和", 1}, {"生存者", 1}}, blockedSilent);
  CheckDeck(Ronin, {{"打击", 4}, {"防御", 4}, {"凝神", 1}, {"预备", 1}},
            {{"凝神", 1}, {"预备", 1}});
}

void CheckPlunder(bool up) {
  const auto& card = Card(Ironclad, "劫掠");
  Fight stop(card, up, {}, {kAttack, kSkill, kAttack, kAttack});
  stop.Play({kEnemy}, 1);
  stop.ExpectDamage(up ? 9 : 6);
  stop.Check(stop.Actor().piles.hand.size() == 3 && stop.Actor().piles.draw.size() == 1,
             "应在抽到首张非攻击牌后停止");

  Fight refill(card, up, {}, {kAttack}, {kSkill});
  refill.Play({kEnemy}, 1);
  refill.Check(refill.Actor().piles.hand.size() == 2 && refill.Actor().piles.draw.empty(),
               "连续抽取应能跨越洗牌");

  Fight full(card, up);
  full.Play({kEnemy}, 1);
  full.Check(full.Actor().piles.hand.size() == 10 && full.Actor().piles.draw.size() == 2,
             "攻击牌连抽不能越过容量");

  Fight empty(card, up, {kAttack}, {});
  empty.Play({kEnemy}, 1);
  empty.Check(empty.Actor().piles.hand.size() == 1, "空堆时不应抽回正在结算的牌");
}

#if defined(CTS_CONTENT_HAS_P5B)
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
      game.Check(game.Actor().hp == 99 && game.Actor().block == 6, "选择前应穿过格挡失去 1 生命");
      game.ExpectStatus(kActor, kStrengthStatus, 3);
      exhausted.push_back(remaining.front());
      result = game.Choose(result, 0, remaining, exhausted);
      remaining.erase(remaining.begin());
    }
    game.CheckResolved(result, 0, {kCard}, exhausted);
    game.Check(game.Actor().hp == 99 && game.Actor().block == 6 && game.Actor().piles.hand == remaining,
               "失血或消耗手牌错误");
    game.ExpectStatus(kActor, kStrengthStatus, up ? 5 : 4);
  }
  Fight lethal(brand, up, {kSkill});
  lethal.Actor().hp = 1;
  lethal.Check(lethal.turns->TryPlay(kA, kCard, {}) == PlayCardResult::ActorDied &&
               !lethal.executor.pendingChoice(), "失血致死不应继续要求选牌");

  const auto& pact = Card(Ironclad, "燃烧契约");
  for (int count : {0, 2, 9}) {
    Fight game(pact, up, std::vector<CardDefinitionId>(count, kSkill));
    const auto hand = game.ExpectedHand();
    // 满手打出后腾出一格，再消耗一张才有两格；空手则直接抽牌。
    const std::size_t draws = count == 9 ? 2 : (up ? 3 : 2);
    auto remaining = game.ExpectedHand(draws);
    auto result = game.turns->TryPlay(kA, kCard, {});
    Fight::Pile exhausted;
    if (!hand.empty()) {
      game.Check(game.Actor().piles.draw.size() == 12, "选择消耗前不能抽牌");
      exhausted.push_back(hand.front());
      result = game.Choose(result, 1, hand, exhausted);
      remaining.erase(remaining.begin());
    }
    game.CheckResolved(result, 1, {kCard}, exhausted);
    game.Check(game.Actor().piles.hand == remaining && game.Actor().piles.draw.size() == 12 - draws,
               "消耗后抽牌错误");
  }
}
#endif

void CheckIronclad(bool up) {
#if defined(CTS_CONTENT_HAS_P5B)
  CheckIroncladChoices(up);
#endif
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
    bully.ExpectDamage(vulnerable ? (up ? 19 : 15) : 4);  // (4 + 层数 × 2/3) 再乘易伤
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
    guard.Check(guard.Actor().block == (up ? 16 + 8 * strength : 15 + 5 * strength), "格挡错误");

    Fight twin(Card(Ironclad, "双重打击"), up);
    twin.Apply(kActor, kStrengthStatus, strength);
    twin.Play({kEnemy}, 1);
    twin.ExpectDamage(2 * ((up ? 7 : 5) + strength));
  }
  Fight blood(Card(Ironclad, "御血术"), up);
  blood.Actor().block = 6;
  blood.Play({kEnemy}, 1);
  blood.Check(blood.Actor().hp == 98 && blood.Actor().block == 6, "自损应穿过格挡");
  blood.ExpectDamage(up ? 20 : 15);

  Fight lethal(blood.card, up);
  lethal.Actor().hp = 2;
  lethal.Check(lethal.turns.value().TryPlay(kA, kCard, {kEnemy}) == PlayCardResult::ActorDied &&
               lethal.Actor().hp == 0, "自损致死应取消后续攻击");
  lethal.ExpectDamage(0);
}

#if defined(CTS_CONTENT_HAS_P5B)
void CheckSilentChoices(bool up) {
  for (int count : {0, 1, 2}) {
    Fight game(Card(Silent, "生存者"), up, std::vector<CardDefinitionId>(count, kSkill));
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
    game.Check(game.Actor().block == (up ? 16 : 13) && game.Actor().piles.hand == hand,
               "格挡或剩余手牌错误");
  }

  const auto drawDiscard = [&](std::string_view name, int cost, int damage,
                               std::size_t draws, std::size_t discards) {
    const auto& card = Card(Silent, name);
    std::vector<EntityId> targets;
    if (damage) targets.push_back(kEnemy);
    // 常规抽牌、满手打出只抽一张、仅一张可抽、抽空但有手牌、完全空牌。
    for (const auto [held, stock] : {std::pair{2, 6}, {9, 6}, {0, 1}, {1, 0}, {0, 0}}) {
      Fight game(card, up, std::vector<CardDefinitionId>(held, kSkill),
                 std::vector<CardDefinitionId>(stock, kAttack));
      const auto drawn = std::min({draws, game.Actor().piles.draw.size(), CardPiles::kMaxHandSize - held});
      auto hand = game.ExpectedHand(drawn);
      auto result = game.turns->TryPlay(kA, kCard, targets);
      game.ExpectDamage(damage);
      Fight::Pile discard;
      for (std::size_t i = 0; i < discards && !hand.empty(); ++i) {
        game.Check(game.Actor().piles.discard == discard && game.Actor().piles.draw.size() == stock - drawn,
                   "弃置前应已完成全部抽牌，上一张弃牌应已入堆");
        const auto chosen = hand.back();  // 可以选刚抽入的牌。
        result = game.Choose(result, cost, hand, {chosen});
        hand.pop_back();
        discard.push_back(chosen);
      }
      discard.push_back(kCard);
      game.CheckResolved(result, cost, discard, {});
      game.ExpectDamage(damage);
      game.Check(game.Actor().piles.hand == hand && game.Actor().piles.draw.size() == stock - drawn,
                 "抽牌或逐张弃置错误");
    }
  };
  drawDiscard("投掷匕首", 1, up ? 12 : 9, 1, 1);
  drawDiscard("早有准备", 0, 0, up ? 2 : 1, up ? 2 : 1);
  drawDiscard("杂技", 1, 0, up ? 4 : 3, 1);
}
#endif

void CheckSilent(bool up) {
#if defined(CTS_CONTENT_HAS_P5B)
  CheckSilentChoices(up);
#endif
  Fight noSkill(Card(Silent, "飞镖"), up, {kAttack});
  noSkill.Apply(kActor, kStrengthStatus, 2);  // 无技能是零段，不能用 0 点攻击代替。
  noSkill.Play({kEnemy}, 1);
  noSkill.ExpectDamage(0);
  for (int strength : {0, 2}) {
    Fight darts(noSkill.card, up, {kSkill, kAttack, kSkill});
    darts.Apply(kActor, kStrengthStatus, strength);
    darts.Play({kEnemy}, 1);
    darts.ExpectDamage(2 * ((up ? 7 : 5) + strength));  // 同名副本逐段享受力量，不计队友。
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
    bubbles.ExpectStatus(kEnemy, kPoisonStatus, poison ? poison + (up ? 12 : 9) : 0);
  }
  Fight(Card(Silent, "蛇咬"), up).ExpectRetain(true);
}

#if defined(CTS_CONTENT_HAS_P5B)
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
    game.Check(game.Actor().piles.hand == hand, "应只消耗本人选中的牌，允许不选");
  }
}
#endif

void CheckColorless(bool up) {
#if defined(CTS_CONTENT_HAS_P5B)
  CheckPurify(up);
#endif
  for (auto other : {kAttack, kSkill}) {
    Fight impatient(Card(Colorless, "急躁"), up, {other});
    impatient.Play({}, 0);
    const auto drawn = other == kAttack ? 0u : (up ? 3u : 2u);
    impatient.Check(impatient.Actor().piles.hand.size() == 1 + drawn, "条件抽牌错误");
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
  rend.ExpectDamage(up ? 54 : 37);  // 三种减益，不数层数和力量；易伤再乘 1.5 向下取整。

  Fight fill(Card(Colorless, "潦草急就"), up, {kSkill, kAttack});
  fill.Play({}, 1, true);
  fill.Check(fill.Actor().piles.hand.size() == 10 && fill.Actor().piles.draw.size() == 4,
             "未准确抽至手牌上限");
  Fight(fill.card, up).ExpectRetain(up);
}

void CheckMissingUpgrade() {
  // 仅测试注册表中的副本缺少升级定义，正式目录仍发布两种形态。
  struct BaseOnlyRegistry final : Registry {
    CardInfo blind = Card(Colorless, "致盲");
    BaseOnlyRegistry() { blind.playable.value().upgraded.reset(); }
    const CardDefinition* findCard(CardDefinitionId id) const override {
      return id == blind.id ? &blind.playable.value() : Registry::findCard(id);
    }
  } content;
  const auto& blind = content.blind;
  Require(blind.upgradedCost == 0 && blind.CanPlayForm(false) && !blind.CanPlayForm(true),
          "有升级费用但缺少升级定义时只能发布基础形态");
  Fight missing(content, blind, true, {kEnemy});
  missing.Check(!missing.turns, "缺失升级形态的实例不应通过装配");

  // 装配拒绝之外，直接验证出牌入口也不能把缺失的升级回退为基础形态。
  Fight base(content, blind, false, {kEnemy});
  base.state.cardInstances.front().upgraded = true;
  const auto result = PlayCardSystem::TryPlay(base.executor, kA, kCard,
      blind.playable.value(), {kEnemy}, &content);
  base.Check(result == PlayCardResult::InvalidContent && ContainsCard(base.Actor().piles.hand) &&
             base.Actor().energy == content.hero.baseEnergy, "缺失的升级形态未被无损拒绝");
  base.ExpectStatus(kEnemy, kWeakStatus, 0);
  base.state.cardInstances.front().upgraded = false;
  base.Play({kEnemy}, 0);
  base.ExpectStatus(kEnemy, kWeakStatus, 2);
}

// 站位与 ID 大小无关；阵亡敌人夹在活敌人之间，手选目标也不是首个敌人。
struct GroupFight : Fight {
  GroupFight(CardPool pool, std::string_view name, bool up)
      : Fight(registry, Card(pool, name), up, {kEnemy, kDead, kSelected, kLast}) {
    Check(turns.has_value(), "缺少群体测试所需的形态");
    Enemy(kDead).block = 9;
    state.players[1].block = 7;
  }

  EnemyState& Enemy(EntityId id) {
    auto* enemy = state.findEnemy(id);
    Check(enemy != nullptr, "敌人站位丢失");
    return *enemy;
  }
  void ExpectEnemy(EntityId id, int lost, int block = 0, int weak = 0, int vulnerable = 0) {
    const auto& enemy = Enemy(id);
    Check(enemy.hp == enemy.maxHp - lost && enemy.block == block,
          "敌人 " + std::to_string(static_cast<unsigned>(id)) + " 扣血或格挡错误");
    ExpectStatus(id, kWeakStatus, weak);
    ExpectStatus(id, kVulnerableStatus, vulnerable);
  }
  void PlayChecked(const std::vector<EntityId>& targets, int cost, bool exhaust = false) {
    const auto weak = StatusSystem::Stacks(state, kActor, kWeakStatus);
#if defined(CTS_CONTENT_HAS_P5B)
    state.events.Discard();  // 忽略开场与初始状态准备事件。
#endif
    const auto reject = [&](const std::vector<EntityId>& invalid) {
      Check(turns->TryPlay(kA, kCard, invalid) == PlayCardResult::InvalidTarget &&
            executor.canBegin() && Actor().energy == registry.hero.baseEnergy &&
            Actor().piles.hand == Pile{kCard} && Actor().piles.resolving.empty(),
            "非法目标未被无损拒绝");
    };
    if (targets.empty()) reject({kSelected});
    else reject({});
    reject({kAlly});
    reject({kDead});
    reject({EntityId{999}});
    reject({kEnemy, kLast});
#if defined(CTS_CONTENT_HAS_P5B)
    Check(state.events.BuildBatch(state.stamp).empty(), "非法目标不应产生战斗事件");
#endif
    Play(targets, cost, exhaust);
    const auto& ally = state.players[1];
    const auto& dead = Enemy(kDead);
    Check(ally.hp == ally.maxHp && ally.block == 7 && ally.statuses.empty() &&
          Actor().hp == Actor().maxHp && Actor().block == 0 &&
          StatusSystem::Stacks(state, kActor, kWeakStatus) == weak, "敌方效果波及了玩家");
    ExpectStatus(kActor, kVulnerableStatus, 0);
    Check(dead.hp == 0 && dead.block == 9 && dead.statuses.empty(), "群体效果波及了已死亡敌人");
  }
#if defined(CTS_CONTENT_HAS_P5B)
  // 仅凭最终生命无法区分先单体再群攻与反序，核对核心实际提交的逐段事件。
  void ExpectOrder(const std::vector<std::pair<EntityId, int>>& hits,
                   const std::vector<EntityId>& weakened = {}) const {
    std::vector<std::pair<EntityId, int>> damage;
    std::vector<EntityId> weak;
    for (const auto& event : state.events.BuildBatch(state.stamp)) {
      if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data)) {
        Check(weak.empty() && hit->source == kActor && hit->kind == DamageKind::Attack,
              "应先完成全部普通攻击再施加虚弱");
        damage.emplace_back(hit->target, hit->blockAbsorbed + hit->hpLost);
      } else if (const auto* status = std::get_if<StatusChangedEvent>(&event.data)) {
        Check(status->status == kWeakStatus, "出现非预期状态效果");
        weak.push_back(status->target);
      }
    }
    Check(damage == hits && weak == weakened, "各段伤害、站位顺序或存活目标错误");
  }
#endif
};

void CheckGroupSkills(bool up) {
  for (const auto& [name, status] : {std::pair{"致盲", kWeakStatus}, {"绊倒", kVulnerableStatus}}) {
    GroupFight game(Colorless, name, up);
    game.Enemy(kSelected).block = 6;
    if (up) game.PlayChecked({}, 0);
    else game.PlayChecked({kSelected}, 0);
    for (auto id : {kEnemy, kSelected, kLast}) {
      const int stacks = up || id == kSelected ? 2 : 0;
      game.ExpectEnemy(id, 0, id == kSelected ? 6 : 0, status == kWeakStatus ? stacks : 0,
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

void CheckGroupAttacks(bool up) {
  GroupFight rush(Ironclad, "突破", up);
  rush.Actor().block = 10;
  rush.Play({}, 1);
  rush.Check(rush.Actor().hp == rush.Actor().maxHp - 1 && rush.Actor().block == 10,
             "突破先付生命，不消耗格挡");
  GroupFight lethalCost(Ironclad, "突破", up);
  lethalCost.Actor().hp = 1;
  lethalCost.Check(lethalCost.turns->TryPlay(kA, kCard, {}) == PlayCardResult::ActorDied,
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
  cut.Check(cut.Enemy(kSelected).hp == 0 && cut.Enemy(kSelected).statuses.empty(),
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
#if defined(CTS_CONTENT_HAS_P5B)
  cut.ExpectOrder({{kEnemy, hit}, {kSelected, hit}, {kLast, hit}}, {kEnemy, kLast});
  chain.ExpectOrder({{kSelected, hit}, {kEnemy, splash}, {kSelected, splash}, {kLast, splash}});
  lethal.ExpectOrder({{kSelected, hit}, {kEnemy, splash}, {kLast, splash}});
#endif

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

void CheckMerchantCards() {
  for (const int base : {11, 21}) {
    DeckEntry entry{CardId(CardPool::Event, base), false};
    for (int tier = 0; tier < 3; ++tier) {
      const auto* info = FindCardInfo(entry.definition);
      Require(info && info->id == CardId(CardPool::Event, base + tier) && !entry.upgraded,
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

void CheckRonin(bool up) {
  Fight sacrifice(Card(Ronin, "舍身"), up);
  sacrifice.Play({kEnemy}, 2);
  sacrifice.ExpectStatus(kActor, kVulnerableStatus, up ? 1 : 2);
  sacrifice.ExpectStatus(kEnemy, kVulnerableStatus, 0);
  sacrifice.ExpectDamage(up ? 28 : 25);

  Fight surprise(Card(Ronin, "突然一击"), up);
  surprise.Play({kEnemy}, 2);
  surprise.ExpectDamage(up ? 20 : 16);
  surprise.Check(surprise.Actor().piles.hand.size() == (up ? 3u : 2u), "抽牌张数错误");
}
}  // namespace

int main() {
  try {
    CheckCatalog();
    CheckMissingUpgrade();
    CheckMerchantCards();
    for (bool up : {false, true}) {
      CheckGroupSkills(up);
      CheckGroupAttacks(up);
      CheckIronclad(up);
      CheckSilent(up);
      CheckColorless(up);
      CheckRonin(up);
    }
    std::cout << "[PASS] " << cts::content::CardCatalog().size() << " 张目录牌及战斗测试\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
  } catch (...) {
    std::cerr << "[FAIL] 未知异常\n";
  }
  return 1;
}
