#include <algorithm>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/ContentAssembly.h"
#include "Battle/Systems/EnemyDefeat.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Content/BattleContent.h"
#include "Content/Monsters.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr EncounterGroup kGhouls{EncounterPool::Elite, 1, 2};
constexpr EncounterGroup kLinked{EncounterPool::Strong, 3, 4};
constexpr EncounterGroup kDoctor{EncounterPool::Elite, 2, 3};
constexpr EncounterGroup kBarrels{EncounterPool::Strong, 1, 4};
constexpr DeckEntry kHammer{CardId(CardPool::Ironclad, 202)};    // 32
constexpr DeckEntry kQuick{CardId(CardPool::Colorless, 27)};   // 0 费，7
constexpr DeckEntry kSweep{CardId(CardPool::Ironclad, 103)};   // 自损 1，全体 9
constexpr DeckEntry kEcho{CardId(CardPool::Silent, 203)};     // 10，真击杀时回响
constexpr DeckEntry kPoisonWave{CardId(CardPool::Silent, 313)};
constexpr DeckEntry kBurnAura{CardId(CardPool::Ironclad, 229)};
constexpr DeckEntry kLossStrength{CardId(CardPool::Ironclad, 232)};
constexpr PlayerId kOwner{1};
constexpr EntityId kHero{41};

void Check(bool ok, const char* why) {
  if (!ok) throw std::runtime_error(why);
}

// 只准备正式内容的入场状态和牌堆。伤害、行动、复活、刷新与终局均由实战根链产生。
struct Fight {
  BattleState state;
  ActionExecutor executor{state};
  std::optional<TurnManager> turns;

  explicit Fight(EncounterGroup key, std::vector<DeckEntry> deck = {kHammer, kQuick},
                 bool duo = false, std::uint64_t seed = 13,
                 std::optional<std::uint64_t> privateSeed = std::nullopt) {
    const auto& registry = BattleContent();
    state.monsterPrivateSeed = privateSeed;
    state.events.Enable(registry);
    std::vector<SeatContentBinding> seats;
    for (unsigned i = 0; i < (duo ? 2u : 1u); ++i) {
      auto& p = state.players.emplace_back();
      p.entity = i ? EntityId{31} : kHero;
      p.player = i ? PlayerId{2} : kOwner;
      p.hp = p.maxHp = 80;
      DrawSystem::SeedShuffleRandom(p, seed, i);
      seats.push_back({p.player, kIroncladCharacter, {}});
      for (const auto& card : deck) {
        const auto id = static_cast<CardInstanceId>(state.nextCardInstanceId++);
        state.cardInstances.push_back({id, card.definition, p.player, card.upgraded});
        p.piles.draw.push_back(id);
      }
    }
    std::vector<EnemyContentBinding> enemies;
    const auto lineup = ResolveEncounter(key, seats.size()).value();
    Check(lineup.size() == 3, "特殊遭遇必须按三名独立敌人装配");
    for (const auto definition : lineup) {
      const auto* def = registry.findEnemy(definition);
      Check(def != nullptr, "特殊遭遇未登记正式定义");
      auto& e = state.enemies.emplace_back();
      e.entity = static_cast<EntityId>(70 + state.enemies.size());
      e.hp = e.maxHp = def->maxHp;
      enemies.push_back({e.entity, definition});
    }
    auto config = ContentAssembly::Build(state, registry, seats, enemies, seed);
    Check(config.has_value(), "特殊遭遇正式装配失败");
    turns.emplace(executor, std::move(*config));
    Check(turns->StartFirstRound() == TurnResult::Advanced, "特殊遭遇开战失败");
  }

