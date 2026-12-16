/***************************************************************************
  文件名称：CardInstance.h
  功    能：表示单场战斗中实际存在的一张牌。
  调用关系：未来建堆时创建；BattleState 持有实例；牌区引用其 ID。
  说    明：实例不复制静态定义，不重复保存所属牌区；所在区由 CardPiles 表示。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_MODEL_CARDINSTANCE_H_
#define COCOSTHESPIRE_CLASSES_MODEL_CARDINSTANCE_H_

#include "Common/Ids.h"

namespace cts::battle {

/***************************************************************************
  类型名称：CardInstance
  功    能：区分同种定义的不同副本。
  说    明：owner 标识归属玩家；移动牌区时 id、definition、owner 均不改变。
 ***************************************************************************/
struct CardInstance {
  CardInstanceId id{};  // 本场唯一的实例 ID。
  CardDefinitionId definition{};  // 指向静态定义的 ID。
  PlayerId owner{};  // 拥有该牌的玩家。
  bool upgraded = false;  // 是否使用升级形态。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_MODEL_CARDINSTANCE_H_
