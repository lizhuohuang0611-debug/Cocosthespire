#include "Battle/Systems/HeroAttackRuntime.h"

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Systems/AdvancedAttack.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

PlayerState* Owner(BattleState& state, EntityId actor) {
  for (auto& player : state.players)
    if (player.entity == actor) return &player;
  return nullptr;
}

CardInstance* OwnedInstance(BattleState& state, PlayerId owner,
                            CardInstanceId id) {
  const auto card =
      std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                   [id](const auto& item) { return item.id == id; });
  return card != state.cardInstances.end() && card->owner == owner ? &*card
                                                                   : nullptr;
}

int FirstStaticAttack(const CardForm& form) {
  for (const auto& spec : form.effects) {
    const auto* primitive = std::get_if<PrimitiveEffectSpec>(&spec);
    if (!primitive) continue;
    if (const auto* hit = std::get_if<DealDamageSpec>(&primitive->effect))
      return hit->amount;
    if (const auto* hit = std::get_if<RepeatedAttackSpec>(&primitive->effect))
      return hit->damage;
  }
  // 动态规则的威力不推算；只有动态攻击段的牌仍可以被消耗。
  return 0;
}

constexpr ActionFault Fault() { return {ActionFaultCode::StateInvariant}; }

class ConsumeAfterHits final : public GameAction {
 public:
  explicit ConsumeAfterHits(EntityId actor) : actor_(actor) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* owner = Owner(state, actor_);
    if (!owner || !state.content) return Fault();
    if (!owner->isAlive()) return StepCompleted{};
    auto* resolving = ResolvingAttackInstance(state, *owner);
    if (!resolving) return Fault();

    struct Candidate {
      CardInstanceId id;
      int damage;
    };
    std::vector<Candidate> attacks;
    for (const auto id : owner->piles.hand) {
      const auto* instance = OwnedInstance(state, owner->player, id);
      if (!instance) return Fault();
      const auto* definition = state.content->findCard(instance->definition);
      if (!definition || (instance->upgraded && !definition->upgraded))
        return Fault();
      const auto& form =
          instance->upgraded ? *definition->upgraded : definition->base;
      if (form.cardClass == CardClass::Attack &&
          !CardPileSystem::IsDeckBound(state, *instance))
        attacks.push_back({id, FirstStaticAttack(form)});
    }
    if (attacks.empty()) return StepCompleted{};

    auto random = owner->effectRandom;
    const auto& chosen =
        attacks[card_detail::RandomIndex(random, attacks.size())];
    if (chosen.damage < 0 || resolving->attackGrowth < 0 ||
        resolving->attackGrowth >
            std::numeric_limits<int>::max() - chosen.damage ||
        CardPileSystem::Move(state, owner->player, chosen.id, CardZone::Hand,
                             CardZone::Exhaust) != CardMoveResult::Moved)
      return Fault();
    resolving->attackGrowth += chosen.damage;
    owner->effectRandom = std::move(random);
    OnCardExhausted(context, actor_, chosen.id);
    return StepCompleted{};
  }

 private:
  EntityId actor_;
};

class ConsumeAttack final : public GameAction {
 public:
  ConsumeAttack(EntityId actor, EntityId target, int damage)
      : actor_(actor), target_(target), damage_(damage) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    const auto* owner = Owner(state, actor_);
    if (!owner || !state.findEnemy(target_)) return Fault();
    if (!owner->isAlive()) return StepCompleted{};
    const auto* card = ResolvingAttackInstance(state, *owner);
    if (!card || damage_ < 0 || card->attackGrowth < 0 ||
        card->attackGrowth > std::numeric_limits<int>::max() - damage_)
      return Fault();
    const int damage = damage_ + card->attackGrowth;
    // 两段锁定同一实例基础值，但每段重新结算属性、格挡、死亡及其派生效果。
    const PrimitiveEffectSpec twoHits{
        TargetBinding::CommandTargets,
        RepeatedAttackSpec{RepeatSource::Fixed, damage, 2, {}, {}}};
    auto hits = MakeAdvancedAttack(actor_, {target_}, twoHits, true);
    if (!hits) return Fault();
    context.scheduleFollowUp(std::move(hits));
    context.scheduleFollowUp(std::make_unique<ConsumeAfterHits>(actor_));
    return StepCompleted{};
  }

 private:
  EntityId actor_, target_;
  int damage_;
};

}  // namespace

CardInstance* ResolvingAttackInstance(BattleState& state,
                                      const PlayerState& owner) {
  if (owner.resolvingClass != CardClass::Attack || !owner.resolvingCard ||
      owner.piles.resolving.empty() ||
      owner.piles.resolving.back() != *owner.resolvingCard)
    return nullptr;
  return OwnedInstance(state, owner.player, *owner.resolvingCard);
}

std::unique_ptr<GameAction> MakeConsumeAttack(EntityId actor, EntityId target,
                                              int damage) {
  return std::make_unique<ConsumeAttack>(actor, target, damage);
}

}  // namespace cts::battle
