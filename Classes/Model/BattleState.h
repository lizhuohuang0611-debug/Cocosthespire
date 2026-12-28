/***************************************************************************
  文件名称：BattleState.h
  功    能：汇总一场战斗的实体、卡牌实例、随机流和事件。
  调用关系：由 BattleSystem 的会话持有，行为通过 ActionContext 访问。
  说    明：玩家和敌人按值保存，牌区只登记实例 ID，外部读取发布后的 BattleSnapshot。
 ***************************************************************************/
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

namespace cts::battle {

// 持有单场战斗的权威状态。这是核心内部的数据模型，
// 并非提供给 UI 或网络客户端的只读快照。
/***************************************************************************
  类型名称：BattleState
  功    能：集中持有单场战斗的权威数据。
  说    明：实体按席位或站位排列，卡牌实例全场统一编号，内容库由外部持有。
 ***************************************************************************/
struct BattleState {
  // 按值持有待发布事件；临时状态副本不会向真实战斗发事件。
  BattleEventDispatcher events;
  BattleViewStamp stamp{};
  BattlePhase phase = BattlePhase::Initialization;
  std::optional<BattleOutcome> outcome;  // 尚未产生结果时为空。

  // 玩家按席位顺序存储，敌人按遭遇配置的站位顺序存储。
  std::vector<PlayerState> players;
  std::vector<EnemyState> enemies;

  // 统一保存本场战斗中的全部卡牌实例。
  // 玩家牌区使用实例 ID 引用这些对象。
  std::vector<CardInstance> cardInstances;

  // 返回 ID 匹配的玩家；若不存在，则返回 nullptr。
  // 返回的指针不拥有对象，vector 发生变化时可能失效。
  // 行为对象应保存 ID，并在需要时重新查找实体。
  /***************************************************************************
    函数名称：findPlayer
    功    能：按玩家 ID 查找战斗席位。
    输入参数：id：玩家身份。
    返 回 值：匹配的玩家指针，未找到时返回 nullptr。
    说    明：指针借用 players 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  PlayerState *findPlayer(PlayerId id);
  /***************************************************************************
    函数名称：findPlayer
    功    能：按玩家 ID 查找战斗席位。
    输入参数：id：玩家身份。
    返 回 值：匹配的玩家指针，未找到时返回 nullptr。
    说    明：指针借用 players 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const PlayerState *findPlayer(PlayerId id) const;

  // 返回 ID 匹配的敌人或 nullptr；指针的有效期限制与上面相同。
  /***************************************************************************
    函数名称：findEnemy
    功    能：按实体 ID 查找敌人。
    输入参数：id：实体编号。
    返 回 值：匹配的敌人指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  EnemyState *findEnemy(EntityId id);
  /***************************************************************************
    函数名称：findEnemy
    功    能：按实体 ID 查找敌人。
    输入参数：id：实体编号。
    返 回 值：匹配的敌人指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const EnemyState *findEnemy(EntityId id) const;

  // 房主独立敌人决策流，不使用任何玩家的 shuffleRandom。
  std::mt19937_64 enemyDecisionRandom{};
  // 联机合作规则开关；由 BattleSetup 传入，仅影响敌人攻击型目标选择。
  bool enemyHitsAllPlayers = false;
  // 倍率入场时固定，死亡与复活均不改变它。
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
  const ContentRegistry *content = nullptr;
  // 实际招式及全部攻击段共用一个标记，意图和轮次不参与标识。
  std::optional<EntityId> actingEnemy;
  std::uint64_t enemyActionSequence = 0;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_MODEL_BATTLE_STATE_H_
