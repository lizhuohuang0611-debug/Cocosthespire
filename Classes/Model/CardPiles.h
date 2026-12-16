/***************************************************************************
  文件名称：CardPiles.h
  功    能：存储一名玩家的五个战斗牌区。
  调用关系：PlayerState 持有；CardPileSystem 按 ID 移牌；后续 DrawSystem 抽牌。
  说    明：每个有效实例只能属于一个牌区；抽牌堆末端是堆顶。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_MODEL_CARDPILES_H_
#define COCOSTHESPIRE_CLASSES_MODEL_CARDPILES_H_

#include <cstddef>
#include <vector>

#include "Common/Ids.h"

namespace cts::battle
{

  /***************************************************************************
    类型名称：CardPiles
    功    能：保存各牌区的卡牌实例 ID。
    说    明：使用 ID 而非指针，避免 vector 扩容使指针失效。
   ***************************************************************************/
  struct CardPiles
  {
    std::vector<CardInstanceId> draw;               // 抽牌堆，back() 是堆顶。
    std::vector<CardInstanceId> hand;               // 当前手牌，按移入顺序排列。
    std::vector<CardInstanceId> resolving;          // 已离手但尚未结算完成的牌。
    std::vector<CardInstanceId> discard;            // 普通弃牌堆。
    std::vector<CardInstanceId> exhaust;            // 消耗堆，不参加普通洗牌。
    static constexpr std::size_t kMaxHandSize = 10; // 所有普通抽牌及手牌转移共用的每玩家容量上限。
  };

} // namespace cts::battle

#endif // COCOSTHESPIRE_CLASSES_MODEL_CARDPILES_H_
