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

// 在敌人原始攻击时记录。只有 Reduce 使用层数。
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

// 格挡和原始伤害限制生效后、按当前生命截断前传入正值余量。推迟到目标下回合结束时返回真。
bool DeferEnemyAttack(const BattleState& state, PlayerState& player,
                      const DamageRequest& request, int amount);

// 在敌方攻击实际扣血和复活后调用，返回假表示状态更新无效。
bool ApplyEnemyAttackFocusLoss(BattleState& state, PlayerState& player,
                               const DamageRequest& request);

std::unique_ptr<GameAction> BeforeTurnCleanup(PlayerId player);
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player,
                                            const ContentRegistry* registry);

}  // namespace RoninCardRuntime
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RONIN_CARD_RUNTIME_H_
