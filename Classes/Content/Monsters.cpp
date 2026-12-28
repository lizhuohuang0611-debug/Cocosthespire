/***************************************************************************
  文件名称：Monsters.cpp
  功    能：实现组织怪物定义、行动选择与战斗阵容。
  调用关系：BattleFacadeAdapter、AdventureContent、BattleContent 引用本文件的实现，
            主要使用 CardCatalog、Dragon、EnemyEffects 中的声明。
  说    明：对应 Monsters.h 的接口，文件内辅助逻辑服务于组织怪物定义、行动选择与战斗阵容。
 ***************************************************************************/
#include "Content/Monsters.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

#include "Content/CardCatalog.h"
#include "Content/Dragon.h"
#include "Content/EnemyEffects.h"

namespace cts::content {
namespace {
using namespace cts::battle;
/***************************************************************************
  类型名称：Ability
  功    能：为能力定义类型别名。
  说    明：对应 MonsterAbility，用于游戏内容中的能力。
 ***************************************************************************/
using Ability = MonsterAbility;

// 重复定义均在组末连续排列。按开战站位而非存活者序号取循环，不能因同伴死亡而挪位。
/***************************************************************************
  函数名称：Rotation
  功    能：确定怪物当前应使用的轮换招式。
  输入参数：monster：怪物；view：待补充的公开视图；slot：目标槽位的索引。
  返 回 值：轮换。
  说    明：用于游戏内容中的组织怪物定义、行动选择与战斗阵容。
 ***************************************************************************/
unsigned Rotation(const MonsterInfo& monster, const EnemyDecisionView& view,
                  std::size_t slot) {
  const auto count = monster.rotations.size();
  const auto first =
      view.enemies.size() > count ? view.enemies.size() - count : 0;
  const auto index = count == 1 || slot < first ? 0 : slot - first;
  const auto& cycle = monster.rotations.at(index);
  return cycle[(view.round - 1) % cycle.size()];
}

/***************************************************************************
  函数名称：SelectMove
  功    能：计算数值中的选择移动。
  输入参数：monster：怪物；view：待补充的公开视图；slot：目标槽位的索引；random：用于候选抽取的随机源；
            facts：事实。
  返 回 值：选择移动。
  说    明：处理过程中调用 Rotation、FindCardInfo、facts.awakened.value_or。
 ***************************************************************************/
unsigned SelectMove(const MonsterInfo& monster, const EnemyDecisionView& view,
                    std::size_t slot, DecisionRandom& random,
                    const MonsterFacts& facts) {
  const auto previous = view.previous ? view.previous->moveId % 10 : 0;
  const bool planning = view.reason == DecisionReason::RoundPlanning;
  const bool firstAlive = view.enemies.front().hp > 0;
  const auto& self = view.enemies[slot];
  const auto ordinary = Rotation(monster, view, slot);
  // 重选只修正已经满足的公开条件。随机招和一次性开场都不得因换目标重抽或推进。
  const auto current = !planning && view.previous ? previous : ordinary;
  switch (monster.ability) {
    case Ability::Overload:
      return current == 2 && self.block == 0 ? 3 : current;
    case Ability::Probe:
      return current == 2 && facts.previousHit == false ? 3 : current;
    case Ability::Demolition:
      if (!planning || !view.previous || facts.skipped)
        return view.previous ? previous : 1;
      return previous == 3 ? 1 : previous + 1;
    case Ability::Barrel:
      // 这些计划只显示提示，爆炸统一由 EnemyDefeat 处理。
      if (facts.barrelCue == MonsterFacts::BarrelCue::Hissing) return 2;
      if (facts.barrelCue == MonsterFacts::BarrelCue::Warning) return 3;
      return 1;
    case Ability::Hearing: {
      if (facts.heardThirdCard) return 3;
      if (!planning && view.previous) return previous;
      // 普通猛撞与循声猛撞都算执行了 A3，下一招固定回 A1。
      const auto last = view.lastExecutedMove % 10;
      return last == 3 ? 1 : last + 1;
    }
    case Ability::FeignDeath:
      if (!planning && view.previous) return previous;
      return (view.round - std::min(view.round, facts.firstRound)) % 3 + 1;
    case Ability::Imitate:
      if (current == 1 && !facts.played.empty()) {
        const auto* first = FindCardInfo(facts.played.front());
        if (first && first->kind == CardKind::Attack) return 3;
        if (first && first->kind == CardKind::Skill) return 4;
        if (first && first->kind == CardKind::Power) return 5;
      }
      return current;
    case Ability::Supply:
      if (firstAlive || slot == 0) return current;
      if (previous < 4) return 4;
      if (!planning) return previous;
      return previous == 7 ? 5 : previous + 1;
    case Ability::Sleep:
      if (!planning && previous != 0) return previous;
      if (previous == 0) {
        const bool awake = facts.awakened.value_or(
            self.hp < self.maxHp || !view.enemies.back().hp || view.round > 2);
        return awake ? 1 : 0;
      }
      return previous == 4 ? 2 : previous + 1;
    case Ability::Bell:
      if (!planning && view.previous)
        return previous == 2 && !firstAlive ? 3 : previous;
      if (!view.previous) return 1;
      if (previous == 3) return 4;
      return previous == 2 || !firstAlive ? 3 : 2;
    case Ability::ProtectThief:
      return current == 3 && !firstAlive ? 4 : current;
    case Ability::Swordsman: {
      if (!planning && view.previous) return previous;
      if (view.round % 3 == 0) return 3;
      if (previous == 4) return random.uniformIndex(2) == 0 ? 1 : 2;
      const auto roll = random.uniformIndex(5);
      return roll < 2 ? 1 : roll < 4 ? 2 : 4;
    }
    case Ability::Mirror:
      if (!view.previous) return 0;
      if (!planning) return previous;
      if (facts.leaderMove) return *facts.leaderMove % 10;
      return view.round % 3 == 1 ? 3 : ordinary;
    case Ability::Champion:
      return facts.crossedThreshold ? 4 : current;
    case Ability::Enrage:
      return facts.enraged || previous == 4 || 2LL * self.hp <= self.maxHp
                 ? 4
                 : current;
    case Ability::Judgment:
      if (current == 2 || current == 4)
        return enemy::Stacks(self, kArtifactStatus) ? 4 : 2;
      return current;
    case Ability::Train:
      return current == 3 && (view.enemies.size() < 2 || !view.enemies[1].hp)
                 ? 4
                 : current;
    default:
      return current;
  }
}
}  // namespace

/***************************************************************************
  函数名称：MonsterInfo::MonsterInfo
  功    能：初始化 MonsterInfo 对象，接收编号、显示名称、生命值。
  输入参数：number：池内编号；displayName：玩家显示名称；hp：当前生命值；initial：初始状态；
            rule：限制候选和选择数量的规则；actions：待执行的行为序列；cycles：循环；
            duoHp：双人生命值。
  返 回 值：无。
  说    明：按容器中的顺序逐项处理。
 ***************************************************************************/
MonsterInfo::MonsterInfo(std::uint32_t number, std::string_view displayName,
                         int hp, MonsterOpening initial, MonsterAbility rule,
                         std::vector<MonsterMove> actions,
                         std::vector<std::vector<unsigned>> cycles,
                         std::optional<int> duoHp)
    : code(number),
      name(displayName),
      solo{EnemyDefinitionId{1000 + number}, hp, EnemyPolicyId{1000 + number}},
      duo{EnemyDefinitionId{2000 + number}, duoHp.value_or((hp * 9 + 4) / 5),
          solo.policy},
      opening(initial),
      ability(rule),
      moves(std::move(actions)),
      rotations(std::move(cycles)) {
  solo.monster = duo.monster = ability;
  duo.soloMaxHp = solo.maxHp;
  solo.openingBlock = duo.openingBlock = opening.block;
  solo.openingArtifact = duo.openingArtifact = opening.artifact;
  if (opening.barricade) solo.openingStatuses.push_back({kBarricadeStatus, 1});
  if (opening.asleep) solo.openingStatuses.push_back({kDormantStatus, 1});
  if (opening.metallicize)
    solo.openingStatuses.push_back({kMetallicizeStatus, opening.metallicize});
  if (opening.regeneration)
    solo.openingStatuses.push_back({kRegenerationStatus, opening.regeneration});
  duo.openingStatuses = solo.openingStatuses;
  for (auto& move : moves) move.id += code * 10;
}

/***************************************************************************
  函数名称：MonsterInfo::FindMove
  功    能：计算怪物移动中的查找移动。
  输入参数：moveId：移动编号。
  返 回 值：怪物移动指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
const MonsterMove* MonsterInfo::FindMove(std::uint32_t moveId) const {
  for (const auto& move : moves)
    if (move.id == moveId) return &move;
  return nullptr;
}

/***************************************************************************
  函数名称：MonsterInfo::plan
  功    能：根据当前战斗信息生成敌人行动计划。
  输入参数：view：待补充的公开视图；random：用于候选抽取的随机源。
  返 回 值：包含招式和目标的敌方计划。
  说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
 ***************************************************************************/
EnemyPlan MonsterInfo::plan(const EnemyDecisionView& view,
                            DecisionRandom& random) const {
  return Decide(view, random, view.monsterFacts.value_or(MonsterFacts{}));
}

/***************************************************************************
  函数名称：MonsterInfo::Decide
  功    能：按决策输入选择怪物招式和目标。
  输入参数：view：待补充的公开视图；random：用于候选抽取的随机源；facts：事实。
  返 回 值：敌人的行动计划及目标。
  说    明：异常分支抛出 std::logic_error、std::overflow_error。
 ***************************************************************************/
EnemyPlan MonsterInfo::Decide(const EnemyDecisionView& view,
                              DecisionRandom& random,
                              const MonsterFacts& facts) const {
  const auto it = std::find_if(
      view.enemies.begin(), view.enemies.end(),
      [&](const auto& item) { return item.id == view.actor && item.hp > 0; });
  if (!view.round || it == view.enemies.end() || rotations.empty() ||
      (view.previous && !FindMove(view.previous->moveId)))
    return {};
  const auto slot = static_cast<std::size_t>(it - view.enemies.begin());
  const auto local = SelectMove(*this, view, slot, random, facts);
  const auto* move = FindMove(code * 10 + local);
  if (!move) throw std::logic_error("怪物轮换引用未登记的招式");
  const auto targetPolicy = ability == Ability::Hearing && facts.heardThirdCard
                                ? EnemyTargetPolicy::AllLiving
                                : EnemyTargetPolicy::Fixed;
  EnemyPlan result{move->id, targetPolicy, {}, move->effects, move->allies};
  if (ability == Ability::Hearing && local == 1 &&
      enemy::Stacks(*it, kHearingStatus) > 0) {
    result.effects.clear();  // 已有循声时，试探不重复加层。
  }
  if (ability == Ability::Sleep && local == 0) {
    // 沉睡招式的末尾只按金属化给一次盾，不另叠加固定格挡。
    const auto layers = enemy::Stacks(*it, kMetallicizeStatus);
    if (layers > 0)
      result.effects.push_back(PrimitiveEffectSpec{
          TargetBinding::Actor, GainBlockSpec{layers, true}});
  }
  if (ability == Ability::Escort && view.enemies.front().hp == 0) {
    result.effects.insert(result.effects.begin(),
                          enemy::Guard(move->allies.block));
    result.aid = {};
  }
  int bonus = 0;
  if (ability == Ability::ShieldBash && local == 2)
    bonus = facts.shieldBeforeClear.value_or(it->block);
  if (ability == Ability::Reflection && local == 2)
    bonus = std::clamp(facts.reflectedLoss, 0, 15);
  if (ability == Ability::Imbalance && view.enemies.size() == 2) {
    const auto& other = view.enemies[1 - slot];
    if (other.hp == 0 || it->hp - other.hp >= 10) bonus = 10;
  }
  bool targetsPlayer = false;
  for (auto& effect : result.effects) {
    auto& spec = std::get<PrimitiveEffectSpec>(effect);
    if (spec.targets == TargetBinding::IntentTargets) targetsPlayer = true;
    if (auto* hit = std::get_if<DealDamageSpec>(&spec.effect)) {
      if (bonus > std::numeric_limits<int>::max() - hit->amount)
        throw std::overflow_error("敌人伤害溢出");
      hit->amount += bonus;
    }
  }
  if (!targetsPlayer || targetPolicy == EnemyTargetPolicy::AllLiving)
    return result;
  for (const auto& player : view.players) {
    if (player.hp > 0) result.preferredTargets.push_back(player.id);
  }
  if ((slot + view.round - 1) % 2)
    std::reverse(result.preferredTargets.begin(),
                 result.preferredTargets.end());
  return result;
}

/***************************************************************************
  函数名称：FindMonster
  功    能：计算怪物信息中的查找怪物。
  输入参数：code：用于区分错误或状态的编号。
  返 回 值：怪物信息指针，未找到时返回 nullptr。
  说    明：处理过程中调用 Monsters。
 ***************************************************************************/
const MonsterInfo* FindMonster(std::uint32_t code) {
  for (const auto& monster : Monsters()) {
    if (monster.code == code) return &monster;
  }
  return nullptr;
}

/***************************************************************************
  函数名称：MonsterForDefinition
  功    能：取得怪物对应定义。
  输入参数：id：待定位的敌人定义编号。
  返 回 值：怪物信息指针，未找到时返回 nullptr。
  说    明：处理过程中调用 Monsters。
 ***************************************************************************/
const MonsterInfo* MonsterForDefinition(EnemyDefinitionId id) {
  for (const auto& monster : Monsters()) {
    if (monster.solo.id == id || monster.duo.id == id) return &monster;
  }
  return nullptr;
}

/***************************************************************************
  函数名称：FindMonsterEncounter
  功    能：查找怪物遭遇。
  输入参数：group：当前处理的组号。
  返 回 值：怪物遭遇指针，未找到时返回 nullptr。
  说    明：处理过程中调用 MonsterEncounters。
 ***************************************************************************/
const MonsterEncounter* FindMonsterEncounter(EncounterGroup group) {
  for (const auto& encounter : MonsterEncounters()) {
    const auto& key = encounter.key;
    if (key.pool == group.pool && key.stage == group.stage &&
        key.group == group.group)
      return &encounter;
  }
  return nullptr;
}

/***************************************************************************
  函数名称：ResolveEncounter
  功    能：计算可选敌人阵容中的结算遭遇。
  输入参数：group：当前处理的组号；playerCount：参与人数。
  返 回 值：敌人阵容，未取得结果时为空。
  说    明：处理过程中调用 FindMonsterEncounter、FindMonster。
 ***************************************************************************/
std::optional<EnemyLineup> ResolveEncounter(EncounterGroup group,
                                            std::size_t playerCount) {
  if (playerCount != 1 && playerCount != 2) return std::nullopt;
  const auto* info = FindMonsterEncounter(group);
  if (!info || info->lineup.empty()) return std::nullopt;
  EnemyLineup lineup;
  for (const auto code : info->lineup) {
    const auto* monster = FindMonster(code);
    if (!monster) return std::nullopt;
    lineup.push_back(playerCount == 1 ? monster->solo.id : monster->duo.id);
  }
  return lineup;
}

/***************************************************************************
  函数名称：CurrentEnemies
  功    能：取得当前敌人。
  输入参数：rooms：房间进度；playerCount：参与人数。
  返 回 值：敌人阵容，未取得结果时为空。
  说    明：处理过程中调用 rooms.Current、rooms.Visited、ResolveEncounter。
 ***************************************************************************/
std::optional<EnemyLineup> CurrentEnemies(const StageEncounters& rooms,
                                          std::size_t playerCount) {
  const auto current = rooms.Current();
  if (!current) return std::nullopt;
  const auto result = rooms.Visited(*current);
  if (!result) return std::nullopt;
  if (result->encounter)
    return ResolveEncounter(*result->encounter, playerCount);
  if (result->type == RoomType::Boss && rooms.Map().boss) {
    auto lineup = BossLineup(*rooms.Map().boss, playerCount);
    if (!lineup.empty()) return lineup;
  } else if (result->type == RoomType::Dragon && rooms.Map().stage == 4) {
    if (const auto* dragon = DragonDefinition(playerCount))
      return EnemyLineup{dragon->id};
  }
  return std::nullopt;
}

}  // namespace cts::content
