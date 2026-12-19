/***************************************************************************
  文件名称：PlayCardAction.h
  功    能：声明已校验出牌的根行为。
  调用关系：PlayCardSystem 创建；ActionExecutor 执行；行为登记效果及收尾。
  说    明：这是内部行为，不是 UI 可直接调用的出牌入口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_PLAY_CARD_ACTION_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_PLAY_CARD_ACTION_H_

#include <memory>
#include <vector>

#include "Battle/Actions/GameAction.h"
#include "Common/Ids.h"
#include "Core/Contracts/BattleTypes.h"

namespace cts::battle {

/***************************************************************************
  类型名称：PlayCardAction
  功    能：封装一次已通过校验的出牌。
  说    明：保存费用、实例 ID、收尾牌区和已解析行为；不保存定义或实体指针。
 ***************************************************************************/
class PlayCardAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PlayCardAction
    功    能：接管已解析的效果行为。
    输入参数：player/card：玩家和牌；cost：费用；destination：收尾牌区；effects：行为列表。
    返 回 值：无（构造函数）。
    说    明：创建时不扣费、不移牌、不造成伤害。
   ***************************************************************************/
  PlayCardAction(PlayerId player, CardInstanceId card, int cost,
                 CardZone destination,
                 std::vector<std::unique_ptr<GameAction>> effects,
                 std::unique_ptr<GameAction> after_finish = nullptr);

  /***************************************************************************
    函数名称：advance
    功    能：扣费、将牌移到 Resolving 并登记效果与收尾。
    输入参数：context：执行环境；input：同步行为不使用。
    返 回 值：完成或内部故障。
    说    明：前置条件由入口检查；异常状态由执行器停止。
   ***************************************************************************/
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override;

 private:
  PlayerId player_;
  CardInstanceId card_;
  int cost_;
  CardZone destination_;
  std::vector<std::unique_ptr<GameAction>> effects_;
  std::unique_ptr<GameAction> after_finish_;  // 普通收尾后的触发行为。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_PLAY_CARD_ACTION_H_
