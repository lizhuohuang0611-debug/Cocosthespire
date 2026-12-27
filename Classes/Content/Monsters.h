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
using MonsterSupport = battle::EnemySupport;
using AllyEffect = battle::EnemyAid;
using MonsterAbility = battle::MonsterMechanic;
using battle::MonsterFacts;

struct MonsterMove {
  std::uint32_t id;
  std::string_view name;
  std::vector<battle::EffectSpec> effects;
  AllyEffect allies{};
  // 目录明确区分额外机制与可直接执行的基础效果，不能把说明文字当战斗行为。
  std::string_view special{};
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

  MonsterInfo(std::uint32_t code, std::string_view name, int hp,
              MonsterOpening opening, MonsterAbility ability,
              std::vector<MonsterMove> moves,
              std::vector<std::vector<unsigned>> rotations,
              std::optional<int> duoHp = std::nullopt);
  const MonsterMove* FindMove(std::uint32_t moveId) const;
  battle::EnemyPlan Decide(const battle::EnemyDecisionView& view,
                           battle::DecisionRandom& random,
                           const MonsterFacts& facts) const;
  battle::EnemyPlan plan(const battle::EnemyDecisionView& view,
                         battle::DecisionRandom& random) const override;
};

struct MonsterEncounter {
  EncounterGroup key;
  std::string_view name;
  std::vector<std::uint32_t> lineup;  // 从左至右，每一项创建单独的实体。
  std::string_view tag;               // 设计编号 W01～W12、S01～S12、E01～E09。
};

const std::vector<MonsterInfo>& Monsters();
const MonsterInfo* FindMonster(std::uint32_t code);
const MonsterInfo* MonsterForDefinition(battle::EnemyDefinitionId id);
const std::vector<MonsterEncounter>& MonsterEncounters();
const MonsterEncounter* FindMonsterEncounter(EncounterGroup group);

// ResolveEncounter 只解析普通和精英组；CurrentEnemies 还按房间解析阶段 Boss 和最终巨龙。
// 不重新抽取。非战斗、未知组或无效人数返回空。
using EnemyLineup = std::vector<battle::EnemyDefinitionId>;
std::optional<EnemyLineup> ResolveEncounter(EncounterGroup group,
                                            std::size_t playerCount);
std::optional<EnemyLineup> CurrentEnemies(const StageEncounters& rooms,
                                          std::size_t playerCount);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_MONSTERS_H_
