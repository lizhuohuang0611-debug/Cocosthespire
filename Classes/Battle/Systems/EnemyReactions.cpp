/***************************************************************************
  文件名称：EnemyReactions.cpp
  功    能：处理敌方受击、死亡、出牌和行动前后的反应。
  调用关系：PlayCardAction、BattleLifecycle、BattleSystem 引用本文件的实现，
            主要使用 DamageResolver、EnemyPlanning、StatusSystem 中的声明。
  说    明：轮内计数在新轮开始时清零，跨轮记录供下一次决策读取。
 ***************************************************************************/
#include "Battle/Systems/EnemyReactions.h"

#include <algorithm>
#include <limits>
#include <random>

#include "Battle/Systems/DamageResolver.h"
#include "Battle/Systems/EnemyPlanning.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace cts::battle::EnemyReactions {
namespace {
/***************************************************************************
  类型名称：Rule
  功    能：简写普通敌人机制类型。
  说    明：用于区分反应规则和计划刷新条件。
 ***************************************************************************/
using Rule = MonsterMechanic;

/***************************************************************************
  函数名称：Add
  功    能：为敌人施加自身状态。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入；status：状态效果；
            stacks：本次涉及的状态层数。
  返 回 值：施加状态未发生故障时为 true。
  说    明：敌人同时作为来源和目标，状态系统报告故障时返回 false。
 ***************************************************************************/
bool Add(BattleState& state, EnemyState& enemy, StatusTypeId status,
         int stacks) {
  return StatusSystem::Apply(state, enemy.entity, enemy.entity, status,
                             stacks) != StatusResult::Fault;
}

/***************************************************************************
  函数名称：Wake
  功    能：唤醒休眠敌人。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入。
  返 回 值：已唤醒或无需唤醒时为 true，状态移除失败时为 false。
  说    明：只处理仍存活且尚未唤醒的敌人，记录唤醒并移除休眠状态。
 ***************************************************************************/
bool Wake(BattleState& state, EnemyState& enemy) {
  if (!enemy.isAlive() || enemy.monsterAwakened) return true;
  enemy.monsterAwakened = true;
  return StatusSystem::Remove(state, enemy.entity, kDormantStatus,
                              std::nullopt) != StatusResult::Fault &&
         StatusSystem::Remove(state, enemy.entity, kMetallicizeStatus,
                              std::nullopt) != StatusResult::Fault;
}

constexpr unsigned kHearingThreshold = 3;

/***************************************************************************
  函数名称：Listening
  功    能：判断听觉敌人是否仍能响应本轮出牌。
  输入参数：state：战斗状态；enemy：敌人状态。
  返 回 值：仍能响应出牌时为 true。
  说    明：检查存活、机制、行动轮次及听觉状态。
 ***************************************************************************/
bool Listening(const BattleState& state, const EnemyState& enemy) {
  return enemy.isAlive() && enemy.monster == Rule::Hearing &&
         enemy.monsterActionRound != state.stamp.round &&
         StatusSystem::Stacks(state, enemy.entity, kHearingStatus).value_or(0) >
             0;
}

/***************************************************************************
  函数名称：HeardThirdCard
  功    能：判断是否有玩家达到听觉出牌阈值。
  输入参数：state：战斗状态。
  返 回 值：至少一名玩家达到阈值时为 true。
  说    明：逐席检查本轮计数，队友的出牌次数不合并。
 ***************************************************************************/
bool HeardThirdCard(const BattleState& state) {
  return std::any_of(
      state.monsterHearingPlaysThisRound.begin(),
      state.monsterHearingPlaysThisRound.end(),
      [](const auto& seat) { return seat.second >= kHearingThreshold; });
}

/***************************************************************************
  函数名称：ChampionThreshold
  功    能：计算冠军的下一生命阈值。
  输入参数：enemy：敌人状态。
  返 回 值：冠军阈值。
  说    明：按已跨越的阈值数取最大生命的四分之三、二分之一或四分之一，向上取整。
 ***************************************************************************/
int ChampionThreshold(const EnemyState& enemy) {
  return static_cast<int>(
      (static_cast<long long>(3 - enemy.monsterCrossedHealth) * enemy.maxHp +
       3) /
      4);
}
}  // namespace

