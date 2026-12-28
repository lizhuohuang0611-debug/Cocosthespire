/***************************************************************************
  文件名称：BossMechanics.cpp
  功    能：实现处理首领转阶段、矿石和巨龙贪婪等专属规则。
  调用关系：PlayCardAction、BattleLifecycle、BattleSystem 引用本文件的实现，
            主要使用 ActionContext、GainBlockAction、DamageResolver 中的声明。
  说    明：对应 BossMechanics.h 的接口，文件内辅助逻辑服务于处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
#include "Battle/Systems/BossMechanics.h"

#include <algorithm>
#include <limits>
#include <memory>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Systems/DamageResolver.h"
#include "Battle/Systems/EnemyPlanning.h"
#include "Battle/Systems/StatusSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "Model/BattleState.h"

namespace cts::battle::BossMechanics {
namespace {

/***************************************************************************
  函数名称：IsGreed
  功    能：判断是否贪婪。
  输入参数：enemy：敌人状态。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 enemy.isAlive。
 ***************************************************************************/
bool IsGreed(const EnemyState& enemy) {
  return enemy.mechanic == BossMechanic::Dragon && enemy.isAlive() &&
         enemy.phase == 1;
}

/***************************************************************************
  函数名称：AddSelfStatus
  功    能：添加自身状态。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入；type：状态类型编号；
            amount：本次数值变化量。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 StatusSystem::Apply。
 ***************************************************************************/
bool AddSelfStatus(BattleState& state, EnemyState& enemy, StatusTypeId type,
                   int amount) {
  return StatusSystem::Apply(state, enemy.entity, enemy.entity, type, amount) !=
         StatusResult::Fault;
}

/***************************************************************************
  函数名称：IsPlayerTurn
  功    能：判断是否玩家回合。
  输入参数：phase：当前战斗阶段。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
bool IsPlayerTurn(BattlePhase phase) {
  return phase == BattlePhase::PlayerAction ||
         phase == BattlePhase::EndTurnSettlement;
}

/***************************************************************************
  函数名称：PreparingRound
  功    能：准备轮次。
  输入参数：phase：当前战斗阶段。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
bool PreparingRound(BattlePhase phase) {
  return phase == BattlePhase::Initialization ||
         phase == BattlePhase::NextRound;
}

/***************************************************************************
  类型名称：DragonHandGuardAction
  功    能：封装巨龙手牌保护所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者。
 ***************************************************************************/
class DragonHandGuardAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：DragonHandGuardAction
    功    能：初始化 DragonHandGuardAction 对象，接收持有者。
    输入参数：owner：玩家身份。
    返 回 值：无。
    说    明：由 DragonHandGuardAction 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit DragonHandGuardAction(PlayerId owner) : owner_(owner) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进巨龙手牌保护的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、state.findPlayer、player->isAlive。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    auto* player = state.findPlayer(owner_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    if (player->isAlive() && player->dragonEndHandGuards > 0 &&
        std::any_of(state.enemies.begin(), state.enemies.end(),
                    [](const auto& enemy) {
                      return enemy.mechanic == BossMechanic::Dragon &&
                             enemy.isAlive() && enemy.phase == 2;
                    })) {
      --player->dragonEndHandGuards;
      context.scheduleFollowUp(
          std::make_unique<GainBlockAction>(player->entity, 7));
    }
    return StepCompleted{};
  }

 private:
  PlayerId owner_;
};

}  // namespace

/***************************************************************************
  函数名称：IsOre
  功    能：判断是否矿石。
  输入参数：mechanic：需要判断的特殊机制。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
bool IsOre(BossMechanic mechanic) {
  return mechanic == BossMechanic::Hematite ||
         mechanic == BossMechanic::Obsidian;
}

/***************************************************************************
  函数名称：RetireOre
  功    能：退场矿石。
  输入参数：state：战斗状态，通过引用传入；ore：矿石。
  返 回 值：无。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
void RetireOre(BattleState& state, EnemyState& ore) {
  ore.hp = ore.block = 0;
  ore.statuses.clear();
  // 实体 ID 用于保持站位；前一块矿石的目标标记不能继承给新生成的矿石。
  for (auto& player : state.players) {
    auto& marks = player.flankedEnemies;
    marks.erase(std::remove(marks.begin(), marks.end(), ore.entity),
                marks.end());
    auto& triggers = player.triggers;
    triggers.erase(std::remove_if(triggers.begin(), triggers.end(),
                                  [&](const auto& trigger) {
                                    return trigger.boundTarget == ore.entity;
                                  }),
                   triggers.end());
  }
}

/***************************************************************************
  函数名称：Initialize
  功    能：初始化。
  输入参数：state：战斗状态，通过引用传入；config：本次操作的配置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsOre、enemy.isAlive、AddSelfStatus。
 ***************************************************************************/
