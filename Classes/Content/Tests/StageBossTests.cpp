#include <algorithm>
#include <array>
#include <iostream>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/ContentAssembly.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Content/BattleContent.h"
#include "Content/Relics/BossRewards.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr EntityId kBoss{700}, kFirst{40}, kSecond{10};  // 席位顺序与实体 ID 顺序不同。
constexpr PlayerId kA{1}, kB{2};
constexpr auto kBlind = CardId(CardPool::Colorless, 20);
constexpr auto kBlood = CardId(CardPool::Ironclad, 206);
constexpr auto kStrike = CardId(CardPool::Ironclad, 1);

void Check(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}

struct NoRandom : DecisionRandom {
  std::uint32_t uniformIndex(std::uint32_t) override {
    throw std::runtime_error("阶段 Boss 不应消耗决策随机数");
  }
};

// 使用正式注册表和核心回合链。测试按已知顺序建堆，便于指定轮次打出卡牌。
struct Fight {
  BattleState state;
  ActionExecutor executor{state};
  std::optional<TurnManager> turns;

  explicit Fight(StageBoss boss, bool duo = false, std::vector<DeckEntry> deck = {},
                 bool withRelics = false, std::vector<RelicDefinitionId> firstRelics = {}) {
    const auto& registry = BattleContent();
    const auto* def = BossDefinition(boss, duo ? 2 : 1);
    Check(def && registry.findEnemy(def->id) == def, "Boss 定义缺失");
    auto& enemy = state.enemies.emplace_back();
    enemy.entity = kBoss;
    enemy.hp = enemy.maxHp = def->maxHp;
    std::vector<SeatContentBinding> seats;
    for (unsigned i = 0; i < (duo ? 2u : 1u); ++i) {
      const auto hero = i == 1 && withRelics ? kSilentCharacter : kIroncladCharacter;
      const auto* character = registry.findCharacter(hero);
      Check(character != nullptr, "角色未注册");
      auto& player = state.players.emplace_back();
      player.player = i ? kB : kA;
      player.entity = i ? kSecond : kFirst;
      player.hp = player.maxHp = character->baseMaxHp;
      DrawSystem::SeedShuffleRandom(player, 7, i);
      seats.push_back({player.player, hero, {}});
      if (i == 0) seats.back().relics = std::move(firstRelics);
      if (withRelics && i == 1) seats.back().relics.push_back(kSnakeRing);
      for (const auto& entry : deck) {
        const auto id = static_cast<CardInstanceId>(state.cardInstances.size() + 1);
        state.cardInstances.push_back({id, entry.definition, player.player, entry.upgraded});
        player.piles.draw.push_back(id);
      }
    }
    auto config = ContentAssembly::Build(state, registry, seats, {{kBoss, def->id}}, 7);
    Check(config.has_value(), "正式内容装配失败");
    turns.emplace(executor, std::move(*config));
    Check(turns->StartFirstRound() == TurnResult::Advanced, "首轮准备失败");
  }

  EnemyState& Enemy() { return state.enemies.front(); }
  PlayerState& First() { return state.players.front(); }
  PlayerState& Second() { return state.players.at(1); }
  void Move(std::uint32_t expected) {
    Check(Enemy().intent && Enemy().intent->moveId == expected, "预告招式错误");
    Check(Enemy().plannedMove && Enemy().plannedMove->moveId == expected, "招式与意图不符");
  }
  void Next() {
    for (const auto& player : state.players) {
      if (!player.isAlive() || player.ready) continue;
      const auto result = turns->EndTurn(player.player);
      if (result == TurnResult::Advanced) return;
      if (result != TurnResult::Applied) {
        throw std::runtime_error("第 " + std::to_string(state.stamp.round) + " 轮结束失败，招式 " +
            std::to_string(Enemy().intent ? Enemy().intent->moveId : 0) + "，TurnResult=" +
            std::to_string(static_cast<int>(result)));
      }
    }
    throw std::runtime_error("未能推进下一轮");
  }
  void Apply(EntityId target, StatusTypeId status, int stacks) {
    Check(StatusSystem::Apply(state, kFirst, target, status, stacks) == StatusResult::Changed,
          "准备状态失败");
  }
  void Expect(EntityId target, StatusTypeId status, int stacks) {
    const auto actual = StatusSystem::Stacks(state, target, status);
    if (actual != stacks) {
      throw std::runtime_error("第 " + std::to_string(state.stamp.round) + " 轮，招式 " +
          std::to_string(Enemy().intent->moveId) + "，状态 " +
          std::to_string(static_cast<unsigned>(status)) + " 预期 " + std::to_string(stacks) +
          "，实际 " + std::to_string(actual.value_or(-1)));
    }
  }
};

