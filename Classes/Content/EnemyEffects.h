/***************************************************************************
  文件名称：EnemyEffects.h
  功    能：声明用于构造敌人攻击、防御、状态及移牌效果的接口和数据类型。
  调用关系：Dragon、MonsterCatalog、Monsters 引用本文件的声明，
            主要使用 ContentProvider、StatusIds 中的声明。
  说    明：使用 ContentProvider、StatusIds 定义的类型表达游戏内容数据。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_ENEMYEFFECTS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_ENEMYEFFECTS_H_

#include "Core/Contracts/ContentProvider.h"
#include "Core/Contracts/StatusIds.h"

// 普通怪、精英和首领共用敌人行动的目标绑定，区别于玩家出牌的 CommandTargets。
namespace cts::content::enemy {

/***************************************************************************
  函数名称：Strike
  功    能：构造敌人打击效果。
  输入参数：damage：本次伤害。
  返 回 值：可由核心解释的基础效果规格。
  说    明：用于游戏内容中的构造敌人攻击、防御、状态及移牌效果。
 ***************************************************************************/
inline battle::PrimitiveEffectSpec Strike(int damage) {
  return {battle::TargetBinding::IntentTargets, battle::DealDamageSpec{damage}};
}
/***************************************************************************
  函数名称：Guard
  功    能：构造敌人保护效果。
  输入参数：block：格挡值。
  返 回 值：可由核心解释的基础效果规格。
  说    明：用于游戏内容中的构造敌人攻击、防御、状态及移牌效果。
 ***************************************************************************/
inline battle::PrimitiveEffectSpec Guard(int block) {
  return {battle::TargetBinding::Actor, battle::GainBlockSpec{block}};
}
/***************************************************************************
  函数名称：Apply
  功    能：应用状态类型编号。
  输入参数：status：状态效果；stacks：本次涉及的状态层数。
  返 回 值：可由核心解释的基础效果规格。
  说    明：用于游戏内容中的构造敌人攻击、防御、状态及移牌效果。
 ***************************************************************************/
inline battle::PrimitiveEffectSpec Apply(battle::StatusTypeId status,
                                         int stacks) {
  return {battle::TargetBinding::IntentTargets,
          battle::ApplyStatusSpec{status, stacks}};
}
/***************************************************************************
  函数名称：ApplySelf
  功    能：计算基础效果规格中的应用自身。
  输入参数：status：状态效果；stacks：本次涉及的状态层数。
  返 回 值：可由核心解释的基础效果规格。
  说    明：用于游戏内容中的构造敌人攻击、防御、状态及移牌效果。
 ***************************************************************************/
inline battle::PrimitiveEffectSpec ApplySelf(battle::StatusTypeId status,
                                             int stacks) {
  return {battle::TargetBinding::Actor,
          battle::ApplyStatusSpec{status, stacks}};
}
/***************************************************************************
  函数名称：Strength
  功    能：构造敌人力量效果。
  输入参数：amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：处理过程中调用 ApplySelf。
 ***************************************************************************/
inline battle::PrimitiveEffectSpec Strength(int amount) {
  return ApplySelf(battle::kStrengthStatus, amount);
}
/***************************************************************************
  函数名称：Operation
  功    能：构造敌人操作效果。
  输入参数：operation：操作；amount：本次数值变化量，默认为 0。
  返 回 值：可由核心解释的基础效果规格。
  说    明：用于游戏内容中的构造敌人攻击、防御、状态及移牌效果。
 ***************************************************************************/
inline battle::PrimitiveEffectSpec Operation(battle::EnemyOperation operation,
                                             int amount = 0) {
  return {battle::TargetBinding::Actor,
          battle::EnemyOperationSpec{operation, amount}};
}
/***************************************************************************
  函数名称：InsertDrawCards
  功    能：插入抽牌卡牌。
  输入参数：card：卡牌定义编号；amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：用于游戏内容中的构造敌人攻击、防御、状态及移牌效果。
 ***************************************************************************/
inline battle::PrimitiveEffectSpec InsertDrawCards(
    battle::CardDefinitionId card, int amount) {
  return {battle::TargetBinding::IntentTargets,
          battle::EnemyOperationSpec{battle::EnemyOperation::GiveCards,
                                     amount,
                                     card,
                                     {},
                                     battle::CardZone::Draw,
                                     true}};
}
/***************************************************************************
  函数名称：ExposeSelf
  功    能：取得暴露自身。
  输入参数：无。
  返 回 值：可由核心解释的基础效果规格。
  说    明：用于游戏内容中的构造敌人攻击、防御、状态及移牌效果。
 ***************************************************************************/
inline battle::PrimitiveEffectSpec ExposeSelf() {
  return {battle::TargetBinding::Actor,
          battle::ApplyStatusSpec{battle::kVulnerableStatus, 2}};
}
/***************************************************************************
  函数名称：Stacks
  功    能：查询指定状态的层数。
  输入参数：entity：参与本次结算的实体；type：状态类型编号。
  返 回 值：该状态的层数。
  说    明：用于游戏内容中的构造敌人攻击、防御、状态及移牌效果。
 ***************************************************************************/
inline int Stacks(const battle::CombatantView& entity,
                  battle::StatusTypeId type) {
  for (const auto& status : entity.statuses) {
    if (status.type == type) return status.stacks;
  }
  return 0;
}

}  // namespace cts::content::enemy

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_ENEMYEFFECTS_H_