  EnemyState& E(std::size_t slot) { return state.enemies.at(slot); }
  PlayerState& Hero() { return state.players.front(); }
  int Stacks(EntityId target, StatusTypeId status) {
    return StatusSystem::Stacks(state, target, status).value();
  }
  void Add(EntityId target, StatusTypeId status, int count) {
    Check(StatusSystem::Apply(state, kHero, target, status, count) == StatusResult::Changed,
          "准备测试状态失败");
  }
  std::uint32_t Move(std::size_t slot) {
    const auto& e = E(slot);
    Check(e.intent && e.plannedMove && e.intent->moveId == e.plannedMove->moveId, "预告与实际计划不一致");
    return e.intent->moveId;
  }
  PlayCardResult Play(std::uint64_t id, std::optional<std::size_t> slot = std::nullopt) {
    std::vector<EntityId> targets;
    if (slot) targets.push_back(E(*slot).entity);
    return turns->TryPlay(kOwner, CardInstanceId{id}, targets);
  }
  void Next() {
    for (const auto& player : state.players) {
      if (!player.isAlive() || player.ready) continue;
      const auto result = turns->EndTurn(player.player);
      if (result == TurnResult::Advanced) return;
      Check(result == TurnResult::Applied, "敌人阶段未正常结算");
    }
    throw std::runtime_error("玩家回合未推进");
  }
  std::vector<BattleEvent> Events() { return state.events.BuildBatch(state.stamp); }
};

void GhoulRevival() {
  Fight f(kGhouls);
  auto& pick = f.E(0);
  Check(f.Move(0) == 1221 && f.Move(1) == 1231 && f.Move(2) == 1241 && f.E(1).block == 8,
        "E02 首招或初始格挡错误");
  f.Add(pick.entity, kPoisonStatus, 5);
  f.Add(pick.entity, kStrengthStatus, 3);
  Check(f.Play(1, 0) == PlayCardResult::Resolved && !pick.isAlive() && !pick.intent && !pick.plannedMove &&
        EnemyDefeat::IsFeigning(pick) && f.Hero().lastDamage && f.Hero().lastDamage->depletedHp &&
        !f.Hero().lastDamage->killed && f.Hero().battleHistory.kills == 0 &&
        f.Play(2, 0) == PlayCardResult::InvalidTarget, "E02 首次假死不可选，且不应触发击杀");
  for (const auto& event : f.Events()) {
    Check(!std::holds_alternative<EnemyDiedEvent>(event.data), "E02 假死不是真正死亡");
  }
  f.Next();
  Check(!pick.isAlive() && pick.block == 0 && f.Hero().hp == 80, "E02 假死者攻击、被掩护或提早复活");
  f.Next();
  Check(pick.hp == 12 && pick.statuses.empty() && pick.block == 0 && f.Hero().hp == 69 &&
        f.Move(0) == 1221 && f.Move(1) == 1233 && f.Move(2) == 1243,
        "E02 第 2 轮空过复活，只有复活者应从首招重开");
  for (const auto& event : f.Events()) {
    Check(!std::holds_alternative<EnemyPhaseChangedEvent>(event.data), "E02 复活不能发布 Boss 满血转阶段事件");
  }
  f.Next();
  Check(f.Hero().hp == 45 && f.Move(0) == 1222, "E02 重开后未实际执行首招或没有推进");
  Check(f.Play(1, 0) == PlayCardResult::Resolved && pick.defeat.retired, "E02 第二次击倒应永久退场");
  f.Next();
  f.Next();
  Check(!pick.isAlive() && !pick.intent, "E02 已耗尽的假死不能再次生效");
}

void GhoulCancellation() {
  Fight later(kGhouls);
  Check(later.Play(1, 0) == PlayCardResult::Resolved, "E02 首次击倒失败");
  later.Next();
  Check(later.Play(1, 2) == PlayCardResult::Resolved, "E02 下一个玩家窗口仍应允许阻止复活");
  later.Next();
  Check(!later.E(0).isAlive() && !later.E(2).isAlive() && later.Hero().hp == 74 &&
        later.Play(1, 1) == PlayCardResult::VictoryLocked, "E02 取消复活或最后一只锁胜失败");

  Fight together(kGhouls, {kSweep});
  together.Add(kHero, kStrengthStatus, 19);  // 28 点群攻，只留下有 8 格挡的背筐者。
  Check(together.Play(1) == PlayCardResult::Resolved && together.E(1).hp == 4 &&
        together.E(0).defeat.retired && together.E(2).defeat.retired,
        "E02 同批两只归零必须立即取消共享假死");
  together.Next();
  together.Next();
  Check(!together.E(0).isAlive() && !together.E(2).isAlive(), "E02 同批取消后仍有复活行动");
}

