/***************************************************************************
  文件名称：AdvancedAttack.h
  功    能：预检并创建逐段攻击、清除格挡和主动结毒行为。
  调用关系：RuntimeEffectSystem 准备行为；ActionExecutor 按原链推进。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ADVANCED_ATTACK_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ADVANCED_ATTACK_H_

#include <memory>
#include <vector>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {

// 只验证规格，不读取战斗、选择结果或随机流。
bool ValidAdvancedAttack(const PrimitiveEffectSpec& spec);

// 非法规格或单体目标数量不匹配返回空指针；按执行时状态取值，回响仅按新击杀追加整轮。
std::unique_ptr<GameAction> MakeAdvancedAttack(
    EntityId actor, const std::vector<EntityId>& targets,
    const PrimitiveEffectSpec& spec, bool card_attack = false);

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ADVANCED_ATTACK_H_
