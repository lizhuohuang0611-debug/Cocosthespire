#ifndef COCOSTHESPIRE_CLASSES_COMMON_IDS_H_
#define COCOSTHESPIRE_CLASSES_COMMON_IDS_H_

#include <cstdint>

namespace cts::battle
{

    // 强类型 ID 可以防止不同用途的标识符被意外混用。
    // 战斗 ID 用于区分不同场次的战斗，重新开战时也应分配新的 ID。
    enum class BattleId : std::uint64_t
    {
    };

    // 标识整个冒险过程中的玩家身份，与战斗实体身份相互独立。
    enum class PlayerId : std::uint64_t
    {
    };

    // 标识本场战斗中的实体，包括玩家操控的角色和敌人。
    enum class EntityId : std::uint64_t
    {
    };

    // 标识已发布的战斗状态版本；P0.2 暂时只存储该值。
    using BattleVersion = std::uint64_t;

} // namespace cts::battle

#endif // COCOSTHESPIRE_CLASSES_COMMON_IDS_H_
