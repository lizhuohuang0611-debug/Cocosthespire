#ifndef COCOSTHESPIRE_CLASSES_MODEL_BATTLE_STATE_H_
#define COCOSTHESPIRE_CLASSES_MODEL_BATTLE_STATE_H_

#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <vector>

#include "Battle/Systems/BattleEventDispatcher.h"
#include "Battle/Systems/EnemyGold.h"
#include "Common/Ids.h"
#include "Core/Contracts/BattleTypes.h"
#include "Model/EnemyState.h"
#include "Model/PlayerState.h"
#include "Model/CardInstance.h"

namespace cts::battle
{

    // 持有单场战斗的权威状态。这是核心内部的数据模型，
    // 并非提供给 UI 或网络客户端的只读快照。
    struct BattleState
    {
        // 按值持有待发布事件；临时状态副本不会向真实战斗发事件。
        BattleEventDispatcher events;
        BattleViewStamp stamp{};
        BattlePhase phase = BattlePhase::Initialization;
        std::optional<BattleOutcome> outcome; // 尚未产生结果时为空。

        // 玩家按席位顺序存储，敌人按遭遇配置的站位顺序存储。
        std::vector<PlayerState> players;
        std::vector<EnemyState> enemies;

        // 统一保存本场战斗中的全部卡牌实例。
        // 玩家牌区使用实例 ID 引用这些对象。
        std::vector<CardInstance> cardInstances;

        // 返回 ID 匹配的玩家；若不存在，则返回 nullptr。
        // 返回的指针不拥有对象，vector 发生变化时可能失效。
        // 行为对象应保存 ID，并在需要时重新查找实体。
        PlayerState *findPlayer(PlayerId id);
        const PlayerState *findPlayer(PlayerId id) const;

        // 返回 ID 匹配的敌人或 nullptr；指针的有效期限制与上面相同。
        EnemyState *findEnemy(EntityId id);
        const EnemyState *findEnemy(EntityId id) const;

  // 房主独立敌人决策流，不使用任何玩家的 shuffleRandom。
  std::mt19937_64 enemyDecisionRandom{};
  // 联机合作规则开关；由 BattleSetup 传入，仅影响敌人攻击型目标选择。
  bool enemyHitsAllPlayers = false;
  // Fixed at admission; deaths and revivals never change the multiplier.
  int enemyScalingMultiplier = kEnemyScalingDenominator;
  std::vector<CardDefinitionId> monsterPlayedThisRound;  // 模仿：全队出牌顺序。
  std::map<PlayerId, unsigned> monsterHearingPlaysThisRound;
  std::optional<std::uint64_t> monsterPrivateSeed;
  EnemyDefeatBatchState defeatBatch;
  EnemyGold enemyGold;
  // 开局实例分配结束后设置；新实例单调递增，死亡删除也不重用编号。
  std::uint64_t nextCardInstanceId = 1;
  // 本场按需校验并登记的可信定义，不写回永久牌组或全局卡库。
  std::vector<CardDefinition> generatedCardDefinitions;
  // 借用已装配的只读注册表，供触发、报价和自动打出校验。只在本场有效。
  const ContentRegistry* content = nullptr;
  // One token for the actual move and all of its attack segments, not for the intent or round.
  std::optional<EntityId> actingEnemy;
  std::uint64_t enemyActionSequence = 0;
};

} // namespace cts::battle

#endif // COCOSTHESPIRE_CLASSES_MODEL_BATTLE_STATE_H_
