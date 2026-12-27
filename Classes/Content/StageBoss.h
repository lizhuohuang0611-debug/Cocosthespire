#ifndef COCOSTHESPIRE_CLASSES_CONTENT_STAGEBOSS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_STAGEBOSS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// B01～B06 同时是地图候选和专属遗物池的身份。最终巨龙不在阶段池中。
enum class StageBoss : std::uint8_t {
  Taotie = 1,
  Medusa = 2,
  Giant = 3,
  Mirror = 4,
  Minotaur = 5,
  Angel = 6
};

struct StageBossInfo {
  StageBoss boss;
  std::uint8_t stage;
  std::string_view name;
  std::string_view hint;
  battle::EnemyDefinition solo;
  battle::EnemyDefinition duo;
};

// 招式效果是基础数值。展示时可从绑定区分自身/玩家，伤害修正只由 core 执行。
enum class BossAim { Self, All, Single };
struct BossMove {
  std::uint32_t id;
  std::string_view name;
  BossAim aim;
  std::vector<battle::EffectSpec> effects;
};

const std::array<StageBossInfo, 6>& StageBosses();
const BossMove* FindBossMove(std::uint32_t moveId);
// 按开战人数选一次；玩家退场后不重新缩放生命。
const battle::EnemyDefinition* BossDefinition(StageBoss boss,
                                              std::size_t playerCount);
// 站位即结算顺序：本体在前，矿石为待召唤槽，小天使开场在场。
// 未知阶段 Boss 或不支持的人数返回空阵容。
std::vector<battle::EnemyDefinitionId> BossLineup(StageBoss boss,
                                                  std::size_t playerCount);
const battle::EnemyDefinition* FindBossEnemy(battle::EnemyDefinitionId id);
std::string_view BossEnemyName(battle::EnemyDefinitionId id);
const battle::IEnemyPolicy* FindBossPolicy(battle::EnemyPolicyId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_STAGEBOSS_H_
