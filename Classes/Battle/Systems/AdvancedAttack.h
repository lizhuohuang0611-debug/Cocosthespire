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

/***************************************************************************
  函数名称：ValidAdvancedAttack
  功    能：校验多段攻击及相关效果规格。
  输入参数：spec：待解释的效果规格。
  返 回 值：检查通过时为true，否则为false。
  说    明：只检查规格，不读取战斗状态、选择结果或随机流。
 ***************************************************************************/
bool ValidAdvancedAttack(const PrimitiveEffectSpec& spec);

/***************************************************************************
  函数名称：MakeAdvancedAttack
  功    能：构造按当前战况执行的攻击行为。
  输入参数：actor：发起效果的实体编号；targets：按选择顺序提供的目标集合；spec：待解释的效果规格；
            card_attack：是否按卡牌攻击处理，默认为false。
  返 回 值：调用方独占的行为对象，规格非法或单体目标数量不匹配时为空。
  说    明：执行时读取状态，回响只在新增击杀时追加整轮攻击。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeAdvancedAttack(
    EntityId actor, const std::vector<EntityId>& targets,
    const PrimitiveEffectSpec& spec, bool card_attack = false);

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ADVANCED_ATTACK_H_
