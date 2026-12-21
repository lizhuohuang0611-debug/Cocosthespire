#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/ContentAssembly.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Content/BattleContent.h"
#include "Content/Dragon.h"
#include "Content/Monsters.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
constexpr auto Weak = EncounterPool::Weak;
constexpr auto Strong = EncounterPool::Strong;
constexpr auto Elite = EncounterPool::Elite;
constexpr EntityId first{70}, second{20};
constexpr PlayerId a{1}, b{2};

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

struct NoRandom final : DecisionRandom {
  std::uint32_t uniformIndex(std::uint32_t) override {
    throw std::runtime_error("固定循环不应消耗随机流");
  }
};

struct Fight {
  BattleState state;
  ActionExecutor executor{state};
  std::optional<TurnManager> turns;

  Fight(EncounterGroup key, std::size_t players, std::vector<DeckEntry> deck = {}) {
    const auto& registry = BattleContent();
    const auto lineup = ResolveEncounter(key, players).value();
    std::vector<EnemyContentBinding> enemies;
    std::vector<SeatContentBinding> seats;
    for (std::size_t i = 0; i < players; ++i) {
      auto& p = state.players.emplace_back();
      p.player = i == 0 ? a : b;
      p.entity = i == 0 ? first : second;
      p.hp = p.maxHp = 80;
      DrawSystem::SeedShuffleRandom(p, 13, static_cast<std::uint32_t>(i));
      seats.push_back({p.player, kIroncladCharacter, {}});
      for (auto entry : deck) {
        const auto id = static_cast<CardInstanceId>(state.cardInstances.size() + 1);
        state.cardInstances.push_back({id, entry.definition, p.player, entry.upgraded});
        p.piles.draw.push_back(id);
      }
    }
    for (const auto id : lineup) {
      const auto* def = registry.findEnemy(id);
      Check(def && def->id == id, "阵容中的敌人未注册");
      auto& e = state.enemies.emplace_back();
      e.entity = static_cast<EntityId>(100 + state.enemies.size());
      e.hp = e.maxHp = def->maxHp;
      enemies.push_back({e.entity, id});
    }
    auto config = ContentAssembly::Build(state, registry, seats, enemies, 13);
    Check(config && config->enemies.size() == lineup.size(), "遭遇装配失败");
    turns.emplace(executor, std::move(*config));
    Check(turns->StartFirstRound() == TurnResult::Advanced, "首轮准备失败");
  }

  EnemyState& Enemy(std::size_t i = 0) { return state.enemies.at(i); }
  void Move(std::uint32_t move, std::size_t i = 0) {
    auto& e = Enemy(i);
    if (!e.intent || !e.plannedMove || e.intent->moveId != move || e.plannedMove->moveId != move) {
      throw std::runtime_error("第 " + std::to_string(state.stamp.round) + " 轮应预告 " +
                               std::to_string(move) + "，实际 " +
                               std::to_string(e.intent ? e.intent->moveId : 0));
    }
  }
  void Next() {
    for (const auto& p : state.players) {
      if (!p.isAlive()) continue;
      const auto result = turns->EndTurn(p.player);
      if (result == TurnResult::Advanced) return;
      Check(result == TurnResult::Applied, "回合结算未正常完成");
    }
    throw std::runtime_error("轮次未推进");
  }
};