void LinkedRevenge() {
  Fight f(kLinked, {kSweep, kQuick});
  f.E(0).hp = f.E(1).hp = 9;
  Check(f.Play(1) == PlayCardResult::Resolved && f.E(2).hp == 26 &&
        f.Stacks(f.E(2).entity, kStrengthStatus) == 4 && !f.E(0).intent && !f.E(1).intent &&
        f.Play(2, 1) == PlayCardResult::InvalidTarget, "S12 同批两人假死只能给第三人加 4 力量");
  bool finalHit = false;
  for (const auto& event : f.Events()) {
    if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data)) {
      if (hit->target == f.E(2).entity) finalHit = true;
    } else if (const auto* change = std::get_if<StatusChangedEvent>(&event.data)) {
      if (change->status == kStrengthStatus) {
        Check(finalHit && change->target == f.E(2).entity, "S12 群攻尚未结束就给临时站立者结算了复仇");
      }
    }
  }
  f.Next();
  Check(f.Hero().hp == 69 && !f.E(0).isAlive() && !f.E(1).isAlive(), "S12 第一轮应只受 6+4 点攻击");
  f.Next();
  Check(f.Hero().hp == 57 && f.E(0).hp == 15 && f.E(1).hp == 15 &&
        f.Stacks(f.E(0).entity, kStrengthStatus) == 0 && f.Stacks(f.E(1).entity, kStrengthStatus) == 0 &&
        f.Move(0) == 3153 && f.Move(1) == 3153 && f.Move(2) == 3153,
        "S12 复活轮不能攻击，下一轮需同步 A3 且不得继承同批错误复仇");
  f.Next();
  Check(f.Hero().hp == 25, "S12 同步 A3 应造成 8+8+16，力量必须逐段生效");
  for (std::size_t i = 0; i < 3; ++i) Check(f.Move(i) == 3154, "S12 第四轮必须同步 A4");
  f.Next();
  Check(f.Hero().hp == 25 && f.Stacks(kHero, kDexterityStatus) == -3 &&
        f.Stacks(f.E(0).entity, kStrengthStatus) == 3 && f.Stacks(f.E(1).entity, kStrengthStatus) == 3 &&
        f.Stacks(f.E(2).entity, kStrengthStatus) == 7 && f.Move(0) == 3151,
        "S12 A4 不攻击，每次执行分别为目标减敏并给存活单位加力");
}

void LinkedRepeatAndVictory() {
  Fight f(kLinked);
  f.Add(kHero, kStrengthStatus, 3);
  Check(f.Play(1, 0) == PlayCardResult::Resolved && f.Stacks(f.E(1).entity, kStrengthStatus) == 2,
        "S12 站立者没有获得首次复仇");
  f.Next();
  Check(f.Play(1, 1) == PlayCardResult::Resolved && f.Stacks(f.E(2).entity, kStrengthStatus) == 4,
        "S12 跨回合复仇没有逐人累积");
  f.Next();
  Check(f.E(0).hp == 15 && !f.E(1).isAlive() && f.Hero().hp == 42, "S12 复活应按各自行动分别计时");
  f.Next();
  Check(f.Hero().hp == 18 && f.E(1).hp == 15 && f.Stacks(f.E(1).entity, kStrengthStatus) == 2,
        "S12 复活丢失既有力量或复活轮错误攻击");
  Check(f.Play(1, 0) == PlayCardResult::Resolved && !f.E(0).defeat.retired &&
        f.Stacks(f.E(1).entity, kStrengthStatus) == 4 && f.Stacks(f.E(2).entity, kStrengthStatus) == 6,
        "S12 同一死士必须能多次假死并触发复仇");
  f.Next();
  f.Hero().block = 40;
  f.Next();
  Check(f.E(0).hp == 15 && f.Move(0) == 3152, "S12 第二次复活没有重新同步全组进度");

  for (bool together : {true, false}) {
    Fight end(kLinked, {kSweep, kHammer});
    end.E(0).hp = end.E(1).hp = 9;
    if (together) end.E(2).hp = 9;
    auto result = end.Play(1);
    if (!together) {
      Check(result == PlayCardResult::Resolved, "S12 仍有站立者时误锁胜");
      end.Next();
      result = end.Play(2, 2);
    }
    Check(result == PlayCardResult::VictoryLocked && end.state.phase == BattlePhase::VictorySettlement &&
          end.turns->EndTurn(kOwner) == TurnResult::BattleClosed, "S12 站立者全部归零必须立即锁胜");
    for (const auto& enemy : end.state.enemies) {
      Check(!enemy.isAlive() && enemy.defeat.retired && !enemy.defeat.wakeRound && !enemy.intent,
            "S12 终局不能残留复活行动");
    }
  }
}

