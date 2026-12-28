/***************************************************************************
  文件名称：EnemyCards.h
  功    能：处理敌方机制引起的卡牌感染和洗牌反应。
  调用关系：PlayCardAction、DrawSystem、TurnManager 引用本文件的声明，
            主要使用 Ids 中的声明。
  说    明：感染在离手前记录相邻实例，碎裂反应在洗牌时处理。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMY_CARDS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMY_CARDS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "Common/Ids.h"

namespace cts::battle {
class ActionContext;
class GameAction;
struct BattleState;
struct PlayerState;

namespace EnemyCards {

/***************************************************************************
  函数名称：HasShatter
  功    能：判断场上是否有存活的碎裂敌人。
  输入参数：state：战斗状态。
  返 回 值：至少有一名时为 true。
  说    明：据此选择是否需要在临时状态中处理洗牌。
 ***************************************************************************/
bool HasShatter(const BattleState& state);
// 在实际洗牌后、下次抽牌前，对暂存状态应用反应。
/***************************************************************************
  函数名称：CardPileShuffled
  功    能：处理洗牌后的碎裂反应。
  输入参数：staged：暂存的结算数据；player：玩家状态，通过引用传入。
  返 回 值：状态施加及复制均成功时为 true，否则为 false。
  说    明：先为存活的碎裂敌人施加状态，再复制指定玩家的牌区快照。
 ***************************************************************************/
bool CardPileShuffled(BattleState& staged, PlayerState& player);

/***************************************************************************
  函数名称：AfterNormalDraw
  功    能：构造常规抽牌后的手牌感染行为。
  输入参数：player：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：执行时按存活敌人和当前手牌判断是否需要感染。
 ***************************************************************************/
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player);

/***************************************************************************
  类型名称：HandInfection
  功    能：保存感染层数和相邻卡牌信息。
  说    明：供手牌感染效果执行时使用。
 ***************************************************************************/
struct HandInfection {
  std::int32_t layers = 0;
  // 零表示无相邻牌，首尾两张牌互不相邻。
  std::array<CardInstanceId, 2> neighbors{};
};
/***************************************************************************
  函数名称：CaptureInfection
  功    能：记录离手前的感染层数和相邻实例。
  输入参数：state：战斗状态；player：玩家状态；handIndex：手牌索引。
  返 回 值：感染记录，未感染时层数为零，索引或实例非法时为负。
  说    明：使用原手牌位置定位相邻牌，离手后牌区顺序可能改变。
 ***************************************************************************/
HandInfection CaptureInfection(const BattleState& state,
                               const PlayerState& player,
                               std::size_t handIndex);
// 支付费用后、调度首次出牌效果前调用一次。
/***************************************************************************
  函数名称：ScheduleInfection
  功    能：登记感染牌的出牌反应。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家身份；infection：感染效果。
  返 回 值：无。
  说    明：层数为零时跳过，其他情况交由行为校验并结算。
 ***************************************************************************/
void ScheduleInfection(ActionContext& context, PlayerId player,
                       HandInfection infection);

}  // namespace EnemyCards
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMY_CARDS_H_
