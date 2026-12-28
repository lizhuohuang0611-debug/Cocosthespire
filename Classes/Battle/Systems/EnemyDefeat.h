/***************************************************************************
  文件名称：EnemyDefeat.h
  功    能：声明用于处理假死、不死、复仇及连锁爆炸的结算顺序的接口和数据类型。
  调用关系：伤害行为和战斗生命周期查询死亡结果，执行器在批次边界处理后续效果。
  说    明：假死和真正击杀分别处理，延迟判定避免群体伤害中途提前锁定胜负。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：EnemyDefeatState
  功    能：保存单个敌人的引信、假死、复仇及退场状态。
  说    明：跨行动保留，私有计时不写入公开意图。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：EnemyDefeatBatchState
  功    能：记录一批伤害中的嵌套深度、死亡及待处理爆炸。
  说    明：在整批伤害及其派生效果结束后集中处理终局。
 ***************************************************************************/
struct EnemyDefeatBatchState {
  std::uint32_t depth = 0;
  bool actorDied = false;
  bool disarmPending = false;
  std::optional<EntityId> explosionSource;
  std::vector<EntityId> pendingExplosions;
};

/***************************************************************************
  类型名称：EnemyDefeat
  功    能：处理假死、不死、复仇及连锁爆炸的结算顺序。
  说    明：通过 Initialize、BeginPhase、BeginAction 提供相关操作。
 ***************************************************************************/
class EnemyDefeat {
 public:
  /***************************************************************************
    类型名称：ZeroResult
    功    能：区分归零结果的取值。
    说    明：取值包括 TrueDeath、Handled、Fault。
   ***************************************************************************/
  enum class ZeroResult { TrueDeath, Handled, Fault };

  /***************************************************************************
    函数名称：Initialize
    功    能：初始化。
    输入参数：state：战斗状态，通过引用传入。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 EnemyDefeat 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static bool Initialize(BattleState& state);
  /***************************************************************************
    函数名称：BeginPhase
    功    能：计算步骤结果中的开始阶段。
    输入参数：context：当前行为访问状态及登记后续效果的上下文。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：由 EnemyDefeat 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static StepResult BeginPhase(ActionContext& context);
  /***************************************************************************
    函数名称：BeginAction
    功    能：计算步骤结果中的开始行为。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；id：实体编号。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：由 EnemyDefeat 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static StepResult BeginAction(ActionContext& context, EntityId id);

  // 生命周期在扣血后、登记击杀前查询；Boss 转阶段仍由核心单独判断。
  /***************************************************************************
    函数名称：IsTrueKill
    功    能：判断是否真实击杀。
    输入参数：state：战斗状态；enemy：敌人状态。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 EnemyDefeat 当前保存的数据。
   ***************************************************************************/
  static bool IsTrueKill(const BattleState& state, const EnemyState& enemy);
  /***************************************************************************
    函数名称：WillGhoulFeign
    功    能：判断食尸鬼在当前战况下是否进入假死。
    输入参数：state：战斗状态；enemy：敌人状态。
    返 回 值：符合假死条件时为 true，否则为 false。
    说    明：死亡处理据此区分假死和真正击杀。
   ***************************************************************************/
  static bool WillGhoulFeign(const BattleState& state, const EnemyState& enemy);
  /***************************************************************************
    函数名称：IsFeigning
    功    能：判断是否假死。
    输入参数：enemy：敌人状态。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 EnemyDefeat 当前保存的数据。
   ***************************************************************************/
  static bool IsFeigning(const EnemyState& enemy);
  /***************************************************************************
    函数名称：UndyingRemaining
    功    能：取得不死剩余。
    输入参数：enemy：敌人状态。
    返 回 值：不死剩余。
    说    明：由 EnemyDefeat 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static int UndyingRemaining(const EnemyState& enemy);
  // 胜利锁定时终止尚未到期的假死；不追补击杀归属。
  /***************************************************************************
    函数名称：RetirePendingGhouls
    功    能：退场待处理食尸鬼。
    输入参数：state：战斗状态，通过引用传入。
    返 回 值：无。
    说    明：由 EnemyDefeat 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  static void RetirePendingGhouls(BattleState& state);
  /***************************************************************************
    函数名称：OnZero
    功    能：处理归零时的回调。
    输入参数：state：战斗状态，通过引用传入；request：本次请求。
    返 回 值：归零结果。
    说    明：查询 EnemyDefeat 当前保存的数据。
   ***************************************************************************/
  static ZeroResult OnZero(BattleState& state, const DamageRequest& request);
  /***************************************************************************
    函数名称：AfterHit
    功    能：之后命中。
    输入参数：state：战斗状态，通过引用传入；request：本次请求；result：上一步的处理结果。
    返 回 值：无。
    说    明：查询 EnemyDefeat 当前保存的数据。
   ***************************************************************************/
  static void AfterHit(BattleState& state, const DamageRequest& request,
                       const DamageResult& result);
  /***************************************************************************
    函数名称：DefersOutcome
    功    能：延迟胜负。
    输入参数：state：战斗状态。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 EnemyDefeat 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static bool DefersOutcome(const BattleState& state);
  /***************************************************************************
    函数名称：DeferOutcome
    功    能：延迟胜负。
    输入参数：state：战斗状态，通过引用传入；actorDied：是否施放者死亡。
    返 回 值：无。
    说    明：由 EnemyDefeat 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  static void DeferOutcome(BattleState& state, bool actorDied);

  // 伤害动作执行既有钩子之后调用。连爆与复仇均在必要的批次边界收尾。
  /***************************************************************************
    函数名称：AfterDamage
    功    能：取得之后伤害。
    输入参数：context：当前行为访问状态及登记后续效果的上下文。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：由 EnemyDefeat 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static StepResult AfterDamage(ActionContext& context);
  // 依赖顺序：整个群伤及其实际派生效果 -> 复仇/终局 -> 调用方的下一段。
  /***************************************************************************
    函数名称：NeedsBatch
    功    能：需要批次。
    输入参数：state：战斗状态。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 EnemyDefeat 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static bool NeedsBatch(const BattleState& state);
  /***************************************************************************
    函数名称：ScheduleBatch
    功    能：安排批次。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；actions：待执行的行为序列，按值移交所有权。
    返 回 值：无。
    说    明：由 EnemyDefeat 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  static void ScheduleBatch(ActionContext& context,
                            std::vector<std::unique_ptr<GameAction>> actions);

 private:
  /***************************************************************************
    函数名称：ResolveExplosion
    功    能：计算步骤结果中的结算爆炸。
    输入参数：context：当前行为访问状态及登记后续效果的上下文。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：由 EnemyDefeat 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static StepResult ResolveExplosion(ActionContext& context);
};

}  // namespace cts::battle

#endif
