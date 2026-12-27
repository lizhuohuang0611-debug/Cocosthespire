#ifndef COCOSTHESPIRE_CLASSES_CONTENT_DRAGON_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_DRAGON_H_

#include <cstddef>
#include <cstdint>

#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 最终巨龙不占阶段 Boss 或普通遭遇的名额。两条生命共用同一实体和策略。
enum class DragonMove : std::uint32_t {
  G1 = 701,
  G2 = 702,
  G3 = 703,
  G4 = 704,
  W1 = 711,
  W2 = 712,
  W3 = 713,
  W4 = 714,
  W5 = 715
};

const battle::EnemyDefinition* DragonDefinition(std::size_t playerCount);
const battle::IEnemyPolicy* FindDragonPolicy(battle::EnemyPolicyId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_DRAGON_H_
