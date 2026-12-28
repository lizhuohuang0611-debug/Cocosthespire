/***************************************************************************
  文件名称：PotionEffectsRuntime.h
  功    能：管理药水在抽牌、回合结束和到期时的效果。
  调用关系：PotionSystem、TurnManager 引用本文件的声明，
            主要使用 GameAction、PlayCardSystem 中的声明。
  说    明：一次性效果与跨轮计数分开处理，抽牌和轮末分别推进对应记录。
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
  功    能：校验药水运行时效果并准备行为。
  输入参数：state：战斗状态；owner：玩家身份；definition：内容库中的定义；
            targets：按选择顺序提供的目标集合；registry：供查找定义和规则的内容注册表；
            action：待执行的行为。
  返 回 值：出牌是否结算、等待选择、被拒绝或发生故障。
  说    明：先清空输出行为，按药水类型和数值决定是否需要额外步骤。
 ***************************************************************************/
PlayCardResult Prepare(const BattleState& state, PlayerId owner,
                       const PotionDefinition& definition,
                       const std::vector<EntityId>& targets,
                       const ContentRegistry* registry,
                       std::unique_ptr<GameAction>& action);

/***************************************************************************
  函数名称：AfterNormalDraw
  功    能：构造常规抽牌后的药水行为。
  输入参数：owner：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：执行时读取并推进追加抽牌计数。
 ***************************************************************************/
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId owner);
/***************************************************************************
  函数名称：AtTurnEnd
  功    能：构造回合结束时的药水行为。
  输入参数：owner：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：按当前仪式层数安排力量增益。
 ***************************************************************************/
std::unique_ptr<GameAction> AtTurnEnd(PlayerId owner);
/***************************************************************************
  函数名称：ExpireTurn
  功    能：清理本轮药水效果。
  输入参数：player：玩家状态，通过引用传入。
  返 回 值：无。
  说    明：重置待重放次数，剩余保留轮数为正时减一。
 ***************************************************************************/
void ExpireTurn(PlayerState& player);

}  // namespace PotionEffectsRuntime
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_POTIONEFFECTSRUNTIME_H_