/***************************************************************************
  函数名称：OpeningHp
  功    能：计算敌人的入场生命值。
  输入参数：definition：内容库中的定义；seed：用于复现随机序列的种子；slot：目标槽位的索引；
            playerCount：参与人数；multiplier：以十分之一为单位的倍率分子。
  返 回 值：开场生命值。
  说    明：蝙蝠和感染随从用种子与站位独立抽取基础值，其他敌人按定义及倍率处理。
 ***************************************************************************/
int OpeningHp(const EnemyDefinition& definition, std::uint64_t seed,
              std::size_t slot, std::size_t playerCount, int multiplier) {
  const bool bat = definition.monster == Rule::BatSwarm;
  if (!bat && definition.monster != Rule::InfectionMinion) {
    if (multiplier == kEnemyScalingDenominator) return definition.maxHp;
    return ScaleEnemyValue(definition.soloMaxHp.value_or(definition.maxHp),
                           multiplier);
  }
  const int minimumHp = bat ? 13 : 21;
  // 用开战种子和站位独立抽取；单/双人用同一个单人值，重试不会推进其他随机流。
  std::seed_seq opening{
      static_cast<std::uint32_t>(seed), static_cast<std::uint32_t>(seed >> 32),
      bat ? std::uint32_t{0x42415448} : std::uint32_t{0x52415448},
      static_cast<std::uint32_t>(slot)};
  std::mt19937_64 random(opening);
  // 2^64 % 3 == 1；拒绝 0，避免取模偏差和库实现不同导致的分布差异。
  std::uint64_t roll;
  do {
    roll = random();
  } while (roll == 0);
  const int hp = minimumHp + static_cast<int>(roll % 3);
  if (multiplier != kEnemyScalingDenominator)
    return ScaleEnemyValue(hp, multiplier);
  return playerCount == 2 ? (hp * 9 + 4) / 5 : hp;
}

/***************************************************************************
  函数名称：LimitHpLoss
  功    能：限制冠军单次生命损失。
  输入参数：enemy：敌人状态；hpLoss：生命值损失。
  返 回 值：上限生命值损失。
  说    明：待处理阈值期间阻止继续失血，跨过全部阈值后恢复普通结算。
 ***************************************************************************/
int LimitHpLoss(const EnemyState& enemy, int hpLoss) {
  if (enemy.monster != Rule::Champion) return hpLoss;
  if (enemy.monsterChampionPending) return 0;
  if (enemy.monsterCrossedHealth >= 3) return hpLoss;
  return std::min(hpLoss, std::max(0, enemy.hp - ChampionThreshold(enemy)));
}

/***************************************************************************
  函数名称：BeginRound
  功    能：重置普通敌人的轮内反应记录。
  输入参数：state：战斗状态，通过引用传入。
  返 回 值：无。
  说    明：清空全队出牌历史和逐席听觉计数，并重置受击统计及清盾前记录。
 ***************************************************************************/
void BeginRound(BattleState& state) {
  state.monsterPlayedThisRound.clear();
  state.monsterHearingPlaysThisRound.clear();
  for (auto& enemy : state.enemies) {
    enemy.monsterFuryHits = 0;
    enemy.monsterMaxAttackLoss = 0;
    enemy.monsterShieldBeforeClear.reset();
  }
}

/***************************************************************************
  函数名称：BaseEnergy
  功    能：按摆钟敌人的存活状态调整基础能量。
  输入参数：state：战斗状态；base：修正前的基础值。
  返 回 值：基础值能量。
  说    明：从第 2 轮起每三轮依次减少一、减少一、增加一，结果限制在有效范围内。
 ***************************************************************************/
int BaseEnergy(const BattleState& state, int base) {
  if (state.stamp.round < 2 || std::none_of(
                                   state.enemies.begin(), state.enemies.end(),
                                   [](const auto& e) {
                                     return e.isAlive() &&
                                            e.monster == Rule::Pendulum;
                                   }))
    return base;
  const bool extra = (state.stamp.round - 2) % 3 == 2;
  return extra ? base + (base < std::numeric_limits<int>::max())
               : std::max(0, base - 1);
}

