#include "Content/Dragon.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "Content/CardCatalog.h"
#include "Content/EnemyEffects.h"

namespace cts::content {
namespace {
using namespace cts::battle;
using namespace enemy;
using Move = DragonMove;

constexpr EnemyPolicyId kPolicy{901};
constexpr int kPhaseHp = 333;  // 单人和双人的两条生命均使用固定值。
const EnemyDefinition kSolo{
    EnemyDefinitionId{901}, kPhaseHp, kPolicy, kPhaseHp,
    BossMechanic::Dragon,   0,        3,       {{kDormantStatus, 1}}};
const EnemyDefinition kDuo{
    EnemyDefinitionId{902}, kPhaseHp, kPolicy, kPhaseHp,
    BossMechanic::Dragon,   0,        3,       {{kDormantStatus, 1}}};
constexpr auto kCoin = CardId(CardPool::Special, 3);
constexpr auto kMolten = CardId(CardPool::Special, 4);
constexpr auto kBurn = CardId(CardPool::Special, 5);

PrimitiveEffectSpec GiveCard(CardDefinitionId card, int count, CardZone zone) {
  return {TargetBinding::IntentTargets,
          EnemyOperationSpec{EnemyOperation::GiveCards, count, card, {}, zone}};
}

PrimitiveEffectSpec MeltCoins() {
  return {
      TargetBinding::IntentTargets,
      EnemyOperationSpec{EnemyOperation::TransformCards, 0, kCoin, kMolten}};
}

Move SelectMove(const EnemyDecisionView& view, const CombatantView& self) {
  // 出牌后或行动前毒伤都可能换阶段。只有实际行动会由核心消费开场标志。
  if (view.phase == 2 && view.phaseOpeningPending) return Move::W1;
  const auto previous =
      view.previous ? static_cast<Move>(view.previous->moveId) : Move::G1;
  if (view.reason != DecisionReason::RoundPlanning && view.previous)
    return previous;

  if (view.phase == 2) {
    switch (static_cast<Move>(view.lastExecutedMove)) {
      case Move::W2:
        return Move::W3;
      case Move::W3:
        return Move::W4;
      case Move::W4:
        return Move::W5;
      default:
        return Move::W2;
    }
  }
  // G1 只可能出现在前四轮。仅在轮初检查是否掉血，完全格挡不打断重复。
  if (previous == Move::G1 && view.round <= 4 && self.hp == self.maxHp)
    return Move::G1;
  if (previous == Move::G2) return Move::G3;
  if (previous == Move::G3) return Move::G4;
  return Move::G2;
}

EnemyPlan AffectAll(std::uint32_t id, const EnemyDecisionView& view,
                    std::vector<EffectSpec> effects) {
  EnemyPlan plan{id, EnemyTargetPolicy::Specified, {}, std::move(effects)};
  for (const auto& player : view.players) {
    if (player.hp > 0) plan.preferredTargets.push_back(player.id);
  }
  return plan;
}

class DragonPolicy final : public IEnemyPolicy {
 public:
  EnemyPlan plan(const EnemyDecisionView& view,
                 DecisionRandom&) const override {
    const auto self = std::find_if(
        view.enemies.begin(), view.enemies.end(),
        [&](const auto& e) { return e.id == view.actor && e.hp > 0; });
    if (!view.round || self == view.enemies.end() ||
        (view.phase != 1 && view.phase != 2))
      return {};
    const auto move = SelectMove(view, *self);
    const auto id = static_cast<std::uint32_t>(move);
    switch (move) {
      case Move::G1:
        return AffectAll(id, view,
                         {Guard(30), GiveCard(kCoin, 3, CardZone::Discard)});
      case Move::G2:
        return AffectAll(id, view, {Strike(15), Apply(kFrailStatus, 1)});
      case Move::G3:
        return AffectAll(id, view,
                         {Strike(8), Strike(8), Strike(8),
                          GiveCard(kCoin, 2, CardZone::Discard)});
      case Move::G4:
        return {id, EnemyTargetPolicy::Fixed, {}, {Guard(20), Strength(4)}};
      case Move::W1:
        return AffectAll(id, view,
                         {MeltCoins(), Apply(kWeakStatus, 99),
                          Apply(kVulnerableStatus, 99)});
      case Move::W2:
        return AffectAll(id, view,
                         {Strike(15), GiveCard(kBurn, 1, CardZone::Hand)});
      case Move::W3:
      case Move::W5:
        return {id, EnemyTargetPolicy::Fixed, {}, {Guard(30), Strength(3)}};
      case Move::W4:
        return AffectAll(
            id, view,
            {Strike(8), Strike(8), GiveCard(kBurn, 2, CardZone::Hand)});
    }
    return {};
  }
};
}  // namespace

const battle::EnemyDefinition* DragonDefinition(std::size_t playerCount) {
  if (playerCount == 1) return &kSolo;
  if (playerCount == 2) return &kDuo;
  return nullptr;
}

const battle::IEnemyPolicy* FindDragonPolicy(battle::EnemyPolicyId id) {
  static const DragonPolicy policy;
  return id == kPolicy ? &policy : nullptr;
}

}  // namespace cts::content
