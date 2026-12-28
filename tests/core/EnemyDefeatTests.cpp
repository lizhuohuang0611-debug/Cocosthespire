/***************************************************************************
  文件名称：EnemyDefeatTests.cpp
  功    能：验证敌人战败相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 ActionExecutor、StatusActions、ContentAssembly 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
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
constexpr EncounterGroup kSwordsman{EncounterPool::Strong, 2, 3};
constexpr EncounterGroup kBarrels{EncounterPool::Strong, 1, 4};
constexpr DeckEntry kHammer{CardId(CardPool::Ironclad, 202)};  // 32
constexpr DeckEntry kQuick{CardId(CardPool::Colorless, 27)};   // 0 费，7
constexpr DeckEntry kSweep{CardId(CardPool::Ironclad, 103)};   // 自损 1，全体 9
constexpr DeckEntry kEcho{CardId(CardPool::Silent, 203)};  // 10，真击杀时回响
constexpr DeckEntry kPoisonWave{CardId(CardPool::Silent, 313)};
constexpr DeckEntry kBurnAura{CardId(CardPool::Ironclad, 229)};
constexpr DeckEntry kLossStrength{CardId(CardPool::Ironclad, 232)};
constexpr PlayerId kOwner{1};
constexpr EntityId kHero{41};

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；why：文本参数。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const char* why) {
  if (!ok) throw std::runtime_error(why);
}

// 只准备正式内容的入场状态和牌堆。伤害、行动、复活、刷新与终局均由实战根链产生。
/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的状态、执行器、回合。
  说    明：通过 E、Hero、Stacks 提供相关操作。
 ***************************************************************************/
struct Fight {
  BattleState state;
  ActionExecutor executor{state};
  std::optional<TurnManager> turns;

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收键、牌组、双人。
    输入参数：key：查找条目使用的键；deck：玩家永久牌组，默认为 {kHammer, kQuick}；duo：是否双人，
              默认为 false；seed：用于复现随机序列的种子，默认为 13；privateSeed：私有种子，
              默认为 std::nullopt；extraEnemy：额外敌人，默认为 std::nullopt。
    返 回 值：无。
    说    明：处理过程中调用 BattleContent、state.events.Enable、DrawSystem::SeedShuffleRandom。
   ***************************************************************************/
  explicit Fight(EncounterGroup key,
                 std::vector<DeckEntry> deck = {kHammer, kQuick},
                 bool duo = false, std::uint64_t seed = 13,
                 std::optional<std::uint64_t> privateSeed = std::nullopt,
                 std::optional<EnemyDefinitionId> extraEnemy = std::nullopt) {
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
        state.cardInstances.push_back(
            {id, card.definition, p.player, card.upgraded});
        p.piles.draw.push_back(id);
      }
    }
    std::vector<EnemyContentBinding> enemies;
    auto lineup = ResolveEncounter(key, seats.size()).value();
    if (extraEnemy) lineup.push_back(*extraEnemy);
    Check(!lineup.empty(), "特殊遭遇缺少敌人");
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

  /***************************************************************************
    函数名称：E
    功    能：获取E信息。
    输入参数：slot：目标槽位的索引。
    返 回 值：敌人状态的引用。
    说    明：以 state.enemies.at(slot) 为依据。
   ***************************************************************************/
  EnemyState& E(std::size_t slot) { return state.enemies.at(slot); }
  /***************************************************************************
    函数名称：Hero
    功    能：获取角色信息。
    输入参数：无。
    返 回 值：玩家状态的引用。
    说    明：以 state.players.front() 为依据。
   ***************************************************************************/
  PlayerState& Hero() { return state.players.front(); }
  /***************************************************************************
    函数名称：Stacks
    功    能：查询指定状态的层数。
    输入参数：target：实体编号；status：状态效果。
    返 回 值：该状态的层数。
    说    明：处理过程中调用 StatusSystem::Stacks。
   ***************************************************************************/
  int Stacks(EntityId target, StatusTypeId status) {
    return StatusSystem::Stacks(state, target, status).value();
  }
  /***************************************************************************
    函数名称：Add
    功    能：向战斗添加实体编号。
    输入参数：target：实体编号；status：状态效果；count：本次处理的数量。
    返 回 值：无。
    说    明：处理过程中调用 Check、StatusSystem::Apply。
   ***************************************************************************/
  void Add(EntityId target, StatusTypeId status, int count) {
    Check(StatusSystem::Apply(state, kHero, target, status, count) ==
              StatusResult::Changed,
          "准备测试状态失败");
  }
  /***************************************************************************
    函数名称：Move
    功    能：移动测试对象。
    输入参数：slot：目标槽位的索引。
    返 回 值：移动。
    说    明：处理过程中调用 E、Check。
   ***************************************************************************/
  std::uint32_t Move(std::size_t slot) {
    const auto& e = E(slot);
    Check(
        e.intent && e.plannedMove && e.intent->moveId == e.plannedMove->moveId,
        "预告与实际计划不一致");
    return e.intent->moveId;
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：id：待定位的64 位无符号整数；slot：目标槽位的索引，默认为 std::nullopt。
    返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
    说    明：处理过程中调用 E、turns->TryPlay。
   ***************************************************************************/
  PlayCardResult Play(std::uint64_t id,
                      std::optional<std::size_t> slot = std::nullopt) {
    std::vector<EntityId> targets;
    if (slot) targets.push_back(E(*slot).entity);
    return turns->TryPlay(kOwner, CardInstanceId{id}, targets);
  }
  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：无。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Next() {
    for (const auto& player : state.players) {
      if (!player.isAlive() || player.ready) continue;
      const auto result = turns->EndTurn(player.player);
      if (result == TurnResult::Advanced) return;
      Check(result == TurnResult::Applied, "敌人阶段未正常结算");
    }
    throw std::runtime_error("玩家回合未推进");
  }
  /***************************************************************************
    函数名称：Events
    功    能：获取事件信息。
    输入参数：无。
    返 回 值：战斗事件列表。
    说    明：以 state.events.BuildBatch(state.stamp) 为依据。
   ***************************************************************************/
  std::vector<BattleEvent> Events() {
    return state.events.BuildBatch(state.stamp);
  }
};