bool Initialize(BattleState& state, const TurnConfig& config) {
  for (auto& enemy : state.enemies) {
    const auto binding =
        std::find_if(config.enemies.begin(), config.enemies.end(),
                     [&](const auto& e) { return e.enemy == enemy.entity; });
    if (binding == config.enemies.end()) return false;
    enemy.mechanic = binding->mechanic;
    enemy.monster = binding->monster;
    enemy.monsterPolicy =
        enemy.monster != MonsterMechanic::None ? binding->policy : nullptr;
    enemy.bossPolicy =
        binding->mechanic != BossMechanic::None ? binding->policy : nullptr;
    enemy.bossParent = binding->bossParent;
    if (binding->secondPhaseHp) enemy.secondPhaseHp = binding->secondPhaseHp;
    if (IsOre(enemy.mechanic)) {
      enemy.hp = enemy.block = 0;
      enemy.statuses.clear();
      continue;
    }
    if (!enemy.isAlive()) continue;
    if (binding->openingBlock > 0) enemy.block = binding->openingBlock;
    if (binding->openingArtifact > 0 &&
        !AddSelfStatus(state, enemy, kArtifactStatus, binding->openingArtifact))
      return false;
    for (const auto& status : binding->openingStatuses) {
      if (!AddSelfStatus(state, enemy, status.status, status.stacks))
        return false;
    }
    if (enemy.mechanic == BossMechanic::Giant &&
        !AddSelfStatus(state, enemy, kBarricadeStatus, 1))
      return false;
    if (enemy.mechanic == BossMechanic::Angel &&
        !AddSelfStatus(state, enemy, kCrownStatus, 3))
      return false;
  }
  for (const auto& seat : config.seats) {
    auto* owner = state.findPlayer(seat.player);
    if (!owner) return false;
    owner->drawOnFirstHeavyAttack = seat.drawOnFirstHeavyAttack;
    for (const auto effect : seat.dragonEffects) {
      switch (effect) {
        case DragonRelicEffect::None:
          break;
        case DragonRelicEffect::G2Shield:
          owner->dragonG2Shield = true;
          break;
        case DragonRelicEffect::W1Shield:
          owner->dragonW2Shield = true;
          break;
        case DragonRelicEffect::Seal:
          owner->dragonSeal = true;
          break;
        case DragonRelicEffect::EndHandGuard:
          owner->dragonEndHandGuards = 3;
          break;
      }
    }
  }
  return true;
}

/***************************************************************************
  函数名称：AfterDamage
  功    能：之后伤害。
  输入参数：state：战斗状态，通过引用传入；request：本次请求；result：上一步的处理结果。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 state.findEnemy、enemy->isAlive、StatusSystem::Stacks。
 ***************************************************************************/