void CheckCatalogAndBranches() {
  std::set<std::uint32_t> codes, moves;
  std::set<EnemyDefinitionId> definitions;
  NoRandom random;
  for (const auto& m : Monsters()) {
    Check(codes.insert(m.code).second && !m.name.empty() && m.solo.maxHp > 0 &&
          m.duo.maxHp == (m.solo.maxHp * 9 + 4) / 5 && m.duo.policy == m.solo.policy &&
          definitions.insert(m.solo.id).second && definitions.insert(m.duo.id).second,
          "怪物编号、名称或生命配置错误");
    Check(BattleContent().findEnemy(m.solo.id) == &m.solo &&
          BattleContent().findEnemy(m.duo.id) == &m.duo &&
          BattleContent().findEnemyPolicy(m.solo.policy) == &m, "怪物注册冲突");
    Check(m.cycle.size() >= 2 && !m.FindMove(0), "循环为空或接受未知招式");
    auto checkMove = [&](const MonsterMove& move) {
      Check(move.id / 10 == m.code && !move.name.empty() && !move.effects.empty() &&
            moves.insert(move.id).second && m.FindMove(move.id) == &move, "招式编号或效果错误");
    };
    for (const auto& move : m.cycle) checkMove(move);
    if (!m.branch) continue;
    const auto& branch = *m.branch;
    checkMove(branch.replacement);
    Check(branch.turn && branch.turn <= m.cycle.size(), "替换步骤越界");
    EnemyDecisionView view{branch.turn, EntityId{100}, DecisionReason::RoundPlanning, std::nullopt,
                           {{first, 80, 80, 0, {}}, {second, 60, 70, 0, {}}},
                           {{EntityId{200}, 12, 12, 0, {}},
                            {EntityId{100}, m.solo.maxHp, m.solo.maxHp, 0, {}}}};
    auto& self = view.enemies.back();
    if (branch.condition == MonsterCondition::HalfHp) self.hp = self.maxHp / 2 + 1;
    const auto normal = m.plan(view, random);
    Check(normal.moveId == m.cycle[branch.turn - 1].id, "不满足条件时错误变招");
    switch (branch.condition) {
      case MonsterCondition::HalfHp: --self.hp; break;
      case MonsterCondition::LastAlive: view.enemies.front().hp = 0; break;
      case MonsterCondition::Weakened: self.statuses.push_back({kWeakStatus, 1, 1}); break;
      case MonsterCondition::Vulnerable: self.statuses.push_back({kVulnerableStatus, 1, 1}); break;
      case MonsterCondition::Poisoned: self.statuses.push_back({kPoisonStatus, 1, std::nullopt}); break;
    }
    const auto alternate = m.plan(view, random);
    Check(alternate.moveId == branch.replacement.id, "达到条件未变招");
    view.previous = EnemyIntent{normal.moveId, {first}, {}};
    view.players.front().hp = 0;
    for (auto reason : {DecisionReason::BoardChanged, DecisionReason::BeforeAction}) {
      view.reason = reason;
      Check(m.plan(view, random).moveId == normal.moveId, "同轮重选不能改招");
    }
  }
  Check(codes.size() == 36 && moves.size() == 107 && definitions.size() == 72,
        "怪物、招式或定义数量错误");
  Check(!FindMonster(1) && !MonsterForDefinition(EnemyDefinitionId{101}) &&
        !ResolveEncounter({Weak, 1, 1}, 0) && !ResolveEncounter({Weak, 1, 1}, 3) &&
        !ResolveEncounter({Weak, 4, 1}, 1) && !ResolveEncounter({Elite, 2, 4}, 2) &&
        !ResolveEncounter({Strong, 2, 0}, 1), "不应接受 Boss 或无效组号/人数");
}

