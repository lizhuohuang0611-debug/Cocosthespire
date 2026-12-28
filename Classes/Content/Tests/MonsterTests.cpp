/***************************************************************************
  文件名称：MonsterTests.cpp
  功    能：验证怪物相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 StatusSystem、BattleContent、CardCatalog 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Systems/StatusSystem.h"
#include "Content/BattleContent.h"
#include "Content/CardCatalog.h"
#include "Content/Dragon.h"
#include "Content/Monsters.h"
#include "Content/Potions/PotionCatalog.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
constexpr auto Weak = EncounterPool::Weak;
constexpr auto Strong = EncounterPool::Strong;
constexpr auto Elite = EncounterPool::Elite;
constexpr PlayerId a{7}, b{2};
constexpr int kHp = 2000;
constexpr auto kHammer = CardId(CardPool::Ironclad, 202);
constexpr auto kBlood = CardId(CardPool::Ironclad, 206);
constexpr auto kAttack = CardId(CardPool::Ironclad, 1);
constexpr auto kSkill = CardId(CardPool::Ironclad, 2);
constexpr auto kPower = CardId(CardPool::Ironclad, 230);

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
  函数名称：Monster
  功    能：获取怪物信息。
  输入参数：code：用于区分错误或状态的编号。
  返 回 值：怪物信息的引用。
  说    明：处理过程中调用 FindMonster、Check。
 ***************************************************************************/
const MonsterInfo& Monster(std::uint32_t code) {
  const auto* monster = FindMonster(code);
  Check(monster != nullptr, "未登记怪物 " + std::to_string(code));
  return *monster;
}

/***************************************************************************
  函数名称：CheckMove
  功    能：验证移动的行为。
  输入参数：move：移动。
  返 回 值：无。
  说    明：处理过程中调用 Check、StatusSystem::CanApply。
 ***************************************************************************/
void CheckMove(const MonsterMove& move) {
  const auto& support = move.allies;
  Check(!move.name.empty() && (!move.effects.empty() || !move.special.empty() ||
                               support.target != MonsterSupport::None),
        "招式缺少名称或行动内容");
  Check(support.block >= 0 && support.strength >= 0 &&
            (support.target == MonsterSupport::None) ==
                (!support.block && !support.strength),
        "友军支援的目标与内容不符");
  for (const auto& effect : move.effects) {
    const auto* spec = std::get_if<PrimitiveEffectSpec>(&effect);
    Check(spec != nullptr, "怪物基础招式不是原子效果");
    const bool self = spec->targets == TargetBinding::Actor;
    const bool player = spec->targets == TargetBinding::IntentTargets;
    if (const auto* hit = std::get_if<DealDamageSpec>(&spec->effect)) {
      Check(player && hit->amount > 0, "攻击目标或伤害错误");
    } else if (const auto* guard = std::get_if<GainBlockSpec>(&spec->effect)) {
      Check(self && guard->amount > 0, "自身格挡目标或数值错误");
    } else if (const auto* op =
                   std::get_if<EnemyOperationSpec>(&spec->effect)) {
      Check(
          (player && (op->operation == EnemyOperation::GiveCards ||
                      op->operation == EnemyOperation::StealGold)) ||
              (self && (op->operation == EnemyOperation::Escape ||
                        op->operation == EnemyOperation::ClearWeakVulnerable)),
          "普通怪专用操作的目标错误");
    } else if (const auto* remove =
                   std::get_if<RemoveStatusSpec>(&spec->effect)) {
      Check(move.id == 2031 && self && !remove->count &&
                (remove->status == kDormantStatus ||
                 remove->status == kMetallicizeStatus),
            "苏醒清理状态非法");
    } else {
      const auto* status = std::get_if<ApplyStatusSpec>(&spec->effect);
      Check(status && (player || self) && status->stacks &&
                StatusSystem::CanApply(status->status, status->stacks),
            "招式状态或目标非法");
    }
  }
}

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BattleContent、Monsters、Check。
 ***************************************************************************/
void CheckCatalog() {
  const auto& registry = BattleContent();
  std::set<std::uint32_t> codes, moves;
  std::set<EnemyDefinitionId> definitions;
  std::set<EnemyPolicyId> policies;
  for (const auto& m : Monsters()) {
    Check(
        m.code && codes.insert(m.code).second && FindMonster(m.code) == &m &&
            !m.name.empty() && m.solo.maxHp > 0 &&
            m.duo.maxHp == (m.code == 214 ? 120 : (m.solo.maxHp * 9 + 4) / 5) &&
            m.opening.block >= 0 && m.opening.artifact >= 0 &&
            m.opening.metallicize >= 0 && m.opening.regeneration >= 0,
        "怪物编号、名称、生命或初始配置错误");
    Check(m.solo.policy == m.duo.policy &&
              policies.insert(m.solo.policy).second &&
              registry.findEnemyPolicy(m.solo.policy) == &m,
          "策略重复或登记错误");
    for (const auto* def : {&m.solo, &m.duo}) {
      Check(def->id != EnemyDefinitionId{} &&
                definitions.insert(def->id).second &&
                registry.findEnemy(def->id) == def &&
                MonsterForDefinition(def->id) == &m,
            "敌人定义重复或无法反查所属怪物");
    }
    Check(!m.moves.empty() && !m.rotations.empty() && !m.FindMove(0),
          "招式或轮转登记错误");
    for (const auto& move : m.moves) {
      Check(move.id / 10 == m.code && moves.insert(move.id).second &&
                m.FindMove(move.id) == &move,
            "招式编号重复或 FindMove 返回错误");
      CheckMove(move);
    }
    // 局部号 0 也可能是合法开场，逐号与登记表比对，不把它当作缺省值。
    for (unsigned id = m.code * 10; id < m.code * 10 + 10; ++id) {
      const auto it =
          std::find_if(m.moves.begin(), m.moves.end(),
                       [id](const auto& move) { return move.id == id; });
      Check(m.FindMove(id) == (it == m.moves.end() ? nullptr : &*it),
            "FindMove 错认未登记的招式");
    }
    for (const auto& rotation : m.rotations) {
      Check(!rotation.empty(), "空轮转");
      for (auto local : rotation) {
        Check(local < 10 && m.FindMove(m.code * 10 + local),
              "轮转引用非法招式");
      }
    }
  }
  Check(!FindMonster(1) && !MonsterForDefinition(EnemyDefinitionId{101}) &&
            !Monster(103).FindMove(1041),
        "未知编号或其他怪物的招式不应命中");
  for (const auto& boss : StageBosses()) {
    for (const auto players : {1, 2}) {
      for (const auto id : BossLineup(boss.boss, players)) {
        const auto* definition = FindBossEnemy(id);
        Check(definition && !MonsterForDefinition(id) &&
                  registry.findEnemy(id) == definition,
              "阶段 Boss、待召唤矿石和小天使只能在首领登记表解析");
      }
    }
  }
  for (const auto pool : {Weak, Strong, Elite}) {
    for (int stage : {0, 4})
      Check(!ResolveEncounter({pool, stage, 1}, 1), "接受了非法阶段");
    for (int group : {-1, 0, pool == Elite ? 4 : 5}) {
      const EncounterGroup key{pool, 2, group};
      Check(!FindMonsterEncounter(key) && !ResolveEncounter(key, 2),
            "接受了非法组号");
    }
    Check(!ResolveEncounter({pool, 1, 1}, 0) &&
              !ResolveEncounter({pool, 1, 1}, 3),
          "接受了非法人数");
  }
}

/***************************************************************************
  函数名称：Tester
  功    能：验证er的行为。
  输入参数：id：玩家身份；deck：玩家永久牌组，默认为 {}；hp：当前生命值，默认为 kHp。
  返 回 值：玩家入场配置。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
PlayerSetup Tester(PlayerId id, std::vector<DeckEntry> deck = {},
                   int hp = kHp) {
  return {id, kIroncladCharacter, hp, kHp, std::move(deck), {}};
}

// 所有实战都走正式开战和命令入口，使用快照中的实体和卡牌实例，不约定分配次序。
/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的核心、状态、标签。
  说    明：通过 Player、Enemy、Move 提供相关操作。
 ***************************************************************************/
struct Fight {
  BattleSystem core{BattleContent()};
  BattleSnapshot state{};
  ClientSequence next[2]{1, 1};
  std::string label;
  std::vector<BattleEvent> events;

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收键、席位、种子。
    输入参数：key：查找条目使用的键；seats：各席位的角色和初始资源，默认为 {Tester(a)}；
              seed：用于复现随机序列的种子，默认为 13；
              enemyHitsAllPlayers：是否让敌方攻击面向所有玩家，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 FindMonsterEncounter、ResolveEncounter、Check。
   ***************************************************************************/
  Fight(EncounterGroup key, std::vector<PlayerSetup> seats = {Tester(a)},
        std::uint64_t seed = 13, bool enemyHitsAllPlayers = false) {
    const auto* group = FindMonsterEncounter(key);
    const auto ids = ResolveEncounter(key, seats.size());
    Check(group && ids && ids->size() == group->lineup.size(), "阵容解析失败");
    label =
        std::string(group->tag) + (seats.size() == 1 ? " 单人：" : " 双人：");
    auto start =
        core.start({BattleId{1}, seed, seats, *ids, enemyHitsAllPlayers});
    Check(!start.error && !start.update.stopped && start.update.frame,
          label + "开战失败");
    state = std::move(start.update.frame->snapshot);
    Check(state.stamp.round == 1 && state.phase == BattlePhase::PlayerAction &&
              state.players.size() == seats.size() &&
              state.enemies.size() == ids->size(),
          label + "首帧错误");
  }