bool AfterDamage(BattleState& state, const DamageRequest& request,
                 const DamageResult& result) {
  if (result.hp_lost <= 0) return true;
  if (request.kind == DamageKind::Attack && request.source &&
      state.phase == BattlePhase::EnemyAction) {
    auto* source = state.findEnemy(*request.source);
    if (source && source->mechanic == BossMechanic::Minotaur &&
        std::any_of(state.players.begin(), state.players.end(),
                    [&](const auto& p) { return p.entity == request.target; }))
      source->attackHpLostThisMove = true;
  }
  auto* enemy = state.findEnemy(request.target);
  if (!enemy || !enemy->isAlive()) return true;
  if (enemy->mechanic == BossMechanic::Giant) {
    const auto sleeping =
        StatusSystem::Stacks(state, enemy->entity, kSleepingStatus);
    if (!sleeping) return false;
    if (*sleeping > 0) {
      if (StatusSystem::Remove(state, enemy->entity, kSleepingStatus,
                               std::nullopt) == StatusResult::Fault ||
          !AddSelfStatus(state, *enemy, kStaggeredStatus, 1))
        return false;
      if (!PreparingRound(state.phase) && enemy->intent &&
          enemy->intent->moveId == 302)
        return EnemyPlanning::RefreshBoss(state, *enemy);
    }
  } else if (enemy->mechanic == BossMechanic::Angel && state.stamp.round &&
             (IsPlayerTurn(state.phase) || PreparingRound(state.phase)) &&
             enemy->crownHpLostThisRound < 20) {
    enemy->crownHpLostThisRound +=
        std::min(result.hp_lost, 20 - enemy->crownHpLostThisRound);
    if (enemy->crownHpLostThisRound == 20) {
      if (StatusSystem::Remove(state, enemy->entity, kCrownStatus, 1) ==
          StatusResult::Fault)
        return false;
      if (!PreparingRound(state.phase) && enemy->intent &&
          enemy->intent->moveId == 603)
        return EnemyPlanning::RefreshBoss(state, *enemy);
    }
  }
  return true;
}

/***************************************************************************
  函数名称：AfterEnemyDeath
  功    能：之后敌人死亡。
  输入参数：state：战斗状态，通过引用传入；enemy：敌人状态，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsOre、RetireOre、state.events.Record。
 ***************************************************************************/
bool AfterEnemyDeath(BattleState& state, EnemyState& enemy) {
  if (enemy.mechanic == BossMechanic::Angel ||
      enemy.mechanic == BossMechanic::Taotie) {
    for (auto& follower : state.enemies) {
      if (follower.bossParent != enemy.entity) continue;
      // 退场没有伤害和击杀；群攻中后续对旧站位的命中将被存活检查跳过。
      if (IsOre(follower.mechanic)) {
        RetireOre(state, follower);
      } else {
        follower.hp = follower.block = 0;
        follower.statuses.clear();
      }
      follower.plannedMove.reset();
      if (follower.intent) {
        follower.intent.reset();
        state.events.Record(
            EnemyIntentChangedEvent{follower.entity, std::nullopt});
      }
    }
  } else if (IsOre(enemy.mechanic) && enemy.bossParent) {
    RetireOre(state, enemy);
    auto* parent = state.findEnemy(*enemy.bossParent);
    if (parent && parent->isAlive() && parent->intent &&
        parent->intent->moveId == 102 &&
        state.phase != BattlePhase::EnemyAction)
      return EnemyPlanning::RefreshBoss(state, *parent);
  }
  return true;
}

/***************************************************************************
  函数名称：RecordCardPlay
  功    能：记录牌出牌。
  输入参数：state：战斗状态，通过引用传入；type：卡牌类别。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 PreparingRound、IsPlayerTurn、enemy.isAlive。
 ***************************************************************************/
bool RecordCardPlay(BattleState& state, CardClass type) {
  if (!state.stamp.round) return true;
  const bool preparing = PreparingRound(state.phase);
  if (!preparing && !IsPlayerTurn(state.phase)) return true;
  for (auto& enemy : state.enemies) {
    if (!enemy.isAlive() || enemy.mechanic != BossMechanic::Mirror ||
        enemy.lastPlayedClass == type)
      continue;
    // 补牌等轮初效果可能自动出牌，此时首个正式意图尚未公布。
    const bool observing =
        preparing ? enemy.lastExecutedMove == 0 || enemy.lastExecutedMove == 404
                  : enemy.intent && enemy.intent->moveId == 401;
    if (!observing) continue;
    enemy.lastPlayedClass = type;
    if (!preparing && !EnemyPlanning::RefreshBoss(state, enemy)) return false;
  }
  return true;
}

/***************************************************************************
  函数名称：BeginRound
  功    能：开始轮次。
  输入参数：state：战斗状态，通过引用传入。
  返 回 值：无。
  说    明：用于战斗规则中的处理首领转阶段、矿石和巨龙贪婪等专属规则。
 ***************************************************************************/