void ExerciseAllGroups() {
  std::set<std::uint32_t> used;
  for (int stage = 1; stage <= 3; ++stage) {
    for (auto pool : {Weak, Strong, Elite}) {
      for (int group = 1; group <= (pool == Elite ? 3 : 4); ++group) {
        const EncounterGroup key{pool, stage, group};
        const auto* encounter = FindMonsterEncounter(key);
        Check(encounter && !encounter->name.empty() && !encounter->lineup.empty() &&
              (pool != Elite || encounter->lineup.size() == 1), "遭遇组缺失或精英数量错误");
        for (auto players : {1, 2}) {
          Fight f(key, players);
          const auto ids = ResolveEncounter(key, players).value();
          for (unsigned round = 1; round <= 4; ++round) {
            for (std::size_t i = 0; i < encounter->lineup.size(); ++i) {
              const auto* m = FindMonster(encounter->lineup[i]);
              Check(m && MonsterForDefinition(ids.at(i)) == m &&
                    m->code / 100 == static_cast<unsigned>(stage) &&
                    f.Enemy(i).maxHp == (players == 1 ? m->solo : m->duo).maxHp,
                    "阵容和实际开战配置不符");
              used.insert(m->code);
              const auto& step = m->cycle[(round - 1) % m->cycle.size()];
              f.Move(step.id, i);
              const auto& intent = *f.Enemy(i).intent;
              const auto count = step.aim == MonsterAim::Self ? 0 : step.aim == MonsterAim::All ? players : 1;
              Check(intent.targets.size() == static_cast<std::size_t>(count) &&
                    intent.previews.size() == step.effects.size(), "目标或逐段预告数量错误");
              if (players == 2 && step.aim == MonsterAim::Single) {
                const bool oddRound = (round % 2 == 1);
                const bool preferFirst = (i % 2 == 0) == oddRound;
                Check(intent.targets == std::vector<EntityId>{preferFirst ? first : second},
                      "双人默认单体目标未按位置与轮次交替");
              }
            }
            if (round < 4) f.Next();
          }
        }
      }
    }
  }
  Check(used.size() == Monsters().size() && MonsterEncounters().size() == 33, "存在未使用的怪物或多余编组");
}

void CheckMultiEnemy() {
  Fight pair({Weak, 2, 3}, 2);
  Check(pair.Enemy().intent->targets == std::vector<EntityId>{first} &&
        pair.Enemy(1).intent->targets == std::vector<EntityId>{second}, "配对怪物起手目标错误");
  pair.Next();
  Check(pair.state.players[0].hp == 74 && pair.state.players[1].hp == 76 && pair.Enemy(1).block == 4 &&
        pair.Enemy(1).intent->targets == std::vector<EntityId>{first}, "分席伤害或交替选敌错误");

  // 首轮重锤击杀同伴，不会立刻变招；下轮矿缝鼠仅剩自己，进入困兽分支。
  Fight lone({Weak, 1, 3}, 1, {{CardId(CardPool::Ironclad, 202)}, {CardId(CardPool::Ironclad, 202)}});
  Check(lone.turns->TryPlay(a, CardInstanceId{1}, {lone.Enemy(1).entity}) == PlayCardResult::Resolved &&
        !lone.Enemy(1).isAlive() && !lone.Enemy(1).intent, "非末敌死亡后仍有意图或提前锁胜");
  lone.Move(1031);
  lone.Next();
  lone.Move(1039);
  Check(lone.state.players[0].hp == 77 && lone.Enemy(1).block == 0, "已死敌人仍在行动");
  Check(lone.turns->TryPlay(a, CardInstanceId{2}, {lone.Enemy().entity}) == PlayCardResult::VictoryLocked,
        "击杀最后一名怪物时应锁胜");

  // 第一名敌人毒死，第二名仍应行动；已公布的第二招不能在敌人序列中改成独存招式。
  Fight poison({Weak, 2, 3}, 1);
  poison.Next();
  poison.Move(2042, 1);
  Check(StatusSystem::Apply(poison.state, first, poison.Enemy().entity, kPoisonStatus, 20) ==
        StatusResult::Changed, "准备毒杀失败");
  const int hp = poison.state.players.front().hp;
  poison.Next();
  Check(!poison.Enemy().isAlive() && poison.state.players.front().hp == hp - 6,
        "毒杀同伴后不应跳过或替换第二名敌人的行动");
  poison.Next();
  poison.Move(2049, 1);
}

