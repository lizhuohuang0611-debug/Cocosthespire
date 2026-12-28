/***************************************************************************
  文件名称：PlayCardAction.h
  功    能：声明用于组织单次出牌的扣费、效果执行和归堆的接口和数据类型。
  调用关系：PlayCardSystem、BattleEventTests 引用本文件的声明，
            主要使用 GameAction、ContentProvider 中的声明。
  说    明：具体实现位于 PlayCardAction.cpp，调用方通过本文件使用战斗规则接口。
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
  功    能：保存出牌牌选项相关的自动来源、类别、X值费用。
  说    明：包含 automaticFrom、kind、xCost、repeats、replayEffects 等字段。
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
  功    能：封装出牌牌所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存玩家、牌、费用。
 ***************************************************************************/
class PlayCardAction final : public GameAction {
 public:
  // 手动、自动共用同一次移牌与支付。after_finish 是原手动根的 CardResolved。
  /***************************************************************************
    函数名称：PlayCardAction
    功    能：初始化 PlayCardAction 对象，接收玩家、牌、费用。
    输入参数：player：玩家身份；card：卡牌实例编号；cost：本次所需的费用；
              destination：移动后的目标牌区；effects：按声明顺序排列的效果，按值移交所有权；
              after_finish：结算完成后的处理，按值移交所有权，默认为 nullptr；
              options：本次操作的可选设置，默认为 {}。
    返 回 值：无。
    说    明：由 PlayCardAction 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  PlayCardAction(PlayerId player, CardInstanceId card, int cost,
                 CardZone destination,
                 std::vector<std::unique_ptr<GameAction>> effects,
                 std::unique_ptr<GameAction> after_finish = nullptr,
                 PlayCardOptions options = {});

  /***************************************************************************
    函数名称：advance
    功    能：推进出牌牌的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；input：首次执行标记、选择结果或跳过标记。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：覆写基类的 advance 接口。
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
