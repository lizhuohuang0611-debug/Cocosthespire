#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EVENT_RELIC_RUNTIME_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EVENT_RELIC_RUNTIME_H_

#include <cstdint>
#include <optional>
#include <vector>

#include "Common/Ids.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

class ActionContext;
struct BattleState;
struct DamageRequest;
struct DamageResult;
struct PlayerState;

// 每席位独立，开战从配置复制所有权；资格和临时状态均不跨战。
struct EventRelicState {
  enum class ShiftTag { WaitingForStrike, WaitingForDefend, Spent };
  struct AttackSegments {
    std::uint64_t execution;
    int count = 0;
  };

  std::uint8_t owned = 0;
  bool lanternUsed = false;
  ShiftTag shiftTag = ShiftTag::WaitingForStrike;
  bool saltCrystalUsed = false;
  bool saltCrystalReady = false;
  std::uint64_t saltCrystalExecution = 0;
  std::optional<CardInstanceId> slowNeedleCard;
  bool slowNeedleOffered = false;
  std::uint32_t gearRound = 0;
  std::vector<AttackSegments> gearAttacks;
  bool featherBraceUsed = false;
  std::uint32_t ashSealRound = 0;
};

namespace EventRelicRuntime {

// 仅正式专属遗物；临时事件收益及 ER06/ER08 继续使用原有路径。
void Install(EventRelicState& relics, RelicDefinitionId id);

// 传本次实际洗回的批次，不传当前抽牌堆的其他实例。
void QueueAfterReshuffle(ActionContext& context, PlayerId owner,
                         const std::vector<CardInstanceId>& shuffled);
void OnEnergyPaid(ActionContext& context, PlayerState& player, int before,
                  int after);

// 每次实际执行（含自动出牌、重放）有独立 executionNumber。收尾必须排在其重放之前。
void OnCardExecutionStarted(ActionContext& context, PlayerState& player,
                            CardInstanceId card, CardClass kind);
void QueueCardExecutionFinished(ActionContext& context,
                                const PlayerState& player, CardClass kind);

// 仅真实牌面攻击，在已经算出攻击修正、实际扣盾扣血之前调用；返回本段最终请求值。
int CardAttackDamage(BattleState& state, EntityId actor, EntityId target,
                     int amount);
void OnDamageResolved(BattleState& state, const DamageRequest& request,
                      const DamageResult& result);

// 在回合末手牌伤害后选牌；清手时保留选中的实例，虚无仍按既有优先级处理。
void QueueEndTurn(ActionContext& context, PlayerId owner);
bool RetainsForCleanup(const PlayerState& player, CardInstanceId card,
                       std::uint32_t round);
void OnTurnStarting(BattleState& state, PlayerState& player,
                    const std::vector<CardDefinition>& cards);

// 调用点必须是主动消耗且实际移动成功；不用于虚无或清理。
void OnActiveExhaust(ActionContext& context, EntityId actor,
                     CardInstanceId card);

}  // namespace EventRelicRuntime
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_EVENT_RELIC_RUNTIME_H_