void CheckEliteBranches() {
  Fight early({Elite, 1, 1}, 1, {{CardId(CardPool::Colorless, 20)}});
  Check(early.turns->TryPlay(a, CardInstanceId{1}, {early.Enemy().entity}) == PlayCardResult::Resolved,
        "无法对精英使用致盲");
  early.Next();
  early.Move(1219);
  early.Next();
  early.Move(1213);
  Check(early.state.players.front().hp == 74 &&
        StatusSystem::Stacks(early.state, early.Enemy().entity, kVulnerableStatus) == 1,
        "提前致盲应取消追责并使督工易伤");

  for (int remaining : {72, 73}) {
    Fight priest({Elite, 3, 2}, 1);
    priest.Next();
    priest.Enemy().hp = remaining;
    priest.Next();
    priest.Move(remaining == 72 ? 3229 : 3223);
    priest.Enemy().hp = 60;
    const int hp = priest.state.players.front().hp;
    priest.Next();
    Check(hp - priest.state.players.front().hp == (remaining == 72 ? 33 : 25),
          "半血分支应锁定，逐段加力量，轮初另有最后一点毒伤");
  }

  // 预告追击第二席后，其付血退场，必须重选第一席而不改变本轮招式或缩减敌人生命。
  Fight target({Elite, 1, 3}, 2, std::vector<DeckEntry>(6, {CardId(CardPool::Ironclad, 206), false}));
  target.state.players[1].hp = 1;
  target.Next();
  target.Move(1232);
  Check(target.Enemy().intent->targets == std::vector<EntityId>{second}, "未按最低生命选敌");
  const auto card = target.state.players[1].piles.hand.front();
  Check(target.turns->TryPlay(b, card, {target.Enemy().entity}) == PlayCardResult::ActorDied,
        "御血术没有使预告目标退场");
  target.Move(1232);
  Check(target.Enemy().intent->targets == std::vector<EntityId>{first} && target.Enemy().maxHp == 116,
        "退场重选或人数锁定错误");
}

void CheckRooms() {
  std::set<EncounterPool> seen;
  bool eventFight = false;
  for (int stage = 1; stage <= 3; ++stage) {
    for (int seed = 0; seed < 32; ++seed) {
      auto map = GenerateStageMap(stage, seed).value();
      for (const auto& path : map.mainPaths) {
        StageEncounters rooms(map, seed);
        Check(!CurrentEnemies(rooms, 1), "未选节点时不应创建敌人");
        for (auto id : path) {
          const auto room = rooms.Enter(id).value();
          const int battles = rooms.NormalBattles();
          const auto lineup = CurrentEnemies(rooms, 2);
          Check(rooms.Enter(id).has_value() && CurrentEnemies(rooms, 2) == lineup &&
                rooms.NormalBattles() == battles, "重载时不应重抽遭遇");
          if (room.encounter) {
            seen.insert(room.encounter->pool);
            eventFight |= map.nodes[id].type == RoomType::Event;
            Check(lineup && lineup == ResolveEncounter(*room.encounter, 2), "地图组号与阵容不符");
          } else if (room.type == RoomType::Boss) {
            Check(lineup && *lineup == EnemyLineup{BossDefinition(*map.boss, 2)->id}, "地图 Boss 被替换");
          } else {
            Check(!lineup, "非战斗房间不应有敌人");
          }
        }
      }
    }
  }
  Check(seen.size() == 3 && eventFight, "未覆盖全部池或事件战斗");
  for (MapNodeId start : {0, 1, 2}) {
    StageEncounters final(GenerateStageMap(4, 12).value(), 12);
    Check(final.Enter(start) && !CurrentEnemies(final, 1), "最终图准备房不能提前开战");
    const auto room = final.Enter(3);
    Check(room && room->type == RoomType::Dragon && !room->encounter && !final.Map().boss &&
          !CurrentEnemies(final, 0) && !CurrentEnemies(final, 3), "巨龙分池或人数校验错误");
    for (auto players : {1, 2}) {
      const auto* dragon = DragonDefinition(players);
      const auto lineup = CurrentEnemies(final, players);
      Check(dragon && lineup && *lineup == EnemyLineup{dragon->id} && !MonsterForDefinition(dragon->id) &&
            final.Enter(3) && CurrentEnemies(final, players) == lineup && !final.NormalBattles(),
            "最终节点应按人数选择唯一巨龙，重载不重新抽取");
    }
  }
}
}  // namespace

int main() {
  try {
    CheckCatalogAndBranches();
    ExerciseAllGroups();
    CheckMultiEnemy();
    CheckEliteBranches();
    CheckRooms();
    std::cout << "[PASS] 36 种怪物、107 招、33 组单双人实战及地图接入\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
