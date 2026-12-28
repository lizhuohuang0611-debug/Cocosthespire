/***************************************************************************
  文件名称：HeroAttackRuntime.h
  功    能：声明用于定位正在结算的攻击牌并构造消耗行为的接口和数据类型。
  调用关系：AdvancedAttack 引用本文件的声明，主要使用 GameAction、Ids 中的声明。
  说    明：具体实现位于 HeroAttackRuntime.cpp，调用方通过本文件使用战斗规则接口。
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
  功    能：取得正在结算的攻击实例。
  输入参数：state：战斗状态，通过引用传入；owner：玩家状态。
  返 回 值：卡牌实例指针。
  说    明：用于战斗规则中的定位正在结算的攻击牌并构造消耗行为。
 ***************************************************************************/
CardInstance* ResolvingAttackInstance(BattleState& state,
                                      const PlayerState& owner);
/***************************************************************************
  函数名称：MakeConsumeAttack
  功    能：构造消耗攻击。
  输入参数：actor：发起效果的实体编号；target：实体编号；damage：本次伤害。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的定位正在结算的攻击牌并构造消耗行为。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeConsumeAttack(EntityId actor, EntityId target,
                                              int damage);
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_HEROATTACKRUNTIME_H_
