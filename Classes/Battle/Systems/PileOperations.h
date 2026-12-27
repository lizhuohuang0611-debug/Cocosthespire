#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PILEOPERATIONS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PILEOPERATIONS_H_

#include <memory>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
// 预检只读静态规格和可信定义，非法返回空。牌区、容量、随机流在行为执行时读取。
std::unique_ptr<GameAction> MakePileOperation(EntityId actor,
                                              const PileOperationSpec& spec,
                                              const ContentRegistry& registry);
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PILEOPERATIONS_H_