  /***************************************************************************
    函数名称：Player
    功    能：计算参战实体视图中的玩家。
    输入参数：i：数量参数，默认为 0。
    返 回 值：参战实体的公开属性的引用。
    说    明：以 state.players.at(i).combatant 为依据。
   ***************************************************************************/
  const CombatantView& Player(std::size_t i = 0) const {
    return state.players.at(i).combatant;
  }
  /***************************************************************************
    函数名称：Enemy
    功    能：获取敌人信息。
    输入参数：i：数量参数，默认为 0。
    返 回 值：敌人视图的引用。
    说    明：以 state.enemies.at(i) 为依据。
   ***************************************************************************/
  const EnemyView& Enemy(std::size_t i = 0) const {
    return state.enemies.at(i);
  }

  /***************************************************************************
    函数名称：Move
    功    能：移动测试对象。
    输入参数：slot：目标槽位的索引；id：待定位的数值；targets：按选择顺序提供的目标集合，默认为 {}。
    返 回 值：无。
    说    明：处理过程中调用 Enemy、Check。
   ***************************************************************************/
  void Move(std::size_t slot, unsigned id,
            std::vector<EntityId> targets = {}) const {
    const auto& intent = Enemy(slot).intent;
    Check(intent && intent->moveId == id && intent->targets == targets,
          label + "第 " + std::to_string(state.stamp.round) + " 轮站位 " +
              std::to_string(slot + 1) + " 应预告 " + std::to_string(id) +
              "，实际 " + std::to_string(intent ? intent->moveId : 0) +
              " 或目标不符");
  }

  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：seat：当前席位；command：待提交的战斗操作；expected：预期结果，
              默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 core.submit、Check。
   ***************************************************************************/
  void Submit(std::size_t seat, BattleCommand command,
              CommandState expected = CommandState::Resolved) {
    const auto player = state.players.at(seat).player;
    const auto seq = next[seat]++;
    auto update = core.submit(
        player, {state.stamp, player, CommandId{seq}, seq, std::move(command)});
    Check(
        !update.stopped && update.results.size() == 1 &&
            update.results.front().state == expected &&
            update.frame.has_value() == (expected != CommandState::Rejected),
        label + "第 " + std::to_string(state.stamp.round) + " 轮命令结果不符");
    if (update.frame) {
      events = std::move(update.frame->events);
      state = std::move(update.frame->snapshot);
    } else {
      events.clear();
    }
  }

  /***************************************************************************
    函数名称：AttackLosses
    功    能：取得攻击损失。
    输入参数：target：实体编号。
    返 回 值：数值列表。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  std::vector<int> AttackLosses(EntityId target) const {
    std::vector<int> losses;
    for (const auto& event : events) {
      const auto* damage = std::get_if<DamageAppliedEvent>(&event.data);
      if (damage && damage->target == target &&
          damage->kind == DamageKind::Attack)
        losses.push_back(damage->hpLost);
    }
    return losses;
  }

  /***************************************************************************
    函数名称：PlayCard
    功    能：出牌牌。
    输入参数：seat：当前席位；definition：卡牌定义编号；enemy：当前敌人，默认为 {}。
    返 回 值：无。
    说    明：处理过程中调用 Check、Submit、Enemy。
   ***************************************************************************/
  void PlayCard(std::size_t seat, CardDefinitionId definition,
                std::optional<std::size_t> enemy = {}) {
    const auto& hand = state.players.at(seat).hand;
    const auto found = std::find_if(
        hand.begin(), hand.end(),
        [=](const auto& card) { return card.definition == definition; });
    Check(found != hand.end(), label + "缺少实际出牌测试实例");
    Submit(seat, PlayCardCommand{
                     found->id,
                     enemy ? std::vector<EntityId>{Enemy(*enemy).combatant.id}
                           : std::vector<EntityId>{}});
  }

  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：seat：当前席位；enemy：当前敌人。
    返 回 值：无。
    说    明：处理过程中调用 Submit、Enemy。
   ***************************************************************************/
  void Play(std::size_t seat, std::size_t enemy) {
    const auto card = state.players.at(seat).hand.at(0).id;
    Submit(seat, PlayCardCommand{card, {Enemy(enemy).combatant.id}});
  }

  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Player、Submit、Check。
   ***************************************************************************/
  void Next() {
    const auto round = state.stamp.round;
    for (std::size_t i = 0; i < state.players.size(); ++i) {
      if (Player(i).hp > 0) Submit(i, EndTurnCommand{});
    }
    Check(state.stamp.round == round + 1 &&
              state.phase == BattlePhase::PlayerAction && !state.outcome,
          label + "未正常进入下一轮");
  }
};

/***************************************************************************
  函数名称：ExerciseAllGroups
  功    能：练习全部分组。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 FindMonsterEncounter、Check、Tester。
 ***************************************************************************/
void ExerciseAllGroups() {
  std::set<std::uint32_t> used;
  std::set<std::string_view> tags;
  for (int stage = 1; stage <= 3; ++stage) {
    for (auto pool : {Weak, Strong, Elite}) {
      for (int group = 1; group <= (pool == Elite ? 3 : 4); ++group) {
        const EncounterGroup key{pool, stage, group};
        const auto* encounter = FindMonsterEncounter(key);
        Check(encounter && !encounter->name.empty() &&
                  !encounter->lineup.empty() && !encounter->tag.empty() &&
                  tags.insert(encounter->tag).second,
              "组号缺失或标签重复");
        for (bool duo : {false, true}) {
          std::vector<PlayerSetup> seats{Tester(a)};
          if (duo) seats.push_back(Tester(b));
          Fight f(key, seats);
          const auto ids = ResolveEncounter(key, seats.size()).value();
          const auto opening = f.state.enemies;
          std::set<EntityId> entities;
          for (const auto& player : f.state.players) {
            Check(player.combatant.hp == kHp && player.hand.empty() &&
                      entities.insert(player.combatant.id).second,
                  f.label + "测试席位应满血空手入场");
          }
          for (std::size_t i = 0; i < ids.size(); ++i) {
            const auto& m = Monster(encounter->lineup[i]);
            const auto& def = duo ? m.duo : m.solo;
            const auto& actor = opening[i].combatant;
            Check(ids[i] == def.id && MonsterForDefinition(ids[i]) == &m &&
                      (m.ability == MonsterAbility::BatSwarm ||
                       m.ability == MonsterAbility::InfectionMinion ||
                       actor.maxHp == def.maxHp) &&
                      actor.hp == actor.maxHp &&
                      entities.insert(actor.id).second,
                  f.label + "定义、站位、实体或开战生命错误");
            used.insert(m.code);
          }
          for (unsigned round = 1; round <= 4; ++round) {
            Check(f.state.enemies.size() == opening.size(),
                  f.label + "敌人站位被移除");
            for (std::size_t i = 0; i < opening.size(); ++i) {
              const auto& e = f.Enemy(i);
              Check(e.combatant.id == opening[i].combatant.id,
                    f.label + "实体挪位");
              if (e.combatant.hp == 0) {
                Check(!e.intent, f.label + "离场后仍有意图");
                continue;
              }
              const auto& m = Monster(encounter->lineup[i]);
              // 引爆和逃跑也会令该站位失去意图，离场不一定表示失血至零。
              if (!e.intent && round > 3 &&
                  (m.ability == MonsterAbility::Barrel ||
                   m.ability == MonsterAbility::Steal))
                continue;
              const auto* move =
                  e.intent ? m.FindMove(e.intent->moveId) : nullptr;
              Check(move, f.label + "存活敌人的意图缺失或未登记");
              const bool attack = std::any_of(
                  move->effects.begin(), move->effects.end(),
                  [](const auto& effect) {
                    return std::holds_alternative<DealDamageSpec>(
                        std::get<PrimitiveEffectSpec>(effect).effect);
                  });
              const bool targetsPlayer = std::any_of(
                  move->effects.begin(), move->effects.end(),
                  [](const auto& effect) {
                    return std::get<PrimitiveEffectSpec>(effect).targets ==
                           TargetBinding::IntentTargets;
                  });
              if (duo && attack) {
                Check(e.intent->targets ==
                          std::vector{f.Player(0).id, f.Player(1).id},
                      f.label + "攻击应命中所有存活席位");
              } else if (targetsPlayer) {
                const auto target = f.Player((i + round - 1) % seats.size()).id;
                Check(e.intent->targets == std::vector{target},
                      f.label + "非攻击招式目标错误");
              }
            }
            f.Next();  // 第四轮也实际结算，而非只看第四轮预告。
          }
        }
      }
    }
  }
  Check(tags.size() == 33 && MonsterEncounters().size() == tags.size() &&
            used.size() == Monsters().size(),
        "遭遇数量不符或存在未使用的怪物");
}

/***************************************************************************
  函数名称：Stacks
  功    能：查询指定状态的层数。
  输入参数：actor：发起效果的实体编号；status：状态效果。
  返 回 值：该状态的层数。
  说    明：供怪物相关用例使用。
 ***************************************************************************/
int Stacks(const CombatantView& actor, StatusTypeId status) {
  for (const auto& item : actor.statuses)
    if (item.type == status) return item.stacks;
  return 0;
}

/***************************************************************************
  函数名称：CheckOpeningEffects
  功    能：验证开场效果的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 drill.Next、Check、drill.Enemy。
 ***************************************************************************/