/***************************************************************************
  函数名称：GhoulRevival
  功    能：食尸鬼复活。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 f.E、Check、f.Move。
 ***************************************************************************/
void GhoulRevival() {
  Fight f(kGhouls);
  auto& pick = f.E(0);
  Check(f.Move(0) == 1221 && f.Move(1) == 1231 && f.Move(2) == 1241 &&
            f.E(1).block == 8 &&
            std::all_of(f.state.enemies.begin(), f.state.enemies.end(),
                        [](const auto& e) {
                          return EnemyDefeat::UndyingRemaining(e) == 2;
                        }),
        "E02 首招、初始格挡或不死次数错误");
  f.Add(pick.entity, kPoisonStatus, 5);
  f.Add(pick.entity, kStrengthStatus, 3);
  Check(f.Play(1, 0) == PlayCardResult::Resolved && !pick.isAlive() &&
            !pick.intent && !pick.plannedMove &&
            EnemyDefeat::IsFeigning(pick) &&
            EnemyDefeat::UndyingRemaining(pick) == 1 && f.Hero().lastDamage &&
            f.Hero().lastDamage->depletedHp && !f.Hero().lastDamage->killed &&
            f.Hero().battleHistory.kills == 0 &&
            f.Play(2, 0) == PlayCardResult::InvalidTarget,
        "E02 首次假死必须消耗一次、不可选且不应触发击杀");
  for (const auto& event : f.Events()) {
    Check(!std::holds_alternative<EnemyDiedEvent>(event.data),
          "E02 假死不是真正死亡");
  }
  f.Next();
  Check(!pick.isAlive() && pick.block == 0 && f.Hero().hp == 80,
        "E02 假死者攻击、被掩护或提早复活");
  f.Next();
  Check(pick.hp == 17 && pick.maxHp == 17 && pick.statuses.empty() &&
            pick.block == 0 && f.Hero().hp == 69 && f.Move(0) == 1221 &&
            f.Move(1) == 1233 && f.Move(2) == 1243,
        "E02 第 2 轮满血复活但空过，只有复活者应从首招重开");
  for (const auto& event : f.Events()) {
    Check(!std::holds_alternative<EnemyPhaseChangedEvent>(event.data),
          "E02 复活不能发布 Boss 满血转阶段事件");
  }
  f.Next();
  Check(f.Hero().hp == 45 && f.Move(0) == 1222,
        "E02 重开后未实际执行首招或没有推进");
  f.Add(pick.entity, kVulnerableStatus, 2);
  Check(f.Play(1, 0) == PlayCardResult::Resolved &&
            EnemyDefeat::IsFeigning(pick) &&
            EnemyDefeat::UndyingRemaining(pick) == 0 && f.Hero().lastDamage &&
            !f.Hero().lastDamage->killed && f.Hero().battleHistory.kills == 0,
        "E02 第二次击倒仍是假死，但次数必须耗尽");
  f.Next();
  Check(!pick.isAlive(), "E02 第二次假死也必须经过一个完整玩家回合");
  f.Next();
  Check(pick.hp == 21 && pick.maxHp == 21 && pick.statuses.empty() &&
            f.Move(0) == 1221,
        "E02 第二次复活必须再加 4 最大生命、回满、清状态并重置招式");
  f.state.events.Discard();
  Check(f.Play(1, 0) == PlayCardResult::Resolved && pick.defeat.retired &&
            !EnemyDefeat::IsFeigning(pick) && f.Hero().lastDamage &&
            f.Hero().lastDamage->killed && f.Hero().battleHistory.kills == 1 &&
            EnemyDefeat::UndyingRemaining(f.E(1)) == 2 &&
            EnemyDefeat::UndyingRemaining(f.E(2)) == 2,
        "E02 耗尽次数后必须真正死亡，且不能改变其他食尸鬼的次数");
  const auto events = f.Events();
  Check(std::count_if(events.begin(), events.end(),
                      [&](const auto& event) {
                        const auto* died =
                            std::get_if<EnemyDiedEvent>(&event.data);
                        return died && died->enemy == pick.entity;
                      }) == 1,
        "E02 真正死亡必须只发出一次死亡事件");
}

/***************************************************************************
  函数名称：GhoulCancellation
  功    能：食尸鬼取消。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 later.Add、Check、later.Play。
 ***************************************************************************/
void GhoulCancellation() {
  Fight later(kGhouls, {kSweep, kHammer});
  later.Add(kHero, kStrengthStatus, 4);  // 13 点群攻，背筐者以 8 格挡存活。
  Check(later.Play(1) == PlayCardResult::Resolved && later.E(1).hp == 10 &&
            EnemyDefeat::IsFeigning(later.E(0)) &&
            EnemyDefeat::IsFeigning(later.E(2)),
        "E02 群攻可使两只食尸鬼同时独立假死");
  later.Next();
  Check(later.E(1).block == 6 && later.E(0).block == 0 &&
            later.E(2).block == 0 &&
            later.Play(2, 1) == PlayCardResult::VictoryLocked &&
            later.Hero().battleHistory.kills == 1 &&
            later.turns->EndTurn(kOwner) == TurnResult::BattleClosed,
        "E02 假死者不受掩护；最后一只倒下锁胜且只给一份击杀");
  for (const auto& e : later.state.enemies) {
    Check(!e.isAlive() && !e.intent && !e.defeat.wakeRound && e.defeat.retired,
          "E02 锁胜应取消全部未到期的复活");
  }

  Fight together(kGhouls, {kSweep});
  together.Add(kHero, kStrengthStatus, 4);
  const auto result = together.Play(1);
  Check(result == PlayCardResult::Resolved &&
            together.Hero().battleHistory.kills == 0,
        "E02 同时假死不能计击杀");
  together.Next();
  together.Next();
  Check(together.E(0).hp == 17 && together.E(2).hp == 13 &&
            together.Hero().hp == 73 && together.Move(0) == 1221 &&
            together.Move(1) == 1233 && together.Move(2) == 1241,
        "E02 同时假死者应在同一个到期阶段满血复活、各自空过并重置招式");

  Fight wipe(kGhouls, {kSweep});
  wipe.Add(kHero, kStrengthStatus, 14);  // 23 点群攻，足够击倒背筐者。
  Check(wipe.Play(1) == PlayCardResult::VictoryLocked &&
            wipe.Hero().battleHistory.kills == 1 &&
            std::all_of(wipe.state.enemies.begin(), wipe.state.enemies.end(),
                        [](const auto& e) {
                          return !e.isAlive() && e.defeat.retired &&
                                 !EnemyDefeat::IsFeigning(e);
                        }),
        "E02 同一群攻使所有食尸鬼归零时不得复活或给假死者击杀归属");
}