void RegistryAndOpening() {
  const auto& registry = BattleContent();
  const auto* ronin = registry.findCharacter(kRoninCharacter);
  const auto* info = FindCharacterInfo(kRoninCharacter);
  Check(ronin && info && info->startingGold == 99 && ronin->baseMaxHp == 75 &&
        ronin->baseEnergy == 3 && ronin->drawPerTurn == 5 && ronin->starterDeck.size() == 10 &&
        info->starterRelic == kMindsEye && registry.findRelic(kMindsEye), "浪人试玩参数或心眼未发布");
  Check(!registry.findCharacter(CharacterDefinitionId{}) && !registry.findRelic(kBurningBlood) &&
        !registry.findEnemy(EnemyDefinitionId{0}) && !registry.findEnemyPolicy(EnemyPolicyId{0}) &&
        !FindBossMove(606) && !BossDefinition(StageBoss::Giant, 3), "无效或不完整内容不应发布");
  Check(BurningBloodHealing(72, 80) == 6 && BurningBloodHealing(79, 80) == 1 &&
        BurningBloodHealing(80, 80) == 0, "燃烧之血治疗封顶错误");
  const auto* hero = registry.findCharacter(kIroncladCharacter);
  const auto* hunter = registry.findCharacter(kSilentCharacter);
  Check(hero && hunter && hero->starterDeck.size() == 10 && hunter->starterDeck.size() == 12,
        "初始牌组信息错误");
  Fight starter(StageBoss::Taotie, false, hero->starterDeck);
  Check(starter.First().piles.hand.size() == 5 && starter.First().energy == 3,
        "正式战士初始牌组无法开战");
  Check(starter.turns->TryPlay(kA, CardInstanceId{10}, {kBoss}) == PlayCardResult::Resolved &&
        starter.Enemy().hp == 112, "真实角色与卡牌注册未互通");
  starter.Expect(kBoss, kVulnerableStatus, 2);

  // 这里使用测试牌组而非删减版猎手起始牌。开战遗物均只作用于绑定席位。
  Fight fight(StageBoss::Taotie, true, std::vector<DeckEntry>(12, {kStrike, false}), true);
  Check(fight.First().hp == 80 && fight.Second().hp == 70 &&
        fight.First().piles.hand.size() == 5 && fight.Second().piles.hand.size() == 7,
        "蛇之戒指应只为本人额外抽两张");
  Check(registry.findRelic(BossRelicId(StageBoss::Minotaur, 2)), "新版狂怒战旗未注册");
  fight.Expect(kFirst, kStrengthStatus, 0);
  fight.Expect(kFirst, kVulnerableStatus, 0);
  fight.Expect(kSecond, kStrengthStatus, 0);
  fight.Expect(kSecond, kVulnerableStatus, 0);
  fight.Next();
  Check(fight.First().hp == 72 && fight.Second().hp == 62 && fight.Second().piles.hand.size() == 5,
        "首轮伤害错误或开战遗物重复触发");
  fight.Expect(kBoss, kVulnerableStatus, 1);
  fight.Next();
  fight.Expect(kFirst, kVulnerableStatus, 0);
  fight.Expect(kFirst, kStrengthStatus, 0);
}