void CheckOpeningEffects() {
  Fight drill({Weak, 1, 2});
  drill.Next();
  Check(drill.Enemy().combatant.block == 30 &&
            Stacks(drill.Enemy().combatant, kBarricadeStatus) == 1,
        "W02 壁垒应保留开场20盾，再叠蓄力10盾");

  const auto bash = CardId(CardPool::Ironclad, 3);
  Fight lions({Elite, 3, 2}, {Tester(a, {{bash}}), Tester(b)});
  lions.Play(0, 0);
  Check(Stacks(lions.Enemy(0).combatant, kArtifactStatus) == 0 &&
            Stacks(lions.Enemy(0).combatant, kVulnerableStatus) == 0 &&
            Stacks(lions.Enemy(1).combatant, kArtifactStatus) == 1,
        "E08 人工制品应分别记账，只抵消被命中者的减益");

  const auto poison = CardId(CardPool::Silent, 114);
  Fight statue({Weak, 2, 3}, {{a, kSilentCharacter, kHp, kHp, {{poison}}, {}}});
  statue.Move(0, 2030);
  statue.PlayCard(0, poison, 0);
  Check(Stacks(statue.Enemy().combatant, kPoisonStatus) == 5 &&
            !Stacks(statue.Enemy().combatant, kPoisonDamagePreviewViewStatus),
        "W07 沉睡石像鬼收下毒层，但不预计毒伤");
  statue.Next();
  Check(statue.Enemy().combatant.block == 8 &&
            Stacks(statue.Enemy().combatant, kMetallicizeStatus) == 8 &&
            statue.Enemy().combatant.hp == 50 &&
            Stacks(statue.Enemy().combatant, kPoisonStatus) == 4,
        "W07 沉睡每次只获得8盾，毒层正常衰减而不造成失血");
  statue.Move(0, 2030);
  statue.Next();  // 守钟人的鸣钟发生在石像鬼当轮已经行动之后。
  Check(!Stacks(statue.Enemy().combatant, kDormantStatus) &&
            !Stacks(statue.Enemy().combatant, kMetallicizeStatus) &&
            Stacks(statue.Enemy().combatant, kStrengthStatus) == 2,
        "W07 鸣钟立即唤醒并给予石像鬼2力");
  statue.Move(0, 2031);
  statue.Next();
  Check(statue.Enemy().combatant.block == 0 &&
            Stacks(statue.Enemy().combatant, kDormantStatus) == 0 &&
            Stacks(statue.Enemy().combatant, kMetallicizeStatus) == 0,
        "W07 苏醒空过后应去除沉睡和金属化，不再给盾");
  statue.Move(0, 2032, {statue.Player().id});
  statue.Next();
  Check(statue.Enemy().combatant.block == 0,
        "W07 苏醒后行动不应继续获得金属化格挡");

  Fight envoy({Weak, 3, 4}, {Tester(a, {{kHammer}})});
  envoy.Play(0, 0);
  Check(envoy.Enemy().combatant.hp == 12, "W12 初始格挡应挡住重锤的前10点伤害");
  envoy.Next();
  Check(envoy.Enemy().combatant.hp == 25 &&
            Stacks(envoy.Enemy().combatant, kRegenerationStatus) == 12,
        "W12 首轮应先增加3层再生，再恢复并减1层");
  envoy.Next();
  Check(envoy.Enemy().combatant.hp == 34 &&
            Stacks(envoy.Enemy().combatant, kRegenerationStatus) == 11,
        "W12 再生应继续按当前层数恢复");
  envoy.Next();
  Check(envoy.Enemy().combatant.hp == 34 &&
            Stacks(envoy.Enemy().combatant, kRegenerationStatus) == 10,
        "W12 再生不能超过最大生命");
}

/***************************************************************************
  函数名称：CheckLiveReactions
  功    能：验证存活反应的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Tester、play、probe.Next。
 ***************************************************************************/
void CheckLiveReactions() {
  const auto play = [](Fight& fight, std::size_t seat, CardDefinitionId id,
                       bool targeted = false) {
    const auto& hand = fight.state.players.at(seat).hand;
    const auto found =
        std::find_if(hand.begin(), hand.end(),
                     [id](const auto& card) { return card.definition == id; });
    Check(found != hand.end(), "缺少实际出牌测试实例");
    fight.Submit(
        seat, PlayCardCommand{
                  found->id,
                  targeted ? std::vector<EntityId>{fight.Enemy().combatant.id}
                           : std::vector<EntityId>{}});
  };
  Fight probe({Strong, 1, 1}, {Tester(a, {{kSkill}, {kSkill}})});
  play(probe, 0, kSkill);
  play(probe, 0, kSkill);
  probe.Next();
  Check(probe.Player().hp == kHp &&
            Stacks(probe.Player(), kVulnerableStatus) == 1,
        "S01 全挡仍应施加易伤");
  probe.Move(0, 1113, {probe.Player().id});
  Fight hit({Strong, 1, 1});
  hit.Next();
  hit.Move(0, 1112, {hit.Player().id});

  Fight mimic({Weak, 2, 2}, {Tester(a, {{kAttack}}), Tester(b, {{kSkill}})});
  play(mimic, 1, kSkill);
  mimic.Move(0, 2024);
  play(mimic, 0, kAttack, true);
  mimic.Move(0, 2024);
  mimic.Next();
  Check(mimic.Enemy().combatant.block == 12,
        "W06 首个实际出牌席位锁定模仿，应真正执行格挡");

  Fight fury({Strong, 3, 1},
             {Tester(a, std::vector<DeckEntry>(
                            3, {CardId(CardPool::Ironclad, 113)}))});
  fury.Next();
  const auto doubleStrike = CardId(CardPool::Ironclad, 113);
  for (int i = 0; i < 3; ++i) play(fury, 0, doubleStrike, true);
  Check(Stacks(fury.Enemy().combatant, kTemporaryStrengthStatus) == 6,
        "S09 实损逐段触发，最多三次");
  const int before = fury.Player().hp;
  fury.Next();
  Check(fury.Player().hp == before - 30 &&
            !Stacks(fury.Enemy().combatant, kTemporaryStrengthStatus),
        "S09 反击应按临时力量结算，再清除");
}

/***************************************************************************
  函数名称：CheckChampion
  功    能：验证冠军的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Tester、champion.Player。
 ***************************************************************************/
void CheckChampion() {
  constexpr auto quick = CardId(CardPool::Colorless, 27);
  Fight champion({Elite, 3, 1}, {Tester(a, {{kHammer, true}, {quick}})});
  const auto target = champion.Player().id;
  const auto boss = champion.Enemy().combatant.id;
  for (int step = 1; step <= 3; ++step) {
    champion.Move(0, 3210 + step, {target});
    const auto floor = 120 - 30 * step;
    champion.PlayCard(0, kHammer, 0);
    Check(champion.AttackLosses(boss) == std::vector{30} &&
              champion.Enemy().combatant.hp == floor &&
              Stacks(champion.Enemy().combatant, kStrengthStatus) == 2 * step,
          "E07 伤害事件不应计入过量伤害，抵达血线的同一段应立即加力");
    champion.Move(0, 3214, {target});
    champion.PlayCard(0, quick, 0);
    Check(champion.AttackLosses(boss) == std::vector{0} &&
              champion.Enemy().combatant.hp == floor && !champion.state.outcome,
          "E07 狂怒执行前的后续攻击不能穿过锁血");
    champion.Next();
    Check(champion.AttackLosses(target) == std::vector(3, 6 + 2 * step) &&
              Stacks(champion.Enemy().combatant, kStrengthStatus) == 2 * step,
          "E07 A4 应只攻击三段，不额外加力，并在执行后解锁");
  }
  champion.Move(0, 3211, {target});
  champion.PlayCard(0, kHammer, 0);
  Check(champion.state.outcome == BattleOutcome::Victory,
        "E07 最后一条血线解锁后应可击杀");

  constexpr auto multi = CardId(CardPool::Ironclad, 113);
  Fight duo({Elite, 3, 1}, {Tester(a, {{kHammer, true}}),
                            Tester(b, {{multi, true}, {quick}})});
  duo.PlayCard(0, kHammer, 0);
  Check(duo.Enemy().combatant.maxHp == 216 && duo.Enemy().combatant.hp == 174 &&
            !Stacks(duo.Enemy().combatant, kStrengthStatus),
        "E07 双人用实际最大生命计算血线");
  duo.PlayCard(1, quick, 0);
  duo.PlayCard(1, multi, 0);
  Check(duo.AttackLosses(duo.Enemy().combatant.id) == std::vector({5, 0}) &&
            duo.Enemy().combatant.hp == 162 &&
            Stacks(duo.Enemy().combatant, kStrengthStatus) == 2,
        "E07 双人共用血线状态，触发段仅计 5 实损，同一张牌的下一段也不能穿过");

  constexpr auto dismantle = CardId(CardPool::Ironclad, 204);
  Fight exact({Elite, 3, 1}, {Tester(a, {{kBlood, true}, {dismantle, true}})});
  exact.PlayCard(0, kBlood, 0);
  Check(exact.Enemy().combatant.hp == 100 &&
            !Stacks(exact.Enemy().combatant, kStrengthStatus),
        "E07 未到血线不得加力或替换");
  exact.PlayCard(0, dismantle, 0);
  exact.Move(0, 3214, {exact.Player().id});
  Check(exact.AttackLosses(exact.Enemy().combatant.id) == std::vector{10} &&
            exact.Enemy().combatant.hp == 90 &&
            Stacks(exact.Enemy().combatant, kStrengthStatus) == 2,
        "E07 恰好打到血线也必须触发锁血");
}

/***************************************************************************
  函数名称：CheckDiscipline
  功    能：验证纪律的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Tester、priest.Player。
 ***************************************************************************/
