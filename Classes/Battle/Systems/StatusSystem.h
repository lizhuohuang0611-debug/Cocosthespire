/***************************************************************************
  文件名称：StatusSystem.h
  功    能：维护状态层数、持续时间及攻击修正。
  调用关系：ApplyStatusAction、StatusDamageAction和回合状态行为调用。
  说    明：规则层不创建行为，不直接扣HP；使用权威BattleState。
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
  说    明：死亡目标、零层变更为Skipped；不支持的类型或溢出为Fault。
 ***************************************************************************/
enum class StatusResult { Changed, Skipped, Fault };

/***************************************************************************
  类型名称：AttackAid
  功    能：记录队友对一次攻击的贡献。
  说    明：按攻击方向区分额外伤害与减免量，计算时尚未应用格挡。
 ***************************************************************************/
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
    功    能：判断状态类型是否受核心支持。
    输入参数：type：状态ID。
    返 回 值：是否支持。
    说    明：用于区分可结算的状态与仅供展示的编号。
   ***************************************************************************/
  static bool IsSupported(StatusTypeId type);

  /***************************************************************************
    函数名称：CanApply
    功    能：检查施加规格是否合法；力量与敏捷允许负层。
    输入参数：type：状态类型编号；stacks：本次涉及的状态层数。
    返 回 值：合法为true。
    说    明：非属性状态不可用负数施加，减少状态用Remove。
   ***************************************************************************/
  static bool CanApply(StatusTypeId type, std::int32_t stacks);

  /***************************************************************************
    函数名称：Remove
    功    能：减去绝对层数或直接清空，向零靠拢。
    输入参数：state：战斗状态，通过引用传入；target：实体编号；type：状态类型编号；count：本次处理的数量。
    返 回 值：变更、跳过或故障。
    说    明：不触发人工制品；状态归零删除并记录事实。
   ***************************************************************************/
  static StatusResult Remove(BattleState& state, EntityId target,
                             StatusTypeId type,
                             std::optional<std::uint32_t> count);

  /***************************************************************************
    函数名称：IsAlive
    功    能：查找唯一实体并返回存活标志。
    输入参数：state：战斗状态；target：目标实体。
    返 回 值：存活标志，未知或重复实体返回nullopt。
    说    明：用于区分正常退场跳过与内部ID错误。
   ***************************************************************************/
  static std::optional<bool> IsAlive(const BattleState& state, EntityId target);

  /***************************************************************************
    函数名称：Stacks
    功    能：查询指定状态的层数。
    输入参数：state：战斗状态；target：实体编号；type：状态类型编号。
    返 回 值：该状态的层数。
    说    明：死亡目标和未拥有的状态返回0。
   ***************************************************************************/
  static std::optional<std::int32_t> Stacks(const BattleState& state,
                                            EntityId target, StatusTypeId type);

  // 用于伤害等实际效果；普通 Stacks 仍返回层数，供显示、施加和衰减使用。
  /***************************************************************************
    函数名称：EffectiveStacks
    功    能：查询实际生效的状态层数。
    输入参数：state：战斗状态；target：实体编号；type：状态类型编号。
    返 回 值：32 位有符号整数，未取得结果时为空。
    说    明：沉睡期间按来源处理被暂停的负面效果。
   ***************************************************************************/
  static std::optional<std::int32_t> EffectiveStacks(const BattleState& state,
                                                     EntityId target,
                                                     StatusTypeId type);

  /***************************************************************************
    函数名称：Apply
    功    能：施加状态；力量与敏捷允许负层，减益可被人工制品抵消。
    输入参数：state：战斗状态，通过引用传入；source：可选来源；target：实体编号；type：状态类型编号；
              stacks：本次涉及的状态层数；debuffApplied：是否负面状态已应用，
              默认为 nullptr。
    返 回 值：StatusResult；debuffApplied可选，只有实际施加减益时写true。
    说    明：消耗人工制品也属于Changed，但不算成功施加减益。
   ***************************************************************************/
  static StatusResult Apply(BattleState& state, std::optional<EntityId> source,
                            EntityId target, StatusTypeId type,
                            std::int32_t stacks, bool* debuffApplied = nullptr);

  /***************************************************************************
    函数名称：Decay
    功    能：令指定状态减少一层，零层删除记录。
    输入参数：state：战斗状态，通过引用传入；target：实体编号；type：状态类型编号。
    返 回 值：状态结果。
    说    明：供中毒及持续型状态的时机行为调用。
   ***************************************************************************/
  static StatusResult Decay(BattleState& state, EntityId target,
                            StatusTypeId type);

  /***************************************************************************
    函数名称：CleanseDragon
    功    能：清除巨龙转阶段时的减益。
    输入参数：state：战斗状态，通过引用传入；target：实体编号。
    返 回 值：状态结果。
    说    明：直接清理受影响的记录和贡献，不消耗人工制品。
   ***************************************************************************/
  static StatusResult CleanseDragon(BattleState& state, EntityId target);

  /***************************************************************************
    函数名称：AttackAmount
    功    能：计算一次普通攻击进入DamageAction前的伤害。
    输入参数：state：战斗状态；actor：发起效果的实体编号；target：实体编号；base：基础伤害；
              focus_multiplier：专注的修正倍率，默认为 1。
    返 回 值：修正值；输入非法为nullopt。
    说    明：先加力量、专注，再合并虚弱、易伤和双方能力倍率，最后统一向下取整。
   ***************************************************************************/
  static std::optional<std::int32_t> AttackAmount(const BattleState& state,
                                                  EntityId actor,
                                                  EntityId target,
                                                  std::int32_t base,
                                                  int focus_multiplier = 1);

  /***************************************************************************
    函数名称：TeammateAttackAid
    功    能：计算队友对格挡前攻击的贡献。
    输入参数：state：战斗状态；actor：发起效果的实体编号；target：实体编号；base：修正前的基础值；
              focus_multiplier：专注的修正倍率。
    返 回 值：存在有效贡献时返回协助记录，否则为空。
    说    明：对比包含和排除队友状态的伤害，区分增伤与减免。
   ***************************************************************************/
  static std::optional<AttackAid> TeammateAttackAid(const BattleState& state,
                                                    EntityId actor,
                                                    EntityId target,
                                                    std::int32_t base,
                                                    int focus_multiplier);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_STATUSSYSTEM_H_
