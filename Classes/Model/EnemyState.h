#ifndef COCOSTHESPIRE_CLASSES_MODEL_ENEMY_STATE_H_
#define COCOSTHESPIRE_CLASSES_MODEL_ENEMY_STATE_H_

#include "Common/Ids.h"
#include <vector>

#include "Model/StatusEffect.h"

namespace cts::battle
{

    // 存储所有参战玩家共享的一名敌人的战斗状态。
    // 敌人 AI、行动意图和状态效果将在后续阶段加入。
    struct EnemyState
    {
        EntityId entity{};
        int hp = 0;
        int maxHp = 0;
        int block = 0;

        // 判断敌人是否仍然存活，能够继续参与战斗。
        bool isAlive() const noexcept { return hp > 0; }

  // 本实体的状态记录；由 StatusSystem 统一维护。
  std::vector<StatusEffect> statuses;
};

} // namespace cts::battle

#endif // COCOSTHESPIRE_CLASSES_MODEL_ENEMY_STATE_H_
