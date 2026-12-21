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
    if (enemies.size() > 1) state.events.Enable(content);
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
  // 在出牌前记录期望候选；测试夹具首轮仅抽到被测牌，抽牌堆末端为堆顶。
  Pile ExpectedHand(std::size_t drawn = 0) {
    auto hand = Actor().piles.hand;
    const auto& draw = Actor().piles.draw;
    Check(!hand.empty() && hand.back() == kCard && drawn <= draw.size(), "选牌场景准备错误");
    hand.pop_back();
    hand.insert(hand.end(), draw.rbegin(), draw.rbegin() + drawn);
    return hand;
  }
  PlayCardResult Choose(PlayCardResult result, int cost, const Pile& options,
                        const Pile& selected, std::size_t maxCount = 1,
                        TargetDomain source = TargetDomain::OwnHand) {
    const auto pending = executor.pendingChoice();
    const auto before = Actor().piles;
    Check(result == PlayCardResult::WaitingForChoice && pending && !options.empty() &&
          pending->battle == state.stamp.battle && pending->owner == kA &&
          pending->rule.domain == source && pending->rule.maxCount == maxCount &&
          pending->rule.minCount == (maxCount == 1 ? 1 : 0) &&
          options == (source == TargetDomain::OwnHand ? before.hand : before.discard) &&
          pending->options == std::vector<ChoiceOption>(options.begin(), options.end()),
          "等待时的候选或选择张数错误");
    const auto allyHand = state.players[1].piles.hand;
    const auto checkWaiting = [&] {
      const auto& piles = Actor().piles;
      Check(!executor.canBegin() && Actor().energy == registry.hero.baseEnergy - cost &&
            piles.hand == before.hand && piles.draw == before.draw && piles.discard == before.discard &&
            piles.exhaust.empty() && piles.resolving == Pile{kCard} &&
            state.players[1].piles.hand == allyHand, "等待时应只扣费一次，拒绝回应不能改变牌区");
    };
    checkWaiting();
    const auto reply = [&](PlayerId owner, const std::vector<ChoiceOption>& values) {
      return turns->ResumePlay(pending->battle, pending->request, owner, values);
    };
    Check(reply(kB, {options.back()}).reply == ChoiceReplyResult::WrongOwner &&
          reply(kA, {allyHand.front()}).reply == ChoiceReplyResult::InvalidOption &&
          reply(kA, {kCard}).reply == ChoiceReplyResult::InvalidOption,
          "不可代选、选择队友牌或正在结算的牌");
    if (maxCount == 1) {
      Check(reply(kA, {}).reply == ChoiceReplyResult::InvalidCount, "不能跳过必选项");
    } else {
      Check(reply(kA, {options.back(), options.back()}).reply == ChoiceReplyResult::DuplicateOption,
            "不能重复选择同一实例");
    }
    if (options.size() > maxCount) {
      const std::vector<ChoiceOption> tooMany(options.begin(), options.begin() + maxCount + 1);
      Check(reply(kA, tooMany).reply == ChoiceReplyResult::InvalidCount, "不能超过选择上限");
    }
    const auto& other = source == TargetDomain::OwnHand ? before.discard : before.hand;
    if (!other.empty()) {
      Check(reply(kA, {other.back()}).reply == ChoiceReplyResult::InvalidOption,
            "不能选择其它牌区的实例");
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
  void CheckResolved(PlayCardResult result, int cost, const Pile& discard, const Pile& exhaust,
                     int gained = 0) {
    Check(result == PlayCardResult::Resolved && executor.canBegin() && !executor.lastFault(),
          "出牌未正常结算");
    Check(Actor().energy == registry.hero.baseEnergy - cost + gained, "扣费或回能错误");
    const auto& piles = Actor().piles;
    Check(!ContainsCard(piles.hand) && !ContainsCard(piles.draw) && piles.resolving.empty() &&
          piles.discard == discard && piles.exhaust == exhaust, "离手、归堆或移牌顺序错误");
  }
  void Play(const std::vector<EntityId>& targets, int cost, bool exhaust = false, int gained = 0) {
    const auto allyHand = state.players[1].piles.hand;
    Pile discarded, exhausted;
    auto result = turns.value().TryPlay(kA, kCard, targets);
    // 目录遍历时每次选末张；各牌的确切候选、次数和数值在独立用例中验证。
    int choices = 0;
    while (result == PlayCardResult::WaitingForChoice) {
      const auto hand = Actor().piles.hand;
      Check(!hand.empty() && ++choices <= 2, "多余的选牌请求");
      const auto limit = card.id == CardId(Colorless, 10) ? (upgraded ? 5 : 3) : 1;
      result = Choose(result, cost, hand, {hand.back()}, limit);
      if (card.pool == Ronin || card.id == CardId(Colorless, 18)) {
        const auto& draw = Actor().piles.draw;
        Check(!draw.empty() && draw.back() == hand.back(), "未置于抽牌堆顶部");
      } else {
        (card.pool == Silent ? discarded : exhausted).push_back(hand.back());
      }
    }
    (exhaust ? exhausted : discarded).push_back(kCard);
    CheckResolved(result, cost, discarded, exhausted, gained);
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
    const bool ally = form.playTargets.domain == TargetDomain::OtherLivingPlayers;
    game.Check(ally == card.multiplayerOnly && (enemy || ally || form.playTargets.domain == TargetDomain::None),
               "目标域或多人限定标记不符");
    const std::vector<EntityId> invalid{enemy ? kAlly : kEnemy};
    game.Check(game.turns.value().TryPlay(kA, kCard, invalid) == PlayCardResult::InvalidTarget &&
               game.Actor().energy == registry.hero.baseEnergy && ContainsCard(game.Actor().piles.hand),
               "非法目标未被无损拒绝");
    std::vector<EntityId> targets;
    if (enemy) targets.push_back(kEnemy);
    if (ally) {
      game.Check(game.turns->TryPlay(kA, kCard, {kActor}) == PlayCardResult::InvalidTarget,
                 "仅队友牌不允许选择本人");
      targets.push_back(kAlly);
    }
    // 默认抽牌堆全是零费牌；灵光一现的非零费用场景另测。
    const auto energy = [&](bool empty) {
      if (card.id == CardId(Ironclad, 216) || card.id == CardId(Colorless, 43)) return up ? 3 : 2;
      if (card.id == CardId(Ironclad, 223)) return up ? 4 : 3;
      if (card.id == CardId(Ironclad, 313) || card.id == CardId(CardPool::Special, 3)) return 2;
      if (card.id == CardId(Silent, 305)) return up ? 2 : 1;
      if (card.id == CardId(Colorless, 46) && empty) return up ? 3 : 2;
      return 0;
    };
    game.Play(targets, *cost, form.exhaustOnPlay, energy(true));

    Fight active(card, up, {kAttack, kSkill});
    active.Actor().block = 11;
    active.Apply(kActor, kStrengthStatus, 2);
    active.Apply(kEnemy, kVulnerableStatus, 3);
    active.Apply(kEnemy, kPoisonStatus, 4);
    active.Play(targets, *cost, form.exhaustOnPlay, energy(false));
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
    if (card.pool == CardPool::Event || card.id == CardId(CardPool::Special, 3)) {
      Require(card.CanPlayForm(false) && !card.CanPlayForm(true) && !card.upgradedCost,
              "三阶事件卡和金币不能再叠加普通升级");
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
  constexpr int dualForms = 122;  // 原设计中双形态种数；仅基础版的金币另计。
  constexpr int expectedDefinitions = dualForms + 1;
  constexpr int expectedForms = dualForms * 2 + 1;
  const auto checkChoice = [&](CardPool pool, std::uint16_t number, std::string_view name,
                               CardKind kind, int cost) {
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
  Require(CardCatalog().size() == 310 + 6 && playable[Ironclad] == 43 && playable[Silent] == 30 &&
          playable[Ronin] == 28 && playable[Colorless] == 19 &&
          playable[CardPool::Special] == 3 && playable[CardPool::Event] == 6 &&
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
  CheckDeck(Silent, {{"打击", 5}, {"防御", 5}, {"中和", 1}, {"生存者", 1}}, {});
  CheckDeck(Ronin, {{"打击", 4}, {"防御", 4}, {"凝神", 1}, {"预备", 1}}, {});
  Require(Card(Ronin, "凝神").id == CardId(Ronin, 3) && !Card(Colorless, "黑暗镣铐").playable &&
          !NextCardUpgrade({CardId(CardPool::Special, 3), false}), "初始牌编号或未发布形态错误");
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

void CheckTopChoices(bool up) {
  for (auto id : {CardId(Ronin, 4), CardId(Ronin, 105), CardId(Colorless, 18), CardId(Ironclad, 105)}) {
    const bool foresight = id == CardId(Colorless, 18);
    const bool retrieve = id == CardId(Ironclad, 105);
    const bool attack = retrieve || id == CardId(Ronin, 105);
    const int cost = foresight ? 0 : 1;
    const std::vector<EntityId> targets = attack ? std::vector<EntityId>{kEnemy} : std::vector<EntityId>{};
    const auto& card = *FindCardInfo(id);
    Fight game(card, up, {kSkill, kAttack}, {kSkill, kAttack, kSkill}, {kAttack, kSkill});
    auto hand = game.ExpectedHand(foresight ? 2 : 0);
    auto draw = game.Actor().piles.draw;
    if (foresight) draw.resize(draw.size() - 2);
    auto discard = game.Actor().piles.discard;
    auto& options = retrieve ? discard : hand;
    const auto chosen = foresight ? options.back() : options.front();
    auto result = game.turns->TryPlay(kA, kCard, targets);
    game.ExpectDamage(retrieve ? (up ? 12 : 9) : attack ? (up ? 10 : 6) : 0);
    game.Check(game.Actor().block == (id == CardId(Ronin, 4) ? (up ? 10 : 7) : 0) &&
               game.Actor().piles.draw == draw, "请求选牌前应完成格挡、攻击或抽牌");
    result = game.Choose(result, cost, options, {chosen}, 1,
                         retrieve ? TargetDomain::OwnDiscard : TargetDomain::OwnHand);
    options.erase(std::find(options.begin(), options.end(), chosen));
    draw.push_back(chosen);
    Fight::Pile exhausted;
    (foresight && !up ? exhausted : discard).push_back(kCard);
    game.CheckResolved(result, cost, discard, exhausted);
    game.Check(game.Actor().piles.hand == hand && game.Actor().piles.draw == draw &&
               game.Actor().roundHistory.extraDrawn == (foresight ? 2 : 0) &&
               !game.Actor().roundHistory.cardsDiscarded, "置顶不能改变其它实例、计作抽牌或弃牌");
    game.Check(game.turns->EndTurn(kA) == TurnResult::Applied &&
               game.turns->EndTurn(kB) == TurnResult::Advanced &&
               game.Actor().piles.hand == Fight::Pile{chosen}, "下一轮应抽回置顶的同一实例");
    Fight empty(card, up, {}, {});
    empty.Play(targets, cost, foresight && !up);
    if (id == CardId(Ronin, 4)) empty.Check(empty.Actor().block == (up ? 10 : 7), "无牌仍获格挡");
  }
}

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

void CheckResources(bool up) {
  for (auto id : {CardId(Ironclad, 216), CardId(Ironclad, 313)}) {
    const bool offering = id == CardId(Ironclad, 313);
    const int loss = offering ? 6 : 3;
    Fight game(*FindCardInfo(id), up);
    game.Actor().block = 9;
    game.Play({}, 0, offering, !offering && up ? 3 : 2);
    game.Check(game.Actor().hp == 100 - loss && game.Actor().block == 9 &&
               game.Actor().piles.hand.size() == (offering ? (up ? 5u : 3u) : 0u),
               "付血不受格挡影响，祭品应在回能后抽牌");
    Fight lethal(game.card, up);
    lethal.Actor().hp = loss;
    lethal.Check(lethal.turns->TryPlay(kA, kCard, {}) == PlayCardResult::ActorDied &&
                 lethal.Actor().energy == registry.hero.baseEnergy && !lethal.Actor().roundHistory.extraDrawn,
                 "致死付血不得执行回能与抽牌");
  }
  Fight ritual(Card(Ironclad, "被遗忘的仪式"), up);
  ritual.Actor().energy = 0;
  ritual.Check(ritual.turns->TryPlay(kA, kCard, {}) == PlayCardResult::InsufficientEnergy &&
               ritual.Actor().energy == 0 && ContainsCard(ritual.Actor().piles.hand), "不能预支本牌的回能");
  ritual.Actor().energy = registry.hero.baseEnergy;
  ritual.Play({}, 1, true, up ? 4 : 3);
  Fight(Card(Colorless, "生产制造"), up).Play({}, 0, true, up ? 3 : 2);
  Fight adrenaline(Card(Silent, "肾上腺素"), up);
  adrenaline.Play({}, 0, true, up ? 2 : 1);
  adrenaline.Check(adrenaline.Actor().piles.hand.size() == 2, "肾上腺素应抽两张");
  Fight anxious(Card(Colorless, "心神不宁"), up);
  anxious.Play({}, 0, false, up ? 3 : 2);
  anxious.Check(anxious.Actor().piles.hand.size() == (up ? 3u : 2u), "空手应回能并抽牌");
  Fight held(anxious.card, up, {kSkill});
  held.Play({}, 0);
  held.Check(held.Actor().piles.hand.size() == 1, "离手后非空不得触发");
  Fight(anxious.card, up).ExpectRetain(true);

  for (int hp : {70, 98}) {
    Fight poison(Card(Ronin, "饮鸩止渴"), up);
    poison.Actor().hp = hp;
    poison.Apply(kActor, kPoisonStatus, 2);
    poison.Play({}, 1, true);
    poison.Check(poison.Actor().hp == std::min(100, hp + (up ? 9 : 7)), "治疗量或生命上限错误");
    poison.ExpectStatus(kActor, kPoisonStatus, 7);
    poison.ExpectStatus(kAlly, kPoisonStatus, 0);
    Fight heal(Card(Ironclad, "时候未到"), up);
    heal.Actor().hp = hp;
    heal.Play({}, 2, true);
    heal.Check(heal.Actor().hp == std::min(100, hp + (up ? 13 : 10)), "治疗量或生命上限错误");
  }
  const auto& spark = Card(Ronin, "灵光一现");
  Fight actual(spark, up, {CardId(Ironclad, 202)}, {CardId(Ironclad, 202), kSkill, CardId(Ronin, 4)});
  actual.Play({}, 2, false, up ? 4 : 1);
  actual.Check(actual.Actor().roundHistory.extraDrawn == (up ? 3 : 2), "灵光一现实抽张数错误");
  Fight full(spark, up, std::vector<CardDefinitionId>(9, kSkill), {CardId(Ironclad, 202), CardId(Ronin, 4)});
  full.Play({}, 2, false, 1);
  full.Check(full.Actor().piles.draw.size() == 1, "满手不能计入未抽到的费用");
  Fight(spark, up, {CardId(Ironclad, 202)}, {}).Play({}, 2);
}

void CheckIronclad(bool up) {
  CheckIroncladChoices(up);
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

void CheckSilent(bool up) {
  CheckSilentChoices(up);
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

void CheckColorless(bool up) {
  CheckPurify(up);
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
    state.events.Discard();  // 忽略开场与初始状态准备事件。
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
    Check(state.events.BuildBatch(state.stamp).empty(), "非法目标不应产生战斗事件");
    Play(targets, cost, exhaust);
    const auto& ally = state.players[1];
    const auto& dead = Enemy(kDead);
    Check(ally.hp == ally.maxHp && ally.block == 7 && ally.statuses.empty() &&
          Actor().hp == Actor().maxHp && Actor().block == 0 &&
          StatusSystem::Stacks(state, kActor, kWeakStatus) == weak, "敌方效果波及了玩家");
    ExpectStatus(kActor, kVulnerableStatus, 0);
    Check(dead.hp == 0 && dead.block == 9 && dead.statuses.empty(), "群体效果波及了已死亡敌人");
  }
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
};

void CheckPlayers(bool up) {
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
               shield.state.players[1].block == 17, "队友获得直接格挡，不扣施放者格挡且不读队友敏捷");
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
  instances.erase(std::remove_if(instances.begin(), instances.end(),
                                 [](const auto& card) { return card.owner == kB; }), instances.end());
  noAlly.Check(noAlly.turns->TryPlay(kA, kCard, {kAlly}) == PlayCardResult::InvalidTarget &&
               noAlly.Actor().hp == 100, "阵亡队友不是合法目标，不能付血");
}

void CheckTemporaryStats(bool up) {
  Fight strike(Card(Ironclad, "预备打击"), up, {CardId(Ironclad, 221)});
  strike.Apply(kActor, kStrengthStatus, 2);
  strike.Play({kEnemy}, 1);
  strike.ExpectDamage(up ? 11 : 9);
  strike.ExpectStatus(kActor, kTemporaryStrengthStatus, up ? 4 : 3);
  strike.Check(strike.turns->TryPlay(kA, CardInstanceId{2}, {}) == PlayCardResult::Resolved &&
               strike.Actor().block == (up ? 45 : 40), "跃跃欲试应合计永久与临时力量");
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
  anticipate.Check(anticipate.turns->TryPlay(kA, CardInstanceId{2}, {}) == PlayCardResult::Resolved &&
                   anticipate.Actor().block == (up ? 10 : 8), "预判应实际增加技能格挡");
  for (auto* fight : {&strike, &wrist, &mangle, &anticipate}) {
    fight->Check(fight->turns->EndTurn(kA) == TurnResult::Applied &&
                 fight->turns->EndTurn(kB) == TurnResult::Advanced, "临时属性到期推进失败");
    fight->ExpectStatus(kActor, kTemporaryStrengthStatus, 0);
    fight->ExpectStatus(kActor, kTemporaryDexterityStatus, 0);
    fight->ExpectStatus(kEnemy, kTemporaryStrengthStatus, 0);
  }
  strike.ExpectStatus(kActor, kStrengthStatus, 2);
  wrist.ExpectStatus(kEnemy, kStrengthStatus, 1);
  GroupFight wail(Silent, "尖啸", up);
  wail.Apply(kSelected, kArtifactStatus, 1);
  wail.PlayChecked({}, 1, true);
  wail.ExpectStatus(kSelected, kArtifactStatus, 0);
  wail.ExpectStatus(kSelected, kTemporaryStrengthStatus, 0);
  for (auto id : {kEnemy, kLast}) wail.ExpectStatus(id, kTemporaryStrengthStatus, up ? -8 : -6);
}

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
  sword.Check(sword.Enemy(kEnemy).hp + sword.Enemy(kSelected).hp + sword.Enemy(kLast).hp ==
              106 - segments * 3, "每段应重新选择存活敌人");
  GroupFight flask(Silent, "弹跳药瓶", up);
  GroupFight replay(Silent, "弹跳药瓶", up);
  flask.PlayChecked({}, 2);
  replay.PlayChecked({}, 2);
  int total = 0;
  for (auto id : {kEnemy, kSelected, kLast}) {
    const int count = StatusSystem::Stacks(flask.state, id, kPoisonStatus).value();
    replay.ExpectStatus(id, kPoisonStatus, count);
    flask.Check(count % 3 == 0, "每段应恰给三层毒");
    total += count;
  }
  flask.Check(total == 3 * segments, "随机施毒段数错误");
}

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
  cut.ExpectOrder({{kEnemy, hit}, {kSelected, hit}, {kLast, hit}}, {kEnemy, kLast});
  chain.ExpectOrder({{kSelected, hit}, {kEnemy, splash}, {kSelected, splash}, {kLast, splash}});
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

void CheckHistoryCards(bool up) {
  const auto& perfect = Card(Ironclad, "完美打击");
  Fight alone(perfect, up, {}, {});
  alone.Play({kEnemy}, 2);
  alone.ExpectDamage(up ? 9 : 8);
  const auto strike = CardId(Ironclad, 1);
  Fight mixed(perfect, up, {strike, strike, kSkill}, {CardId(Ironclad, 109), kSkill},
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
  Fight discard(Card(Silent, "早有准备"), true, {memento.id}, {kSkill, kAttack});
  discard.state.cardInstances.at(1).upgraded = up;
  discard.Play({}, 0);
  discard.Check(discard.Actor().roundHistory.cardsDiscarded == 2 &&
                discard.Actor().piles.discard.size() == 3 &&
                discard.turns->TryPlay(kA, CardInstanceId{2}, {kEnemy}) == PlayCardResult::Resolved,
                "主动弃两张与出牌归堆必须分开");
  discard.ExpectDamage(up ? 21 : 17);

  const auto& murder = Card(Silent, "谋杀");
  Fight first(murder, up);
  first.Play({kEnemy}, up ? 2 : 3);
  first.ExpectDamage(2);  // 首轮实际抽到本牌，队友的抽牌不算。
  Fight unpaid(murder, up);
  const auto energy = up ? 1 : 2;
  unpaid.Actor().energy = energy;
  unpaid.Check(unpaid.turns->TryPlay(kA, kCard, {kEnemy}) == PlayCardResult::InsufficientEnergy &&
               unpaid.Actor().energy == energy && ContainsCard(unpaid.Actor().piles.hand) &&
               !unpaid.Actor().battleHistory.cardsPlayed, "费用不足不得改变实例、能量或出牌历史");
  unpaid.ExpectDamage(0);

  // 首轮抽后空翻，额外抽两张；次轮正常抽到谋杀。只打指定目标。
  Fight draw(registry, Card(Silent, "后空翻"), false, {kEnemy, kLast}, {},
             {murder.id, kAttack, kSkill});
  draw.state.cardInstances.at(1).upgraded = up;
  draw.Play({}, 1);
  draw.Check(draw.turns->EndTurn(kA) == TurnResult::Applied &&
             draw.turns->EndTurn(kB) == TurnResult::Advanced &&
             draw.Actor().battleHistory.normalDrawn == 2 && draw.Actor().battleHistory.extraDrawn == 2 &&
             draw.turns->TryPlay(kA, CardInstanceId{2}, {kLast}) == PlayCardResult::Resolved &&
             draw.Actor().energy == 20 - (up ? 2 : 3) && draw.state.enemies[1].hp == 495,
             "谋杀应合计本人跨轮实抽，升级仅降费");
  draw.ExpectDamage(0);

  // 只有一张库存时，抽二只计实际入手的一张。
  Fight shortDraw(Card(Silent, "后空翻"), false, {}, {murder.id});
  shortDraw.state.cardInstances.at(1).upgraded = up;
  shortDraw.Play({}, 1);
  shortDraw.Check(shortDraw.turns->TryPlay(kA, CardInstanceId{2}, {kEnemy}) == PlayCardResult::Resolved,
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
  game.Check(game.turns->TryPlay(kA, CardInstanceId{3}, {kEnemy}) == PlayCardResult::Resolved &&
             game.turns->TryPlay(kA, CardInstanceId{2}, {}) == PlayCardResult::Resolved &&
             game.Actor().block == 2 * (up ? 12 : 9), "邪眼应分两段获得格挡");
  game.ExpectDamage((up ? 3 : 2) * 7);

  // 上一轮的付血与消耗仍在整场历史里，不能使本轮的两种条件成立。
  for (const auto id : {spite.id, eye.id}) {
    Fight reset(Card(Ironclad, "祭品"), false, {}, {id, kSkill, kSkill, kSkill});
    reset.state.cardInstances.at(1).upgraded = up;
    reset.Play({}, 0, true, 2);
    const auto targets = id == spite.id ? std::vector<EntityId>{kEnemy} : std::vector<EntityId>{};
    reset.Check(reset.turns->EndTurn(kA) == TurnResult::Applied &&
                reset.turns->EndTurn(kB) == TurnResult::Advanced &&
                reset.turns->TryPlay(kA, CardInstanceId{2}, targets) == PlayCardResult::Resolved &&
                reset.Actor().block == (id == eye.id ? (up ? 11 : 8) : 0), "邪眼误计上轮消耗");
    reset.ExpectDamage(id == spite.id ? 5 : 0);
  }
}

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
  chain.Check(chain.turns->TryPlay(kB, chain.state.players[1].piles.hand.front(), {}) == PlayCardResult::Resolved &&
              chain.turns->EndTurn(kA) == TurnResult::Applied && chain.turns->EndTurn(kB) == TurnResult::Advanced &&
              chain.turns->TryPlay(kA, CardInstanceId{2}, {kEnemy}) == PlayCardResult::Resolved &&
              chain.Actor().battleHistory.cardsPlayed == 2, "金斧跨轮计数错误");
  chain.ExpectDamage(11);
  for (int count : {2, 3}) {
    for (auto name : {"灰烬打击", "契约终结"}) {
      const auto& card = Card(Ironclad, name);
      const bool single = card.id == CardId(Ironclad, 201);
      Fight game(registry, card, up, {kEnemy, kLast}, std::vector<CardDefinitionId>(count, kSkill));
      auto& piles = game.Actor().piles;
      piles.exhaust.assign(piles.hand.begin(), piles.hand.end() - 1);
      piles.hand = {kCard};
      const auto result = single ? game.turns->TryPlay(kA, kCard, {kEnemy}) : game.turns->TryPlay(kA, kCard, {});
      game.CheckResolved(result, single ? 1 : 0, {kCard}, piles.exhaust);
      const int all = !single && count >= 3 ? (up ? 24 : 18) : 0;
      game.ExpectDamage(single ? 6 + count * (up ? 4 : 3) : all);
      game.Check(game.state.enemies[1].hp == 500 - all, "按本人当前消耗堆判定群体攻击");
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
  for (const auto& stock : std::vector<std::vector<CardDefinitionId>>{{}, {kAttack}, {kSkill}}) {
    Fight escape(Card(Silent, "逃脱计划"), up, {kSkill}, stock);
    escape.Play({}, 0);
    const bool skill = !stock.empty() && stock.front() == kSkill;
    escape.Check(escape.Actor().block == (skill ? (up ? 5 : 3) : 0) &&
                 escape.Actor().piles.hand.size() == 1 + stock.size(), "应只检查本次实抽的牌");
  }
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

void CheckFocus(bool up) {
  const auto& thrust = Card(Ronin, "突刺");
  Fight combo(Card(Ronin, "凝神"), up, {thrust.id, CardId(Ronin, 1)});
  combo.Play({}, up ? 0 : 1);
  combo.ExpectStatus(kActor, kFocusStatus, 2);
  combo.ExpectStatus(kActor, kStrengthStatus, 0);
  combo.Check(combo.turns->TryPlay(kA, CardInstanceId{2}, {kEnemy}) == PlayCardResult::Resolved,
              "凝神后突刺失败");
  combo.ExpectDamage(8);  // 先伤害，此时目标还没有撕裂。
  combo.ExpectStatus(kEnemy, kRendStatus, 1);
  combo.Check(combo.turns->TryPlay(kA, CardInstanceId{3}, {kEnemy}) == PlayCardResult::Resolved,
              "撕裂后的打击失败");
  combo.ExpectDamage(8 + 6 + 4);
  combo.Check(combo.turns->EndTurn(kA) == TurnResult::Applied &&
              combo.turns->EndTurn(kB) == TurnResult::Advanced, "专注跨轮失败");
  combo.ExpectStatus(kEnemy, kRendStatus, 1);
  combo.ExpectStatus(kActor, kFocusStatus, 2);

  struct Attacker final : Registry {
    EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const override {
      return {1, EnemyTargetPolicy::Fixed, {kActor},
              {PrimitiveEffectSpec{TargetBinding::IntentTargets, DealDamageSpec{5}}}};
    }
  } attacker;
  for (int block : {4, 5}) {
    Fight hit(attacker, combo.card, up, {kEnemy}, {CardId(Ironclad, 216)}, {kSkill});
    hit.Play({}, up ? 0 : 1);
    hit.Check(hit.turns->TryPlay(kA, CardInstanceId{2}, {}) == PlayCardResult::Resolved, "放血失败");
    hit.ExpectStatus(kActor, kFocusStatus, 2);
    hit.Apply(kActor, kPoisonStatus, 1);
    hit.Actor().block = block;
    hit.Check(hit.turns->EndTurn(kA) == TurnResult::Applied &&
              hit.turns->EndTurn(kB) == TurnResult::Advanced && hit.Actor().hp == 96 - (5 - block),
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
  drill.ExpectDamage(up ? 9 : 6);
  drill.ExpectStatus(kEnemy, kRendStatus, 2);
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
    twin.ExpectDamage(up ? 9 : 6);
    twin.Check(twin.Actor().block == focus, "二刀流未按专注给格挡");
    Fight dull(Card(Ronin, "钝感"), up);
    dull.Apply(kActor, kFocusStatus, focus);
    dull.Play({}, 2);
    dull.Check(dull.Actor().block == std::max(0, (up ? 19 : 16) - focus), "钝感格挡错误");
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
    spend.Check(spend.Actor().block == std::min(3, focus) * (up ? 9 : 7), "识破只能消耗最多三点");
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
    exploit.ExpectDamage(2 * ((up ? 4 : 3) + (rend ? 4 : 0)));
    exploit.Check(exploit.Actor().piles.hand.size() == (rend ? (up ? 2u : 1u) : 0u), "撕裂条件抽牌错误");
  }
  for (bool secondPhase : {false, true}) {
    GroupFight kill(Ronin, "击破", up);
    kill.Enemy(kSelected).hp = up ? 35 : 30;
    if (secondPhase) kill.Enemy(kSelected).secondPhaseHp = 55;
    kill.PlayChecked({kSelected}, 3);
    kill.ExpectStatus(kActor, kFocusStatus, secondPhase ? 0 : (up ? 6 : 5));
    kill.Check(kill.Enemy(kSelected).hp == (secondPhase ? 55 : 0), "转阶段不得判定为斩杀");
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
// 同一怪物定义在一场出现三次。群体牌必须按实体逐一命中，不能按定义去重或重复结算胜利。
void CheckBatSweep() {
  const auto lineup = ResolveEncounter({EncounterPool::Weak, 1, 4}, 1).value();
  Require(lineup.size() == 3 && lineup[0] == lineup[1] && lineup[1] == lineup[2], "蝙蝠群阵容错误");
  for (const bool upgraded : {false, true}) {
    BattleSystem core(BattleContent());
    const DeckEntry sweep{CardId(Ironclad, 103), upgraded};
    const auto start = core.start({BattleId{71}, 236, {{kA, kIroncladCharacter, 80, 80, {sweep}, {}}}, lineup});
    Require(start.update.frame && !start.update.stopped, "蝙蝠群开场失败");
    const auto& s = start.update.frame->snapshot;
    const CommandEnvelope command{s.stamp, kA, CommandId{1}, 1, PlayCardCommand{s.players.front().hand.at(0).id, {}}};
    const auto update = core.submit(kA, command);
    Require(update.frame && !update.stopped && !core.submit(kA, command).frame, "群体攻击未结算或被重发");
    const auto& after = update.frame->snapshot;
    std::set<EntityId> targets;
    for (const auto& enemy : after.enemies) {
      Require(targets.insert(enemy.combatant.id).second && enemy.combatant.hp == (upgraded ? 0 : 2),
              "突破没有逐个命中三只独立蝙蝠");
    }
    Require(targets.size() == 3 && after.players.front().combatant.hp == 79 &&
            (upgraded ? after.outcome == BattleOutcome::Victory : !after.outcome), "突破付血或终局错误");
  }
}
}  // namespace

int main() {
  try {
    CheckCatalog();
    CheckBatSweep();
    CheckMissingUpgrade();
    CheckMerchantCards();
    Fight(Card(CardPool::Special, "金币"), false).Play({}, 0, true, 2);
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
    std::cout << "[PASS] " << cts::content::CardCatalog().size() << " 张目录牌及战斗测试\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
  } catch (...) {
    std::cerr << "[FAIL] 未知异常\n";
  }
  return 1;
}
