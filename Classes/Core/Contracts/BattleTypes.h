#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_TYPES_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_TYPES_H_

#include <cstdint>

#include "Common/Ids.h"

namespace cts::battle
{

    // 定义战斗各阶段的名称，阶段切换逻辑将在后续由 TurnManager 实现。
    enum class BattlePhase
    {
        Initialization,
        PlayerAction,
        EndTurnSettlement,
        EnemyAction,
        NextRound,
        VictorySettlement,
        Victory,
        Defeat
    };

    // 表示战斗结果，而不是战斗阶段或尚未产生结果的状态。
    enum class BattleOutcome
    {
        Victory,
        Defeat
    };

    // 标识客户端所观察到的战斗及已发布的状态版本。
    struct BattleViewStamp
    {
        BattleId battle{};
        std::uint32_t round = 0;   // 首轮开始之前为 0。
        BattleVersion version = 0; // P0.2 暂不实现版本发布逻辑。
    };

} // namespace cts::battle

#endif // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_TYPES_H_
