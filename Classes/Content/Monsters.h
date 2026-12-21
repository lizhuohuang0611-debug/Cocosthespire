#ifndef COCOSTHESPIRE_CLASSES_CONTENT_MONSTERS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_MONSTERS_H_

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "Content/Maps/Encounters.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

enum class MonsterAim { Self, Single, All, Alternate, Opposite, LowestHp };
enum class MonsterCondition { HalfHp, LastAlive, Weakened, Vulnerable, Poisoned };

struct MonsterMove {
  std::uint32_t id;
  std::string_view name;
  MonsterAim aim;
  std::vector<battle::EffectSpec> effects;
};

// 只替换循环中的一招，不增加回合、不重置循环。条件只在轮初判断。
struct MonsterBranch {
  std::uint32_t turn;  // 循环内序号，从 1 开始。
  MonsterCondition condition;
  MonsterMove replacement;
};

// 同种怪物的不同实例共用只读策略；通过 view.actor 区分当前行动者。
struct MonsterInfo final : battle::IEnemyPolicy {
  std::uint32_t code;
  std::string_view name;
  battle::EnemyDefinition solo;
  battle::EnemyDefinition duo;
  std::vector<MonsterMove> cycle;
  std::optional<MonsterBranch> branch;

  MonsterInfo(std::uint32_t code, std::string_view name, int hp,
              std::vector<MonsterMove> cycle, std::optional<MonsterBranch> branch = std::nullopt);
  const MonsterMove* FindMove(std::uint32_t moveId) const;
  battle::EnemyPlan plan(const battle::EnemyDecisionView& view, battle::DecisionRandom&) const override;
};

struct MonsterEncounter {
  EncounterGroup key;
  std::string_view name;
  std::vector<std::uint32_t> lineup;  // 从左至右，每一项创建单独的实体。
};

const std::vector<MonsterInfo>& Monsters();
const MonsterInfo* FindMonster(std::uint32_t code);
const MonsterInfo* MonsterForDefinition(battle::EnemyDefinitionId id);
const std::vector<MonsterEncounter>& MonsterEncounters();
const MonsterEncounter* FindMonsterEncounter(EncounterGroup group);

// ResolveEncounter 只解析普通和精英组；CurrentEnemies 还按房间解析阶段 Boss 和最终巨龙。
// 不重新抽取。非战斗、未知组或无效人数返回空。
using EnemyLineup = std::vector<battle::EnemyDefinitionId>;
std::optional<EnemyLineup> ResolveEncounter(EncounterGroup group, std::size_t playerCount);
std::optional<EnemyLineup> CurrentEnemies(const StageEncounters& rooms, std::size_t playerCount);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_MONSTERS_H_
