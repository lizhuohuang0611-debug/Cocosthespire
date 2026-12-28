/***************************************************************************
  文件名称：PlayCardSystem.h
  功    能：声明用于校验出牌、安排自动打出并恢复中途选择的接口和数据类型。
  调用关系：TurnManager 调用出牌入口，执行器在选择完成后继续原行为链。
  说    明：命令去重由 BattleSystem 处理，内部规则拒绝与执行故障分别报告。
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
  说    明：仅当前内部入口使用；后续由BattleSystem映射至公共命令回执。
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
  说    明：非法回应没有play；合法回应可能进入下一次等待。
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
    输入参数：executor：绑定当前战斗的行为执行器；player：玩家身份；card：卡牌实例编号；
              definition：可信定义；targets：所选实体；
              registry：供查找定义和规则的内容注册表，默认为 nullptr；
              after_finish：结算完成后的处理，按值移交所有权，默认为 nullptr。
    返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
    说    明：拒绝或不支持的内容在扣费前返回；内部故障不自动回滚已生效状态。
   ***************************************************************************/
  static PlayCardResult TryPlay(
      ActionExecutor& executor, PlayerId player, CardInstanceId card,
      const CardDefinition& definition, const std::vector<EntityId>& targets,
      const ContentRegistry* registry = nullptr,
      std::unique_ptr<GameAction> after_finish = nullptr);

  // 只准备当前堆顶的一张自动牌；规则拒绝直接弃置，不调用 TryPlay 或重入执行器。
  /***************************************************************************
    函数名称：QueueTopCard
    功    能：队列堆顶牌。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份；
              force_exhaust：是否强制将牌移入消耗区；registry：供查找定义和规则的内容注册表。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：查询 PlayCardSystem 当前保存的数据。
   ***************************************************************************/
  static StepResult QueueTopCard(ActionContext& context, PlayerId owner,
                                 bool force_exhaust,
                                 const ContentRegistry& registry);

  // 非堆顶的自动牌也走同一预检、支付和收尾。指定目标失效或原牌已移走则不补位。
  /***************************************************************************
    函数名称：QueueAutomatic
    功    能：计算步骤结果中的队列自动。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份；card：卡牌实例编号；
              source：牌区；registry：供查找定义和规则的内容注册表；target：效果作用的目标，
              默认为 std::nullopt；force_exhaust：是否强制将牌移入消耗区，
              默认为 false。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：查询 PlayCardSystem 当前保存的数据。
   ***************************************************************************/
  static StepResult QueueAutomatic(
      ActionContext& context, PlayerId owner, CardInstanceId card,
      CardZone source, const ContentRegistry& registry,
      std::optional<EntityId> target = std::nullopt,
      bool force_exhaust = false);

  /***************************************************************************
    函数名称：Resume
    功    能：根据玩家的选择回应恢复行为链。
    输入参数：executor：绑定当前战斗的行为执行器；battle：战斗场次；request：选择请求编号；
              owner：玩家身份；values：按选择顺序提交的选项。
    返 回 值：回应校验及原操作的推进结果。
    说    明：校验失败时不推进，成功后按出牌或用药路径继续。
   ***************************************************************************/
  static PlayResumeResult Resume(ActionExecutor& executor, BattleId battle,
                                 ChoiceRequestId request, PlayerId owner,
                                 const std::vector<ChoiceOption>& values);

 private:
  /***************************************************************************
    函数名称：Finish
    功    能：推进当前出牌链并整理结算结果。
    输入参数：executor：原执行器。
    返 回 值：本次出牌的完成、等待选择或故障状态。
    说    明：执行器等待时保留出牌进度，完成后清除当前出牌标记。
   ***************************************************************************/
  static PlayCardResult Finish(ActionExecutor& executor);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PLAY_CARD_SYSTEM_H_
