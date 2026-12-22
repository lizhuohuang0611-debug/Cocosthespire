/***************************************************************************
  文件名称：PotionSystem.h
  功    能：提供战斗内用药入口与选择恢复。
  调用关系：TurnManager::UsePotion 调用；BattleSystem 负责身份与命令去重。
  说    明：药水不耗能、不算出牌；目标与效果来自可信内容定义。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_POTION_SYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_POTION_SYSTEM_H_

#include <vector>

#include "Battle/Systems/PlayCardSystem.h"
#include "Common/Ids.h"
#include "Core/Contracts/ContentProvider.h"
#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {

class ActionExecutor;
struct BattleState;
struct PlayerState;

/***************************************************************************
  类型名称：PotionSystem
  功    能：在合法性检查与行为执行之间建立药水入口。
  说    明：与出牌共用执行器、选择会话及结果枚举；不移动卡牌、不扣能量。
 ***************************************************************************/
class PotionSystem {
 public:
  /***************************************************************************
    函数名称：TryUse
    功    能：处理一瓶药水，推进到选择等待、普通结算或终局锁定。
    输入参数：executor：执行器；player：身份；definition：可信定义；targets：所选实体。
    返 回 值：PlayCardResult。
    说    明：拒绝在构造行为前返回；内部故障不自动回滚已生效状态。
   ***************************************************************************/
  static PlayCardResult TryUse(ActionExecutor& executor, PlayerId player,
                               const PotionDefinition& definition,
                               const std::vector<EntityId>& targets,
                               const ContentRegistry* registry,
                               std::optional<std::uint32_t> slot = std::nullopt);
  static bool TryRevive(BattleState& state, PlayerState& player);
  static bool Generate(BattleState& state, PlayerState& player, bool wine);

  /***************************************************************************
    函数名称：Finish
    功    能：推进已受理药水并处理终局结果。
    输入参数：executor：原执行器。
    返 回 值：结算结果，可能继续等待选择。
    说    明：执行器持有收尾值数据，跨等待不依赖局部变量。
   ***************************************************************************/
  static PlayCardResult Finish(ActionExecutor& executor);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_POTION_SYSTEM_H_
