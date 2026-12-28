/***************************************************************************
  文件名称：AdvancedAttack.h
  功    能：声明用于预检并构造多段攻击、清除格挡及主动结毒行为的接口和数据类型。
  调用关系：RuntimeEffectSystem 准备行为，ActionExecutor 按原链推进。
  说    明：预检只检查规格，实际攻击参数在执行时读取。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ADVANCED_ATTACK_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ADVANCED_ATTACK_H_

#include <memory>
#include <vector>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {

// 只验证规格，不读取战斗、选择结果或随机流。
/***************************************************************************
  函数名称：ValidAdvancedAttack
  功    能：检查高级攻击是否合法。
  输入参数：spec：待解释的效果规格。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战斗规则中的预检并构造多段攻击、清除格挡及主动结毒行为。
 ***************************************************************************/
bool ValidAdvancedAttack(const PrimitiveEffectSpec& spec);

// 非法规格或单体目标数量不匹配返回空指针；按执行时状态取值，回响仅按新击杀追加整轮。
/***************************************************************************
  函数名称：MakeAdvancedAttack
  功    能：构造高级攻击。
  输入参数：actor：发起效果的实体编号；targets：按选择顺序提供的目标集合；spec：待解释的效果规格；
            card_attack：是否按卡牌攻击处理，默认为 false。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的预检并构造多段攻击、清除格挡及主动结毒行为。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeAdvancedAttack(
    EntityId actor, const std::vector<EntityId>& targets,
    const PrimitiveEffectSpec& spec, bool card_attack = false);

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ADVANCED_ATTACK_H_
