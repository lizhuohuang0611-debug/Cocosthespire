/***************************************************************************
  文件名称：EnemyState.h
  功    能：保存敌人的生命、意图、行动计划及特殊机制进度。
  调用关系：由 BattleState 按站位保存，EnemyPlanning 生成计划，伤害与死亡系统更新生命状态。
  说    明：公开意图与内部计划分别保存，转阶段沿用实体 ID。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_MODEL_ENEMY_STATE_H_
#define COCOSTHESPIRE_CLASSES_MODEL_ENEMY_STATE_H_

#include "Common/Ids.h"
#include "Battle/Systems/EnemyDefeat.h"
#include <vector>

#include "Model/StatusEffect.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

/***************************************************************************
  类型名称：EnemyState
  功    能：维护全体玩家共享的单个敌人状态。
  说    明：规划系统维护意图和计划，状态系统维护效果层数，执行前需核对目标。
 ***************************************************************************/
struct EnemyState {
  EntityId entity{};
  int hp = 0;
  int maxHp = 0;
  int block = 0;

  // 假死者同样是零生命，不参与常规行动、选目标或存活计数。
  /***************************************************************************
    函数名称：isAlive
    功    能：判断该实体是否存活。
    输入参数：无。
    返 回 值：生命值大于零时为 true，否则为 false。
    说    明：从当前生命值推导，避免维护独立的存活标记。
   ***************************************************************************/
  bool isAlive() const noexcept { return hp > 0; }

  // 本实体的状态记录；由 StatusSystem 统一维护。
  StatusEffects statuses;

  // 已公布意图的内部数据；供快照和意图变更事件读取。
  std::optional<EnemyIntent> intent{};

  // 与意图配对的可信计划，执行时重新核对存活目标。
  std::optional<EnemyPlan> plannedMove{};
  // 只有配置了第二生命的敌人可转阶段；始终使用原实体 ID。
  std::optional<std::int32_t> secondPhaseHp;
  std::uint32_t phase = 1;
  // 转阶段后等待强制开场行动，实际执行时才清除。
  bool phaseOpeningPending = false;
  // 独立于 W1 和存活状态，下一轮开始时失效。
  bool dragonTransitionGuard = false;
  /***************************************************************************
    函数名称：canReceiveHostileTarget
    功    能：判断敌人是否可作为敌对操作目标。
    输入参数：无。
    返 回 值：存活且不处于巨龙转阶段保护时为 true。
    说    明：转阶段保护独立于生命值。
   ***************************************************************************/
  bool canReceiveHostileTarget() const noexcept {
    return isAlive() && !dragonTransitionGuard;
  }

  BossMechanic mechanic = BossMechanic::None;
  // 借用内容库的首领策略，随本场战斗使用；随从通过实体编号关联首领。
  const IEnemyPolicy* bossPolicy = nullptr;
  std::optional<EntityId> bossParent;
  std::uint32_t lastExecutedMove = 0;
  CardClass lastPlayedClass = CardClass::Other;
  bool attackHpLostThisMove = false;
  int completedNaps = 0;
  int crownHpLostThisRound = 0;

  MonsterMechanic monster = MonsterMechanic::None;
  const IEnemyPolicy* monsterPolicy = nullptr;
  // 行动轮次用于判断本轮是否已行动，招式轮次供其他敌人读取上轮行为。
  std::uint32_t monsterActionRound = 0;
  std::uint32_t monsterLastMoveRound = 0;
  // 上次攻击是否命中，尚无记录时为空。
  std::optional<bool> monsterPreviousHit;
  // 清除格挡前的数值供敌方反应读取，轮初重置。
  std::optional<int> monsterShieldBeforeClear;
  // 本轮受击次数和单次最大攻击失血量按轮清零，反伤值在招式执行时更新。
  int monsterFuryHits = 0;
  int monsterMaxAttackLoss = 0;
  int monsterReflection = 0;
  unsigned monsterCrossedHealth = 0;
  bool monsterChampionPending = false;
  bool monsterEnraged = false;
  bool monsterAwakened = false;
  bool monsterEscaped = false;
  // 假死、引爆等死亡机制的进度随实体保存，跨伤害批次保留。
  EnemyDefeatState defeat;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_MODEL_ENEMY_STATE_H_
