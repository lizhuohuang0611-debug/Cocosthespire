/***************************************************************************
  文件名称：PlayCardSystem.h
  功    能：提供出牌、选择恢复与明确的执行结果。
  调用关系：测试或未来 BattleSystem 使用可信内容定义调用 TryPlay；内部启动执行器。
  说    明：不是完整网络命令 API；身份认证和命令去重仍由未来 BattleSystem 完成。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PLAY_CARD_SYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PLAY_CARD_SYSTEM_H_

#include <memory>
#include <optional>
#include <vector>

#include "Battle/Actions/GameAction.h"

#include "Common/Ids.h"
#include "Core/Contracts/ContentTypes.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

class ActionExecutor;

/***************************************************************************
  类型名称：PlayCardResult
  功    能：区分成功、规则拒绝与内部故障。
  说    明：仅当前内部入口使用；后续由 BattleSystem 映射至公共命令回执。
 ***************************************************************************/
enum class PlayCardResult {
  Resolved,
  ActorDied,
  VictoryLocked,
  Defeat,
  Busy,
  BattleClosed,
  WrongPhase,
  UnknownPlayer,
  PlayerDead,
  AlreadyReady,
  UnknownCard,
  WrongOwner,
  CardNotInHand,
  InsufficientEnergy,
  InvalidTarget,
  InvalidContent,
  InternalFault,
  WaitingForChoice,
  ConditionNotMet
};

/***************************************************************************
  类型名称：PlayResumeResult
  功    能：同时返回选择回应状态及原出牌的推进结果。
  说    明：非法回应没有 play；合法回应可能进入下一次等待。
 ***************************************************************************/
struct PlayResumeResult {
  ChoiceReplyResult reply;
  std::optional<PlayCardResult> play;
};

/***************************************************************************
  类型名称：PlayCardSystem
  功    能：在合法性检查与行为执行之间建立边界。
  说    明：使用执行器绑定的状态，防止将另一场战斗误传给规则系统。
 ***************************************************************************/
class PlayCardSystem {
 public:
  /***************************************************************************
    函数名称：TryPlay
    功    能：处理一张牌，推进到选择等待、普通结算或终局锁定。
    输入参数：executor：执行器；player/card：身份；definition：可信定义；targets：所选实体。
    返 回 值：PlayCardResult。
    说    明：拒绝或不支持的内容在扣费前返回；内部故障不自动回滚已生效状态。
   ***************************************************************************/
  static PlayCardResult TryPlay(
      ActionExecutor& executor, PlayerId player, CardInstanceId card,
      const CardDefinition& definition, const std::vector<EntityId>& targets,
      const ContentRegistry* registry = nullptr,
      std::unique_ptr<GameAction> after_finish = nullptr);

  // 只准备当前堆顶的一张自动牌；规则拒绝直接弃置，不调用 TryPlay 或重入执行器。
  static StepResult QueueTopCard(ActionContext& context, PlayerId owner,
                                 bool force_exhaust, const ContentRegistry& registry);

  // 非堆顶的自动牌也走同一预检、支付和收尾。指定目标失效或原牌已移走则不补位。
  static StepResult QueueAutomatic(ActionContext& context, PlayerId owner, CardInstanceId card,
                                   CardZone source, const ContentRegistry& registry,
                                   std::optional<EntityId> target = std::nullopt,
                                   bool force_exhaust = false);

  /***************************************************************************
  函数名称：Resume
  功    能：验证回应并继续原出牌根链。
  输入参数：executor、battle、request、owner、values。
  返 回 值：回应状态与原出牌结果。
  说    明：不重新扣费或构造根行为。
 ***************************************************************************/
  static PlayResumeResult Resume(ActionExecutor& executor, BattleId battle,
                                 ChoiceRequestId request, PlayerId owner,
                                 const std::vector<ChoiceOption>& values);
 private:
  /***************************************************************************
    函数名称：Finish
    功    能：推进已受理出牌，完成时处理终局收尾。
    输入参数：executor：原执行器。
    返 回 值：出牌结果。
    说    明：执行器持有收尾值数据，跨等待不依赖局部变量。
   ***************************************************************************/
  static PlayCardResult Finish(ActionExecutor& executor);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PLAY_CARD_SYSTEM_H_
