/***************************************************************************
  文件名称：StatusEffect.h
  功    能：保存战斗实体的状态记录。
  调用关系：PlayerState、EnemyState 持有；StatusSystem 读写。
  说    明：ID 从公共 StatusIds.h 取得；模型不依赖 Cocos。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_MODEL_STATUSEFFECT_H_
#define COCOSTHESPIRE_CLASSES_MODEL_STATUSEFFECT_H_

#include <cstdint>
#include <optional>

#include "Core/Contracts/StatusIds.h"

namespace cts::battle {

/***************************************************************************
  类型名称：StatusEffect
  功    能：描述某个战斗实体当前的一项状态。
  说    明：同一类型至多一条；弱化和易伤的层数即持续回合数；来源记录最近一次施加者。
 ***************************************************************************/
struct StatusEffect {
  StatusTypeId type{};
  std::int32_t stacks = 0;
  std::optional<std::uint32_t> remainingTurns;
  std::optional<EntityId> source;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_MODEL_STATUSEFFECT_H_
