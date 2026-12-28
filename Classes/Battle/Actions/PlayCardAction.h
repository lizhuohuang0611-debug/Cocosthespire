/***************************************************************************
  文件名称：PlayCardAction.h
  功    能：组织单次出牌的扣费、效果执行和归堆。
  调用关系：PlayCardSystem、BattleEventTests 引用本文件的声明，
            主要使用 GameAction、ContentProvider 中的声明。
  说    明：归堆行为负责清理结算区，嵌套出牌结束后恢复父牌记录。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_PLAY_CARD_ACTION_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_PLAY_CARD_ACTION_H_

#include <memory>
#include <optional>
#include <vector>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

// 只在实际有重放时保留规格和首次目标的值副本，不能跨等待借用卡牌定义。
// 重放只展开本轮效果，不会再次进入支付入口或继承新的重放资格。
/***************************************************************************
  类型名称：PlayCardOptions
  功    能：描述出牌方式及重放参数。
  说    明：自动出牌注明来源牌区，重放沿用目标并重新解析效果。
 ***************************************************************************/
struct PlayCardOptions {
  // 空值才是手动命令；实抽打击、轮末攻击可以从手牌自动打出。
  std::optional<CardZone> automaticFrom;
  CardClass kind = CardClass::Other;
  bool xCost = false;
  int repeats = 0;
  std::vector<EffectSpec> replayEffects;
  std::vector<EntityId> targets;
  const ContentRegistry* registry = nullptr;
};

/***************************************************************************
  类型名称：PlayCardAction
  功    能：管理单张牌的支付、效果和归堆。
  说    明：手动与自动出牌共用结算流程，自动出牌还需恢复父牌上下文。
 ***************************************************************************/
class PlayCardAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PlayCardAction
    功    能：接收待执行效果并保存出牌参数。
    输入参数：player：玩家身份；card：卡牌实例编号；cost：本次所需的费用；
              destination：移动后的目标牌区；effects：按声明顺序排列的效果，按值移交所有权；
              after_finish：手动根行为的结算通知，按值移交所有权，默认为 nullptr；
              options：本次操作的可选设置，默认为 {}。
    返 回 值：无。
    说    明：构造时只接管行为对象，实际支付在推进时执行。
   ***************************************************************************/
  PlayCardAction(PlayerId player, CardInstanceId card, int cost,
                 CardZone destination,
                 std::vector<std::unique_ptr<GameAction>> effects,
                 std::unique_ptr<GameAction> after_finish = nullptr,
                 PlayCardOptions options = {});

  /***************************************************************************
    函数名称：advance
    功    能：校验出牌并安排效果和收尾。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；input：首次执行标记、选择结果或跳过标记。
    返 回 值：安排成功时完成，状态或效果异常时返回故障。
    说    明：自动出牌费用必须为零，手动出牌要求当前席位可行动。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput& input) override;

 private:
  PlayerId player_;
  CardInstanceId card_;
  int cost_;
  CardZone destination_;
  std::vector<std::unique_ptr<GameAction>> effects_;
  std::unique_ptr<GameAction> after_finish_;
  PlayCardOptions options_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_PLAY_CARD_ACTION_H_