void CheckDiscipline() {
  constexpr auto chain = CardId(CardPool::Ironclad, 314);
  constexpr auto multi = CardId(CardPool::Ironclad, 113);
  Fight priest({Elite, 3, 3},
               {Tester(a, {{chain}, {multi}, {kAttack}, {kSkill}, {kSkill}})});
  const auto target = priest.Player().id;
  priest.PlayCard(0, chain);
  Check(!Stacks(priest.Enemy().combatant, kStrengthStatus),
        "E09 禁武期间非攻击牌不违规");
  priest.PlayCard(0, multi, 0);
  Check(Stacks(priest.Enemy().combatant, kStrengthStatus) == 4,
        "E09 重放多段攻击应计两次执行，不按攻击段计");
  priest.PlayCard(0, kAttack, 0);
  priest.Move(0, 3231, {target});
  Check(Stacks(priest.Enemy().combatant, kStrengthStatus) == 6,
        "E09 第三次违规应继续叠力，不换意图");
  priest.Next();
  Check(priest.AttackLosses(target) == std::vector{16} &&
            Stacks(priest.Player(), kVulnerableStatus) == 3,
        "E09 禁武应按新力量攻击且仍施加三层易伤");
  priest.PlayCard(0, kSkill);
  priest.PlayCard(0, kSkill);
  priest.Move(0, 3232, {target});
  Check(Stacks(priest.Enemy().combatant, kStrengthStatus) == 10,
        "E09 禁术每张技能叠力且继承上轮累计");
  priest.Next();
  Check(priest.AttackLosses(target) == std::vector({17, 27}) &&
            Stacks(priest.Player(), kFrailStatus) == 1,
        "E09 禁术应保持双段攻击及脆弱");
  priest.PlayCard(0, kSkill);
  priest.PlayCard(0, kAttack, 0);
  priest.Move(0, 3233, {target});
  Check(Stacks(priest.Enemy().combatant, kStrengthStatus) == 10,
        "E09 A3 不限牌型");
  priest.Next();
  priest.Move(0, 3234);
  priest.Next();
  Check(priest.AttackLosses(target).empty() &&
            priest.Enemy().combatant.block == 15 &&
            Stacks(priest.Enemy().combatant, kStrengthStatus) == 14,
        "E09 A4 应只加格挡和永久力量");
  priest.Move(0, 3231, {target});

  constexpr auto autoplay = CardId(CardPool::Ironclad, 233);
  Fight shared({Elite, 3, 3},
               {Tester(a, {{autoplay}, {kAttack}}), Tester(b, {{kAttack}})});
  shared.PlayCard(0, autoplay);
  shared.PlayCard(1, kAttack, 0);
  Check(Stacks(shared.Enemy().combatant, kStrengthStatus) == 2,
        "E09 第一席能力牌不应违规");
  shared.Next();
  Check(Stacks(shared.Enemy().combatant, kStrengthStatus) == 4 &&
            shared.AttackLosses(shared.Player().id) == std::vector{14},
        "E09 自动打出与另一席手动打出应各增加 2 力量");
}

/***************************************************************************
  函数名称：CheckHearing
  功    能：验证听觉的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Tester、hearing.Player、Check。
 ***************************************************************************/
void CheckHearing() {
  constexpr EncounterGroup e01{Elite, 1, 1};
  Fight hearing(e01, {Tester(a, {{kAttack}, {kSkill}, {kSkill}})});
  const auto listenerTarget = hearing.Player().id;
  Check(!Stacks(hearing.Enemy().combatant, kHearingStatus),
        "E01 开场不应自带循声");
  hearing.PlayCard(0, kSkill);
  hearing.PlayCard(0, kAttack, 0);
  hearing.PlayCard(0, kSkill);
  hearing.Move(0, 1211);  // 首轮尚未循声，三次执行不能抢先触发。
  hearing.Next();
  const auto& statuses = hearing.Enemy().combatant.statuses;
  constexpr StatusTypeId hearingAbility{
      kMonsterAbilityStatusBase +
      static_cast<std::uint32_t>(MonsterMechanic::Hearing)};
  const auto effectCount = std::count_if(
      statuses.begin(), statuses.end(),
      [=](const auto& status) { return status.type != hearingAbility; });
  const auto active = std::find_if(
      statuses.begin(), statuses.end(),
      [](const auto& status) { return status.type == kHearingStatus; });
  Check(hearing.AttackLosses(listenerTarget).empty() && effectCount == 1 &&
            active != statuses.end() && active->stacks == 1 &&
            !active->remainingTurns,
        "E01 试探只获得 1 层永久循声，不造成伤害");
  hearing.Move(0, 1212);
  hearing.Next();
  Check(hearing.AttackLosses(listenerTarget).empty() &&
            hearing.Enemy().combatant.block == 5 &&
            Stacks(hearing.Enemy().combatant, kStrengthStatus) == 5 &&
            Stacks(hearing.Enemy().combatant, kHearingStatus) == 1,
        "E01 蓄势获得 5 格挡与 5 力量，保留循声");
  hearing.Move(0, 1213, {listenerTarget});
  hearing.Next();
  Check(hearing.AttackLosses(listenerTarget) == std::vector{25} &&
            Stacks(hearing.Enemy().combatant, kHearingStatus) == 1,
        "E01 普通猛撞是 20 基础伤害，不消耗循声");
  hearing.Move(0, 1211);
  Check(hearing.Enemy().intent->previews.empty(),
        "E01 已循声时，试探不预告重复加层");
  hearing.Next();
  Check(hearing.AttackLosses(listenerTarget).empty() &&
            Stacks(hearing.Enemy().combatant, kHearingStatus) == 1 &&
            std::none_of(hearing.events.begin(), hearing.events.end(),
                         [](const auto& event) {
                           const auto* change =
                               std::get_if<StatusChangedEvent>(&event.data);
                           return change && change->status == kHearingStatus;
                         }),
        "E01 已循声时，试探不重复施加状态");
  hearing.Next();  // 再蓄势一次，累计到 10 力量。
  hearing.Next();
  hearing.Move(0, 1211);
  hearing.PlayCard(0, kSkill);
  hearing.PlayCard(0, kSkill);
  hearing.PlayCard(0, kAttack, 0);
  hearing.Move(0, 1213, {listenerTarget});  // 循声也可替换试探本身。
  hearing.Next();
  Check(hearing.AttackLosses(listenerTarget) == std::vector{20} &&
            !Stacks(hearing.Enemy().combatant, kHearingStatus),
        "E01 特殊猛撞应计入已有力量，且不执行被替换的试探");
  hearing.Move(0, 1211);

  for (const bool allAttacks : {false, true}) {
    for (const std::size_t loud : {0, 1}) {
      const auto quiet = 1 - loud;
      const std::vector<DeckEntry> loudDeck{{kSkill}, {kSkill}, {kAttack}};
      const std::vector<DeckEntry> quietDeck{{kSkill}, {kAttack}, {kAttack}};
      Fight duo(e01,
                {Tester(a, loud == 0 ? loudDeck : quietDeck),
                 Tester(b, loud == 1 ? loudDeck : quietDeck)},
                13, allAttacks);
      const std::vector targets{duo.Player(0).id, duo.Player(1).id};
      duo.Next();
      duo.Move(0, 1212);
      duo.PlayCard(loud, kSkill);
      duo.PlayCard(loud, kSkill);
      duo.PlayCard(quiet, kSkill);
      duo.Move(0, 1212);  // 2 + 1 不触发。
      duo.PlayCard(quiet, kAttack, 0);
      duo.Move(0, 1212);  // 2 + 2 也不触发。
      Check(Stacks(duo.Enemy().combatant, kHearingStatus) == 1,
            "E01 不应提前消耗循声");
      duo.PlayCard(loud, kAttack, 0);
      duo.Move(0, 1213, targets);
      Check(!Stacks(duo.Enemy().combatant, kHearingStatus),
            "E01 触发时立即消耗循声");
      duo.PlayCard(quiet, kAttack, 0);
      duo.Move(0, 1213, targets);
      Check(
          std::none_of(duo.events.begin(), duo.events.end(),
                       [](const auto& event) {
                         return std::holds_alternative<EnemyIntentChangedEvent>(
                             event.data);
                       }),
          "E01 另一席也打出第 3 张牌时，不应再次替换意图");
      duo.Next();
      Check(duo.AttackLosses(targets[loud]) == std::vector{10} &&
                duo.AttackLosses(targets[quiet]) == std::vector{15} &&
                !duo.Enemy().combatant.block &&
                !Stacks(duo.Enemy().combatant, kStrengthStatus),
            "E01 循声猛撞分别结算两席的格挡，且不执行被替换的蓄势");
      duo.Move(0, 1211);
      duo.Next();
      Check(Stacks(duo.Enemy().combatant, kHearingStatus) == 1,
            "E01 下一次试探重新获得循声");
      duo.PlayCard(loud, kSkill);
      duo.PlayCard(loud, kAttack, 0);
      duo.Move(0, 1212);
      duo.Next();
      duo.PlayCard(loud, kSkill);
      duo.Move(0, 1213, targets);  // 同一席上轮 2 张加本轮 1 张不触发。
      duo.PlayCard(loud, kSkill);
      duo.PlayCard(loud, kAttack, 0);
      duo.Move(0, 1213, targets);  // 循声换招仍攻击两席。
      duo.Next();
      duo.Move(0, 1211);
    }
  }

  Fight survivor(e01, {Tester(a, {{kSkill}, {kSkill}, {kSkill}}),
                       Tester(b, {{kBlood}}, 2)});
  const auto alive = survivor.Player(0).id, dead = survivor.Player(1).id;
  survivor.Next();
  for (int i = 0; i < 3; ++i) survivor.PlayCard(0, kSkill);
  survivor.Move(0, 1213, {alive, dead});
  survivor.PlayCard(1, kBlood, 0);
  Check(survivor.Player(1).hp == 0, "E01 测试需要一席在意图替换后退场");
  survivor.Move(0, 1213, {alive});
  survivor.Next();
  Check(survivor.AttackLosses(dead).empty() &&
            survivor.AttackLosses(alive) == std::vector{5},
        "E01 循声扑击只攻击存活席位");

  const auto copy =
      static_cast<PotionDefinitionId>(PotionId::DuplicationPotion);
  const auto block = static_cast<PotionDefinitionId>(PotionId::BlockPotion);
  auto replaySeat = Tester(a, {{kSkill}, {kSkill}, {kAttack}});
  replaySeat.potions = {copy, block};
  replaySeat.potionCapacity = 2;
  Fight replay(e01, {replaySeat});
  const auto replayTarget = replay.Player().id;
  replay.Next();
  replay.Submit(0, UsePotionCommand{copy, {}, 0});
  replay.PlayCard(0, kSkill);  // 一次打出 + 一次重放 = 2。
  replay.Move(0, 1212);
  replay.Submit(0, UsePotionCommand{block, {}, 0});
  replay.Move(0, 1212);  // 药水本身不计。
  const auto& hand = replay.state.players.front().hand;
  const auto attack =
      std::find_if(hand.begin(), hand.end(),
                   [](const auto& card) { return card.definition == kAttack; });
  Check(attack != hand.end(), "E01 缺少用于测试无效目标的攻击牌");
  replay.Submit(0, PlayCardCommand{attack->id, {}}, CommandState::Rejected);
  replay.Move(0, 1212);
  replay.PlayCard(0, kSkill);
  replay.Move(0, 1213, {replayTarget});

  const auto chaos = static_cast<PotionDefinitionId>(PotionId::DistilledChaos);
  auto autoSeat = Tester(b, std::vector<DeckEntry>(8, {kSkill}));
  autoSeat.potions = {chaos};
  autoSeat.potionCapacity = 1;
  Fight automatic(e01, {Tester(a), autoSeat});
  const auto first = automatic.Player(0).id, second = automatic.Player(1).id;
  automatic.Next();
  automatic.Move(0, 1212);
  automatic.Submit(1, UsePotionCommand{chaos, {}, 0});
  automatic.Move(0, 1213, {first, second});
  automatic.Next();
  Check(automatic.AttackLosses(first) == std::vector{20} &&
            automatic.AttackLosses(second) == std::vector{5},
        "E01 药水自动打出的牌应按实际执行计数");
}

