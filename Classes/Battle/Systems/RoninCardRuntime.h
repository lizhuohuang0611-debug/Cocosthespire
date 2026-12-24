#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RONIN_CARD_RUNTIME_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RONIN_CARD_RUNTIME_H_

#include <memory>
#include <vector>

#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {
class ContentRegistry;
class GameAction;
struct BattleState;
struct DamageRequest;
struct PlayerState;

// Captured on the original enemy attack. Only Reduce uses the stack count.
struct EnemyAttackFocusLoss {
  enum class Mode { Protected, Reduce, Clear };
  Mode mode = Mode::Clear;
  unsigned stacks = 0;
};

namespace RoninCardRuntime {

struct DeferredHit {
  EntityId source{};
  int amount = 0;
  std::uint32_t hitRound = 0;
  EnemyAttackFocusLoss focusLoss;
};

struct State {
  std::vector<CardGenerationEntry> feints;
  unsigned flowLoss = 0;
  bool delayEnemyAttacks = false;
  std::vector<DeferredHit> deferredHits;
};

bool ValidTrigger(const CardTriggerSpec& spec, const ContentRegistry& registry);
bool Install(PlayerState& player, const CardTriggerSpec& spec);

// Called with the positive HP-bound remainder after block and all original-hit limits,
// before clamping to current HP. Returns true when redirected to the end of the target's next turn.
bool DeferEnemyAttack(const BattleState& state, PlayerState& player,
                      const DamageRequest& request, int amount);

// Called after actual enemy attack HP loss and revival. False means an invalid status update.
bool ApplyEnemyAttackFocusLoss(BattleState& state, PlayerState& player,
                               const DamageRequest& request);

std::unique_ptr<GameAction> BeforeTurnCleanup(PlayerId player);
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player, const ContentRegistry* registry);

}  // namespace RoninCardRuntime
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RONIN_CARD_RUNTIME_H_