void BellNormalDraw() {
  // 快照手牌总数相同不能区分正常抽牌和额外抽牌，直接核实核心实际计数。
  Fight fight(StageBoss::Taotie, true, std::vector<DeckEntry>(12, {kStrike, false}), true,
              {BossRelicId(StageBoss::Giant, 2)});
  for (unsigned round = 1; round <= 4; ++round) {
    if (round > 1) fight.Next();
    const auto normal = round == 1 ? 4u : 5u;
    const auto extra = round == 1 ? 0u : 2u;
    const auto& owner = fight.First();
    Check(owner.piles.hand.size() == normal + extra && owner.roundHistory.normalDrawn == normal &&
          owner.roundHistory.extraDrawn == extra && fight.Second().roundHistory.normalDrawn == 5 &&
          fight.Second().piles.hand.size() == (round == 1 ? 7u : 5u),
          "迟鸣钟舌首轮正常抽 4 张，后续正常抽 5 张再额外抽 2 张，不能影响蛇戒");
  }
}

void CatalogAndPlans() {
  constexpr int solo[] = {120, 110, 195, 180, 260, 240};
  constexpr int duo[] = {216, 198, 351, 324, 468, 432};
  constexpr int moves[] = {4, 5, 7, 4, 4, 5};
  std::set<EnemyDefinitionId> ids;
  NoRandom random;
  for (const auto& boss : StageBosses()) {
    const auto index = static_cast<unsigned>(boss.boss) - 1;
    Check(index < 6 && boss.stage == index / 2 + 1 && !boss.name.empty() && !boss.hint.empty(),
          "地图信息与阶段不符");
    Check(boss.solo.maxHp == solo[index] && boss.duo.maxHp == duo[index] &&
          boss.solo.policy == boss.duo.policy && ids.insert(boss.solo.id).second &&
          ids.insert(boss.duo.id).second, "单双人生命或 ID 错误");
    const auto* policy = BattleContent().findEnemyPolicy(boss.solo.policy);
    Check(policy != nullptr, "策略未注册");
    for (int n = 1; n <= moves[index]; ++n) {
      const auto id = (index + 1) * 100 + n;
      auto* spec = FindBossMove(id);
      Check(spec && !spec->name.empty() && !spec->effects.empty(), "招式资料不完整");
      // 同轮目标失效时，应保持已预告招式；不能借此再读取血量改变决策。
      EnemyDecisionView view{2, kBoss, DecisionReason::BeforeAction, EnemyIntent{id, {}, {}},
                             {{kFirst, 0, 80, 0, {}}, {kSecond, 60, 70, 0, {}}},
                             {{kBoss, 1, boss.duo.maxHp, 0, {}}}};
      auto plan = policy->plan(view, random);
      Check(plan.moveId == id && plan.effects.size() == spec->effects.size(), "目标重选时错误换招");
      if (spec->aim == BossAim::Self) Check(plan.preferredTargets.empty(), "自身招式多选玩家");
      else Check(plan.preferredTargets == std::vector<EntityId>{kSecond}, "目标失效后未过滤死亡席位");
    }
    for (bool two : {false, true}) {
      Fight battle(boss.boss, two);
      battle.Move((index + 1) * 100 + 1);
      if (two && boss.boss != StageBoss::Giant && boss.boss != StageBoss::Minotaur) {
        Check(battle.Enemy().intent->targets == std::vector<EntityId>{kFirst, kSecond},
              "全体攻击使用了错误的席位顺序");
      }
    }
  }
}

void Taotie() {
  for (bool duo : {false, true}) {
    for (int delta : {0, 1}) {
      Fight f(StageBoss::Taotie, duo);
      for (int cycle = 1; cycle <= 4; ++cycle) {
        f.Move(101);
        const auto carried = StatusSystem::Stacks(f.state, kBoss, kVulnerableStatus).value();
        f.Next();
        f.Move(102);
        // 噎住的余额会叠加；张口 +2，Boss 行动结束时再衰减一层。
        f.Expect(kBoss, kVulnerableStatus, carried + 1);
        f.Enemy().hp = cycle == 4 ? 1 : f.Enemy().maxHp * (4 - cycle) / 4 + delta;
        f.Next();
        const bool choke = cycle <= 3 && !delta;
        f.Move(choke ? 104 : 103);
        Check(f.Enemy().intent->targets.empty(), "吞咽不应选人");
        if (delta && cycle < 4) --f.Enemy().hp;
        f.Next();
        Check(f.Enemy().block == (choke ? 0 : 6), "吞咽分支格挡错误");
        f.Expect(kBoss, kStrengthStatus, delta ? 2 * cycle : (cycle == 4 ? 2 : 0));
        for (auto& player : f.state.players) player.hp = player.maxHp;
      }
    }
  }
}

