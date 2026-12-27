#include "Model/BattleState.h"

namespace cts::battle
{

    // 玩家只有一至两名，敌人数量也较少，因此线性查找已足够。
    PlayerState *BattleState::findPlayer(PlayerId id)
    {
        for (auto &player : players)
        {
            if (player.player == id)
            {
                return &player;
            }
        }
        return nullptr;
    }

    const PlayerState *BattleState::findPlayer(PlayerId id) const
    {
        for (const auto &player : players)
        {
            if (player.player == id)
            {
                return &player;
            }
        }
        return nullptr;
    }

    EnemyState *BattleState::findEnemy(EntityId id)
    {
        for (auto &enemy : enemies)
        {
            if (enemy.entity == id)
            {
                return &enemy;
            }
        }
        return nullptr;
    }

    const EnemyState *BattleState::findEnemy(EntityId id) const
    {
        for (const auto &enemy : enemies)
        {
            if (enemy.entity == id)
            {
                return &enemy;
            }
        }
        return nullptr;
    }

} // namespace cts::battle