void LinkedAlternateBatches() {
  Fight echo(kLinked, {kEcho});
  echo.E(0).hp = echo.E(1).hp = 10;
  Check(echo.Play(1) == PlayCardResult::Resolved && echo.E(2).hp == 25 &&
        echo.Stacks(echo.E(2).entity, kStrengthStatus) == 4 && echo.Hero().battleHistory.kills == 0,
        "S12 高级群攻必须延迟复仇，假死不能触发回响");

  Fight poison(kLinked, {kPoisonWave});
  poison.E(0).hp = poison.E(1).hp = 9;
  Check(poison.Play(1) == PlayCardResult::Resolved && poison.E(2).hp == 26 &&
        poison.Stacks(poison.E(2).entity, kStrengthStatus) == 4,
        "S12 群体立即毒伤同样是单批");

  Fight response(kLinked, {kBurnAura, kSweep});
  Check(response.Play(1) == PlayCardResult::Resolved, "未能注册失血群伤响应");
  response.E(0).hp = response.E(1).hp = 6;
  Check(response.Play(2) == PlayCardResult::Resolved && response.E(2).hp == 20 &&
        response.Stacks(response.E(2).entity, kStrengthStatus) == 4 &&
        response.state.defeatBatch.depth == 0, "S12 牌触发衍生群伤也应只结算一次复仇");

  Fight end(kLinked, {kEcho});
  for (auto& enemy : end.state.enemies) enemy.hp = 10;
  Check(end.Play(1) == PlayCardResult::VictoryLocked && end.Hero().battleHistory.kills == 0 &&
        end.state.defeatBatch.depth == 0, "S12 链接终局不可计入回响或击杀奖励");
}

void LinkedPoison() {
  Fight f(kLinked);
  f.Add(f.E(0).entity, kPoisonStatus, 35);
  f.Next();
  Check(!f.E(0).isAlive() && f.Hero().hp == 60, "S12 自身行动起点毒死后应立即让后续死士复仇");
  f.Next();
  Check(!f.E(0).isAlive() && f.Hero().hp == 30, "S12 不能将中毒致死的本次行动算作下一次空过");
  f.Next();
  Check(f.E(0).hp == 15 && f.Move(0) == 3154 && f.Hero().hp == 6, "S12 毒死后的复活时点错误");
}

void DuoRevival() {
  for (const auto key : {kGhouls, kLinked}) {
    Fight f(key, {kHammer}, true);
    f.Add(kHero, kStrengthStatus, 31);
    Check(f.Play(1, 0) == PlayCardResult::Resolved && !f.E(0).isAlive(), "双人首次归零应假死");
    f.Next();
    f.Next();
    const bool ghoul = key.pool == EncounterPool::Elite;
    Check(f.E(0).hp == (ghoul ? 12 : 15) && f.E(0).maxHp == (ghoul ? 51 : 63),
          "双人只放大生命上限，不应放大固定复活量");
    if (ghoul) {
      Check(f.Play(1, 2) == PlayCardResult::Resolved && f.E(2).defeat.retired,
            "E02 另一只不能在首只复活后获得自己的假死机会");
    }
  }
}

