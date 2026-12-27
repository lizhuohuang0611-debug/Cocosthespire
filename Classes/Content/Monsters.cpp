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
using Ability = MonsterAbility;

// 重复定义均在组末连续排列。按开战站位而非存活者序号取循环，不能因同伴死亡而挪位。
unsigned Rotation(const MonsterInfo& monster, const EnemyDecisionView& view,
                  std::size_t slot) {
  const auto count = monster.rotations.size();
  const auto first =
      view.enemies.size() > count ? view.enemies.size() - count : 0;
  const auto index = count == 1 || slot < first ? 0 : slot - first;
  const auto& cycle = monster.rotations.at(index);
  return cycle[(view.round - 1) % cycle.size()];
}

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

const MonsterMove* MonsterInfo::FindMove(std::uint32_t moveId) const {
  for (const auto& move : moves)
    if (move.id == moveId) return &move;
  return nullptr;
}

EnemyPlan MonsterInfo::plan(const EnemyDecisionView& view,
                            DecisionRandom& random) const {
  return Decide(view, random, view.monsterFacts.value_or(MonsterFacts{}));
}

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

const MonsterInfo* FindMonster(std::uint32_t code) {
  for (const auto& monster : Monsters()) {
    if (monster.code == code) return &monster;
  }
  return nullptr;
}

const MonsterInfo* MonsterForDefinition(EnemyDefinitionId id) {
  for (const auto& monster : Monsters()) {
    if (monster.solo.id == id || monster.duo.id == id) return &monster;
  }
  return nullptr;
}

const MonsterEncounter* FindMonsterEncounter(EncounterGroup group) {
  for (const auto& encounter : MonsterEncounters()) {
    const auto& key = encounter.key;
    if (key.pool == group.pool && key.stage == group.stage &&
        key.group == group.group)
      return &encounter;
  }
  return nullptr;
}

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