void BeginRound(BattleState& state) {
  for (auto& enemy : state.enemies) {
    enemy.dragonTransitionGuard = false;
    enemy.crownHpLostThisRound = 0;
    if (enemy.mechanic == BossMechanic::Mirror &&
        (enemy.lastExecutedMove == 0 || enemy.lastExecutedMove == 404))
      enemy.lastPlayedClass = CardClass::Other;
  }
}

/***************************************************************************
  函数名称：SettleDragonGreed
  功    能：结算巨龙贪婪。
  输入参数：state：战斗状态，通过引用传入。
  返 回 值：数值，未取得结果时为空。
  说    明：处理过程中调用 player.isAlive、ScaleEnemyValue、IsGreed。
 ***************************************************************************/
std::optional<int> SettleDragonGreed(BattleState& state) {
  if (std::none_of(state.enemies.begin(), state.enemies.end(), IsGreed))
    return 0;
  std::int64_t strength = 0;
  std::int64_t baseBlock = 0;
  for (const auto& player : state.players) {
    if (!player.isAlive()) continue;
    if (player.energy < 0) return std::nullopt;
    strength += 2 * static_cast<std::int64_t>(player.energy);
    baseBlock += 2 * static_cast<std::int64_t>(player.piles.hand.size());
  }
  if (strength > std::numeric_limits<int>::max() ||
      baseBlock > std::numeric_limits<int>::max())
    return std::nullopt;
  const auto block = ScaleEnemyValue(static_cast<int>(baseBlock),
                                     state.enemyScalingMultiplier);
  for (auto& enemy : state.enemies) {
    if (strength && IsGreed(enemy) &&
        !AddSelfStatus(state, enemy, kStrengthStatus,
                       static_cast<int>(strength)))
      return std::nullopt;
  }
  return block;
}

/***************************************************************************
  函数名称：QueueDragonGreedBlock
  功    能：队列巨龙贪婪格挡。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；enemy：敌人状态；block：格挡值。
  返 回 值：无。
  说    明：处理过程中调用 IsGreed、context.scheduleFollowUp。
 ***************************************************************************/
void QueueDragonGreedBlock(ActionContext& context, const EnemyState& enemy,
                           int block) {
  if (block > 0 && IsGreed(enemy))
    context.scheduleFollowUp(
        std::make_unique<GainBlockAction>(enemy.entity, block));
}

/***************************************************************************
  函数名称：BeforeMove
  功    能：之前移动。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；enemy：敌人状态。
  返 回 值：无。
  说    明：处理过程中调用 context.state、player.isAlive、context.scheduleFollowUp。
 ***************************************************************************/
void BeforeMove(ActionContext& context, const EnemyState& enemy) {
  if (enemy.mechanic != BossMechanic::Dragon) return;
  const auto move = enemy.intent->moveId;
  const bool phaseTwoAttack = move == 712;     // W2，W1 只会踉跄。
  if (move != 702 && !phaseTwoAttack) return;  // G2，或第一阶段未用盾时的 W2。
  for (const auto target : enemy.intent->targets) {
    for (auto& player : context.state().players) {
      if (player.entity != target || !player.isAlive()) continue;
      if (player.dragonG2Shield) {
        player.dragonG2Shield = false;
        context.scheduleFollowUp(std::make_unique<GainBlockAction>(target, 18));
      }
      if (phaseTwoAttack && player.dragonW2Shield) {
        player.dragonW2Shield = false;
        context.scheduleFollowUp(std::make_unique<GainBlockAction>(target, 20));
      }
      break;
    }
  }
}

/***************************************************************************
  函数名称：BeforeHandDamage
  功    能：之前手牌伤害。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份。
  返 回 值：无。
  说    明：处理过程中调用 context.state、context.scheduleFollowUp。
 ***************************************************************************/
void BeforeHandDamage(ActionContext& context, PlayerId owner) {
  const auto* player = context.state().findPlayer(owner);
  if (player && player->dragonEndHandGuards > 0)
    context.scheduleFollowUp(std::make_unique<DragonHandGuardAction>(owner));
}

}  // namespace cts::battle::BossMechanics
