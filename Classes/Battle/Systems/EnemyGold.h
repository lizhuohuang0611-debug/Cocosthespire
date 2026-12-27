#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYGOLD_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYGOLD_H_

#include <map>

#include "Battle/Actions/ActionTypes.h"
#include "Common/Ids.h"

namespace cts::battle {
struct BattleState;

// 房主局内账本：扣本人可用余额，按窃贼与原主人托管。只有实际退场的净损失可以结转。
class EnemyGold {
 public:
  void AddSeat(PlayerId player, int balance);
  void AddGold(PlayerId player, int amount);
  int Steal(EntityId thief, PlayerId owner, int amount);
  void Refund(EntityId thief);
  void Escape(EntityId thief);
  int EscapedLoss(PlayerId owner) const;

 private:
  struct Seat {
    int gross;  // 入场金币及调试增量，未扣任何局内失窃。
    int available;
    int escaped = 0;
  };
  void Resolve(EntityId thief, bool escaped);

  std::map<PlayerId, Seat> seats_;
  std::map<EntityId, std::map<PlayerId, int>> escrow_;
};

// 撤离不算击杀，但最后一名敌人撤离仍按正常路径进入胜利结算。
StepResult EscapeWithGold(BattleState& state, EntityId thief);
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_ENEMYGOLD_H_
