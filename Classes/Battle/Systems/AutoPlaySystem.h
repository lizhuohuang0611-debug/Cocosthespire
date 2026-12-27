#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_AUTO_PLAY_SYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_AUTO_PLAY_SYSTEM_H_

#include <memory>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

// 在当前行为链中逐张尝试堆顶牌。useX 时首次执行读取所属出牌的 X，加上 count。
// 不进入手牌、不扣能量；选牌等待和剩余张数由原执行器的计划栈保存。
std::unique_ptr<GameAction> MakeAutoPlayAction(EntityId actor,
                                               AutoPlaySpec spec,
                                               const ContentRegistry& registry);

// 仅由主动选弃、实抽及相应的轮末/牌面响应登记；子计划执行时重验原实例和牌区。
void QueueSly(ActionContext& context, EntityId actor, CardInstanceId card);
void QueueDrawnStrike(ActionContext& context, EntityId actor,
                      CardInstanceId card);
void QueueExhaustedAtEnd(ActionContext& context, EntityId actor);
void QueueRandomAttack(ActionContext& context, EntityId actor);
void QueueExhaustedShivs(ActionContext& context, EntityId actor,
                         EntityId target, bool upgrade);

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_AUTO_PLAY_SYSTEM_H_