void DoctorMinions() {
  for (bool duo : {false, true}) {
    Fight f(kDoctor, {kHammer, kQuick}, duo);
    const int doctorHp = duo ? 270 : 150;
    const int ratHp = duo ? 144 : 80;
    Check(f.E(0).hp == doctorHp && f.E(1).hp == ratHp && f.E(2).hp == ratHp &&
          f.Stacks(f.E(0).entity, kArtifactStatus) == 3, "E06 医生和试药鼠首帧错误");
    f.E(1).hp = 7;
    Check(f.Play(2, 1) == PlayCardResult::Resolved && !f.E(1).isAlive() && !f.E(1).monsterEscaped &&
          f.E(0).hp == doctorHp && f.E(2).hp == ratHp && f.Hero().battleHistory.kills == 1,
          "E06 单独击杀试药鼠应算击杀，不触发同伴退场");
    f.Next();
    Check(f.Move(0) == 2232 && f.Move(2) == 2243 && f.Stacks(f.E(2).entity, kStrengthStatus) == 2,
          "E06 剩余爪牙不应改变轮转，医生的加力应正常执行");
    f.E(0).hp = 10;
    f.state.events.Discard();
    Check(f.Play(1, 0) == PlayCardResult::VictoryLocked && f.Hero().battleHistory.kills == 2 &&
          f.E(2).monsterEscaped && !f.E(2).isAlive() && !f.E(2).intent && !f.E(2).plannedMove,
          "E06 医生死后爪牙应非击杀退场且立刻锁胜");
    const auto events = f.Events();
    const auto deaths = std::count_if(events.begin(), events.end(), [](const auto& event) {
      return std::holds_alternative<EnemyDiedEvent>(event.data);
    });
    Check(deaths == 1, "E06 爪牙退场不能发布额外的死亡事件");
  }
}

void TimedBarrels() {
  bool seenLeft = false, seenRight = false;
  for (std::uint64_t seed = 0; seed < 16; ++seed) {
    Fight f(kBarrels, {}, false, seed);
    const auto left = f.E(1).defeat.fuseRound;
    const auto right = f.E(2).defeat.fuseRound;
    Check((left == 3 && right == 5) || (left == 5 && right == 3), "S04 开场必须各指定一枚第 3/5 轮的桶");
    seenLeft |= left == 3;
    seenRight |= right == 3;
    Check(SameIntent(f.E(1).intent, f.E(2).intent) && f.Move(1) == 1161 &&
          f.E(1).intent->previews.empty(), "S04 隐藏引信不应通过公开意图泄漏");
  }
  Check(seenLeft && seenRight, "S04 不同种子下的先炸位置始终固定");
  bool privateLeft = false, privateRight = false;
  const Fight baseline(kBarrels, {}, true, 13, 0);
  for (std::uint64_t privateSeed = 0; privateSeed < 16; ++privateSeed) {
    Fight salted(kBarrels, {}, true, 13, privateSeed);
    privateLeft |= salted.E(1).defeat.fuseRound == 3;
    privateRight |= salted.E(2).defeat.fuseRound == 3;
    Check(salted.state.enemyDecisionRandom == baseline.state.enemyDecisionRandom,
          "S04 私有引信布局不应改变敌人决策随机流");
  }
  Check(privateLeft && privateRight, "S04 相同公开种子仍可产生不同的私有引信分配");
  Fight f(kBarrels);
  const auto early = f.E(1).defeat.fuseRound == 3 ? 1u : 2u;
  const auto late = 3u - early;
  f.Next();
  f.Next();
  Check(f.Hero().hp == 73 && f.E(0).block == 15 && f.Move(0) == 1153 && f.Move(early) == 1161 &&
        SameIntent(f.E(early).intent, f.E(late).intent), "S04 定时桶提早爆炸或泄漏倒计时");
  f.Next();
  Check(!f.E(early).isAlive() && f.E(late).hp == 4 && f.E(0).hp == 40 && f.Hero().hp == 46 &&
        f.Move(0) == 1151, "S04 第 3 轮应先炸后攻：15 盾挡下 8，玩家失血 8+19");
  f.Next();
  Check(f.E(late).hp == 4 && f.Move(0) == 1152 && f.Hero().hp == 36, "S04 第 4 轮不能提早引爆第二桶");
  f.Next();
  Check(!f.E(late).isAlive() && f.Hero().hp == 28 && f.E(0).hp == 32 && f.E(0).block == 0 &&
        f.Move(0) == 1152, "S04 第 5 轮实际失血后必须空过防护并保留该招");
  f.Next();
  Check(f.E(0).block == 15 && f.Move(0) == 1153, "S04 晕眩结束后应补执行防护，再进铁镐");
}

