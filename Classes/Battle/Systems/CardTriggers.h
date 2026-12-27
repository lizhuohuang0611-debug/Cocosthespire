#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARDTRIGGERS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARDTRIGGERS_H_

#include <memory>
#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
struct BattleState;
struct PlayerState;

// 生成并验证本场能力、延迟效果和实例修改。旧角色/遗物钩子仍使用原安全白名单。
std::unique_ptr<GameAction> MakeCardRuleAction(
    EntityId actor, const std::vector<EntityId>& targets,
    const PrimitiveEffectSpec& effect, const ContentRegistry& registry);
std::unique_ptr<GameAction> MakePaidFixedCardTrigger(EntityId actor);
std::unique_ptr<GameAction> MakePlayedTrigger(EntityId actor, CardClass kind,
                                              CardInstanceId card);
void QueueCardTriggers(ActionContext& context, EntityId actor,
                       CardTiming timing, EntityId other = {},
                       CardClass kind = CardClass::Other,
                       CardInstanceId card = {}, EntityId attacker = {});
void OnCardExhausted(ActionContext& context, EntityId actor,
                     CardInstanceId card, bool active = true);
void OnSelectionMoved(ActionContext& context, const PlayerState& owner);
void OnRealDraw(ActionContext& context, PlayerState& owner, CardInstanceId id);
bool RecordKillReward(PlayerState& owner);
bool KeepBlock(const BattleState& state, const PlayerState& owner);
void ExpireCardTriggers(PlayerState& owner, std::uint32_t round);
}  // namespace cts::battle
#endif
