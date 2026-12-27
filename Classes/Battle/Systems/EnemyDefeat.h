#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMY_DEFEAT_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMY_DEFEAT_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "Battle/Actions/ActionTypes.h"
#include "Common/Ids.h"

namespace cts::battle {

class ActionContext;
class GameAction;
struct BattleState;
struct DamageRequest;
struct DamageResult;
struct EnemyState;

// 权威实体的跨行动状态；引信绝不用于意图、快照或公开事件。
struct EnemyDefeatState {
  std::uint32_t fuseRound = 0;
  std::uint32_t wakeRound = 0;
  std::uint32_t firstRound = 1;
  std::uint8_t undyingRemaining = 0;
  bool revengePending = false;
  bool stunned = false;
  bool skipAction = false;
  bool retired = false;
  bool disarmed = false;
};

// 仅在执行器的伤害链内有效。稳定回合边界没有尚未结算的伤害批次。
struct EnemyDefeatBatchState {
  std::uint32_t depth = 0;
  bool actorDied = false;
  bool disarmPending = false;
  std::optional<EntityId> explosionSource;
  std::vector<EntityId> pendingExplosions;
};

class EnemyDefeat {
 public:
  enum class ZeroResult { TrueDeath, Handled, Fault };

  static bool Initialize(BattleState& state);
  static StepResult BeginPhase(ActionContext& context);
  static StepResult BeginAction(ActionContext& context, EntityId id);

  // 生命周期在扣血后、登记击杀前查询；Boss 转阶段仍由核心单独判断。
  static bool IsTrueKill(const BattleState& state, const EnemyState& enemy);
  static bool WillGhoulFeign(const BattleState& state, const EnemyState& enemy);
  static bool IsFeigning(const EnemyState& enemy);
  static int UndyingRemaining(const EnemyState& enemy);
  // 胜利锁定时终止尚未到期的假死；不追补击杀归属。
  static void RetirePendingGhouls(BattleState& state);
  static ZeroResult OnZero(BattleState& state, const DamageRequest& request);
  static void AfterHit(BattleState& state, const DamageRequest& request,
                       const DamageResult& result);
  static bool DefersOutcome(const BattleState& state);
  static void DeferOutcome(BattleState& state, bool actorDied);

  // 伤害动作执行既有钩子之后调用。连爆与复仇均在必要的批次边界收尾。
  static StepResult AfterDamage(ActionContext& context);
  // 依赖顺序：整个群伤及其实际派生效果 -> 复仇/终局 -> 调用方的下一段。
  static bool NeedsBatch(const BattleState& state);
  static void ScheduleBatch(ActionContext& context,
                            std::vector<std::unique_ptr<GameAction>> actions);

 private:
  static StepResult ResolveExplosion(ActionContext& context);
};

}  // namespace cts::battle

#endif