/***************************************************************************
  函数名称：CheckChangedCycles
  功    能：验证变化循环的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 crab.Next、Check、crab.AttackLosses。
 ***************************************************************************/
void CheckChangedCycles() {
  Fight crab({Weak, 2, 1});
  for (const auto& hits :
       std::vector<std::vector<int>>{{12}, {16}, {5, 5, 5}, {14}}) {
    crab.Next();
    Check(crab.AttackLosses(crab.Player().id) == hits,
          "W05 连钳应先打 5×3，再永久加力");
  }
  Check(Stacks(crab.Enemy().combatant, kStrengthStatus) == 2,
        "W05 连钳应提高 2 力量");

  constexpr auto multi = CardId(CardPool::Ironclad, 113);
  Fight crystal({Elite, 1, 3},
                {Tester(a, {{kAttack, true}, {multi}, {kHammer}})});
  crystal.PlayCard(0, multi, 0);
  crystal.PlayCard(0, kAttack, 0);
  crystal.Next();
  crystal.PlayCard(0, kHammer, 0);
  crystal.Next();
  Check(crystal.AttackLosses(crystal.Player().id) == std::vector{17},
        "E03 反冲只读蓄能窗口最高的单段实损 9，不受本轮攻击影响");

  constexpr auto anger = CardId(CardPool::Ironclad, 101);
  Fight stone({Weak, 2, 3}, {Tester(a, {{anger, true}})});
  stone.Play(0, 0);
  stone.Move(0, 2030);
  Check(stone.Enemy().combatant.hp == 50 && stone.Enemy().combatant.block == 0,
        "W07 恰好破盾不唤醒");
  Fight woken({Weak, 2, 3}, {Tester(a, {{kAttack, true}})});
  woken.Play(0, 0);
  Check(woken.Enemy().combatant.hp == 49 &&
            !Stacks(woken.Enemy().combatant, kDormantStatus) &&
            !Stacks(woken.Enemy().combatant, kMetallicizeStatus),
        "W07 穿盾 1 点立即清沉睡和金属化");
  woken.Move(0, 2031);
  woken.Next();
  woken.Move(0, 2032, {woken.Player().id});
  woken.Next();
  woken.Move(0, 2033, {woken.Player().id});

  Fight mirrors({Strong, 2, 3});
  mirrors.Next();
  mirrors.Next();
  mirrors.Move(0, 2133, {mirrors.Player().id});
  Check(mirrors.Enemy(1).intent->moveId != 2143,
        "S07 倒影不能抄本轮的重斩预告");
  mirrors.Next();
  mirrors.Move(1, 2143, {mirrors.Player().id});

  Fight bell({Elite, 2, 1});
  const std::vector<std::vector<int>> bellHits{{20}, {12}, {14}, {9, 9, 9}};
  const unsigned bellMoves[]{2211, 2212, 2212, 2213};
  const int energy[]{3, 2, 2, 4, 2, 2, 4};
  for (std::size_t i = 0; i < std::size(energy); ++i) {
    Check(bell.state.players.front().energy == energy[i],
          "E04 钟摆能量循环错误");
    if (i < bellHits.size()) {
      bell.Move(0, bellMoves[i], {bell.Player().id});
      bell.Next();
      Check(bell.AttackLosses(bell.Player().id) == bellHits[i],
            "E04 伤害与逐轮加力顺序错误");
      if (i == 0)
        Check(Stacks(bell.Player(), kWeakStatus) == 2, "E04 敲钟应施加 2 虚弱");
      if (i == 3)
        Check(Stacks(bell.Enemy().combatant, kStrengthStatus) == 6,
              "E04 首循环合计增加 6 力量");
    } else if (i + 1 < std::size(energy)) {
      bell.Next();
    }
  }

  Fight doctor({Elite, 2, 3});
  const auto patient = doctor.Player().id;
  doctor.Next();
  Check(doctor.AttackLosses(patient) == std::vector({1, 1, 1, 7, 5, 5}),
        "E06 医生先攻击再为全队加力，试药鼠当轮受益");
  doctor.Next();
  Check(doctor.AttackLosses(patient) == std::vector({5, 5, 6}) &&
            doctor.Enemy().combatant.block == 20 &&
            Stacks(doctor.Player(), kWeakStatus) == 2 &&
            !Stacks(doctor.Player(), kPoisonStatus),
        "E06 防护与错位抓伤应给 20 盾、2 虚弱且无中毒");
  doctor.Next();
  Check(doctor.AttackLosses(patient) == std::vector({14, 6, 7}) &&
            doctor.Enemy().combatant.block == 10,
        "E06 手术刀应打 12 加先前力量，并获得 10 盾");

  constexpr auto dismantle = CardId(CardPool::Ironclad, 204);
  for (auto [card, bonus] : {std::pair{kAttack, 0}, std::pair{dismantle, 10}}) {
    Fight lions({Elite, 3, 2}, {Tester(a, {{card, true}})});
    lions.Play(0, 1);
    Check(lions.Enemy(0).intent->previews.front().amount == 14 + bonus &&
              !Stacks(lions.Enemy(0).combatant, kStrengthStatus),
          "E08 生命差 9/10 边界与即时预告错误");
    lions.Next();
    Check(lions.AttackLosses(lions.Player().id) == std::vector({14 + bonus, 7}),
          "E08 差值加成只给高血狮子的基础伤害");
    lions.Play(0, 0);
    Check(lions.Enemy(0).intent->previews.front().amount == 7,
          "E08 生命差消失后应实时取消加成");
  }
  for (std::size_t fallen : {0u, 1u}) {
    Fight lions({Elite, 3, 2}, {Tester(a, {{kHammer}, {kHammer}})});
    lions.PlayCard(0, kHammer, fallen);
    lions.Next();
    lions.PlayCard(0, kHammer, fallen);
    const auto survivor = 1 - fallen;
    const int expected = fallen == 0 ? 24 : 17;
    Check(
        !lions.Enemy(fallen).combatant.hp && !lions.Enemy(fallen).intent &&
            lions.Enemy(survivor).intent->previews.front().amount == expected &&
            !Stacks(lions.Enemy(survivor).combatant, kStrengthStatus),
        "E08 任一同伴死亡后，幸存狮应立即保留一份基础伤害加成而非获得力量");
    lions.Next();
    Check(lions.AttackLosses(lions.Player().id) == std::vector{expected} &&
              lions.Enemy(survivor).intent->previews.front().amount ==
                  (fallen == 0 ? 17 : 24),
          "E08 失衡在实战中只结算一次，并延续到幸存者的另一招");
  }
}

/***************************************************************************
  函数名称：CheckReflectionProjection
  功    能：验证反射投影的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Tester、Check、Stacks。
 ***************************************************************************/
void CheckReflectionProjection() {
  Fight f({Strong, 2, 3}, {Tester(a, {{kHammer, true}})});
  Check(Stacks(f.Enemy(1).combatant, kMinionViewStatus) == 1 &&
            !Stacks(f.Enemy(0).combatant, kMinionViewStatus),
        "S07 只有存活倒影应显示爪牙状态");
  f.Play(0, 0);
  Check(f.Enemy(0).combatant.hp == 58 && f.Enemy(1).combatant.hp == 56 &&
            f.AttackLosses(f.Enemy(0).combatant.id) == std::vector{32} &&
            f.AttackLosses(f.Enemy(1).combatant.id).empty(),
        "S07 42 点攻击应按 32/10 分伤，倒影不是第二次攻击");
  for (int round = 1; round < 8 && !f.state.outcome; ++round) {
    f.Next();
    f.Play(0, 0);
  }
  const auto& mirror = f.Enemy(1);
  Check(f.state.outcome == BattleOutcome::Victory && !mirror.combatant.hp &&
            !mirror.intent &&
            Stacks(mirror.combatant, kEscapedViewStatus) == 1 &&
            !Stacks(mirror.combatant, kMinionViewStatus),
        "S07 倒影退场后只显示逃离，不应保留爪牙状态或意图");
}

/***************************************************************************
  函数名称：CheckRatHealth
  功    能：验证老鼠生命的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Tester、Check、solo.Enemy。
 ***************************************************************************/