/***************************************************************************
  函数名称：LinkedRevenge
  功    能：关联复仇。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 f.E、Check、f.Play。
 ***************************************************************************/
void LinkedRevenge() {
  Fight f(kLinked, {kSweep, kQuick});
  f.E(0).hp = f.E(1).hp = 9;
  Check(f.Play(1) == PlayCardResult::Resolved && f.E(2).hp == 26 &&
            f.Stacks(f.E(2).entity, kStrengthStatus) == 4 && !f.E(0).intent &&
            !f.E(1).intent && f.Play(2, 1) == PlayCardResult::InvalidTarget,
        "S12 同批两人假死只能给第三人加 4 力量");
  bool finalHit = false;
  for (const auto& event : f.Events()) {
    if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data)) {
      if (hit->target == f.E(2).entity) finalHit = true;
    } else if (const auto* change =
                   std::get_if<StatusChangedEvent>(&event.data)) {
      if (change->status == kStrengthStatus) {
        Check(finalHit && change->target == f.E(2).entity,
              "S12 群攻尚未结束就给临时站立者结算了复仇");
      }
    }
  }
  f.Next();
  Check(f.Hero().hp == 69 && !f.E(0).isAlive() && !f.E(1).isAlive(),
        "S12 第一轮应只受 6+4 点攻击");
  f.Next();
  Check(f.Hero().hp == 57 && f.E(0).hp == 15 && f.E(1).hp == 15 &&
            f.Stacks(f.E(0).entity, kStrengthStatus) == 0 &&
            f.Stacks(f.E(1).entity, kStrengthStatus) == 0 &&
            f.Move(0) == 3153 && f.Move(1) == 3153 && f.Move(2) == 3153,
        "S12 复活轮不能攻击，下一轮需同步 A3 且不得继承同批错误复仇");
  f.Next();
  Check(f.Hero().hp == 25, "S12 同步 A3 应造成 8+8+16，力量必须逐段生效");
  for (std::size_t i = 0; i < 3; ++i)
    Check(f.Move(i) == 3154, "S12 第四轮必须同步 A4");
  f.Next();
  Check(f.Hero().hp == 25 && f.Stacks(kHero, kDexterityStatus) == -3 &&
            f.Stacks(f.E(0).entity, kStrengthStatus) == 3 &&
            f.Stacks(f.E(1).entity, kStrengthStatus) == 3 &&
            f.Stacks(f.E(2).entity, kStrengthStatus) == 7 && f.Move(0) == 3151,
        "S12 A4 不攻击，每次执行分别为目标减敏并给存活单位加力");
}

/***************************************************************************
  函数名称：LinkedRepeatAndVictory
  功    能：关联重复与胜利。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 f.Add、Check、f.Play。
 ***************************************************************************/
void LinkedRepeatAndVictory() {
  Fight f(kLinked);
  f.Add(kHero, kStrengthStatus, 3);
  Check(f.Play(1, 0) == PlayCardResult::Resolved &&
            f.Stacks(f.E(1).entity, kStrengthStatus) == 2,
        "S12 站立者没有获得首次复仇");
  f.Next();
  Check(f.Play(1, 1) == PlayCardResult::Resolved &&
            f.Stacks(f.E(2).entity, kStrengthStatus) == 4,
        "S12 跨回合复仇没有逐人累积");
  f.Next();
  Check(f.E(0).hp == 15 && !f.E(1).isAlive() && f.Hero().hp == 42,
        "S12 复活应按各自行动分别计时");
  f.Next();
  Check(f.Hero().hp == 18 && f.E(1).hp == 15 &&
            f.Stacks(f.E(1).entity, kStrengthStatus) == 2,
        "S12 复活丢失既有力量或复活轮错误攻击");
  Check(f.Play(1, 0) == PlayCardResult::Resolved && !f.E(0).defeat.retired &&
            f.Stacks(f.E(1).entity, kStrengthStatus) == 4 &&
            f.Stacks(f.E(2).entity, kStrengthStatus) == 6,
        "S12 同一死士必须能多次假死并触发复仇");
  f.Next();
  f.Hero().block = 40;
  f.Next();
  Check(f.E(0).hp == 15 && f.Move(0) == 3152,
        "S12 第二次复活没有重新同步全组进度");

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
    Check(result == PlayCardResult::VictoryLocked &&
              end.state.phase == BattlePhase::VictorySettlement &&
              end.turns->EndTurn(kOwner) == TurnResult::BattleClosed,
          "S12 站立者全部归零必须立即锁胜");
    for (const auto& enemy : end.state.enemies) {
      Check(!enemy.isAlive() && enemy.defeat.retired &&
                !enemy.defeat.wakeRound && !enemy.intent,
            "S12 终局不能残留复活行动");
    }
  }
}

/***************************************************************************
  函数名称：LinkedAlternateBatches
  功    能：关联备选批次。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 echo.E、Check、echo.Play。
 ***************************************************************************/