void EarlyBarrels() {
  Fight shield(kBarrels);
  shield.Next();
  shield.Next();
  const auto early = shield.E(1).defeat.fuseRound == 3 ? 1u : 2u;
  Check(shield.Play(1, early) == PlayCardResult::Resolved && shield.E(0).block == 7 &&
        shield.E(0).hp == 40 && !shield.E(0).defeat.stunned && shield.Hero().hp == 65,
        "S04 提前引爆只破盾时应剩 7 格挡且不晕眩");
  shield.Next();
  Check(shield.Hero().hp == 46 && shield.Move(0) == 1151, "S04 已提前击杀的桶不能定时重复爆炸");

  for (int block : {7, 8}) {
    Fight edge(kBarrels);
    edge.E(0).block = block;
    Check(edge.Play(1, 1) == PlayCardResult::Resolved && edge.E(0).block == 0 &&
          edge.E(0).defeat.stunned == (block == 7), "S04 恰好破盾不晕，穿盾 1 点必须晕眩");
  }

  Fight poison(kBarrels);
  const auto first = poison.E(1).defeat.fuseRound == 3 ? 1u : 2u;
  poison.Add(poison.E(first).entity, kPoisonStatus, 12);
  poison.Next();
  Check(poison.Hero().hp == 65 && poison.E(0).defeat.stunned && poison.Move(0) == 1152,
        "S04 爆破工已行动后桶被毒杀，应延迟至下一次行动晕眩");
  poison.Next();
  Check(poison.E(0).block == 0 && poison.Move(0) == 1152, "S04 行动后晕眩应跳过下轮防护");
  poison.Next();
  Check(poison.E(0).block == 15 && poison.Move(0) == 1153, "S04 延迟晕眩恢复后应继续防护");

  Fight f(kBarrels);
  Check(f.Play(2, 2) == PlayCardResult::Resolved && f.E(2).hp == 5, "S04 未能准备连锁目标");
  f.state.events.Discard();
  Check(f.Play(1, 1) == PlayCardResult::Resolved && f.Hero().hp == 60 && f.E(0).hp == 20 &&
        f.Hero().battleHistory.enemyAttackHpLost == 20 && f.Stacks(kHero, kVulnerableStatus) == 4 &&
        f.Stacks(f.E(0).entity, kVulnerableStatus) == 4 && !f.E(1).isAlive() && !f.E(2).isAlive(),
        "S04 提前秒杀连锁应各失血 8+12 并累计 4 易伤");
  int hits = 0, debuffs = 0;
  for (const auto& event : f.Events()) {
    if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data)) {
      if (hit->source == kHero) continue;
      Check(hit->kind == DamageKind::Attack && hit->source == f.E(hits < 3 ? 1 : 2).entity &&
            debuffs == (hits < 3 ? 0 : 2), "S04 必须全场先伤后易伤，再结算下一桶");
      ++hits;
    } else if (const auto* change = std::get_if<StatusChangedEvent>(&event.data)) {
      if (change->status == kVulnerableStatus) {
        Check(hits == (debuffs < 2 ? 3 : 5), "S04 易伤插入了同一桶的全场伤害中间");
        ++debuffs;
      }
    }
  }
  Check(hits == 5 && debuffs == 4, "S04 爆炸目标缺失或同桶重复入队");
  f.Next();
  Check(f.Move(0) == 1151 && f.Hero().hp == 60, "S04 连锁晕眩应保留投掷碎石");
  f.Next();
  Check(f.Move(0) == 1152 && f.Hero().hp == 50, "S04 多次晕眩只空过一次，之后继续原招");
}

