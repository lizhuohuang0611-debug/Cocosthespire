/***************************************************************************
  文件名称：CardInstance.h
  功    能：表示单场战斗中实际存在的一张牌。
  调用关系：未来建堆时创建；BattleState 持有实例；牌区引用其 ID。
  说    明：实例不复制静态定义，不重复保存所属牌区；所在区由 CardPiles 表示。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_MODEL_CARDINSTANCE_H_
#define COCOSTHESPIRE_CLASSES_MODEL_CARDINSTANCE_H_

#include <cstdint>
#include <vector>

#include "Common/Ids.h"
#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {

// 只记录已生效的操作及期限，不缓存费用，也不在过期时恢复旧报价。
struct CardCostChange {
  CardChange change = CardChange::CostFree;
  ChangeDuration duration = ChangeDuration::Battle;
  int amount = 0;
  // 用轮内计数把动态减费放回封顶之前或之后；跨轮保留的修改从零开始。
  std::uint64_t attacksBefore = 0;
  std::uint64_t skillsBefore = 0;
  std::uint64_t teamExhaustedBefore = 0;  // 跨轮保留，与本轮牌型计数分开。
};

/***************************************************************************
  类型名称：CardInstance
  功    能：区分同种定义的不同副本。
  说    明：owner 标识归属玩家；移动牌区时 id、definition、owner 均不改变。
 ***************************************************************************/
struct CardInstance {
  CardInstanceId id{};            // 本场唯一的实例 ID。
  CardDefinitionId definition{};  // 指向静态定义的 ID。
  PlayerId owner{};               // 拥有该牌的玩家。
  bool upgraded = false;          // 是否使用升级形态。
  int replay = 0;                 // 本场附加执行次数，非额外支付或复制。
  bool exhaustOnPlay = false;
  bool retainTurn = false;
  bool ethereal = false;
  // 仅由本轮效果赋予的标记才需复原；原有升级和本场效果不能误清。
  bool upgradeTurn = false;
  bool etherealTurn = false;
  bool exhaustOnPlayTurn = false;
  std::vector<CardCostChange> costChanges{};  // 按生效顺序重算。
  bool sly = false, slyTurn = false;
  int attackGrowth = 0;  // 同名牌不共享，洗回牌堆不重置。
  bool inky = false;
  std::int32_t infection = 0;  // 只存在于手牌；离手时清零。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_MODEL_CARDINSTANCE_H_