void LinkedAlternateBatches() {
  Fight echo(kLinked, {kEcho});
  echo.E(0).hp = echo.E(1).hp = 10;
  Check(echo.Play(1) == PlayCardResult::Resolved && echo.E(2).hp == 25 &&
            echo.Stacks(echo.E(2).entity, kStrengthStatus) == 4 &&
            echo.Hero().battleHistory.kills == 0,
        "S12 高级群攻必须延迟复仇，假死不能触发回响");

  Fight poison(kLinked, {kPoisonWave});
  poison.E(0).hp = poison.E(1).hp = 9;
  Check(poison.Play(1) == PlayCardResult::Resolved && poison.E(2).hp == 26 &&
            poison.Stacks(poison.E(2).entity, kStrengthStatus) == 4,
        "S12 群体立即毒伤同样是单批");

  Fight response(kLinked, {kBurnAura, kSweep});
  Check(response.Play(1) == PlayCardResult::Resolved, "未能注册失血群伤响应");
  response.E(0).hp = response.E(1).hp = 6;
  Check(response.Play(2) == PlayCardResult::Resolved &&
            response.E(2).hp == 20 &&
            response.Stacks(response.E(2).entity, kStrengthStatus) == 4 &&
            response.state.defeatBatch.depth == 0,
        "S12 牌触发衍生群伤也应只结算一次复仇");

  Fight end(kLinked, {kEcho});
  for (auto& enemy : end.state.enemies) enemy.hp = 10;
  Check(end.Play(1) == PlayCardResult::VictoryLocked &&
            end.Hero().battleHistory.kills == 0 &&
            end.state.defeatBatch.depth == 0,
        "S12 链接终局不可计入回响或击杀奖励");
}

/***************************************************************************
  函数名称：LinkedPoison
  功    能：关联中毒。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 f.Add、f.E、f.Next。
 ***************************************************************************/
void LinkedPoison() {
  Fight f(kLinked);
  f.Add(f.E(0).entity, kPoisonStatus, 35);
  f.Next();
  Check(!f.E(0).isAlive() && f.Hero().hp == 60,
        "S12 自身行动起点毒死后应立即让后续死士复仇");
  f.Next();
  Check(!f.E(0).isAlive() && f.Hero().hp == 30,
        "S12 不能将中毒致死的本次行动算作下一次空过");
  f.Next();
  Check(f.E(0).hp == 15 && f.Move(0) == 3154 && f.Hero().hp == 6,
        "S12 毒死后的复活时点错误");
}

/***************************************************************************
  函数名称：GhoulPoison
  功    能：食尸鬼中毒。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 f.Add、f.E、f.Next。
 ***************************************************************************/
void GhoulPoison() {
  Fight f(kGhouls);
  f.Add(f.E(0).entity, kPoisonStatus, 13);
  f.Next();
  Check(EnemyDefeat::IsFeigning(f.E(0)) && f.Hero().hp == 80,
        "E02 自身行动起点毒死同样假死且不行动");
  f.Next();
  Check(f.E(0).hp == 17 && f.E(0).statuses.empty() && f.Hero().hp == 69 &&
            f.Move(0) == 1221,
        "E02 毒死后应空过复活阶段且不保留毒层");
}

/***************************************************************************
  函数名称：DuoRevival
  功    能：双人复活。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 f.Add、Check、f.E。
 ***************************************************************************/
void DuoRevival() {
  {
    Fight f(kGhouls, {kHammer}, true);
    f.Add(kHero, kStrengthStatus, 31);
    Check(f.E(0).maxHp == 24 && f.E(1).maxHp == 27 && f.E(2).maxHp == 17,
          "E02 双人沿用原倍率和取整");
    Check(f.Play(1, 0) == PlayCardResult::Resolved &&
              EnemyDefeat::IsFeigning(f.E(0)),
          "E02 双人首次归零应假死");
    f.Next();
    Check(f.Play(1, 2) == PlayCardResult::Resolved &&
              EnemyDefeat::IsFeigning(f.E(2)) &&
              f.turns->EndTurn(kOwner) == TurnResult::Applied &&
              !f.E(0).isAlive() && !f.E(2).isAlive(),
          "E02 双人等待全员结束才能复活，不同轮假死可同时待复活");
    f.Next();
    Check(f.E(0).hp == 28 && f.E(0).maxHp == 28 &&
              EnemyDefeat::IsFeigning(f.E(2)),
          "E02 双人复活也只增加 4 点上限，未到期的其他食尸鬼不可一同复活");
    f.Next();
    Check(f.E(2).hp == 21 && f.E(2).maxHp == 21 && f.Move(2) == 1241,
          "E02 错开的假死应各自等待一个完整玩家回合");
  }
  {
    Fight f(kLinked, {kHammer}, true);
    f.Add(kHero, kStrengthStatus, 31);
    Check(f.Play(1, 0) == PlayCardResult::Resolved && !f.E(0).isAlive(),
          "双人首次归零应假死");
    f.Next();
    f.Next();
    Check(f.E(0).hp == 15 && f.E(0).maxHp == 63,
          "双人只放大生命上限，不应放大固定复活量");
  }
}

/***************************************************************************
  函数名称：DoctorMinions
  功    能：医生随从。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、f.E、f.Stacks。
 ***************************************************************************/
void DoctorMinions() {
  for (bool duo : {false, true}) {
    Fight f(kDoctor, {kHammer, kQuick}, duo);
    const int doctorHp = duo ? 270 : 150;
    const int ratHp = duo ? 42 : 23;
    Check(f.E(0).hp == doctorHp && f.E(1).hp == ratHp && f.E(2).hp == ratHp &&
              f.Stacks(f.E(0).entity, kArtifactStatus) == 3,
          "E06 医生和试药鼠首帧错误");
    f.E(1).hp = 7;
    Check(f.Play(2, 1) == PlayCardResult::Resolved && !f.E(1).isAlive() &&
              !f.E(1).monsterEscaped && f.E(0).hp == doctorHp &&
              f.E(2).hp == ratHp && f.Hero().battleHistory.kills == 1,
          "E06 单独击杀试药鼠应算击杀，不触发同伴退场");
    f.Next();
    Check(f.Move(0) == 2232 && f.Move(2) == 2243 &&
              f.Stacks(f.E(2).entity, kStrengthStatus) == 2,
          "E06 剩余爪牙不应改变轮转，医生的加力应正常执行");
    f.E(0).hp = 10;
    f.state.events.Discard();
    Check(f.Play(1, 0) == PlayCardResult::VictoryLocked &&
              f.Hero().battleHistory.kills == 2 && f.E(2).monsterEscaped &&
              !f.E(2).isAlive() && !f.E(2).intent && !f.E(2).plannedMove,
          "E06 医生死后爪牙应非击杀退场且立刻锁胜");
    const auto events = f.Events();
    const auto deaths =
        std::count_if(events.begin(), events.end(), [](const auto& event) {
          return std::holds_alternative<EnemyDiedEvent>(event.data);
        });
    Check(deaths == 1, "E06 爪牙退场不能发布额外的死亡事件");
  }
}

