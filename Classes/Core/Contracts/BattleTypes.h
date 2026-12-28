/***************************************************************************
  文件名称：BattleTypes.h
  功    能：约定战斗阶段、伤害类别、牌区及敌方数值缩放规则。
  调用关系：BattleSetup、TurnManager 和 DamageResolver 共用这些类型。
  说    明：敌人缩放倍率按十分之一表示，入场后不随存活人数变化。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_TYPES_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_TYPES_H_

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

#include "Common/Ids.h"

namespace cts::battle {
/***************************************************************************
  类型名称：EnemyScalingProfile
  功    能：区分章节、普通敌人、首领和巨龙的缩放档位。
  说    明：根据档位及开场席位数选择数值倍率。
 ***************************************************************************/
enum class EnemyScalingProfile {
  Stage1,
  Stage2,
  Stage3Mobs,
  Stage3Boss,
  Dragon
};
inline constexpr int kEnemyScalingDenominator = 10;

// 返回以十分之一为单位的分子，入场配置或席位数无效时返回零。
/***************************************************************************
  函数名称：EnemyScalingMultiplier
  功    能：按章节和席位数选择敌方数值倍率。
  输入参数：profile：按章节和敌人种类划分的缩放档位；seats：参战席位数。
  返 回 值：以十分之一为单位的倍率分子，配置无效时为零。
  说    明：单人使用原值，双人按档位选择不同倍率。
 ***************************************************************************/
constexpr int EnemyScalingMultiplier(EnemyScalingProfile profile,
                                     std::size_t seats) {
  if (seats != 1 && seats != 2) return 0;
  switch (profile) {
    case EnemyScalingProfile::Stage1:
      return seats == 1 ? kEnemyScalingDenominator : 22;
    case EnemyScalingProfile::Stage2:
    case EnemyScalingProfile::Stage3Mobs:
      return seats == 1 ? kEnemyScalingDenominator : 24;
    case EnemyScalingProfile::Stage3Boss:
      return seats == 1 ? kEnemyScalingDenominator : 26;
    case EnemyScalingProfile::Dragon:
      return seats == 1 ? kEnemyScalingDenominator : 28;
  }
  return 0;
}

// 防御值非负。先用宽类型相乘，最后统一向上取整。
/***************************************************************************
  函数名称：ScaleEnemyValue
  功    能：按指定倍率放大敌方非负数值。
  输入参数：base：修正前的基础值；multiplier：以十分之一为单位的倍率分子。
  返 回 值：向上取整后的整数。
  说    明：先用 64 位整数相乘，结果超出 int 上限时抛出 overflow_error。
 ***************************************************************************/
constexpr int ScaleEnemyValue(int base, int multiplier) {
  const auto scaled = (static_cast<std::int64_t>(base) * multiplier +
                       kEnemyScalingDenominator - 1) /
                      kEnemyScalingDenominator;
  if (scaled > std::numeric_limits<int>::max())
    throw std::overflow_error("enemy scaling overflow");
  return static_cast<int>(scaled);
}

// 缩放后的剩余量至多贡献其还原后的整数部分。
/***************************************************************************
  函数名称：EnemyBaseValue
  功    能：将缩放后的剩余数值折算为基础值。
  输入参数：amount：本次数值变化量；multiplier：以十分之一为单位的倍率分子。
  返 回 值：折算结果的整数部分。
  说    明：倍率必须非零，先用宽整数乘以分母再相除。
 ***************************************************************************/
constexpr int EnemyBaseValue(int amount, int multiplier) {
  return static_cast<int>(static_cast<std::int64_t>(amount) *
                          kEnemyScalingDenominator / multiplier);
}

// 定义战斗各阶段的名称，由 TurnManager 推进阶段。
/***************************************************************************
  类型名称：BattlePhase
  功    能：标识初始化、玩家行动、回合结算、敌方行动及终局等阶段。
  说    明：TurnManager 根据阶段限制可受理的操作。
 ***************************************************************************/
enum class BattlePhase {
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
/***************************************************************************
  类型名称：BattleOutcome
  功    能：区分胜利与失败。
  说    明：尚未产生结果时由外层 optional 表示空值。
 ***************************************************************************/
enum class BattleOutcome { Victory, Defeat };

// 伤害类别，用于区分不同的伤害结算规则。
// DamageAction 保存该类型，DamageResolver 根据类型决定
// 伤害是否需要经过格挡吸收。
/***************************************************************************
  类型名称：DamageKind
  功    能：区分攻击、中毒、生命消耗、非攻击伤害、生命流失和反击。
  说    明：DamageResolver 据此决定格挡吸收和攻击修正是否适用。
 ***************************************************************************/
enum class DamageKind {
  Attack,      // 普通攻击，优先消耗格挡。
  Poison,      // 中毒伤害，直接扣除生命值。
  HpCost,      // HP 消耗，直接扣除生命值。
  NonAttack,   // 非攻击、可格挡；不应用普通攻击倍率。
  HpLoss,      // 非付费生命流失，绕过格挡。
  Retaliation  // 反击，可格挡；不当作普通攻击。
};

// 标识客户端所观察到的战斗及已发布的状态版本。
/***************************************************************************
  类型名称：BattleViewStamp
  功    能：标识客户端所见的战斗、轮次和发布版本。
  说    明：命令携带该标记，房主用它判断请求所依据的状态。
 ***************************************************************************/
struct BattleViewStamp {
  BattleId battle{};
  std::uint32_t round = 0;    // 首轮开始之前为 0。
  BattleVersion version = 0;  // 每次发布权威状态时更新。
};

/***************************************************************************
  类型名称：CardZone
  功    能：标识战斗中的五个牌区。
  说    明：CardPileSystem根据该类型找到玩家对应的牌区容器。
 ***************************************************************************/
enum class CardZone { Draw, Hand, Resolving, Discard, Exhaust };
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_TYPES_H_
