#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_TYPES_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_TYPES_H_

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

#include "Common/Ids.h"

namespace cts::battle
{
    enum class EnemyScalingProfile { Stage1, Stage2, Stage3Mobs, Stage3Boss, Dragon };
    inline constexpr int kEnemyScalingDenominator = 10;

    // Returns a numerator in tenths, or 0 for an invalid admission profile or seat count.
    constexpr int EnemyScalingMultiplier(EnemyScalingProfile profile, std::size_t seats) {
        if (seats != 1 && seats != 2) return 0;
        switch (profile) {
            case EnemyScalingProfile::Stage1: return seats == 1 ? kEnemyScalingDenominator : 22;
            case EnemyScalingProfile::Stage2:
            case EnemyScalingProfile::Stage3Mobs: return seats == 1 ? kEnemyScalingDenominator : 24;
            case EnemyScalingProfile::Stage3Boss: return seats == 1 ? kEnemyScalingDenominator : 26;
            case EnemyScalingProfile::Dragon: return seats == 1 ? kEnemyScalingDenominator : 28;
        }
        return 0;
    }

    // Defensive values are nonnegative. Multiply in wide precision and round up once.
    constexpr int ScaleEnemyValue(int base, int multiplier) {
        const auto scaled = (static_cast<std::int64_t>(base) * multiplier + kEnemyScalingDenominator - 1) /
            kEnemyScalingDenominator;
        if (scaled > std::numeric_limits<int>::max()) throw std::overflow_error("enemy scaling overflow");
        return static_cast<int>(scaled);
    }

    // A remaining scaled amount contributes at most its unscaled whole units.
    constexpr int EnemyBaseValue(int amount, int multiplier) {
        return static_cast<int>(static_cast<std::int64_t>(amount) * kEnemyScalingDenominator / multiplier);
    }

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

    // 伤害类别，用于区分不同的伤害结算规则。
    // DamageAction 保存该类型，DamageResolver 根据类型决定
    // 伤害是否需要经过格挡吸收。
    enum class DamageKind
    {
        Attack, // 普通攻击，优先消耗格挡。
        Poison, // 中毒伤害，直接扣除生命值。
        HpCost, // HP 消耗，直接扣除生命值。
        NonAttack, // 非攻击、可格挡；不应用普通攻击倍率。
        HpLoss, // 非付费生命流失，绕过格挡。
        Retaliation // 反击，可格挡；不当作普通攻击。
    };

    // 标识客户端所观察到的战斗及已发布的状态版本。
    struct BattleViewStamp
    {
        BattleId battle{};
        std::uint32_t round = 0;   // 首轮开始之前为 0。
        BattleVersion version = 0; // P0.2 暂不实现版本发布逻辑。
    };

    /***************************************************************************
      类型名称：CardZone
      功    能：标识战斗中的五个牌区。
      说    明：
        CardPileSystem 根据该类型找到玩家对应的牌区容器。
     ***************************************************************************/
    enum class CardZone
    {
        Draw,
        Hand,
        Resolving,
        Discard,
        Exhaust
    };
} // namespace cts::battle

#endif // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_TYPES_H_