/***************************************************************************
  函数名称：SwordsmanReflection
  功    能：剑士反射。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、split.E、split.Add。
 ***************************************************************************/
void SwordsmanReflection() {
  constexpr DeckEntry feed{CardId(CardPool::Ironclad, 302)};
  const auto deaths = [](Fight& fight) {
    std::vector<EntityId> result;
    for (const auto& event : fight.Events()) {
      if (const auto* death = std::get_if<EnemyDiedEvent>(&event.data))
        result.push_back(death->enemy);
    }
    return result;
  };

  const auto hits = [](Fight& fight) {
    std::vector<DamageAppliedEvent> result;
    for (const auto& event : fight.Events()) {
      const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
      if (hit && fight.state.findEnemy(hit->target)) result.push_back(*hit);
    }
    return result;
  };
  const auto isHit = [](const DamageAppliedEvent& hit, EntityId target,
                        DamageKind kind, int block, int hp) {
    return hit.source == kHero && hit.target == target && hit.kind == kind &&
           hit.blockAbsorbed == block && hit.hpLost == hp;
  };

  for (bool duo : {false, true}) {
    for (const int block : {17, 29, 32}) {
      Fight split(kSwordsman, {kHammer}, duo);
      auto& sword = split.E(0);
      auto& mirror = split.E(1);
      sword.block = block;
      mirror.block = 40;
      split.Add(mirror.entity, kIntangibleStatus, 1);
      split.state.events.Discard();
      const int shared = (32 - block) / 4;
      const int direct = 32 - block - shared;
      Check(split.Play(1, 0) == PlayCardResult::Resolved &&
                sword.hp == sword.maxHp - direct && !sword.block &&
                mirror.hp == mirror.maxHp - shared && mirror.block == 40 &&
                split.Stacks(mirror.entity, kIntangibleStatus) == 1,
            "S07 应先扣剑士格挡再向下取整，分伤不消耗倒影格挡或受无实体减伤");
      const auto result = hits(split);
      Check(
          result.size() == (shared ? 2 : 1) &&
              isHit(result[0], sword.entity, DamageKind::Attack, block,
                    direct) &&
              (!shared ||
               isHit(result[1], mirror.entity, DamageKind::HpLoss, 0, shared)),
          "S07 事件应按直接攻击、附带失血顺序各记录实际损失，无分伤时只记录攻击");
    }

    Fight retreats(kSwordsman, {feed}, duo);
    auto& sword = retreats.E(0);
    auto& mirror = retreats.E(1);
    Check(retreats.state.enemies.size() == 2 && sword.hp == (duo ? 162 : 90) &&
              mirror.hp == (duo ? 120 : 66) && retreats.Move(1) == 2140,
          "S07 首帧阵容、生命或意图错误");
    retreats.Next();  // 让倒影实际获得格挡，进入复制状态，再验证有状态的退场。
    retreats.Add(mirror.entity, kStrengthStatus, 1);
    Check(mirror.block > 0 && mirror.lastExecutedMove == 2140 &&
              retreats.Move(1) == 2140 + sword.lastExecutedMove % 10,
          "S07 倒影先显形并获得格挡，再复制剑士上一轮实际执行的招式");
    sword.hp = 3;  // 少于 4 点失血，向下取整后没有分伤，倒影立即退场。
    sword.block = 0;
    retreats.state.events.Discard();
    Check(retreats.Play(1, 0) == PlayCardResult::VictoryLocked &&
              !sword.monsterEscaped && !mirror.isAlive() &&
              mirror.defeat.retired && mirror.monsterEscaped && !mirror.block &&
              mirror.statuses.empty() && !mirror.intent &&
              !mirror.plannedMove && retreats.Hero().roundHistory.kills == 1 &&
              retreats.Hero().battleHistory.kills == 1 &&
              retreats.Hero().earnedMaxHp == 3 &&
              deaths(retreats) == std::vector{sword.entity} &&
              hits(retreats).size() == 1,
          "S07 剑士斩杀应单独计数、发放狂宴奖励；倒影不发布死亡且立即退场锁胜");

    Fight killed(kSwordsman, {feed, kQuick}, duo);
    auto& target = killed.E(1);
    target.hp = 10;
    killed.state.events.Discard();
    Check(killed.Play(1, 1) == PlayCardResult::Resolved && !target.isAlive() &&
              !target.monsterEscaped && !target.intent && !target.plannedMove &&
              killed.E(0).isAlive() && killed.Hero().roundHistory.kills == 1 &&
              killed.Hero().battleHistory.kills == 1 &&
              killed.Hero().earnedMaxHp == 3 &&
              deaths(killed) == std::vector{target.entity},
          "S07 直接斩杀倒影应正常计数、发布死亡及发放狂宴奖励，剑士继续战斗");
    killed.E(0).hp = 7;
    killed.state.events.Discard();
    Check(killed.Play(2, 0) == PlayCardResult::VictoryLocked &&
              !target.monsterEscaped &&
              killed.Hero().battleHistory.kills == 2 &&
              killed.Hero().earnedMaxHp == 3 &&
              deaths(killed) == std::vector{killed.E(0).entity},
          "S07 已击杀的倒影不得再次退场或结算");
  }

  Fight collateral(kSwordsman, {feed});
  auto& sword = collateral.E(0);
  auto& mirror = collateral.E(1);
  sword.hp = 8;
  mirror.hp = 1;
  mirror.block = 5;
  collateral.state.events.Discard();
  Check(
      collateral.Play(1, 0) == PlayCardResult::Resolved && sword.hp == 1 &&
          !mirror.hp && !mirror.monsterEscaped && !mirror.intent &&
          !mirror.plannedMove && collateral.Hero().battleHistory.kills == 1 &&
          collateral.Hero().earnedMaxHp == 0 &&
          deaths(collateral) == std::vector{mirror.entity},
      "S07 剑士过量伤害须先受当前生命封顶；倒影分伤致死是真击杀但不给狂宴奖励");
  const auto capped = hits(collateral);
  const auto& recorded = collateral.Hero().playDamage;
  Check(capped.size() == 2 &&
            isHit(capped[0], sword.entity, DamageKind::Attack, 0, 7) &&
            isHit(capped[1], mirror.entity, DamageKind::HpLoss, 0, 1) &&
            collateral.Hero().lastDamage &&
            collateral.Hero().lastDamage->target == sword.entity &&
            !collateral.Hero().lastDamage->killed && recorded.size() == 2 &&
            recorded[0].hpLost == 7 && recorded[1].hpLost == 1 &&
            recorded[1].target == mirror.entity && recorded[1].killed,
        "S07 倒影生命不足时余量留给剑士，两份实损入账且不污染直接命中记录");

  Fight phases(kSwordsman, {feed, kQuick});
  phases.E(1).hp = 2;
  phases.E(1).block = 10;
  phases.E(1).secondPhaseHp = 7;  // 用第二生命走同一个真实伤害生命周期。
  phases.state.events.Discard();
  Check(phases.Play(1, 0) == PlayCardResult::Resolved && phases.E(0).hp == 82 &&
            phases.E(1).phase == 2 && phases.E(1).hp == 7 &&
            !phases.E(1).block && phases.Hero().battleHistory.kills == 0 &&
            phases.Hero().earnedMaxHp == 0 && deaths(phases).empty(),
        "S07 分伤归零必须按普通第二生命规则转阶段，不能预记死亡或击杀");
  const auto phaseEvents = phases.Events();
  Check(std::count_if(phaseEvents.begin(), phaseEvents.end(),
                      [](const auto& event) {
                        return std::holds_alternative<EnemyPhaseChangedEvent>(
                            event.data);
                      }) == 1 &&
            phases.Play(2, 1) == PlayCardResult::Resolved &&
            phases.Hero().battleHistory.kills == 1,
        "S07 分伤只转一次阶段，新生命可被后续攻击正常击杀");

  Fight intangible(kSwordsman, {kHammer});
  intangible.Add(intangible.E(0).entity, kIntangibleStatus, 1);
  intangible.state.events.Discard();
  Check(intangible.Play(1, 0) == PlayCardResult::Resolved &&
            intangible.E(0).hp == 89 && intangible.E(1).hp == 66 &&
            hits(intangible).size() == 1,
        "S07 剑士受无实体限制后只有 1 点实际失血，不能产生分伤");

  Fight sweep(kSwordsman, {kSweep});
  sweep.state.events.Discard();
  Check(sweep.Play(1) == PlayCardResult::Resolved && sweep.E(0).hp == 83 &&
            sweep.E(1).hp == 55,
        "S07 正常群攻依次分伤 2 点并对存活倒影实打 9 点");
  const auto swept = hits(sweep);
  Check(swept.size() == 3 &&
            isHit(swept[0], sweep.E(0).entity, DamageKind::Attack, 0, 7) &&
            isHit(swept[1], sweep.E(1).entity, DamageKind::HpLoss, 0, 2) &&
            isHit(swept[2], sweep.E(1).entity, DamageKind::Attack, 0, 9),
        "S07 群攻不得遗漏存活倒影的独立攻击段，也不能把分伤递归导回剑士");

  for (bool retires : {false, true}) {
    // 保留额外敌人，确保测试的是站位重查而不是战斗终局取消。
    Fight downs(kSwordsman, {kSweep}, false, 13, std::nullopt,
                FindMonster(101)->solo.id);
    if (retires)
      downs.E(0).hp = 3;
    else
      downs.E(1).hp = 2;
    auto& extra = downs.E(2);
    extra.hp = 20;
    downs.state.events.Discard();
    Check(downs.Play(1) == PlayCardResult::Resolved,
          "S07 有后续存活目标时群攻应正常结算");
    Check(downs.E(1).monsterEscaped == retires && !downs.E(1).hp,
          "S07 群攻的倒影击杀与退场不能混淆");
    Check(downs.E(2).hp == 11, "S07 群攻应继续打后续存活目标");
    const auto live = hits(downs);
    Check(live.size() == (retires ? 2 : 3) &&
              live.front().target == downs.E(0).entity &&
              isHit(live.back(), extra.entity, DamageKind::Attack, 0, 9) &&
              (retires ||
               isHit(live[1], downs.E(1).entity, DamageKind::HpLoss, 0, 2)),
          "S07 群攻不能再次命中分伤致死或已退场的倒影");
  }

  Fight blast(kSwordsman, {kHammer}, false, 13, std::nullopt,
              FindMonster(116)->solo.id);
  blast.E(0).hp = 3;
  blast.state.events.Discard();
  Check(blast.Play(1, 2) == PlayCardResult::VictoryLocked &&
            blast.E(1).monsterEscaped,
        "S07 炸药桶的群攻也应在剑士死亡时立即跳过倒影");
  const auto explosion = hits(blast);
  Check(explosion.size() == 2 && explosion.back().source == blast.E(2).entity &&
            explosion.back().target == blast.E(0).entity &&
            explosion.back().hpLost == 3,
        "S07 桶爆炸不能对早先记录但已退场的倒影发布伤害");

  Fight poison(kSwordsman, {});
  poison.Next();
  const auto playerHp = poison.Hero().hp;
  poison.E(0).hp = 3;
  poison.Add(poison.E(0).entity, kPoisonStatus, 3);
  poison.state.events.Discard();
  Check(poison.turns->EndTurn(kOwner) == TurnResult::VictoryLocked &&
            poison.E(1).monsterEscaped && poison.Hero().hp == playerHp &&
            poison.Hero().battleHistory.kills == 0 &&
            deaths(poison) == std::vector{poison.E(0).entity},
        "S07 剑士行动前毒死，倒影不得按已排定意图行动或冒领击杀");
}

