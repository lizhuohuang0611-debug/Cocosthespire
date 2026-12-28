/***************************************************************************
  文件名称：TutorialController.cpp
  功    能：实现管理教学步骤与操作引导。
  调用关系：TutorialRunContext 引用本文件的实现，
            主要使用 GameSession、TutorialScenario、CardCatalog 中的声明。
  说    明：对应 TutorialController.h 的接口，文件内辅助逻辑服务于管理教学步骤与操作引导。
 ***************************************************************************/
#include "Common/TutorialController.h"

#include <algorithm>

#include "Common/GameSession.h"
#include "Common/TutorialScenario.h"
#include "Content/CardCatalog.h"
#include "Core/Contracts/StatusIds.h"

namespace cocosthespire {
namespace {

constexpr battle::PlayerId kLocalPlayer{1};

/***************************************************************************
  函数名称：PlayedForm
  功    能：已打出的牌卡牌形态。
  输入参数：card：卡牌控件。
  返 回 值：对应形态的费用和效果配置指针，未找到时返回 nullptr。
  说    明：处理过程中调用 cts::content::FindCardInfo。
 ***************************************************************************/
const battle::CardForm* PlayedForm(const battle::CardView& card) {
  const auto* info = cts::content::FindCardInfo(card.definition);
  if (!info || !info->playable) return nullptr;
  const auto& definition = *info->playable;
  return card.upgraded ? (definition.upgraded ? &*definition.upgraded : nullptr)
                       : &definition.base;
}

/***************************************************************************
  函数名称：GivesBlock
  功    能：给予格挡。
  输入参数：form：卡牌当前形态。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于应用公共层中的管理教学步骤与操作引导。
 ***************************************************************************/
bool GivesBlock(const battle::CardForm& form) {
  return std::any_of(
      form.effects.begin(), form.effects.end(), [](const auto& effect) {
        const auto* primitive =
            std::get_if<battle::PrimitiveEffectSpec>(&effect);
        return primitive &&
               std::holds_alternative<battle::GainBlockSpec>(primitive->effect);
      });
}

}  // namespace

/***************************************************************************
  函数名称：TutorialController::TargetNode
  功    能：取得目标节点。
  输入参数：无。
  返 回 值：目标节点。
  说    明：由 TutorialController 提供，使用当前实例的状态。
 ***************************************************************************/
int TutorialController::TargetNode() const {
  switch (step_) {
    case TutorialStep::Map:
      return kTutorialNode;
    case TutorialStep::EventMap:
      return kTutorialRelicNode;
    case TutorialStep::PotionMap:
      return kTutorialPotionNode;
    case TutorialStep::FinalMap:
      return kTutorialFinalNode;
    default:
      return -1;
  }
}

/***************************************************************************
  函数名称：TutorialController::EnterRoom
  功    能：进入房间。
  输入参数：session：当前会话。
  返 回 值：无。
  说    明：处理过程中调用 session.IsTutorial、TargetNode、session.current_node。
 ***************************************************************************/
void TutorialController::EnterRoom(const GameSession& session) {
  if (!session.IsTutorial() || TargetNode() < 0 ||
      session.current_node() != TargetNode())
    return;
  const auto* event = session.current_event();
  switch (step_) {
    case TutorialStep::Map:
      if (session.current_node_type() == NodeType::kBattle)
        step_ = TutorialStep::Hand;
      break;
    case TutorialStep::EventMap:
      if (event && event->id == kTutorialRelicEvent)
        step_ = TutorialStep::Event;
      break;
    case TutorialStep::PotionMap:
      if (event && event->id == kTutorialPotionEvent)
        step_ = TutorialStep::PotionEvent;
      break;
    case TutorialStep::FinalMap:
      if (session.current_node_type() != NodeType::kBattle) break;
      final_battle_ = true;
      first_battle_ = battle_;
      battle_.reset();
      version_ = 0;
      last_event_ = 0;
      phase_ = battle::BattlePhase::Initialization;
      step_ = TutorialStep::PotionUse;
      break;
    default:
      break;
  }
}

/***************************************************************************
  函数名称：TutorialController::LeaveEvent
  功    能：离开事件。
  输入参数：session：当前会话。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 session.current_node、session.CompleteTutorialEvent。
 ***************************************************************************/
bool TutorialController::LeaveEvent(GameSession& session) {
  const bool relic = step_ == TutorialStep::Event &&
                     session.current_node() == kTutorialRelicNode;
  const bool potion = step_ == TutorialStep::PotionEvent &&
                      session.current_node() == kTutorialPotionNode;
  if ((!relic && !potion) || !session.CompleteTutorialEvent()) return false;
  step_ = relic ? TutorialStep::PotionMap : TutorialStep::FinalMap;
  return true;
}

/***************************************************************************
  函数名称：TutorialController::Observe
  功    能：根据真实战斗更新推进教程。
  输入参数：update：本次处理产生的战斗更新。
  返 回 值：无。
  说    明：按当前教学步骤检查回执和事件是否满足引导要求。
 ***************************************************************************/
void TutorialController::Observe(const battle::BattleUpdate& update) {
  switch (step_) {
    case TutorialStep::Hand:
    case TutorialStep::Attack:
    case TutorialStep::Status:
    case TutorialStep::Guard:
    case TutorialStep::EndTurn:
    case TutorialStep::NewRound:
    case TutorialStep::Victory:
    case TutorialStep::PotionUse:
    case TutorialStep::FinalVictory:
      break;
    default:
      return;
  }
  if (update.stopped) {
    if (*update.stopped == battle::BattleStopReason::InternalFault) Fail();
    return;
  }
  if (!update.frame) return;  // 被拒绝或取消的输入不改变权威状态。

  const auto& snapshot = update.frame->snapshot;
  if (first_battle_ == snapshot.stamp.battle ||
      (battle_ && (*battle_ != snapshot.stamp.battle ||
                   snapshot.stamp.version <= version_)))
    return;
  const auto player = std::find_if(
      snapshot.players.begin(), snapshot.players.end(),
      [](const auto& view) { return view.player == kLocalPlayer; });
  if (player == snapshot.players.end()) return;
  if (!battle_) previous_block_ = player->combatant.block;
  battle_ = snapshot.stamp.battle;
  version_ = snapshot.stamp.version;

  // 该固定药水同步生效。使用成功时，同一权威帧内消耗药水并产生两个状态事件。
  if (final_battle_) {
    constexpr auto potion =
        static_cast<battle::PotionDefinitionId>(kTutorialPotion);
    const auto held = static_cast<int>(
        std::count(player->potions.begin(), player->potions.end(), potion));
    const auto applied = [&](battle::StatusTypeId type) {
      return std::any_of(
          update.frame->events.begin(), update.frame->events.end(),
          [&](const auto& event) {
            const auto* status =
                std::get_if<battle::StatusChangedEvent>(&event.data);
            return event.battle == *battle_ && event.sequence > last_event_ &&
                   status && status->target == player->combatant.id &&
                   status->status == type && status->stacks > 0;
          });
    };
    if (step_ == TutorialStep::PotionUse &&
        phase_ == battle::BattlePhase::PlayerAction &&
        previous_tutorial_potions_ == held + 1 &&
        std::any_of(update.results.begin(), update.results.end(),
                    [](const auto& result) {
                      return result.key.player == kLocalPlayer &&
                             result.state == battle::CommandState::Resolved &&
                             result.error == battle::CommandError::None;
                    }) &&
        applied(battle::kStrengthStatus) && applied(battle::kDexterityStatus)) {
      step_ = TutorialStep::FinalVictory;
    }
    previous_tutorial_potions_ = held;
  }

  const auto is_enemy = [&](battle::EntityId id) {
    return std::any_of(
        snapshot.enemies.begin(), snapshot.enemies.end(),
        [id](const auto& enemy) { return enemy.combatant.id == id; });
  };
  for (const auto& event : update.frame->events) {
    if (event.battle != *battle_ || event.sequence <= last_event_) continue;
    last_event_ = event.sequence;
    if (const auto* ended =
            std::get_if<battle::BattleEndedEvent>(&event.data)) {
      step_ = ended->outcome == battle::BattleOutcome::Victory &&
                      (!final_battle_ || step_ == TutorialStep::FinalVictory)
                  ? TutorialStep::Reward
                  : TutorialStep::Failed;
      return;
    }
    if (const auto* phase =
            std::get_if<battle::PhaseChangedEvent>(&event.data)) {
      phase_ = phase->phase;
      if (phase_ != battle::BattlePhase::PlayerAction) {
        attack_pending_ = false;
        guard_pending_ = false;
      }
      if (phase_ == battle::BattlePhase::EnemyAction &&
          (step_ == TutorialStep::EndTurn ||
           (step_ == TutorialStep::NewRound && !new_round_ready_))) {
        enemy_round_ = phase->round;
        block_absorbed_ = 0;
        hp_lost_ = 0;
      }
    }
    if (const auto* played = std::get_if<battle::CardPlayedEvent>(&event.data);
        played && played->player == kLocalPlayer) {
      const auto* form = PlayedForm(played->card);
      attack_pending_ = step_ == TutorialStep::Attack && form &&
                        form->cardClass == battle::CardClass::Attack;
      guard_pending_ =
          step_ == TutorialStep::Guard && form && GivesBlock(*form);
    }
    if (const auto* damage =
            std::get_if<battle::DamageAppliedEvent>(&event.data)) {
      if (attack_pending_ && damage->kind == battle::DamageKind::Attack &&
          damage->source == player->combatant.id && damage->hpLost > 0 &&
          is_enemy(damage->target)) {
        attack_pending_ = false;
        step_ = TutorialStep::Status;
      }
      if (enemy_round_ && phase_ == battle::BattlePhase::EnemyAction &&
          !new_round_ready_ && damage->target == player->combatant.id) {
        block_absorbed_ += damage->blockAbsorbed;
        hp_lost_ += damage->hpLost;
      }
    }
  }

  // 核心用角色状态表示格挡。教程要求格挡牌被接受且格挡实际增加，单击或打出其他技能均不算完成。
  if (guard_pending_ && player->combatant.block > previous_block_) {
    guard_played_ = true;
    if (intent_inspected_) step_ = TutorialStep::EndTurn;
  }
  previous_block_ = player->combatant.block;
  phase_ = snapshot.phase;
  if (step_ == TutorialStep::Status) {
    status_ready_ = std::any_of(
        snapshot.enemies.begin(), snapshot.enemies.end(),
        [](const auto& enemy) {
          return enemy.combatant.hp > 0 &&
                 std::any_of(
                     enemy.combatant.statuses.begin(),
                     enemy.combatant.statuses.end(), [](const auto& status) {
                       return status.type == battle::kVulnerableStatus &&
                              status.stacks > 0;
                     });
        });
  }
  // 仅在权威结算链等待输入时保留待核实记录。
  if (!snapshot.pendingChoice) {
    attack_pending_ = false;
    guard_pending_ = false;
  }
  if (phase_ == battle::BattlePhase::PlayerAction &&
      snapshot.stamp.round != 0) {
    hand_ready_ = true;
    if (enemy_round_ && snapshot.stamp.round > *enemy_round_ &&
        (step_ == TutorialStep::EndTurn || step_ == TutorialStep::NewRound)) {
      new_round_ready_ = true;
      step_ = TutorialStep::NewRound;
    }
  }
}

/***************************************************************************
  函数名称：TutorialController::Acknowledge
  功    能：确认已完成的教学提示。
  输入参数：无。
  返 回 值：无。
  说    明：手牌或新回合提示准备完成后推进到对应步骤。
 ***************************************************************************/
void TutorialController::Acknowledge() {
  if (step_ == TutorialStep::Hand && hand_ready_)
    step_ = TutorialStep::Attack;
  else if (step_ == TutorialStep::NewRound && new_round_ready_)
    step_ = TutorialStep::Victory;
}

/***************************************************************************
  函数名称：TutorialController::InspectIntent
  功    能：检查意图。
  输入参数：无。
  返 回 值：无。
  说    明：在不满足处理条件时提前返回。
 ***************************************************************************/
void TutorialController::InspectIntent() {
  if (step_ != TutorialStep::Guard) return;
  intent_inspected_ = true;
  if (guard_played_) step_ = TutorialStep::EndTurn;
}

/***************************************************************************
  函数名称：TutorialController::InspectStatus
  功    能：检查状态。
  输入参数：无。
  返 回 值：无。
  说    明：由 TutorialController 提供，使用当前实例的状态。
 ***************************************************************************/
void TutorialController::InspectStatus() {
  if (step_ == TutorialStep::Status && status_ready_)
    step_ = TutorialStep::Guard;
}

/***************************************************************************
  函数名称：TutorialController::SkipHint
  功    能：跳过提示。
  输入参数：无。
  返 回 值：无。
  说    明：由 TutorialController 提供，使用当前实例的状态。
 ***************************************************************************/
void TutorialController::SkipHint() {
  switch (step_) {
    case TutorialStep::Hand:
      step_ = TutorialStep::Attack;
      break;
    case TutorialStep::Attack:
      step_ = TutorialStep::Status;
      break;
    case TutorialStep::Status:
      step_ = TutorialStep::Guard;
      break;
    case TutorialStep::Guard:
      step_ = TutorialStep::EndTurn;
      break;
    case TutorialStep::EndTurn:
      step_ = TutorialStep::NewRound;
      break;
    case TutorialStep::NewRound:
      step_ = TutorialStep::Victory;
      break;
    default:
      return;
  }
  attack_pending_ = false;
  guard_pending_ = false;
}

/***************************************************************************
  函数名称：TutorialController::CardRewardResolved
  功    能：牌奖励结算完成。
  输入参数：before：变化前的数据；after：变化后的数据。
  返 回 值：无。
  说    明：在不满足处理条件时提前返回。
 ***************************************************************************/
void TutorialController::CardRewardResolved(std::size_t before,
                                            std::size_t after) {
  // 实际奖励操作只允许加一张牌或明确放弃。
  if (step_ != TutorialStep::Reward || reward_resolved_ || after < before ||
      after - before > 1)
    return;
  deck_before_reward_ = before;
  deck_after_reward_ = after;
  reward_resolved_ = true;
}

/***************************************************************************
  函数名称：TutorialController::LeaveReward
  功    能：离开奖励。
  输入参数：无。
  返 回 值：无。
  说    明：在不满足处理条件时提前返回。
 ***************************************************************************/
void TutorialController::LeaveReward() {
  if (step_ != TutorialStep::Reward || !reward_resolved_) return;
  if (final_battle_) {
    step_ = TutorialStep::Complete;
    return;
  }
  reward_resolved_ = false;
  deck_before_reward_ = deck_after_reward_ = 0;
  step_ = TutorialStep::EventMap;
}

/***************************************************************************
  函数名称：TutorialController::Fail
  功    能：标记教程失败。
  输入参数：无。
  返 回 值：无。
  说    明：已完成的教程保持原状态。
 ***************************************************************************/
void TutorialController::Fail() {
  if (step_ != TutorialStep::Complete) step_ = TutorialStep::Failed;
}

}  // namespace cocosthespire
