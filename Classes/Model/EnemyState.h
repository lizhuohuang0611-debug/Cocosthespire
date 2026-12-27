#ifndef COCOSTHESPIRE_CLASSES_MODEL_ENEMY_STATE_H_
#define COCOSTHESPIRE_CLASSES_MODEL_ENEMY_STATE_H_

#include "Common/Ids.h"
#include "Battle/Systems/EnemyDefeat.h"
#include <vector>

#include "Model/StatusEffect.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle
{

    // 存储所有参战玩家共享的一名敌人的战斗状态。
    // 敌人 AI、行动意图和状态效果将在后续阶段加入。
    struct EnemyState
    {
        EntityId entity{};
        int hp = 0;
        int maxHp = 0;
        int block = 0;

        // 假死者同样是零生命，不参与常规行动、选目标或存活计数。
        bool isAlive() const noexcept { return hp > 0; }

  // 本实体的状态记录；由 StatusSystem 统一维护。
  StatusEffects statuses;

  // 已公布意图的内部数据；P5 负责快照及变更事件。
  std::optional<EnemyIntent> intent{};

  // 与意图配对的可信计划，执行时重新核对存活目标。
  std::optional<EnemyPlan> plannedMove{};
  // 只有配置了第二生命的敌人可转阶段；始终使用原实体 ID。
  std::optional<std::int32_t> secondPhaseHp;
  std::uint32_t phase = 1;
  bool phaseOpeningPending = false;
  // Independent of W1 and liveness; expires at the next round boundary.
  bool dragonTransitionGuard = false;
  bool canReceiveHostileTarget() const noexcept { return isAlive() && !dragonTransitionGuard; }

  BossMechanic mechanic = BossMechanic::None;
  const IEnemyPolicy* bossPolicy = nullptr;
  std::optional<EntityId> bossParent;
  std::uint32_t lastExecutedMove = 0;
  CardClass lastPlayedClass = CardClass::Other;
  bool attackHpLostThisMove = false;
  int completedNaps = 0;
  int crownHpLostThisRound = 0;

  MonsterMechanic monster = MonsterMechanic::None;
  const IEnemyPolicy* monsterPolicy = nullptr;
  std::uint32_t monsterActionRound = 0;
  std::uint32_t monsterLastMoveRound = 0;
  std::optional<bool> monsterPreviousHit;
  std::optional<int> monsterShieldBeforeClear;
  int monsterFuryHits = 0;
  int monsterMaxAttackLoss = 0;
  int monsterReflection = 0;
  unsigned monsterCrossedHealth = 0;
  bool monsterChampionPending = false;
  bool monsterEnraged = false;
  bool monsterAwakened = false;
  bool monsterEscaped = false;
  EnemyDefeatState defeat;
};

} // namespace cts::battle

#endif // COCOSTHESPIRE_CLASSES_MODEL_ENEMY_STATE_H_