/***************************************************************************
  函数名称：TimedBarrels
  功    能：限时火药桶。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 FindMonster、Check、barrel->FindMove。
 ***************************************************************************/
void TimedBarrels() {
  constexpr auto hidden = 1161u, warning = 1163u, hissing = 1162u;
  const auto* barrel = FindMonster(116);
  Check(barrel && barrel->FindMove(hidden) &&
            barrel->FindMove(hidden)->name == "?" &&
            barrel->FindMove(warning) &&
            barrel->FindMove(warning)->name == "即将爆炸" &&
            barrel->FindMove(hissing) &&
            barrel->FindMove(hissing)->name == "嘶……",
        "S04 意图文案错误");
  const auto cueIs = [](Fight& fight, std::size_t slot, unsigned move) {
    return fight.Move(slot) == move && fight.E(slot).intent->targets.empty() &&
           fight.E(slot).intent->previews.empty();
  };
  bool seenLeft = false, seenRight = false;
  for (std::uint64_t seed = 0; seed < 16; ++seed) {
    Fight f(kBarrels, {}, false, seed);
    const auto left = f.E(1).defeat.fuseRound;
    const auto right = f.E(2).defeat.fuseRound;
    Check((left == 3 && right == 5) || (left == 5 && right == 3),
          "S04 开场必须各指定一枚第 3/5 轮的桶");
    seenLeft |= left == 3;
    seenRight |= right == 3;
    Check(cueIs(f, 1, hidden) && cueIs(f, 2, hidden),
          "S04 隐藏引信不应通过公开意图泄漏");
  }
  Check(seenLeft && seenRight, "S04 不同种子下的先炸位置始终固定");
  bool privateLeft = false, privateRight = false;
  const Fight baseline(kBarrels, {}, true, 13, 0);
  for (std::uint64_t privateSeed = 0; privateSeed < 16; ++privateSeed) {
    Fight salted(kBarrels, {}, true, 13, privateSeed);
    privateLeft |= salted.E(1).defeat.fuseRound == 3;
    privateRight |= salted.E(2).defeat.fuseRound == 3;
    Check(
        salted.state.enemyDecisionRandom == baseline.state.enemyDecisionRandom,
        "S04 私有引信布局不应改变敌人决策随机流");
  }
  Check(privateLeft && privateRight,
        "S04 相同公开种子仍可产生不同的私有引信分配");
  Fight f(kBarrels);
  const auto early = f.E(1).defeat.fuseRound == 3 ? 1u : 2u;
  const auto late = 3u - early;
  f.Next();
  Check(f.state.stamp.round == 2 && cueIs(f, early, warning) &&
            cueIs(f, late, hidden),
        "S04 第 2 轮只预警早爆桶");
  f.Next();
  Check(f.state.stamp.round == 3 && cueIs(f, early, hissing) &&
            cueIs(f, late, hidden) && f.Hero().hp == 73 && f.E(0).block == 15 &&
            f.Move(0) == 1153,
        "S04 第 3 轮玩家阶段只显示早爆桶嘶声，尚未引爆");
  f.Next();
  Check(f.state.stamp.round == 4 && !f.E(early).isAlive() &&
            !f.E(early).intent && cueIs(f, late, warning) &&
            f.E(late).hp == 4 && f.E(0).hp == 40 && f.Hero().hp == 46 &&
            f.Move(0) == 1151,
        "S04 第 3 轮应先炸后攻：15 盾挡下 8，玩家失血 8+19；随后预警晚爆桶");
  f.Next();
  Check(f.state.stamp.round == 5 && cueIs(f, late, hissing) &&
            f.E(late).hp == 4 && f.Move(0) == 1152 && f.Hero().hp == 36,
        "S04 第 5 轮玩家阶段晚爆桶应显示嘶声，尚未引爆");
  f.Next();
  Check(!f.E(late).isAlive() && !f.E(late).intent && f.Hero().hp == 28 &&
            f.E(0).hp == 32 && f.E(0).block == 0 && f.Move(0) == 1152,
        "S04 第 5 轮实际失血后必须空过防护并保留该招");
  f.Next();
  Check(f.E(0).block == 15 && f.Move(0) == 1153,
        "S04 晕眩结束后应补执行防护，再进铁镐");
}

