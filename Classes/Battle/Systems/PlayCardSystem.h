/***************************************************************************
  文件名称：PlayCardSystem.h
  功    能：提供最小同步出牌入口和明确的执行结果。
  调用关系：测试或未来 BattleSystem 使用可信内容定义调用 TryPlay；内部启动执行器。
  说    明：不是完整网络命令 API；身份认证和命令去重仍由未来 BattleSystem 完成。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PLAY_CARD_SYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PLAY_CARD_SYSTEM_H_

#include <vector>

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
  InternalFault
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
    功    能：同步处理一张牌，从校验推进到普通结算或终局锁定。
    输入参数：executor：执行器；player/card：身份；definition：可信定义；targets：所选实体。
    返 回 值：PlayCardResult。
    说    明：拒绝或不支持的内容在扣费前返回；内部故障不自动回滚已生效状态。
   ***************************************************************************/
  static PlayCardResult TryPlay(
      ActionExecutor& executor, PlayerId player, CardInstanceId card,
      const CardDefinition& definition, const std::vector<EntityId>& targets,
      const ContentRegistry* registry = nullptr /* CTS_P48B_PLAY_HEADER */);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_PLAY_CARD_SYSTEM_H_
