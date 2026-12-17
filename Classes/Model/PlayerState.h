#ifndef COCOSTHESPIRE_CLASSES_MODEL_PLAYER_STATE_H_
#define COCOSTHESPIRE_CLASSES_MODEL_PLAYER_STATE_H_

#include <random>
#include "Common/Ids.h"
#include "Model/CardPiles.h"
#include <vector>

#include "Model/StatusEffect.h"

namespace cts::battle
{

    // 存储一名玩家在单场战斗中可变的战斗状态。
    // 游戏运行期间，只有战斗核心应修改权威状态实例。
    struct PlayerState
    {
        PlayerId player{}; // 冒险过程中的玩家身份。
        EntityId entity{}; // 行为及目标选择使用的战斗实体身份。
        CardPiles piles;   // 当前玩家独立的五个牌区。

        int hp = 0;
        int maxHp = 0;
        int block = 0;
        int energy = 0;

        // 表示玩家已请求结束当前回合。
        // 此时不代表回合结束结算已经执行。
        bool ready = false;

        // 根据 HP 推导存活状态，避免额外存储 alive 标记。
        bool isAlive() const noexcept { return hp > 0; }

        // 本玩家独立的洗牌随机引擎，只在开战时按战斗种子和席位初始化。
        // 由 DrawSystem 推进；不与队友或敌人的随机决策共享。
        std::mt19937_64 shuffleRandom{};

  // 本实体的状态记录；由 StatusSystem 统一维护。
  std::vector<StatusEffect> statuses;
};

} // namespace cts::battle

#endif // COCOSTHESPIRE_CLASSES_MODEL_PLAYER_STATE_H_
