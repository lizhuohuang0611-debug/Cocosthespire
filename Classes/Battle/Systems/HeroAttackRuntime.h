/***************************************************************************
  文件名称：HeroAttackRuntime.h
  功    能：定位正在结算的攻击牌并构造消耗行为。
  调用关系：AdvancedAttack 引用本文件的声明，主要使用 GameAction、Ids 中的声明。
  说    明：只在攻击实例位于结算区栈顶时读取或累积该实例的增伤。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_HEROATTACKRUNTIME_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_HEROATTACKRUNTIME_H_

#include <memory>

#include "Battle/Actions/GameAction.h"
#include "Common/Ids.h"

namespace cts::battle {
struct BattleState;
struct CardInstance;
struct PlayerState;

/***************************************************************************
  函数名称：ResolvingAttackInstance
  功    能：查找正在结算的攻击牌实例。
  输入参数：state：战斗状态，通过引用传入；owner：玩家状态。
  返 回 值：借用的实例指针，条件不符时返回 nullptr。
  说    明：须同时匹配出牌类别、当前编号和结算区栈顶。
 ***************************************************************************/
CardInstance* ResolvingAttackInstance(BattleState& state,
                                      const PlayerState& owner);
/***************************************************************************
  函数名称：MakeConsumeAttack
  功    能：构造消耗攻击牌的行为。
  输入参数：actor：发起效果的实体编号；target：实体编号；damage：本次伤害。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：执行时读取当前攻击实例的累计增伤，并在命中后处理消耗。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeConsumeAttack(EntityId actor, EntityId target,
                                              int damage);
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_HEROATTACKRUNTIME_H_