/***************************************************************************
  函数名称：EarlyBarrels
  功    能：提前火药桶。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 shield.Next、shield.E、Check。
 ***************************************************************************/
void EarlyBarrels() {
  Fight shield(kBarrels);
  shield.Next();
  shield.Next();
  const auto early = shield.E(1).defeat.fuseRound == 3 ? 1u : 2u;
  Check(shield.Play(1, early) == PlayCardResult::Resolved &&
            shield.E(0).block == 7 && shield.E(0).hp == 40 &&
            !shield.E(0).defeat.stunned && shield.Hero().hp == 65,
        "S04 提前引爆只破盾时应剩 7 格挡且不晕眩");
  shield.Next();
  Check(shield.Hero().hp == 46 && shield.Move(0) == 1151,
        "S04 已提前击杀的桶不能定时重复爆炸");

  for (int block : {7, 8}) {
    Fight edge(kBarrels);
    edge.E(0).block = block;
    Check(edge.Play(1, 1) == PlayCardResult::Resolved && edge.E(0).block == 0 &&
              edge.E(0).defeat.stunned == (block == 7),
          "S04 恰好破盾不晕，穿盾 1 点必须晕眩");
  }

  Fight poison(kBarrels);
  const auto first = poison.E(1).defeat.fuseRound == 3 ? 1u : 2u;
  poison.Add(poison.E(first).entity, kPoisonStatus, 12);
  poison.Next();
  Check(poison.Hero().hp == 65 && poison.E(0).defeat.stunned &&
            poison.Move(0) == 1152,
        "S04 爆破工已行动后桶被毒杀，应延迟至下一次行动晕眩");
  poison.Next();
  Check(poison.E(0).block == 0 && poison.Move(0) == 1152,
        "S04 行动后晕眩应跳过下轮防护");
  poison.Next();
  Check(poison.E(0).block == 15 && poison.Move(0) == 1153,
        "S04 延迟晕眩恢复后应继续防护");

  Fight f(kBarrels);
  Check(f.Play(2, 2) == PlayCardResult::Resolved && f.E(2).hp == 5,
        "S04 未能准备连锁目标");
  f.state.events.Discard();
  Check(f.Play(1, 1) == PlayCardResult::Resolved && f.Hero().hp == 60 &&
            f.E(0).hp == 20 && f.Hero().battleHistory.enemyAttackHpLost == 20 &&
            f.Stacks(kHero, kVulnerableStatus) == 4 &&
            f.Stacks(f.E(0).entity, kVulnerableStatus) == 4 &&
            !f.E(1).isAlive() && !f.E(2).isAlive(),
        "S04 提前秒杀连锁应各失血 8+12 并累计 4 易伤");
  int hits = 0, debuffs = 0;
  for (const auto& event : f.Events()) {
    if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data)) {
      if (hit->source == kHero) continue;
      Check(hit->kind == DamageKind::Attack &&
                hit->source == f.E(hits < 3 ? 1 : 2).entity &&
                debuffs == (hits < 3 ? 0 : 2),
            "S04 必须全场先伤后易伤，再结算下一桶");
      ++hits;
    } else if (const auto* change =
                   std::get_if<StatusChangedEvent>(&event.data)) {
      if (change->status == kVulnerableStatus) {
        Check(hits == (debuffs < 2 ? 3 : 5),
              "S04 易伤插入了同一桶的全场伤害中间");
        ++debuffs;
      }
    }
  }
  Check(hits == 5 && debuffs == 4, "S04 爆炸目标缺失或同桶重复入队");
  f.Next();
  Check(f.Move(0) == 1151 && f.Hero().hp == 60, "S04 连锁晕眩应保留投掷碎石");
  f.Next();
  Check(f.Move(0) == 1152 && f.Hero().hp == 50,
        "S04 多次晕眩只空过一次，之后继续原招");
}

