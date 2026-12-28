/***************************************************************************
  文件名称：PotionSystem.h
  功    能：声明用于校验药水使用，处理生成、复活及结算收尾的接口和数据类型。
  调用关系：TurnManager::UsePotion调用；BattleSystem负责身份与命令去重。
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
    输入参数：executor：绑定当前战斗的行为执行器；player：玩家身份；definition：可信定义；
              targets：所选实体；registry：供查找定义和规则的内容注册表；slot：目标槽位的索引，
              默认为 std::nullopt。
    返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
    说    明：拒绝在构造行为前返回；内部故障不自动回滚已生效状态。
   ***************************************************************************/
  static PlayCardResult TryUse(
      ActionExecutor& executor, PlayerId player,
      const PotionDefinition& definition, const std::vector<EntityId>& targets,
      const ContentRegistry* registry,
      std::optional<std::uint32_t> slot = std::nullopt);
  /***************************************************************************
    函数名称：TryRevive
    功    能：尝试复活。
    输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 PotionSystem 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static bool TryRevive(BattleState& state, PlayerState& player);
  /***************************************************************************
    函数名称：Generate
    功    能：生成。
    输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；wine：是否葡萄酒。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 PotionSystem 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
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
