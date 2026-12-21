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

class PlayCardAction final : public GameAction {
 public:
  // 手动、自动共用同一次移牌与支付。after_finish 是原手动根的 CardResolved。
  PlayCardAction(PlayerId player, CardInstanceId card, int cost,
                 CardZone destination,
                 std::vector<std::unique_ptr<GameAction>> effects,
                 std::unique_ptr<GameAction> after_finish = nullptr,
                 PlayCardOptions options = {});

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
