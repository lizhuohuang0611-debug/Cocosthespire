/***************************************************************************
  文件名称：CardInstance.h
  功    能：记录单张牌在本场的归属、费用和临时变化。
  调用关系：BattleState 统一存储实例，CardPiles 用实例 ID 记录所在牌区。
  说    明：定义编号描述牌种，实例编号区分本场中同种牌的不同副本。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_MODEL_CARDINSTANCE_H_
#define COCOSTHESPIRE_CLASSES_MODEL_CARDINSTANCE_H_

#include <cstdint>
#include <vector>

#include "Common/Ids.h"
#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {

/***************************************************************************
  类型名称：CardCostChange
  功    能：记录一次费用修改及其生效期限。
  说    明：报价时按顺序重算，过期后移除该项，保留其他修改。
 ***************************************************************************/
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
  功    能：将卡牌定义与本场的一张具体牌关联。
  说    明：多张牌可共享定义，费用及其他实例变化按实例 ID 区分。
 ***************************************************************************/
struct CardInstance {
  CardInstanceId id{};            // 本场唯一的实例 ID。
  CardDefinitionId definition{};  // 指向静态定义的 ID。
  PlayerId owner{};               // 拥有该牌的玩家。
  bool upgraded = false;          // 是否使用升级形态。
  int replay = 0;                 // 本场附加执行次数，非额外支付或复制。
  // 打出时消耗、轮末保留和虚无消耗分别在对应时机检查。
  bool exhaustOnPlay = false;
  bool retainTurn = false;
  bool ethereal = false;
  // 仅由本轮效果赋予的标记才需复原；原有升级和本场效果不能误清。
  bool upgradeTurn = false;
  bool etherealTurn = false;
  bool exhaustOnPlayTurn = false;
  std::vector<CardCostChange> costChanges{};  // 按生效顺序重算。
  // 分开记录本场和本轮附加的弃牌自动打出标记，轮末清除临时标记。
  bool sly = false, slyTurn = false;
  int attackGrowth = 0;  // 同名牌不共享，洗回牌堆不重置。
  bool inky = false;
  std::int32_t infection = 0;  // 只存在于手牌；离手时清零。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_MODEL_CARDINSTANCE_H_