/***************************************************************************
  函数名称：RecordCardPlay
  功    能：登记普通敌人关注的出牌记录。
  输入参数：state：战斗状态，通过引用传入；card：卡牌实例编号。
  返 回 值：记录及必要的敌方反应成功时为 true。
  说    明：模仿机制按全队顺序记录，听觉机制按席位独立计数。
 ***************************************************************************/
bool RecordCardPlay(BattleState& state, CardInstanceId card) {
  const auto hasLiving = [&](Rule rule) {
    return std::any_of(
        state.enemies.begin(), state.enemies.end(),
        [rule](const auto& e) { return e.isAlive() && e.monster == rule; });
  };
  const bool imitate = hasLiving(Rule::Imitate);
  const bool hearing =
      state.stamp.round != 0 && !HeardThirdCard(state) &&
      std::any_of(state.enemies.begin(), state.enemies.end(),
                  [&](const auto& enemy) { return Listening(state, enemy); });
  if (!imitate && !hearing && !hasLiving(Rule::Discipline)) return true;
  const auto found =
      std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                   [card](const auto& entry) { return entry.id == card; });
  if (found == state.cardInstances.end()) return false;
  const auto* player = state.findPlayer(found->owner);
  if (!player) return false;
  if (imitate) state.monsterPlayedThisRound.push_back(found->definition);
  const bool hearingTriggered =
      hearing &&
      ++state.monsterHearingPlaysThisRound[player->player] == kHearingThreshold;
  for (auto& enemy : state.enemies) {
    if (!enemy.isAlive()) continue;
    if (hearingTriggered && Listening(state, enemy)) {
      // 立即消耗循声；本轮席位计数保留触发，供后续意图刷新与退场换目标使用。
      if (StatusSystem::Remove(state, enemy.entity, kHearingStatus,
                               std::nullopt) == StatusResult::Fault ||
          !EnemyPlanning::RefreshMonster(state, enemy))
        return false;
    }
    if (enemy.monster == Rule::Imitate &&
        !EnemyPlanning::RefreshMonster(state, enemy))
      return false;
    if (enemy.monster != Rule::Discipline || state.stamp.round == 0 ||
        enemy.monsterActionRound == state.stamp.round)
      continue;
    // 轮初抽牌触发的自动出牌可能先于新意图；用本轮禁令，不能误读上一轮意图。
    const auto window = (state.stamp.round - 1) % 4;
    const auto kind = player->resolvingClass;
    // 预告保留同一招式的基础段数，展示层从同帧力量状态计算当前伤害。
    if (((window == 0 && kind == CardClass::Attack) ||
         (window == 1 && kind == CardClass::Skill)) &&
        !Add(state, enemy, kStrengthStatus, 2))
      return false;
  }
  return true;
}

/***************************************************************************
  函数名称：MirrorLeader
  功    能：定位镜像敌人对应的剑士。
  输入参数：state：战斗状态；mirror：镜像。
  返 回 值：敌人状态指针，未找到时返回 nullptr。
  说    明：按站位查找镜像之前最近的剑士，返回值借用敌人容器。
 ***************************************************************************/
const EnemyState* MirrorLeader(const BattleState& state,
                               const EnemyState& mirror) {
  const EnemyState* leader = nullptr;
  for (const auto& ally : state.enemies) {
    if (&ally == &mirror) return leader;
    if (ally.monster == Rule::Swordsman) leader = &ally;
  }
  return nullptr;
}

/***************************************************************************
  函数名称：Facts
  功    能：收集敌人决策所需的当前战斗信息。
  输入参数：state：战斗状态；enemy：敌人状态。
  返 回 值：怪物事实。
  说    明：按敌人机制提取出牌、受击和同伴行动记录，供策略读取。
 ***************************************************************************/
