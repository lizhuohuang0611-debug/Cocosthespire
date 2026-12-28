/***************************************************************************
  文件名称：DrawCardsAction.h
  功    能：推进抽牌请求并安排洗牌及溢出处理。
  调用关系：EffectResolver或抽牌行为创建；ActionExecutor调用advance。
  说    明：抽牌链按单张推进，洗牌和触发效果完成后再处理余量。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_DRAWCARDSACTION_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_DRAWCARDSACTION_H_

#include <cstdint>

#include "Battle/Actions/GameAction.h"
#include "Common/Ids.h"

namespace cts::battle {

/***************************************************************************
  类型名称：DrawCardsAction
  功    能：推进单次抽牌请求。
  说    明：每次推进至多抽一张或分流一张溢出牌，或登记洗牌与剩余请求。
 ***************************************************************************/
class DrawCardsAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：DrawCardsAction
    功    能：推进单次抽牌请求。
    输入参数：actor：发起效果的实体编号；remaining：尚未处理的数量；normal_draw：是否常规抽牌，
              默认为 false；continuation：是否续执行，默认为 false；
              until_hand_full：是否直到手牌已满，默认为 false。
    返 回 值：无。
    说    明：每次推进至多抽一张或分流一张溢出牌，或登记洗牌与剩余请求。
   ***************************************************************************/
  explicit DrawCardsAction(EntityId actor, std::uint32_t remaining,
                           bool normal_draw = false, bool continuation = false,
                           bool until_hand_full = false);

  /***************************************************************************
    函数名称：advance
    功    能：执行本次牌堆步骤。
    输入参数：context：原始状态及后续计划；input：同步阶段不使用。
    返 回 值：StepCompleted或ActionFault。
    说    明：只登记后续行为，不直接调用执行器或其他行为的advance。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  EntityId actor_;  // 施放者实体 ID，每次推进时重新查找玩家。
  bool normal_draw_;
  bool continuation_;
  bool until_hand_full_;
  std::uint32_t remaining_;  // 当前尚未满足的抽牌请求。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_DRAWCARDSACTION_H_