/***************************************************************************
  函数名称：BarrelDamageHooks
  功    能：火药桶伤害钩子。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、f.Play、f.Add。
 ***************************************************************************/
void BarrelDamageHooks() {
  Fight f(kBarrels, {kLossStrength, kQuick});
  Check(f.Play(1) == PlayCardResult::Resolved, "未能注册角色失血触发器");
  f.Add(kHero, kFocusStatus, 2);
  f.E(1).hp = 7;
  Check(f.Play(2, 1) == PlayCardResult::Resolved && f.Hero().hp == 72 &&
            f.Stacks(kHero, kFocusStatus) == 0 &&
            f.Stacks(kHero, kStrengthStatus) == 1 &&
            f.Hero().battleHistory.hpLossCount == 1 &&
            f.Hero().battleHistory.kills == 1,
        "S04 爆炸必须保留普通失血/专注钩子，提前击杀桶要给真击杀");

  const auto before = f.E(0).hp;
  f.executor.begin(
      std::make_unique<StatusDamageAction>(f.E(1).entity, f.E(0).entity, 8));
  Check(f.executor.runUntilBlocked() == ExecutorState::Idle &&
            f.E(0).hp == before,
        "S04 不得放宽已死亡来源的普通攻击");

  Fight duo(kBarrels, {kQuick, kLossStrength}, true);
  Check(duo.turns->TryPlay(PlayerId{2}, CardInstanceId{4}, {}) ==
            PlayCardResult::Resolved,
        "未能注册队友的失血触发器");
  duo.Hero().hp = 8;
  duo.E(1).hp = 7;
  Check(duo.Play(1, 1) == PlayCardResult::ActorDied &&
            duo.Stacks(duo.state.players.back().entity, kStrengthStatus) == 1,
        "S04 非终局时出牌者阵亡，队友的失血响应仍需执行");
}

/***************************************************************************
  函数名称：BarrelOutcomes
  功    能：火药桶结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、direct.Play、direct.Hero。
 ***************************************************************************/
void BarrelOutcomes() {
  Fight direct(kBarrels, {{kHammer.definition, true}});
  Check(direct.Play(1, 0) == PlayCardResult::VictoryLocked &&
            direct.Hero().hp == 80 && !direct.E(1).isAlive() &&
            !direct.E(2).isAlive() && !direct.E(1).intent &&
            !direct.E(2).intent,
        "S04 直接击杀爆破工应令存活随从失效并立即锁胜");
  for (bool chain : {false, true}) {
    Fight f(kBarrels);
    f.E(0).hp = 8;
    if (chain)
      Check(f.Play(2, 2) == PlayCardResult::Resolved, "S04 同批击杀准备失败");
    Check(f.Play(1, 1) == PlayCardResult::VictoryLocked &&
              f.Hero().hp == (chain ? 60 : 72) && !f.E(2).isAlive() &&
              f.state.phase == BattlePhase::VictorySettlement,
          "S04 爆破工同批归零时只失效活桶，已炸死的桶仍须完成连锁再锁胜");
  }
  Fight mutual(kBarrels);
  mutual.Hero().hp = mutual.E(0).hp = mutual.E(2).hp = 8;
  Check(mutual.Play(1, 1) == PlayCardResult::Defeat && !mutual.E(0).isAlive() &&
            !mutual.E(2).isAlive() &&
            mutual.state.outcome == BattleOutcome::Defeat,
        "S04 玩家先归零不能截断剩余伤害，同时全灭判负");

  for (bool victory : {false, true}) {
    Fight duo(kBarrels, {kHammer}, true);
    duo.Hero().hp = 8;
    if (victory) duo.E(0).hp = 8;
    const auto result = duo.Play(1, 1);
    Check(result == (victory ? PlayCardResult::VictoryLocked
                             : PlayCardResult::ActorDied) &&
              !duo.Hero().isAlive() && duo.Hero().piles.resolving.empty() &&
              duo.state.players.back().hp == 72 && !duo.executor.lastFault(),
          "S04 双人出牌者被炸死后仍应处理队友、清理结算牌及正确锁胜");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行敌人战败相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    GhoulRevival();
    GhoulCancellation();
    GhoulPoison();
    LinkedRevenge();
    LinkedRepeatAndVictory();
    LinkedAlternateBatches();
    LinkedPoison();
    DuoRevival();
    DoctorMinions();
    SwordsmanReflection();
    TimedBarrels();
    EarlyBarrels();
    BarrelDamageHooks();
    BarrelOutcomes();
    std::cout
        << "[PASS] E02 独立假死、S12 生命链接和复仇、S04 定时与连锁爆炸、S07／E06 爪牙退场实战\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
