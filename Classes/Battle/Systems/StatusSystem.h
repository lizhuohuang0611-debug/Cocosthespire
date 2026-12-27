/***************************************************************************
  文件名称：StatusSystem.h
  功    能：提供状态查询、叠加、衰减、攻击伤害修正规则。
  调用关系：ApplyStatusAction、StatusDamageAction 和回合状态行为调用。
  说    明：规则层不创建行为，不直接扣 HP；使用权威 BattleState。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_STATUSSYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_STATUSSYSTEM_H_

#include <cstdint>
#include <optional>

#include "Model/StatusEffect.h"

namespace cts::battle {

struct BattleState;

/***************************************************************************
  类型名称：StatusResult
  功    能：区分状态变更、正常跳过及内部故障。
  说    明：死亡目标、零层变更为 Skipped；不支持的类型或溢出为 Fault。
 ***************************************************************************/
enum class StatusResult { Changed, Skipped, Fault };

struct AttackAid {
  PlayerId player;
  std::int32_t prevented = 0, bonus = 0;
};

/***************************************************************************
  类型名称：StatusSystem
  功    能：统一管理单个实体上的状态记录。
  说    明：所有方法为静态；状态与玩家、敌人对象一起保存在战斗内。
 ***************************************************************************/
class StatusSystem {
 public:
  /***************************************************************************
    函数名称：IsSupported
    功    能：判断是否支持指定状态类型。
    输入参数：type：状态 ID。
    返 回 值：是否支持。
    说    明：P4 支持中毒、力量、虚弱、易伤。
   ***************************************************************************/
  static bool IsSupported(StatusTypeId type);

  /***************************************************************************
    函数名称：CanApply
    功    能：检查施加规格是否合法；力量与敏捷允许负层。
    输入参数：type、stacks。
    返 回 值：合法为 true。
    说    明：非属性状态不可用负数施加，减少状态用 Remove。
   ***************************************************************************/
  static bool CanApply(StatusTypeId type, std::int32_t stacks);

  /***************************************************************************
    函数名称：Remove
    功    能：减去绝对层数或直接清空，向零靠拢。
    输入参数：state、target、type、count（nullopt 全部）。
    返 回 值：变更、跳过或故障。
    说    明：不触发人工制品；状态归零删除并记录事实。
   ***************************************************************************/
  static StatusResult Remove(BattleState& state, EntityId target,
                             StatusTypeId type,
                             std::optional<std::uint32_t> count);

  /***************************************************************************
    函数名称：IsAlive
    功    能：查找唯一实体并返回存活标志。
    输入参数：state：战斗；target：目标实体。
    返 回 值：存活标志，未知或重复实体返回 nullopt。
    说    明：用于区分正常退场跳过与内部 ID 错误。
   ***************************************************************************/
  static std::optional<bool> IsAlive(const BattleState& state, EntityId target);

  /***************************************************************************
    函数名称：Stacks
    功    能：查找存活实体的某项状态层数。
    输入参数：state：战斗；target：目标；type：类型。
    返 回 值：层数；未知实体或记录非法返回 nullopt。
    说    明：死亡目标和未拥有的状态返回 0。
   ***************************************************************************/
  static std::optional<std::int32_t> Stacks(const BattleState& state,
                                            EntityId target, StatusTypeId type);

  // 用于伤害等实际效果；普通 Stacks 仍返回层数，供显示、施加和衰减使用。
  static std::optional<std::int32_t> EffectiveStacks(const BattleState& state,
                                                     EntityId target,
                                                     StatusTypeId type);

  /***************************************************************************
    函数名称：Apply
    功    能：施加状态；力量与敏捷允许负层，减益可被人工制品抵消。
    输入参数：state：战斗；source：可选来源；target：目标；type：类型；stacks：数量。
    返 回 值：StatusResult；debuffApplied 可选，只有实际施加减益时写 true。
    说    明：消耗人工制品也属于 Changed，但不算成功施加减益。
   ***************************************************************************/
  static StatusResult Apply(BattleState& state, std::optional<EntityId> source,
                            EntityId target, StatusTypeId type,
                            std::int32_t stacks, bool* debuffApplied = nullptr);

  /***************************************************************************
    函数名称：Decay
    功    能：令指定状态减少一层，零层删除记录。
    输入参数：state：战斗；target：实体；type：状态。
    返 回 值：StatusResult。
    说    明：供中毒及持续型状态的时机行为调用。
   ***************************************************************************/
  static StatusResult Decay(BattleState& state, EntityId target,
                            StatusTypeId type);

  // 巨龙转阶段时清除负面效果，不消耗人工制品。
  static StatusResult CleanseDragon(BattleState& state, EntityId target);

  /***************************************************************************
    函数名称：AttackAmount
    功    能：计算一次普通攻击进入 DamageAction 前的伤害。
    输入参数：state：战斗；actor：攻击者；target：受击者；base：基础伤害。
    返 回 值：修正值；输入非法为 nullopt。
    说    明：先加力量、专注，再合并虚弱、易伤和双方能力倍率，最后统一向下取整。
   ***************************************************************************/
  static std::optional<std::int32_t> AttackAmount(const BattleState& state,
                                                  EntityId actor,
                                                  EntityId target,
                                                  std::int32_t base,
                                                  int focus_multiplier = 1);

  // 计算格挡前另一席位对本次攻击的边际贡献。
  // 敌人攻击队友时，合计首层有效虚弱和负力量。
  // 队友攻击敌人时计算正力量，无变化则返回 nullopt。
  static std::optional<AttackAid> TeammateAttackAid(const BattleState& state,
                                                    EntityId actor,
                                                    EntityId target,
                                                    std::int32_t base,
                                                    int focus_multiplier);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_STATUSSYSTEM_H_