void CheckRatHealth() {
  constexpr EncounterGroup key{Elite, 2, 3};
  std::set<int> possible[2];
  bool differing = false;
  for (std::uint64_t seed = 0; seed < 32; ++seed) {
    Fight solo(key, {Tester(a)}, seed);
    Fight duo(key, {Tester(a), Tester(b)}, seed);
    Check(solo.Enemy(0).combatant.maxHp == 150 &&
              duo.Enemy(0).combatant.maxHp == 270,
          "E06 医生的生命不变");
    for (std::size_t i = 1; i <= 2; ++i) {
      const auto& rat = solo.Enemy(i).combatant;
      const auto& coop = duo.Enemy(i).combatant;
      Check(rat.hp == rat.maxHp && rat.maxHp >= 21 && rat.maxHp <= 23 &&
                coop.hp == coop.maxHp && coop.maxHp == (9 * rat.maxHp + 4) / 5,
            "E06 试药鼠单人生命应为21～23，双人沿用生命倍率");
      possible[i - 1].insert(rat.maxHp);
    }
    differing |= solo.Enemy(1).combatant.maxHp != solo.Enemy(2).combatant.maxHp;
  }
  Check(differing && possible[0].size() == 3 && possible[1].size() == 3,
        "E06 两只试药鼠按站位分别抽取三种生命");
  constexpr std::uint64_t seed = 13;
  Fight rats(key, {Tester(a)}, seed);
  const auto before = rats.state.enemies;
  rats.core.abort(BattleId{1}, BattleStopReason::RoomAborted);
  const auto retry = rats.core.start(
      {BattleId{2}, seed, {Tester(a)}, ResolveEncounter(key, 1).value()});
  Check(retry.update.frame && !retry.error && !retry.update.stopped &&
            retry.update.frame->snapshot.enemies[1].combatant.maxHp ==
                before[1].combatant.maxHp &&
            retry.update.frame->snapshot.enemies[2].combatant.maxHp ==
                before[2].combatant.maxHp,
        "E06 同种子重开不应重抽试药鼠生命");
}

/***************************************************************************
  函数名称：CheckBats
  功    能：验证蝙蝠的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Tester、solo.Enemy、Check。
 ***************************************************************************/
void CheckBats() {
  constexpr EncounterGroup key{Weak, 1, 4};
  std::set<int> possible[3];
  bool seenSame = false, seenDifferent = false;
  for (std::uint64_t seed = 0; seed < 32; ++seed) {
    Fight solo(key, {Tester(a)}, seed);
    Fight duo(key, {Tester(a), Tester(b)}, seed);
    std::set<int> thisFight;
    for (std::size_t i = 0; i < 3; ++i) {
      const int hp = solo.Enemy(i).combatant.maxHp;
      Check(hp >= 13 && hp <= 15 && solo.Enemy(i).combatant.hp == hp &&
                duo.Enemy(i).combatant.hp == duo.Enemy(i).combatant.maxHp &&
                duo.Enemy(i).combatant.maxHp == (9 * hp + 4) / 5,
            "W04 双人先抽单人生命再换算");
      possible[i].insert(hp);
      thisFight.insert(hp);
    }
    seenSame |= thisFight.size() < 3;
    seenDifferent |= thisFight.size() > 1;
  }
  Check(seenSame && seenDifferent && possible[0].size() == 3 &&
            possible[1].size() == 3 && possible[2].size() == 3,
        "W04 每个站位可取三种生命，既可相同也可不同");
  Fight bats(key);
  const auto beforeRetry = bats.state.enemies;
  const auto ended =
      bats.core.abort(BattleId{1}, BattleStopReason::RoomAborted);
  Check(ended.stopped == BattleStopReason::RoomAborted, "W04 测试未退出原战斗");
  const auto retry = bats.core.start(
      {BattleId{2}, 13, {Tester(a)}, ResolveEncounter(key, 1).value()});
  Check(!retry.error && retry.update.frame && !retry.update.stopped,
        "W04 未能以同种子重开");
  bats.state = retry.update.frame->snapshot;
  for (std::size_t i = 0; i < 3; ++i) {
    Check(bats.Enemy(i).combatant.hp == beforeRetry[i].combatant.hp &&
              bats.Enemy(i).intent->moveId == beforeRetry[i].intent->moveId,
          "W04 同种子重开不应重抽生命或改变错位意图");
  }
  const unsigned rotation[][3] = {
      {1051, 1052, 1053}, {1052, 1053, 1051}, {1053, 1051, 1052}};
  const int losses[] = {8, 11, 12};
  for (unsigned round = 0; round < 3; ++round) {
    for (std::size_t i = 0; i < 3; ++i) {
      const auto move = rotation[round][i];
      if (move == 1053)
        bats.Move(i, move);
      else
        bats.Move(i, move, {bats.Player().id});
    }
    const int hp = bats.Player().hp;
    bats.Next();
    const auto& flying = bats.Enemy(2 - round).combatant;
    Check(hp - bats.Player().hp == losses[round] && flying.block == 6 &&
              Stacks(flying, kStrengthStatus) == 1,
          "W04 飞离加力、逐段伤害或错位轮转错误");
  }

  Fight survivors({Weak, 1, 4}, {Tester(a, {{kHammer}})});
  const auto left = survivors.Enemy(1).combatant.id;
  const auto right = survivors.Enemy(2).combatant.id;
  const auto target = survivors.Player().id;
  survivors.Play(0, 0);
  Check(!survivors.Enemy().intent && !survivors.Enemy().combatant.hp,
        "W04 第一只蝙蝠未死亡");
  survivors.Move(1, 1052, {target});
  survivors.Move(2, 1053);
  survivors.Next();
  survivors.Move(1, 1053);
  survivors.Move(2, 1051, {target});
  Check(survivors.Player().hp == kHp - 5, "W04 已死蝙蝠仍在行动");
  survivors.Next();
  survivors.Move(1, 1051, {target});
  survivors.Move(2, 1052, {target});
  Check(survivors.Enemy(1).combatant.id == left &&
            survivors.Enemy(2).combatant.id == right &&
            survivors.Player().hp == kHp - 5 - 6,
        "W04 同种实体死亡后重排站位或串用力量");
}

/***************************************************************************
  函数名称：CheckBeetles
  功    能：验证甲虫的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Tester、duo.Player、Check。
 ***************************************************************************/
void CheckBeetles() {
  constexpr EncounterGroup pair{Weak, 1, 3};
  Fight duo(pair, {Tester(a), Tester(b)});
  const auto first = duo.Player().id, second = duo.Player(1).id;
  Check(!duo.Enemy(1).combatant.block, "W03 酸囊虫没有初始格挡");
  duo.Move(0, 1031, {first, second});
  duo.Move(1, 1041, {second});
  duo.Next();
  Check(duo.Player().hp == kHp - 6 && duo.Player(1).hp == kHp - 6 &&
            !Stacks(duo.Player(), kFrailStatus) &&
            !Stacks(duo.Player(), kWeakStatus) &&
            Stacks(duo.Player(1), kFrailStatus) == 1 &&
            !Stacks(duo.Player(1), kWeakStatus),
        "W03 钳击应打两席，纯酸液减益只选一席");
  duo.Move(0, 1032, {first, second});
  duo.Move(1, 1042, {first, second});
  duo.Next();
  Check(duo.Player().hp == kHp - 18 && duo.Player(1).hp == kHp - 18,
        "W03 重击和喷射应各命中两席");
  duo.Move(0, 1033);
  duo.Move(1, 1043, {first, second});
  duo.Next();
  Check(duo.Enemy().combatant.block == 8 && duo.Player().hp == kHp - 23 &&
            duo.Player(1).hp == kHp - 23,
        "W03 缩壳或啃咬错误");

  Fight kill(pair, {Tester(a, {{kHammer}, {kHammer}})});
  kill.Play(0, 1);
  Check(!kill.Enemy(1).combatant.hp && !kill.Enemy(1).intent &&
            !kill.state.outcome,
        "W03 非末敌死亡后仍有意图或提前获胜");
  kill.Move(0, 1031, {kill.Player().id});
  kill.Next();
  Check(kill.Player().hp == kHp - 6 && !Stacks(kill.Player(), kFrailStatus) &&
            !Stacks(kill.Player(), kWeakStatus),
        "W03 已死酸囊虫仍施加减益");
  kill.Play(0, 0);
  Check(kill.state.outcome == BattleOutcome::Victory,
        "W03 最后一名敌人死亡未获胜");

  // 三次未升级的带毒刺击打 18，留下的 9 毒足够在行动前击杀锹甲虫。
  PlayerSetup silent{a,
                     kSilentCharacter,
                     kHp,
                     kHp,
                     std::vector<DeckEntry>(3, {CardId(CardPool::Silent, 105)}),
                     {}};
  Fight poison(pair, {silent});
  poison.Next();
  for (int i = 0; i < 3; ++i) poison.Play(0, 0);
  const auto& beetle = poison.Enemy().combatant;
  Check(beetle.hp > 0 && beetle.hp <= Stacks(beetle, kPoisonStatus),
        "W03 未形成行动前致死毒伤");
  poison.Move(0, 1032, {poison.Player().id});
  const int hp = poison.Player().hp;
  poison.Next();
  Check(!poison.Enemy().combatant.hp && !poison.Enemy().intent &&
            poison.Player().hp == hp - 3,
        "W03 毒杀后不应重击，后位酸囊虫仍应喷射");
  poison.Move(1, 1043, {poison.Player().id});
}

/***************************************************************************
  函数名称：CheckRetarget
  功    能：验证重新选目标的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Tester、f.Player、f.Move。
 ***************************************************************************/
void CheckRetarget() {
  // 第二席被首轮攻击打倒，之后的晶体反冲只能命中第一席。
  Fight f({Elite, 1, 3}, {Tester(a), Tester(b, {}, 2)});
  const auto first = f.Player().id, second = f.Player(1).id;
  f.Move(0, 1251, {first, second});
  f.Next();
  f.Move(0, 1252, {first});
  Check(!f.Player(1).hp && f.Enemy().combatant.maxHp == 144,
        "E03 目标退场或双人生命锁定错误");
  f.Next();
  Check(f.Player().hp == kHp - 10 - 8, "E03 退场重选未实际命中存活席位");
  f.Move(0, 1253, {first});
}