MonsterFacts Facts(const BattleState& state, const EnemyState& enemy) {
  MonsterFacts facts;
  facts.previousHit = enemy.monsterPreviousHit;
  if (enemy.monster == Rule::Imitate)
    facts.played = state.monsterPlayedThisRound;
  if (enemy.monster == Rule::Hearing)
    facts.heardThirdCard = HeardThirdCard(state);
  facts.awakened = enemy.monsterAwakened;
  facts.reflectedLoss = enemy.monsterReflection;
  facts.enraged = enemy.monsterEnraged;
  facts.crossedThreshold = enemy.monsterChampionPending;
  if (enemy.monster == Rule::ShieldBash) {
    facts.shieldBeforeClear =
        EnemyBaseValue(enemy.monsterShieldBeforeClear.value_or(enemy.block),
                       state.enemyScalingMultiplier);
  }
  facts.firstRound = enemy.defeat.firstRound;
  facts.skipped = enemy.defeat.skipAction;
  if (enemy.monster == Rule::Barrel && enemy.defeat.fuseRound != 0) {
    const auto fuse = enemy.defeat.fuseRound;
    if (fuse <= state.stamp.round)
      facts.barrelCue = MonsterFacts::BarrelCue::Hissing;
    else if (fuse - state.stamp.round == 1)
      facts.barrelCue = MonsterFacts::BarrelCue::Warning;
  }
  if (enemy.monster == Rule::Mirror) {
    const auto* leader = MirrorLeader(state, enemy);
    if (leader && leader->isAlive() && leader->lastExecutedMove &&
        leader->monsterLastMoveRound + 1 == state.stamp.round) {
      facts.leaderMove = leader->lastExecutedMove;
    }
  }
  return facts;
}

/***************************************************************************
  函数名称：ReplansOnBoardChange
  功    能：判断普通敌人是否需要随战局变化重新规划。
  输入参数：rule：限制候选和选择数量的规则。
  返 回 值：机制要求随战局变化重新规划时为 true。
  说    明：按机制类型筛选，实际刷新仍需检查行动状态。
 ***************************************************************************/
bool ReplansOnBoardChange(Rule rule) {
  switch (rule) {
    case Rule::Overload:
    case Rule::Supply:
    case Rule::Sleep:
    case Rule::Bell:
    case Rule::ProtectThief:
    case Rule::ShieldBash:
    case Rule::Escort:
    case Rule::Enrage:
    case Rule::Judgment:
    case Rule::Train:
    case Rule::Champion:
    case Rule::Imbalance:
    case Rule::Mirror:
      return true;
    default:
      return false;
  }
}

/***************************************************************************
  函数名称：RefreshLiving
  功    能：刷新受战局变化影响的存活敌人。
  输入参数：state：战斗状态，通过引用传入。
  返 回 值：所有必要的刷新均成功时为 true。
  说    明：按站位检查需要重新规划的机制，任一刷新失败即返回 false。
 ***************************************************************************/
bool RefreshLiving(BattleState& state) {
  for (auto& enemy : state.enemies) {
    if (enemy.isAlive() && ReplansOnBoardChange(enemy.monster) &&
        !EnemyPlanning::RefreshMonster(state, enemy))
      return false;
  }
  return true;
}

/***************************************************************************
  函数名称：AfterDamage
  功    能：处理普通敌人的受击和命中反应。
  输入参数：state：战斗状态，通过引用传入；request：本次请求；hit：本次命中。
  返 回 值：命中反应处理完成或无需处理时为 true。
  说    明：跳过未结算的命中，按实际失血更新攻击记录及阈值状态。
 ***************************************************************************/
