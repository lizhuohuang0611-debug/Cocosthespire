#include "Content/Monsters.h"

#include <algorithm>
#include <utility>

#include "Content/Dragon.h"
#include "Content/EnemyEffects.h"

namespace cts::content {
namespace {
using namespace cts::battle;

bool Matches(MonsterCondition condition, const EnemyDecisionView& view, const CombatantView& self) {
  switch (condition) {
    case MonsterCondition::HalfHp: return 2LL * self.hp <= self.maxHp;
    case MonsterCondition::LastAlive:
      return std::none_of(view.enemies.begin(), view.enemies.end(), [&](const auto& other) {
        return other.id != self.id && other.hp > 0;
      });
    case MonsterCondition::Weakened: return enemy::Stacks(self, kWeakStatus) > 0;
    case MonsterCondition::Vulnerable: return enemy::Stacks(self, kVulnerableStatus) > 0;
    case MonsterCondition::Poisoned: return enemy::Stacks(self, kPoisonStatus) > 0;
  }
  return false;
}

// 目标失效时仍沿用本轮预告；同轮击破格挡或击杀同伴都不应导致变招。
const MonsterMove* SelectMove(const MonsterInfo& monster, const EnemyDecisionView& view) {
  if (view.round == 0 || monster.cycle.empty()) return nullptr;
  const auto self = std::find_if(view.enemies.begin(), view.enemies.end(), [&](const auto& item) {
    return item.id == view.actor && item.hp > 0;
  });
  if (self == view.enemies.end()) return nullptr;
  if (view.reason != DecisionReason::RoundPlanning && view.previous) {
    return monster.FindMove(view.previous->moveId);
  }
  const auto index = (view.round - 1) % monster.cycle.size();
  if (monster.branch && monster.branch->turn == index + 1 &&
      Matches(monster.branch->condition, view, *self)) {
    return &monster.branch->replacement;
  }
  return &monster.cycle[index];
}
}  // namespace

MonsterInfo::MonsterInfo(std::uint32_t number, std::string_view displayName, int hp,
                         std::vector<MonsterMove> actions, std::optional<MonsterBranch> alternate)
    : code(number), name(displayName),
      solo{EnemyDefinitionId{1000 + number}, hp, EnemyPolicyId{1000 + number}},
      duo{EnemyDefinitionId{2000 + number}, (hp * 9 + 4) / 5, solo.policy},
      cycle(std::move(actions)), branch(std::move(alternate)) {}

const MonsterMove* MonsterInfo::FindMove(std::uint32_t moveId) const {
  if (branch && branch->replacement.id == moveId) return &branch->replacement;
  for (const auto& move : cycle) {
    if (move.id == moveId) return &move;
  }
  return nullptr;
}

EnemyPlan MonsterInfo::plan(const EnemyDecisionView& view, DecisionRandom&) const {
  const auto* move = SelectMove(*this, view);
  if (!move) return {};
  EnemyPlan result{move->id, EnemyTargetPolicy::Fixed, {}, move->effects};
  switch (move->aim) {
    case MonsterAim::Self: return result;
    case MonsterAim::LowestHp:
      result.targetPolicy = EnemyTargetPolicy::LowestHp;
      return result;
    case MonsterAim::All:
      result.targetPolicy = EnemyTargetPolicy::Specified;
      break;
    case MonsterAim::Single:
    case MonsterAim::Alternate:
    case MonsterAim::Opposite:
      break;
  }
  // 使用开战席位而非实体编号。默认单体招式按设计表：首轮第 1、3 位敌人优先甲，
  // 第 2 位优先乙，次轮相反并交替；多敌时各自独立选目标，不再全体同伤。
  for (const auto& player : view.players) {
    if (player.hp > 0) result.preferredTargets.push_back(player.id);
  }
  const bool even = view.round % 2 == 0;
  bool reverseTargets = false;
  if (move->aim == MonsterAim::Single) {
    const auto self = std::find_if(view.enemies.begin(), view.enemies.end(),
                                   [&](const auto& enemy) { return enemy.id == view.actor; });
    const auto position = static_cast<std::size_t>(self - view.enemies.begin());
    reverseTargets = ((position % 2 == 0) == even);
  } else if (move->aim == MonsterAim::Alternate) {
    reverseTargets = even;
  } else if (move->aim == MonsterAim::Opposite) {
    reverseTargets = !even;
  }
  if (reverseTargets) {
    std::reverse(result.preferredTargets.begin(), result.preferredTargets.end());
  }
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
    if (key.pool == group.pool && key.stage == group.stage && key.group == group.group) return &encounter;
  }
  return nullptr;
}

std::optional<EnemyLineup> ResolveEncounter(EncounterGroup group, std::size_t playerCount) {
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

std::optional<EnemyLineup> CurrentEnemies(const StageEncounters& rooms, std::size_t playerCount) {
  const auto current = rooms.Current();
  if (!current) return std::nullopt;
  const auto result = rooms.Visited(*current);
  if (!result) return std::nullopt;
  if (result->encounter) return ResolveEncounter(*result->encounter, playerCount);
  const EnemyDefinition* boss = nullptr;
  if (result->type == RoomType::Boss && rooms.Map().boss) {
    boss = BossDefinition(*rooms.Map().boss, playerCount);
  } else if (result->type == RoomType::Dragon && rooms.Map().stage == 4) {
    boss = DragonDefinition(playerCount);
  }
  if (!boss) return std::nullopt;
  return EnemyLineup{boss->id};
}

}  // namespace cts::content