void BarrelDamageHooks() {
  Fight f(kBarrels, {kLossStrength, kQuick});
  Check(f.Play(1) == PlayCardResult::Resolved, "未能注册角色失血触发器");
  f.Add(kHero, kFocusStatus, 2);
  f.E(1).hp = 7;
  Check(f.Play(2, 1) == PlayCardResult::Resolved && f.Hero().hp == 72 &&
        f.Stacks(kHero, kFocusStatus) == 0 && f.Stacks(kHero, kStrengthStatus) == 1 &&
        f.Hero().battleHistory.hpLossCount == 1 && f.Hero().battleHistory.kills == 1,
        "S04 爆炸必须保留普通失血/专注钩子，提前击杀桶要给真击杀");

  const auto before = f.E(0).hp;
  f.executor.begin(std::make_unique<StatusDamageAction>(f.E(1).entity, f.E(0).entity, 8));
  Check(f.executor.runUntilBlocked() == ExecutorState::Idle && f.E(0).hp == before,
        "S04 不得放宽已死亡来源的普通攻击");

  Fight duo(kBarrels, {kQuick, kLossStrength}, true);
  Check(duo.turns->TryPlay(PlayerId{2}, CardInstanceId{4}, {}) == PlayCardResult::Resolved,
        "未能注册队友的失血触发器");
  duo.Hero().hp = 8;
  duo.E(1).hp = 7;
  Check(duo.Play(1, 1) == PlayCardResult::ActorDied &&
        duo.Stacks(duo.state.players.back().entity, kStrengthStatus) == 1,
        "S04 非终局时出牌者阵亡，队友的失血响应仍需执行");
}

void BarrelOutcomes() {
  Fight direct(kBarrels, {{kHammer.definition, true}});
  Check(direct.Play(1, 0) == PlayCardResult::VictoryLocked && direct.Hero().hp == 80 &&
        !direct.E(1).isAlive() && !direct.E(2).isAlive() && !direct.E(1).intent && !direct.E(2).intent,
        "S04 直接击杀爆破工应令存活随从失效并立即锁胜");
  for (bool chain : {false, true}) {
    Fight f(kBarrels);
    f.E(0).hp = 8;
    if (chain) Check(f.Play(2, 2) == PlayCardResult::Resolved, "S04 同批击杀准备失败");
    Check(f.Play(1, 1) == PlayCardResult::VictoryLocked && f.Hero().hp == (chain ? 60 : 72) &&
          !f.E(2).isAlive() && f.state.phase == BattlePhase::VictorySettlement,
          "S04 爆破工同批归零时只失效活桶，已炸死的桶仍须完成连锁再锁胜");
  }
  Fight mutual(kBarrels);
  mutual.Hero().hp = mutual.E(0).hp = mutual.E(2).hp = 8;
  Check(mutual.Play(1, 1) == PlayCardResult::Defeat && !mutual.E(0).isAlive() && !mutual.E(2).isAlive() &&
        mutual.state.outcome == BattleOutcome::Defeat, "S04 玩家先归零不能截断剩余伤害，同时全灭判负");

  for (bool victory : {false, true}) {
    Fight duo(kBarrels, {kHammer}, true);
    duo.Hero().hp = 8;
    if (victory) duo.E(0).hp = 8;
    const auto result = duo.Play(1, 1);
    Check(result == (victory ? PlayCardResult::VictoryLocked : PlayCardResult::ActorDied) &&
          !duo.Hero().isAlive() && duo.Hero().piles.resolving.empty() && duo.state.players.back().hp == 72 &&
          !duo.executor.lastFault(), "S04 双人出牌者被炸死后仍应处理队友、清理结算牌及正确锁胜");
  }
}
}  // namespace

int main() {
  try {
    GhoulRevival();
    GhoulCancellation();
    LinkedRevenge();
    LinkedRepeatAndVictory();
    LinkedAlternateBatches();
    LinkedPoison();
    DuoRevival();
    DoctorMinions();
    TimedBarrels();
    EarlyBarrels();
    BarrelDamageHooks();
    BarrelOutcomes();
    std::cout << "[PASS] E02 共享假死、S12 生命链接和复仇、S04 定时与连锁爆炸、E06 爪牙退场实战\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