// 仅在声明了范围的决策中允许恰好一次抽取。固定招及同轮重选不应碰随机流。
/***************************************************************************
  类型名称：Roll
  功    能：保存随机抽取相关的绑定。
  说    明：继承 DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct Roll final : DecisionRandom {
  std::uint32_t bound, value;
  /***************************************************************************
    函数名称：Roll
    功    能：初始化 Roll 对象，接收数量、索引。
    输入参数：count：本次处理的数量，默认为 0；index：目标索引，默认为 0。
    返 回 值：无。
    说    明：由 Roll 提供，使用当前实例的状态。
   ***************************************************************************/
  Roll(std::uint32_t count = 0, std::uint32_t index = 0)
      : bound(count), value(index) {}
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：以 value 为依据。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Check(count == bound && value < count, "随机范围错误或重复抽取");
    bound = 0;
    return value;
  }
};

// 按真实编组构造只读视图。只传入已知结算事实，不从玩家剩余生命或核心接入程度推断。
/***************************************************************************
  类型名称：Decision
  功    能：保存决策相关的视图、事实。
  说    明：通过 Refresh、Next、Plan 提供相关操作。
 ***************************************************************************/
struct Decision {
  const MonsterInfo& monster;
  EnemyDecisionView view{};
  MonsterFacts facts{};

  /***************************************************************************
    函数名称：Decision
    功    能：初始化 Decision 对象，接收键、槽位、轮次。
    输入参数：key：查找条目使用的键；slot：目标槽位的索引，默认为 0；round：当前轮次，默认为 1；
              duo：是否双人，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 FindMonsterEncounter、Monster。
   ***************************************************************************/
  Decision(EncounterGroup key, std::size_t slot = 0, unsigned round = 1,
           bool duo = false)
      : monster(Monster(FindMonsterEncounter(key)->lineup.at(slot))) {
    view.round = round;
    view.reason = DecisionReason::RoundPlanning;
    view.players = {{EntityId{70}, kHp, kHp, 0, {}}};
    if (duo) view.players.push_back({EntityId{20}, kHp, kHp, 0, {}});
    for (auto code : FindMonsterEncounter(key)->lineup) {
      const auto& member = Monster(code);
      const int hp = (duo ? member.duo : member.solo).maxHp;
      view.enemies.push_back(
          {EntityId{100 + view.enemies.size()}, hp, hp, 0, {}});
    }
    view.actor = view.enemies.at(slot).id;
  }

  /***************************************************************************
    函数名称：Refresh
    功    能：刷新测试对象的状态。
    输入参数：id：待定位的数值；reason：触发处理的原因，
              默认为 DecisionReason::BoardChanged。
    返 回 值：无。
    说    明：由 Decision 提供，使用当前实例的状态。
   ***************************************************************************/
  void Refresh(unsigned id,
               DecisionReason reason = DecisionReason::BoardChanged) {
    view.reason = reason;
    view.previous = EnemyIntent{id, {}, {}};
  }
  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：id：待定位的数值。
    返 回 值：无。
    说    明：处理过程中调用 Refresh。
   ***************************************************************************/
  void Next(unsigned id) {
    ++view.round;
    Refresh(id, DecisionReason::RoundPlanning);
    facts = {};
  }
  /***************************************************************************
    函数名称：Plan
    功    能：获取计划信息。
    输入参数：random：用于候选抽取的随机源，默认为 {}。
    返 回 值：敌人的行动计划及目标。
    说    明：以 plan 为依据。
   ***************************************************************************/
  EnemyPlan Plan(Roll random = {}) const {
    auto plan = monster.Decide(view, random, facts);
    Check(!random.bound, "应抽取随机招式但没有抽取");
    return plan;
  }
  /***************************************************************************
    函数名称：Expect
    功    能：预期。
    输入参数：id：待定位的数值；attacks：攻击，默认为 {}；block：格挡值，默认为 0；strength：力量，
              默认为 0。
    返 回 值：无。
    说    明：处理过程中调用 Plan、Check。
   ***************************************************************************/
  void Expect(unsigned id, std::vector<int> attacks = {}, int block = 0,
              int strength = 0) const {
    const auto plan = Plan();
    std::vector<int> hits;
    int guard = 0, power = 0;
    for (const auto& effect : plan.effects) {
      const auto& spec = std::get<PrimitiveEffectSpec>(effect);
      if (const auto* hit = std::get_if<DealDamageSpec>(&spec.effect))
        hits.push_back(hit->amount);
      if (const auto* shield = std::get_if<GainBlockSpec>(&spec.effect))
        guard += shield->amount;
      if (const auto* status = std::get_if<ApplyStatusSpec>(&spec.effect)) {
        if (status->status == kStrengthStatus &&
            spec.targets == TargetBinding::Actor)
          power += status->stacks;
      }
    }
    Check(plan.moveId == id && hits == attacks && guard == block &&
              power == strength,
          std::string(monster.name) + " 第 " + std::to_string(view.round) +
              " 轮应选 " + std::to_string(id) + "，实际 " +
              std::to_string(plan.moveId) + " 或逐段效果错误");
  }
};

/***************************************************************************
  函数名称：CheckSwordAndMirror
  功    能：验证剑与镜像的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 sword.Plan、Check、sword.Next。
 ***************************************************************************/
void CheckSwordAndMirror() {
  constexpr EncounterGroup key{Strong, 2, 3};
  const unsigned expected[] = {2131, 2131, 2132, 2132, 2134};
  for (unsigned i = 0; i < 5; ++i) {
    Decision sword(key, 0, 1, true);
    const auto plan = sword.Plan({5, i});
    Check(plan.moveId == expected[i],
          "S07 横斩、二连斩、剑阵的 40/40/20 边界错误");
    if (i == 4) continue;
    const auto first = sword.view.players[0].id,
               second = sword.view.players[1].id;
    Check(!plan.preferredTargets.empty() &&
              plan.preferredTargets.front() == first,
          "S07 首席目标错误");
    sword.view.previous = EnemyIntent{plan.moveId, {first}, {}};
    sword.view.players[0].hp = 0;
    for (auto reason :
         {DecisionReason::BoardChanged, DecisionReason::BeforeAction}) {
      sword.view.reason = reason;
      const auto again = sword.Plan();
      Check(again.moveId == plan.moveId &&
                again.preferredTargets == std::vector<EntityId>{second},
            "S07 退场重选应保留原招并更换目标");
    }
  }
  Decision sword(key);
  sword.Next(2134);
  Check(sword.Plan({2, 0}).moveId == 2131 && sword.Plan({2, 1}).moveId == 2132,
        "S07 剑阵后应等概率二选一");
  sword.Next(2132);
  sword.Expect(2133, {16});
  sword.view.round = 6;
  sword.Refresh(2134, DecisionReason::RoundPlanning);
  sword.Expect(2133, {16});

  Decision mirror(key, 1);
  mirror.Expect(2140, {}, 8);
  mirror.Next(2140);
  mirror.facts.leaderMove = 2132;
  mirror.Expect(2142, {3, 3});
  mirror.Next(2142);
  mirror.facts.leaderMove = 2134;
  mirror.Expect(2144, {}, 4, 1);
  mirror.Next(2144);
  mirror.facts.leaderMove = 2133;
  mirror.Expect(2143, {10});
  mirror.Refresh(2143, DecisionReason::BeforeAction);
  mirror.facts.leaderMove = 2131;
  mirror.Expect(2143, {10});  // 同轮重选不应改写已确定的复制招式。
}

/***************************************************************************
  函数名称：CheckFacts
  功    能：验证事实的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 drill.Expect、drill.Refresh、drill.Next。
 ***************************************************************************/
void CheckFacts() {
  Decision drill({Weak, 1, 2}, 0, 2);
  drill.view.enemies[0].block = 1;
  drill.Expect(1022, {8});
  drill.Refresh(1022);
  drill.view.enemies[0].block = 0;
  drill.Expect(1023, {14});
  drill.Next(1023);
  drill.Expect(1024, {3, 3});

  Decision probe({Strong, 1, 1});
  probe.Next(1111);
  probe.view.players[0].statuses.push_back({kVulnerableStatus, 1, 1});
  probe.facts.previousHit = true;
  probe.Expect(1112, {12});
  probe.facts.previousHit = false;
  probe.Expect(1113, {5}, 6);
  probe.Next(1113);
  probe.Expect(1111, {7});

  Decision hearing({Elite, 1, 1}, 0, 2);
  hearing.Refresh(1212);
  hearing.Expect(1212, {}, 5, 5);
  hearing.facts.heardThirdCard = true;
  hearing.Expect(1213, {20});
  Check(hearing.Plan().targetPolicy == EnemyTargetPolicy::AllLiving,
        "E01 循声 A3 应独立选择全体存活目标");
  hearing.Next(1213);
  hearing.view.lastExecutedMove = 1213;
  hearing.Expect(1211);
  hearing.Next(1211);
  hearing.view.lastExecutedMove = 1211;
  hearing.Expect(1212, {}, 5, 5);
  hearing.Next(1212);
  hearing.view.lastExecutedMove = 1212;
  hearing.Expect(1213, {20});
  Check(hearing.Plan().targetPolicy == EnemyTargetPolicy::Fixed,
        "E01 普通 A3 应保留通常的目标策略");

  Decision crystal({Elite, 1, 3}, 0, 2);
  crystal.facts.reflectedLoss = 0;
  crystal.Expect(1252, {8});
  crystal.facts.reflectedLoss = 9;
  crystal.Expect(1252, {17});
  crystal.facts.reflectedLoss = 20;
  crystal.Expect(1252, {23});
  crystal.Next(1252);
  crystal.Expect(1253, {6, 6, 6}, 0, 2);

  Decision imitate({Weak, 2, 2});
  imitate.Expect(2021, {10});
  imitate.Refresh(2021);
  imitate.facts.played = {kAttack, kSkill};
  imitate.Expect(2023, {5, 5});
  imitate.facts.played = {kSkill, kPower};
  imitate.Expect(2024, {}, 12);
  imitate.facts.played = {kPower, kAttack};
  imitate.Expect(2025, {}, 0, 3);
  imitate.facts.played = {CardId(CardPool::Special, 5), kAttack};
  imitate.Expect(2021, {10});
  imitate.Next(2021);
  imitate.facts.played = {kSkill};
  imitate.Expect(2022, {16});

  Decision bash({Strong, 2, 1}, 0, 2);
  for (int shield : {16, 5, 0}) {
    bash.view.enemies[0].block = shield;
    bash.Expect(2112, {8 + shield});
  }

  Decision rage({Weak, 3, 2});
  rage.Refresh(3021);
  rage.view.enemies[0].hp = 42;
  rage.Expect(3021, {12}, 6);
  rage.view.enemies[0].hp = 41;
  rage.Expect(3024, {5, 5, 5}, 0, 1);
  rage.view.enemies[0].hp = 82;
  rage.facts.enraged = true;
  rage.Expect(3024, {5, 5, 5}, 0, 1);
  rage.Next(3024);
  rage.Expect(3024, {5, 5, 5}, 0, 1);

  Decision judge({Strong, 3, 2}, 0, 2);
  judge.view.enemies[0].statuses.push_back({kArtifactStatus, 1, std::nullopt});
  judge.Expect(3124, {28});
  judge.Refresh(3124);
  judge.view.enemies[0].statuses.clear();
  judge.Expect(3122, {18});

  Decision champion({Elite, 3, 1});
  champion.Refresh(3211);
  champion.view.enemies[0].hp = 90;
  champion.facts.crossedThreshold = true;
  champion.Expect(3214, {6, 6, 6});
  champion.Next(3214);
  champion.Expect(3212, {10, 10});

  Decision lions({Elite, 3, 2});
  lions.view.enemies[1].hp = 45;
  lions.Expect(3221, {14});
  lions.view.enemies[1].hp = 44;
  lions.view.enemies[1].block = 20;
  lions.Expect(3221, {24});
  lions.view.actor = lions.view.enemies[1].id;
  lions.Expect(3222, {7}, 8);
  lions.view.enemies[0].hp = 34;
  lions.Expect(3222, {17}, 8);
  lions.view.enemies[0].hp = 0;
  lions.Expect(3222, {17}, 8);  // 差值和孤存不叠加。
  lions.view.enemies[1].hp = 1;
  lions.Expect(3222, {17}, 8);  // 同伴死亡后不再要求 10 点差值。

  Decision priest({Elite, 3, 3});
  priest.Expect(3231, {10});
  priest.Next(3231);
  priest.Expect(3232, {8, 8});
  priest.Next(3232);
  priest.Expect(3233, {7, 7, 7});
  priest.Next(3233);
  priest.Expect(3234, {}, 15, 4);
}

