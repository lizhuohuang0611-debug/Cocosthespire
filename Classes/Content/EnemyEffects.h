#ifndef COCOSTHESPIRE_CLASSES_CONTENT_ENEMYEFFECTS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_ENEMYEFFECTS_H_

#include "Core/Contracts/ContentProvider.h"
#include "Core/Contracts/StatusIds.h"

// 普通怪、精英和首领共用敌人行动的目标绑定，区别于玩家出牌的 CommandTargets。
namespace cts::content::enemy {

inline battle::PrimitiveEffectSpec Strike(int damage) {
  return {battle::TargetBinding::IntentTargets, battle::DealDamageSpec{damage}};
}
inline battle::PrimitiveEffectSpec Guard(int block) {
  return {battle::TargetBinding::Actor, battle::GainBlockSpec{block}};
}
inline battle::PrimitiveEffectSpec Apply(battle::StatusTypeId status,
                                         int stacks) {
  return {battle::TargetBinding::IntentTargets,
          battle::ApplyStatusSpec{status, stacks}};
}
inline battle::PrimitiveEffectSpec ApplySelf(battle::StatusTypeId status,
                                             int stacks) {
  return {battle::TargetBinding::Actor,
          battle::ApplyStatusSpec{status, stacks}};
}
inline battle::PrimitiveEffectSpec Strength(int amount) {
  return ApplySelf(battle::kStrengthStatus, amount);
}
inline battle::PrimitiveEffectSpec Operation(battle::EnemyOperation operation,
                                             int amount = 0) {
  return {battle::TargetBinding::Actor,
          battle::EnemyOperationSpec{operation, amount}};
}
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
inline battle::PrimitiveEffectSpec ExposeSelf() {
  return {battle::TargetBinding::Actor,
          battle::ApplyStatusSpec{battle::kVulnerableStatus, 2}};
}
inline int Stacks(const battle::CombatantView& entity,
                  battle::StatusTypeId type) {
  for (const auto& status : entity.statuses) {
    if (status.type == type) return status.stacks;
  }
  return 0;
}

}  // namespace cts::content::enemy

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_ENEMYEFFECTS_H_
