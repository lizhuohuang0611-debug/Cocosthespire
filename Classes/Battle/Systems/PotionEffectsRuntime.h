/***************************************************************************
  文件名称：PotionEffectsRuntime.h
  功    能：管理药水在抽牌、回合结束和到期时的效果。
  调用关系：PotionSystem、TurnManager 引用本文件的声明，
            主要使用 GameAction、PlayCardSystem 中的声明。
  说    明：具体实现位于 PotionEffectsRuntime.cpp，调用方通过本文件使用战斗规则接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_POTIONEFFECTSRUNTIME_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_POTIONEFFECTSRUNTIME_H_

#include <memory>
#include <vector>

#include "Battle/Actions/GameAction.h"
#include "Battle/Systems/PlayCardSystem.h"

namespace cts::battle {

struct BattleState;
struct PlayerState;

namespace PotionEffectsRuntime {

// 检查特殊效果及首批候选，不变更状态。Resolved 可能不需要追加行为。
/***************************************************************************
  函数名称：Prepare
  功    能：准备战斗状态。
  输入参数：state：战斗状态；owner：玩家身份；definition：内容库中的定义；
            targets：按选择顺序提供的目标集合；registry：供查找定义和规则的内容注册表；
            action：待执行的行为。
  返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
  说    明：用于战斗规则中的管理药水在抽牌、回合结束和到期时的效果。
 ***************************************************************************/
PlayCardResult Prepare(const BattleState& state, PlayerId owner,
                       const PotionDefinition& definition,
                       const std::vector<EntityId>& targets,
                       const ContentRegistry* registry,
                       std::unique_ptr<GameAction>& action);

/***************************************************************************
  函数名称：AfterNormalDraw
  功    能：取得之后常规抽牌。
  输入参数：owner：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的管理药水在抽牌、回合结束和到期时的效果。
 ***************************************************************************/
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId owner);
/***************************************************************************
  函数名称：AtTurnEnd
  功    能：取得位于回合结束。
  输入参数：owner：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的管理药水在抽牌、回合结束和到期时的效果。
 ***************************************************************************/
std::unique_ptr<GameAction> AtTurnEnd(PlayerId owner);
/***************************************************************************
  函数名称：ExpireTurn
  功    能：到期回合。
  输入参数：player：玩家状态，通过引用传入。
  返 回 值：无。
  说    明：用于战斗规则中的管理药水在抽牌、回合结束和到期时的效果。
 ***************************************************************************/
void ExpireTurn(PlayerState& player);

}  // namespace PotionEffectsRuntime
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_POTIONEFFECTSRUNTIME_H_