/***************************************************************************
  函数名称：CheckCompanions
  功    能：验证同伴的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 supply.Expect、supply.Refresh、supply.Next。
 ***************************************************************************/
void CheckCompanions() {
  Decision supply({Strong, 1, 3}, 1, 2);
  supply.Expect(1142, {4});
  supply.Refresh(1142);
  supply.view.enemies[0].hp = 0;
  supply.Expect(1144, {}, 0, 3);
  supply.Refresh(1144, DecisionReason::BeforeAction);
  supply.Expect(1144, {}, 0, 3);
  supply.Next(1144);
  supply.Expect(1145, {4}, 5);
  supply.Next(1145);
  supply.Expect(1146, {3, 3, 3});
  supply.Next(1146);
  supply.Expect(1147, {10});
  supply.Next(1147);
  supply.Expect(1145, {4}, 5);

  // 核心可在出牌后或下一次规划时调用策略。以加压实际结算为起点检查整套 C 循环。
  Fight alone({Strong, 1, 3}, {Tester(a, {{kHammer, true}})});
  alone.Play(0, 0);
  Check(!alone.Enemy().combatant.hp && !alone.Enemy().intent,
        "S03 重锤+ 未击杀风镐工");
  alone.Next();
  if (!Stacks(alone.Enemy(1).combatant, kStrengthStatus)) {
    alone.Move(1, 1144);
    alone.Next();
  }
  const auto target = alone.Player().id;
  Check(Stacks(alone.Enemy(1).combatant, kStrengthStatus) == 3 &&
            alone.Player().hp == kHp,
        "S03 加压未获得 3 力量或插入额外行动");
  alone.Move(1, 1145, {target});
  alone.Next();
  Check(alone.Player().hp == kHp - 7 && alone.Enemy(1).combatant.block == 5,
        "S03 防卫结算错误");
  alone.Move(1, 1146, {target});
  alone.Next();
  Check(alone.Player().hp == kHp - 7 - 18, "S03 高压喷射未逐段应用力量");
  alone.Move(1, 1147, {target});
  alone.Next();
  Check(alone.Player().hp == kHp - 7 - 18 - 13 &&
            Stacks(alone.Player(), kWeakStatus) == 1,
        "S03 扳手重击伤害或虚弱错误");
  alone.Move(1, 1145, {target});

  Decision miner({Strong, 1, 4});
  miner.Next(1151);
  miner.facts.skipped = true;
  miner.Expect(1151, {7});
  miner.Next(1151);
  miner.Expect(1152, {}, 15);

  Decision ghoul({Elite, 1, 2}, 0, 3);
  ghoul.facts.firstRound = 3;
  ghoul.Expect(1221, {9});
  ghoul.view.round = 4;
  ghoul.Expect(1222, {4, 4});

  Decision statue({Weak, 2, 3});
  statue.view.enemies[0].statuses = {{kDormantStatus, 1, std::nullopt},
                                     {kMetallicizeStatus, 8, std::nullopt}};
  statue.facts.awakened = false;
  statue.Expect(2030, {}, 8);
  statue.Refresh(2030);
  statue.facts.awakened = true;
  statue.Expect(2031);
  statue.Next(2031);
  statue.Expect(2032, {8});
  statue.Next(2032);
  statue.Expect(2033, {4, 4});
  statue.Next(2033);
  statue.Expect(2034, {}, 8, 2);
  statue.Next(2034);
  statue.Expect(2032, {8});
  Decision bell({Weak, 2, 3}, 1);
  bell.Expect(2041, {9});
  bell.Next(2041);
  bell.Expect(2042);
  bell.Refresh(2042);
  bell.view.enemies[0].hp = 0;
  bell.Expect(2043, {12});
  bell.Next(2043);
  bell.Expect(2044, {7}, 8);
  bell.Next(2044);
  bell.Expect(2043, {12});

  Decision thief({Weak, 2, 4}, 0, 3);
  thief.Expect(2053);
  Decision rat({Weak, 2, 4}, 2);
  rat.Expect(2063);
  rat.Refresh(2063);
  rat.view.enemies[0].hp = 0;
  rat.Expect(2064, {}, 0, 2);
  rat.Next(2064);
  rat.Expect(2062, {7});
  rat.view.actor = rat.view.enemies[1].id;
  rat.Expect(2064, {}, 0, 2);

  Decision escort({Weak, 3, 4}, 1);
  escort.Expect(3062);
  escort.view.enemies[0].hp = 0;
  escort.Expect(3062, {}, 8);
  escort.view.actor = escort.view.enemies[2].id;
  escort.Expect(3061, {7}, 4);

  Decision trainer({Strong, 3, 3}, 0, 3);
  trainer.Expect(3133, {}, 10);
  trainer.Refresh(3133);
  trainer.view.enemies[1].hp = 0;
  trainer.Expect(3134, {}, 10, 3);
}

/***************************************************************************
  函数名称：CheckRooms
  功    能：验证房间的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 GenerateStageMap、Check、CurrentEnemies。
 ***************************************************************************/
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
          Check(rooms.Enter(id).has_value() &&
                    CurrentEnemies(rooms, 2) == lineup &&
                    rooms.NormalBattles() == battles,
                "重载时不应重抽遭遇");
          if (room.encounter) {
            seen.insert(room.encounter->pool);
            eventFight |= map.nodes[id].type == RoomType::Event;
            Check(lineup && lineup == ResolveEncounter(*room.encounter, 2),
                  "地图组号与阵容不符");
          } else if (room.type == RoomType::Boss) {
            for (const auto players : {1, 2}) {
              const auto bossLineup = CurrentEnemies(rooms, players);
              Check(bossLineup &&
                        *bossLineup == BossLineup(*map.boss, players) &&
                        !bossLineup->empty() &&
                        bossLineup->front() ==
                            BossDefinition(*map.boss, players)->id,
                    "地图 Boss 身份、随从站位或按人数解析的阵容错误");
            }
            Check(!CurrentEnemies(rooms, 0) && !CurrentEnemies(rooms, 3),
                  "地图 Boss 接受了非法人数");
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
    Check(final.Enter(start) && !CurrentEnemies(final, 1),
          "最终图准备房不能提前开战");
    const auto room = final.Enter(3);
    Check(room && room->type == RoomType::Dragon && !room->encounter &&
              !final.Map().boss && !CurrentEnemies(final, 0) &&
              !CurrentEnemies(final, 3),
          "巨龙分池或人数校验错误");
    for (auto players : {1, 2}) {
      const auto* dragon = DragonDefinition(players);
      const auto lineup = CurrentEnemies(final, players);
      Check(dragon && lineup && *lineup == EnemyLineup{dragon->id} &&
                !MonsterForDefinition(dragon->id) && final.Enter(3) &&
                CurrentEnemies(final, players) == lineup &&
                !final.NormalBattles(),
            "最终节点应按人数选择唯一巨龙，重载不重新抽取");
    }
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行怪物相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckCatalog();
    ExerciseAllGroups();
    CheckOpeningEffects();
    CheckLiveReactions();
    CheckChampion();
    CheckDiscipline();
    CheckHearing();
    CheckChangedCycles();
    CheckReflectionProjection();
    CheckBats();
    CheckRatHealth();
    CheckBeetles();
    CheckRetarget();
    CheckSwordAndMirror();
    CheckFacts();
    CheckCompanions();
    CheckRooms();
    std::cout << "[PASS] 怪物登记、33 组单双人四轮实战、条件决策及地图接入\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