void Medusa() {
  for (bool early : {false, true}) {
    Fight f(StageBoss::Medusa, false, std::vector<DeckEntry>(6, {kBlind, false}));
    f.Next();
    f.Move(202);
    Check(f.First().hp == 72, "游蛇应逐段攻击再在轮初结算毒伤");
    if (!early) f.Apply(kBoss, kPoisonStatus, 3);
    auto blind = [&] {
      Check(f.turns->TryPlay(kA, f.First().piles.hand.front(), {kBoss}) == PlayCardResult::Resolved,
            "致盲出牌失败");
    };
    if (early) blind();
    f.Next();
    f.Move(early ? 204 : 203);
    Check(f.Enemy().block == 8, "蛇发覆面应为自身获得格挡");
    if (!early) blind();
    f.Move(early ? 204 : 203);
    const auto hp = f.First().hp;
    f.Next();
    Check(hp - f.First().hp == (early ? 6 : 11), "提前或当轮虚弱的段数/取整错误");
    f.Move(205);
    f.Next();
    f.Move(201);
    f.Expect(kBoss, kStrengthStatus, 1);
  }
  Fight vulnerable(StageBoss::Medusa);
  vulnerable.Next();
  vulnerable.Apply(kBoss, kVulnerableStatus, 2);
  vulnerable.Next();
  vulnerable.Move(204);
}

void Giant() {
  for (bool duo : {false, true}) {
    for (int delta : {0, 1}) {
      Fight f(StageBoss::Giant, duo);
      f.Next();
      f.Move(302);
      Check(f.Enemy().block == 8, "酣眠格挡错误");
      f.Enemy().hp = (duo ? 263 : 146) + delta;
      f.Next();
      if (delta) {
        f.Move(302);
        f.Enemy().hp = 1;
        f.Next();
        f.Move(304);
      } else {
        f.Move(303);
      }
      f.Next();
      f.Move(305);
      Check(f.Enemy().block == (delta ? 12 : 0), "惊坐和钟响不能同时触发");
      f.Expect(kBoss, kStrengthStatus, delta ? 2 : 0);
      f.Expect(kBoss, kVulnerableStatus, delta ? 0 : 1);
      const int hp = f.First().hp;
      f.Next();
      f.Move(306);
      Check(hp - f.First().hp == 24 + 2 * delta, "落锤未应用当前力量");
      f.Next();
      f.Move(307);
      f.Next();
      f.Move(305);
      f.Expect(kBoss, kStrengthStatus, delta ? 4 : 2);
    }
  }
}

void Mirror() {
  Fight f(StageBoss::Mirror, true, std::vector<DeckEntry>(5, {CardId(CardPool::Ironclad, 2), true}));
  f.Apply(kFirst, kStrengthStatus, 1);
  f.Apply(kSecond, kStrengthStatus, 4);
  f.Apply(kBoss, kStrengthStatus, 2);
  f.Next();
  f.Move(402);
  Check(f.Enemy().block == 8, "取影不能按玩家数重复加盾");
  const auto hp = f.First().hp;
  f.Next();
  f.Move(404);
  Check(f.First().hp == hp - 21 && f.Second().hp == hp - 21, "临摹剑锋的三段伤害错误");
  // 四轮累计 85 点，双方各打出一张防御+，确保能进入第二次力量比较。
  for (const auto& player : f.state.players) {
    const auto card = player.piles.hand.front();
    Check(f.turns->TryPlay(player.player, card, {}) == PlayCardResult::Resolved, "防御出牌失败");
  }
  f.Expect(kBoss, kStrengthStatus, 4);
  f.Next();
  f.Move(401);
  f.Next();
  f.Move(403);
}

