#ifndef COCOSTHESPIRE_CLASSES_CONTENT_MONSTERS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_MONSTERS_H_

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "Content/Maps/Encounters.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 与组号、实体 ID 分离。同种敌人共享只读定义，按开战站位选择各自的行动序列。
struct MonsterOpening {
  int block = 0;
  int artifact = 0;
  bool barricade = false;
  bool asleep = false;
  int metallicize = 0;
  int regeneration = 0;
};

// 不是玩家牌的 TargetBinding。友方支援指向开战站位，绝不能发给预告中的玩家。
enum class MonsterSupport { None, First, Second, AllOthers };
struct AllyEffect {
  MonsterSupport target = MonsterSupport::None;
  int block = 0;
  int strength = 0;
};

enum class MonsterAbility {
  None, Overload, Probe, Burn, Supply, Demolition, Barrel, Hearing, FeignDeath, Reflection,
  Imitate, Sleep, Bell, Steal, ProtectThief, ShieldBash, Drain, Swordsman, Mirror,
  Pendulum, Shatter, Infection, Enrage, Pride, Escort, Fury, Judgment, Train,
  LifeLink, Champion, Imbalance, Discipline
};

struct MonsterMove {
  std::uint32_t id;
  std::string_view name;
  std::vector<battle::EffectSpec> effects;
  AllyEffect allies{};
  // 目录明确区分额外机制与可直接执行的基础效果，不能把说明文字当战斗行为。
  std::string_view special{};
};

// 只读的实际结算事实。缺值表示当前核心未提供，不用玩家剩余 HP 或状态猜测上次伤害。
struct MonsterFacts {
  std::optional<bool> previousHit;
  std::optional<std::uint32_t> leaderMove;
  std::optional<bool> awakened;
  std::vector<battle::CardDefinitionId> played;
  int reflectedLoss = 0;
  bool crossedThreshold = false;
  bool enraged = false;
  bool skipped = false;
  std::uint32_t firstRound = 1;
};

struct MonsterInfo final : battle::IEnemyPolicy {
  std::uint32_t code;
  std::string_view name;
  battle::EnemyDefinition solo;
  battle::EnemyDefinition duo;
  MonsterOpening opening;
  MonsterAbility ability;
  std::vector<MonsterMove> moves;  // 含开场、普通招及条件替换；位置不表示轮次。
  // 每行是一个同种实例的循环，元素为该定义的局部招式号。死亡不重排实例。
  std::vector<std::vector<unsigned>> rotations;

  MonsterInfo(std::uint32_t code, std::string_view name, int hp, MonsterOpening opening,
              MonsterAbility ability, std::vector<MonsterMove> moves,
              std::vector<std::vector<unsigned>> rotations);
  const MonsterMove* FindMove(std::uint32_t moveId) const;
  battle::EnemyPlan Decide(const battle::EnemyDecisionView& view, battle::DecisionRandom& random,
                           const MonsterFacts& facts) const;
  battle::EnemyPlan plan(const battle::EnemyDecisionView& view, battle::DecisionRandom& random) const override;
};

struct MonsterEncounter {
  EncounterGroup key;
  std::string_view name;
  std::vector<std::uint32_t> lineup;  // 从左至右，每一项创建单独的实体。
  std::string_view tag;              // 设计编号 W01～W12、S01～S12、E01～E09。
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
