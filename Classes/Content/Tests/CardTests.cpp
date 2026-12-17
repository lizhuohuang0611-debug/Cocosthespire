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
struct Registry final : CardRegistry, IEnemyPolicy {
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
      : card(info), upgraded(up) {
    PlayerState a;
    a.player = kA;
    a.entity = kActor;
    a.hp = a.maxHp = registry.hero.baseMaxHp;
    PlayerState b = a;
    b.player = kB;
    b.entity = kAlly;
    DrawSystem::SeedShuffleRandom(a, 42, 0);
    DrawSystem::SeedShuffleRandom(b, 42, 1);
    EnemyState enemy;
    enemy.entity = kEnemy;
    enemy.hp = enemy.maxHp = registry.enemy.maxHp;
    state.enemies.push_back(enemy);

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

    auto config = ContentAssembly::Build(state, registry,
        {{kA, registry.hero.id, {}}, {kB, registry.hero.id, {}}},
        {{kEnemy, registry.enemy.id}}, 42);
    Check(config.has_value() == card.CanPlayForm(up), "装配结果与该形态的发布状态不符");
    if (!config) return;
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
  void Play(const std::vector<EntityId>& targets, int cost, bool exhaust = false) {
    const auto allyHand = state.players[1].piles.hand;
    Check(turns.value().TryPlay(kA, kCard, targets) == PlayCardResult::Resolved &&
          executor.canBegin() && !executor.lastFault(), "出牌未正常结算");
    Check(Actor().energy == registry.hero.baseEnergy - cost, "扣费错误");
    const auto& piles = Actor().piles;
    Check(!ContainsCard(piles.hand) && !ContainsCard(piles.draw) && piles.resolving.empty() &&
          (exhaust ? piles.exhaust : piles.discard) == std::vector<CardInstanceId>{kCard} &&
          (exhaust ? piles.discard : piles.exhaust).empty(), "离手或归堆错误");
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
  int forms = 0;
  for (const auto& card : CardCatalog()) {
    Require(ids.insert(card.id).second && FindCardInfo(card.id) == &card, "ID 重复或查找错误");
    const auto number = static_cast<std::uint16_t>(card.id);
    Require(number && card.id == CardId(card.pool, number), "ID 与所属池不符");
    ++total[card.pool];
    if (card.IsCharacterReward(false)) ++solo[card.pool];
    if (card.IsCharacterReward(true)) ++duo[card.pool];
    const bool special = card.pool == CardPool::Special || (card.pool == Ronin && card.name == "佯攻");
    Require((card.rarity == Rarity::Special) == special, "特殊牌归属错误");
    CheckForms(card);
    if (card.CanPlayForm(false)) ++playable[card.pool];
    forms += card.CanPlayForm(false) + card.CanPlayForm(true);
  }
  Require(total.size() == 5 && total[Ironclad] == 90 && total[Silent] == 91 && total[Ronin] == 64 &&
          total[Colorless] == 58 && total[CardPool::Special] == 7, "设计卡池数量错误");
  Require(playable[Ironclad] == 23 && playable[Silent] == 15 && playable[Ronin] == 6 &&
          playable[Colorless] == 12 && playable[CardPool::Special] == 2 && forms == 114,
          "发布形态清单变化，请核对卡牌接口缺口.md");
  std::cout << "[PASS] " << forms << " 个可执行形态均通过双人装配与出牌测试\n";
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
  CheckDeck(Silent, {{"打击", 5}, {"防御", 5}, {"中和", 1}, {"生存者", 1}},
            {{"生存者", 1}});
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

void CheckIronclad(bool up) {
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

void CheckSilent(bool up) {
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

void CheckColorless(bool up) {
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

void CheckBaseOnly() {
  const auto& blind = Card(Colorless, "致盲");
  Require(blind.CanPlayForm(false) && !blind.CanPlayForm(true), "致盲应仅发布基础形态");
  Fight base(blind, false);
  base.Play({kEnemy}, 0);
  base.ExpectStatus(kEnemy, kWeakStatus, 2);

  // 装配拒绝之外，直接验证出牌入口也不能把缺失的升级回退为基础形态。
  Fight invalid(blind, false);
  invalid.state.cardInstances.front().upgraded = true;
  const auto result = PlayCardSystem::TryPlay(invalid.executor, kA, kCard,
      blind.playable.value(), {kEnemy}, &registry);
  invalid.Check(result == PlayCardResult::InvalidContent && ContainsCard(invalid.Actor().piles.hand),
                "缺失的升级形态未被拒绝");
  invalid.ExpectStatus(kEnemy, kWeakStatus, 0);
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
    CheckBaseOnly();
    for (bool up : {false, true}) {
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
