/***************************************************************************
  文件名称：TutorialController.h
  功    能：管理教学步骤与操作引导。
  调用关系：TutorialRunContext 引用本文件的声明，主要使用 BattleApi 中的声明。
  说    明：具体实现位于 TutorialController.cpp，调用方通过本文件使用应用公共层接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_COMMON_TUTORIAL_CONTROLLER_H_
#define COCOSTHESPIRE_COMMON_TUTORIAL_CONTROLLER_H_

#include <cstddef>
#include <cstdint>
#include <optional>

#include "Common/BattleApi.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：TutorialStep
  功    能：区分教程步骤的取值。
  说    明：取值包括 Map、Hand、Attack、Status、Guard 等。
 ***************************************************************************/
enum class TutorialStep {
  Map,
  Hand,
  Attack,
  Status,
  Guard,
  EndTurn,
  NewRound,
  Victory,
  Reward,
  EventMap,
  Event,
  PotionMap,
  PotionEvent,
  FinalMap,
  PotionUse,
  FinalVictory,
  Complete,
  Failed
};

class GameSession;

// 独立于场景观察单机战斗，不提交操作或发放奖励。
/***************************************************************************
  类型名称：TutorialController
  功    能：管理教学步骤与操作引导。
  说    明：通过 Step、Observe、EnterRoom 提供相关操作。
 ***************************************************************************/
class TutorialController {
 public:
  /***************************************************************************
    函数名称：Step
    功    能：计算教程步骤中的读取步骤。
    输入参数：无。
    返 回 值：教程步骤。
    说    明：直接访问成员 step_。
   ***************************************************************************/
  TutorialStep Step() const { return step_; }
  /***************************************************************************
    函数名称：Observe
    功    能：根据真实战斗更新推进教程。
    输入参数：update：本次处理产生的战斗更新。
    返 回 值：无。
    说    明：按当前教学步骤检查回执和事件是否满足引导要求。
   ***************************************************************************/
  void Observe(const battle::BattleUpdate& update);

  // 界面仅在指定教程房间内操作成功后调用。
  /***************************************************************************
    函数名称：EnterRoom
    功    能：进入房间。
    输入参数：session：当前会话。
    返 回 值：无。
    说    明：由 TutorialController 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void EnterRoom(const GameSession& session);
  /***************************************************************************
    函数名称：LeaveEvent
    功    能：离开事件。
    输入参数：session：当前会话。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 TutorialController 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool LeaveEvent(GameSession& session);
  /***************************************************************************
    函数名称：TargetNode
    功    能：取得目标节点。
    输入参数：无。
    返 回 值：目标节点。
    说    明：查询 TutorialController 当前保存的数据。
   ***************************************************************************/
  int TargetNode() const;
  /***************************************************************************
    函数名称：InspectIntent
    功    能：检查意图。
    输入参数：无。
    返 回 值：无。
    说    明：由 TutorialController 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void InspectIntent();
  /***************************************************************************
    函数名称：InspectStatus
    功    能：检查状态。
    输入参数：无。
    返 回 值：无。
    说    明：由 TutorialController 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void InspectStatus();
  /***************************************************************************
    函数名称：CardRewardResolved
    功    能：牌奖励结算完成。
    输入参数：before：变化前的数据；after：变化后的数据。
    返 回 值：无。
    说    明：由 TutorialController 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void CardRewardResolved(std::size_t before, std::size_t after);
  /***************************************************************************
    函数名称：LeaveReward
    功    能：离开奖励。
    输入参数：无。
    返 回 值：无。
    说    明：由 TutorialController 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void LeaveReward();

  /***************************************************************************
    函数名称：Acknowledge
    功    能：确认已完成的教学提示。
    输入参数：无。
    返 回 值：无。
    说    明：手牌或新回合提示准备完成后推进到对应步骤。
   ***************************************************************************/
  void Acknowledge();
  /***************************************************************************
    函数名称：SkipHint
    功    能：跳过提示。
    输入参数：无。
    返 回 值：无。
    说    明：由 TutorialController 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SkipHint();
  /***************************************************************************
    函数名称：Fail
    功    能：标记教程失败。
    输入参数：无。
    返 回 值：无。
    说    明：已完成的教程保持原状态。
   ***************************************************************************/
  void Fail();