bool AfterDamage(BattleState& state, const DamageRequest& request,
                 const DamageResult& hit) {
  if (hit.skipped) return true;
  if (request.kind == DamageKind::Attack && hit.hp_lost > 0 && request.source) {
    auto* source = state.findEnemy(*request.source);
    if (source && source->isAlive() && !state.findEnemy(request.target)) {
      if (source->monster == Rule::Probe && source->lastExecutedMove % 10 == 1)
        source->monsterPreviousHit = true;
      if (source->monster == Rule::Drain &&
          source->lastExecutedMove % 10 == 2) {
        const auto healing = ScaleEnemyValue(4, state.enemyScalingMultiplier);
        source->hp += std::min(healing, source->maxHp - source->hp);
      }
    }
  }
  auto* enemy = state.findEnemy(request.target);
  if (!enemy || !enemy->isAlive()) return true;
  const auto move = enemy->intent ? enemy->intent->moveId % 10 : 0;
  const bool pending = enemy->monsterActionRound != state.stamp.round;
  if (hit.hp_lost > 0) {
    if (enemy->monster == Rule::Sleep && !Wake(state, *enemy)) return false;
    if (enemy->monster == Rule::Enrage && !enemy->monsterEnraged &&
        2LL * enemy->hp <= enemy->maxHp) {
      enemy->monsterEnraged = true;
      if (!Add(state, *enemy, kStrengthStatus, 3)) return false;
    }
    if (enemy->monster == Rule::Champion && !enemy->monsterChampionPending &&
        enemy->monsterCrossedHealth < 3 &&
        enemy->hp == ChampionThreshold(*enemy)) {
      ++enemy->monsterCrossedHealth;
      enemy->monsterChampionPending = true;
      if (!Add(state, *enemy, kStrengthStatus, 2)) return false;
    }
    if (request.kind == DamageKind::Attack && pending && move == 1 &&
        enemy->monster == Rule::Reflection) {
      enemy->monsterMaxAttackLoss =
          std::max(enemy->monsterMaxAttackLoss, hit.hp_lost);
    }
    if (request.kind == DamageKind::Attack && pending && move == 2 &&
        enemy->monster == Rule::Fury && enemy->monsterFuryHits < 3) {
      ++enemy->monsterFuryHits;
      if (!Add(state, *enemy, kTemporaryStrengthStatus, 2)) return false;
    }
  }
  return (hit.block_absorbed == 0 && hit.hp_lost == 0) || RefreshLiving(state);
}

/***************************************************************************
  函数名称：AfterEnemyDeath
  功    能：处理普通敌人死亡后的联动。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态。
  返 回 值：唤醒和刷新等必要处理均成功时为 true。
  说    明：钟死亡时检查首位休眠敌人，随后刷新受影响的存活敌人。
 ***************************************************************************/
bool AfterEnemyDeath(BattleState& state, const EnemyState& enemy) {
  if (enemy.monster == Rule::Bell && !state.enemies.empty() &&
      state.enemies.front().monster == Rule::Sleep &&
      !Wake(state, state.enemies.front()))
    return false;
  return RefreshLiving(state);
}

/***************************************************************************
  函数名称：BeforeMove
  功    能：更新普通敌人行动前的状态。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入；plan：待执行的计划。
  返 回 值：行动前状态更新成功时为 true。
  说    明：记录本轮已行动，按招式类型初始化命中记录。
 ***************************************************************************/
bool BeforeMove(BattleState& state, EnemyState& enemy, const EnemyPlan& plan) {
  const auto move = plan.moveId % 10;
  enemy.monsterActionRound = state.stamp.round;
  if (enemy.monster == Rule::Probe && move == 1)
    enemy.monsterPreviousHit = false;
  if (enemy.monster == Rule::Pride && enemy.hp == enemy.maxHp &&
      !Add(state, enemy, kStrengthStatus, 2))
    return false;
  if (enemy.monster == Rule::Judgment && move == 4 &&
      StatusSystem::Remove(state, enemy.entity, kArtifactStatus, 1) ==
          StatusResult::Fault)
    return false;
  return true;
}

/***************************************************************************
  函数名称：AfterMove
  功    能：更新普通敌人招式结束后的记录。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入；id：实际执行的招式编号。
  返 回 值：招式记录及后续反应处理成功时为 true。
  说    明：登记上次实际行动轮次，按反射招式更新反伤量。
 ***************************************************************************/
bool AfterMove(BattleState& state, EnemyState& enemy, std::uint32_t id) {
  const auto move = id % 10;
  enemy.monsterLastMoveRound = state.stamp.round;
  if (enemy.monster == Rule::Reflection && move == 1)
    enemy.monsterReflection = enemy.monsterMaxAttackLoss;
  if (enemy.monster == Rule::Champion && move == 4)
    enemy.monsterChampionPending = false;
  if (enemy.monster == Rule::Reflection && move == 2)
    enemy.monsterReflection = 0;
  if (enemy.monster == Rule::Bell && move == 2 && !state.enemies.empty() &&
      state.enemies.front().monster == Rule::Sleep) {
    if (!Wake(state, state.enemies.front())) return false;
    return RefreshLiving(state);
  }
  return true;
}
}  // namespace cts::battle::EnemyReactions