void Minotaur() {
  for (int delta : {0, 1}) {
    Fight f(StageBoss::Minotaur, true);
    Check(f.Enemy().intent->targets == std::vector<EntityId>{kFirst}, "第一趟应优先第一席");
    f.Next();
    f.Move(502);
    f.Expect(kFirst, kVulnerableStatus, 2);
    f.Next();
    f.Move(504);
    Check(f.First().hp == 40 && f.Second().hp == 80, "冲锋易伤或单体目标错误");
    f.Next();
    f.Move(501);
    Check(f.Enemy().intent->targets == std::vector<EntityId>{kSecond}, "第二趟未换席位");
    f.Enemy().hp = 234 + delta;
    f.Next();
    f.Move(delta ? 502 : 503);
    const auto hp = f.Second().hp;
    f.Next();
    Check(hp - f.Second().hp == (delta ? 33 : 39), "冲锋应逐段独立计算易伤");
  }
  Fight reselect(StageBoss::Minotaur, true, std::vector<DeckEntry>(6, {kBlood, false}));
  reselect.Next();
  reselect.Move(502);
  reselect.Enemy().hp = 230;
  reselect.First().hp = 2;
  Check(reselect.turns->TryPlay(kA, reselect.First().piles.hand.front(), {kBoss}) ==
        PlayCardResult::ActorDied, "御血术应使首选席位退场");
  reselect.Move(502);
  Check(reselect.Enemy().intent->targets == std::vector<EntityId>{kSecond}, "预告目标未更新");
  reselect.Next();
  Check(reselect.Second().hp == 60 && reselect.Enemy().maxHp == 468, "重选不应转移易伤或缩血");

  Fight noRedirect(StageBoss::Minotaur, true);
  noRedirect.Enemy().hp = 234;
  noRedirect.Next();
  noRedirect.Move(503);
  noRedirect.First().hp = 1;
  noRedirect.Next();
  Check(!noRedirect.First().isAlive() && noRedirect.Second().hp == 80, "段间不能转火");
}

void AngelAndPoison() {
  for (bool duo : {false, true}) {
    for (int quarter : {1, 2, 3}) {
      for (int delta : {0, 1}) {
        Fight f(StageBoss::Angel, duo);
        f.Next();
        f.Move(605);
        Check(f.Enemy().block == 15, "三重冠格挡错误");
        f.Enemy().hp = f.Enemy().maxHp * quarter / 4 + delta;
        f.Next();
        const auto segments = 5 - quarter - delta;
        f.Move(600 + segments);
        const auto& previews = f.Enemy().intent->previews;
        Check(std::count_if(previews.begin(), previews.end(), [](const auto& p) {
          return p.kind == IntentKind::Attack && p.repetitions == 1;
        }) == segments, "持冠意图应逐段预告");
        f.Enemy().hp = 1;
        f.Next();
        f.Move(605);
        Check(f.Enemy().block == (4 - segments) * 5, "持冠格挡或预告锁定错误");
      }
    }
    Fight poison(StageBoss::Angel, duo);
    poison.Next();
    poison.Move(605);
    poison.Enemy().hp = 2;
    poison.Apply(kBoss, kPoisonStatus, 2);
    const int before = poison.First().hp;
    if (duo) Check(poison.turns->EndTurn(kB) == TurnResult::Applied, "应等首席确认");
    Check(poison.turns->EndTurn(kA) == TurnResult::VictoryLocked &&
          poison.First().hp == before && !poison.Enemy().isAlive() && poison.Enemy().block == 0,
          "轮初毒杀必须取消已预告的行动");
  }
}
}  // namespace

int main() {
  try {
    RegistryAndOpening();
    BellNormalDraw();
    CatalogAndPlans();
    Taotie();
    Medusa();
    Giant();
    Mirror();
    Minotaur();
    AngelAndPoison();
    std::cout << "[PASS] 六位阶段 Boss、29 招、单/双人回合与角色遗物\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