  /***************************************************************************
    函数名称：HandReady
    功    能：读取手牌准备状态。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 hand_ready_。
   ***************************************************************************/
  bool HandReady() const { return hand_ready_; }
  /***************************************************************************
    函数名称：NewRoundReady
    功    能：读取新建轮次准备状态。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 new_round_ready_。
   ***************************************************************************/
  bool NewRoundReady() const { return new_round_ready_; }
  /***************************************************************************
    函数名称：IntentInspected
    功    能：读取意图已查看。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 intent_inspected_。
   ***************************************************************************/
  bool IntentInspected() const { return intent_inspected_; }
  /***************************************************************************
    函数名称：StatusReady
    功    能：读取状态准备状态。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 status_ready_。
   ***************************************************************************/
  bool StatusReady() const { return status_ready_; }
  /***************************************************************************
    函数名称：IsFinalBattle
    功    能：读取最终战斗。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 final_battle_。
   ***************************************************************************/
  bool IsFinalBattle() const { return final_battle_; }
  /***************************************************************************
    函数名称：BlockAbsorbed
    功    能：读取格挡吸收。
    输入参数：无。
    返 回 值：格挡吸收。
    说    明：直接访问成员 block_absorbed_。
   ***************************************************************************/
  int BlockAbsorbed() const { return block_absorbed_; }
  /***************************************************************************
    函数名称：HpLost
    功    能：读取生命值丢失。
    输入参数：无。
    返 回 值：生命值丢失。
    说    明：直接访问成员 hp_lost_。
   ***************************************************************************/
  int HpLost() const { return hp_lost_; }
  /***************************************************************************
    函数名称：RewardResolved
    功    能：读取奖励结算完成。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 reward_resolved_。
   ***************************************************************************/
  bool RewardResolved() const { return reward_resolved_; }
  /***************************************************************************
    函数名称：DeckSizeBeforeReward
    功    能：读取牌组之前奖励。
    输入参数：无。
    返 回 值：牌组尺寸之前奖励。
    说    明：直接访问成员 deck_before_reward_。
   ***************************************************************************/
  std::size_t DeckSizeBeforeReward() const { return deck_before_reward_; }
  /***************************************************************************
    函数名称：DeckSizeAfterReward
    功    能：读取牌组之后奖励。
    输入参数：无。
    返 回 值：牌组尺寸之后奖励。
    说    明：直接访问成员 deck_after_reward_。
   ***************************************************************************/
  std::size_t DeckSizeAfterReward() const { return deck_after_reward_; }

 private:
  TutorialStep step_ = TutorialStep::Map;
  std::optional<battle::BattleId> battle_;
  std::optional<battle::BattleId> first_battle_;
  battle::BattleVersion version_ = 0;
  battle::EventSequence last_event_ = 0;
  battle::BattlePhase phase_ = battle::BattlePhase::Initialization;
  int previous_block_ = 0;
  bool attack_pending_ = false;
  bool guard_pending_ = false;
  bool hand_ready_ = false;
  bool status_ready_ = false;
  bool final_battle_ = false;
  int previous_tutorial_potions_ = 0;
  bool intent_inspected_ = false;
  bool guard_played_ = false;
  std::optional<std::uint32_t> enemy_round_;
  bool new_round_ready_ = false;
  int block_absorbed_ = 0;
  int hp_lost_ = 0;
  bool reward_resolved_ = false;
  std::size_t deck_before_reward_ = 0;
  std::size_t deck_after_reward_ = 0;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_COMMON_TUTORIAL_CONTROLLER_H_
