/***************************************************************************
  文件名称：EnemyCards.h
  功    能：声明用于处理敌方机制引起的卡牌感染和洗牌反应的接口和数据类型。
  调用关系：PlayCardAction、DrawSystem、TurnManager 引用本文件的声明，
            主要使用 Ids 中的声明。
  说    明：具体实现位于 EnemyCards.cpp，调用方通过本文件使用战斗规则接口。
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
  功    能：检查是否存在碎裂。
  输入参数：state：战斗状态。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战斗规则中的处理敌方机制引起的卡牌感染和洗牌反应。
 ***************************************************************************/
bool HasShatter(const BattleState& state);
// 在实际洗牌后、下次抽牌前，对暂存状态应用反应。
/***************************************************************************
  函数名称：CardPileShuffled
  功    能：牌牌堆洗牌。
  输入参数：staged：暂存的结算数据；player：玩家状态，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理敌方机制引起的卡牌感染和洗牌反应。
 ***************************************************************************/
bool CardPileShuffled(BattleState& staged, PlayerState& player);

/***************************************************************************
  函数名称：AfterNormalDraw
  功    能：取得之后常规抽牌。
  输入参数：player：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的处理敌方机制引起的卡牌感染和洗牌反应。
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
  功    能：取得捕获感染。
  输入参数：state：战斗状态；player：玩家状态；handIndex：手牌索引。
  返 回 值：手牌感染。
  说    明：用于战斗规则中的处理敌方机制引起的卡牌感染和洗牌反应。
 ***************************************************************************/
HandInfection CaptureInfection(const BattleState& state,
                               const PlayerState& player,
                               std::size_t handIndex);
// 支付费用后、调度首次出牌效果前调用一次。
/***************************************************************************
  函数名称：ScheduleInfection
  功    能：安排感染。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家身份；infection：感染效果。
  返 回 值：无。
  说    明：用于战斗规则中的处理敌方机制引起的卡牌感染和洗牌反应。
 ***************************************************************************/
void ScheduleInfection(ActionContext& context, PlayerId player,
                       HandInfection infection);

}  // namespace EnemyCards
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMY_CARDS_H_
