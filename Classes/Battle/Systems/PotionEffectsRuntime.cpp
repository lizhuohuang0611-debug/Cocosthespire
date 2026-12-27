#include "Battle/Systems/PotionEffectsRuntime.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace cts::battle::PotionEffectsRuntime {
namespace {

constexpr int kMaxPotionReplays = 32;

// nullopt 表示牌区或可信卡面损坏，false 表示正常但不符合零费选择。
std::optional<bool> CanSetCostZero(const BattleState& state, PlayerId owner,
                                   CardInstanceId id,
                                   const ContentRegistry& registry) {
  const auto* card = ChoiceSourceCard(state, owner, id, CardZone::Hand);
  if (!card) return std::nullopt;
  const auto* definition = registry.findCard(card->definition);
  if (!definition || definition->id != card->definition ||
      (card->upgraded && !definition->upgraded))
    return std::nullopt;
  const auto& form = card->upgraded ? *definition->upgraded : definition->base;
  return !form.xCost && !form.unplayable && form.energyCost >= 0;
}

class SetHandCostZero final : public GameAction {
 public:
  SetHandCostZero(PlayerId owner, std::uint8_t max_count,
                  std::vector<CardInstanceId> candidates,
                  const ContentRegistry& registry)
      : owner_(owner),
        rule_{TargetDomain::OwnHand, 1, max_count},
        candidates_(std::move(candidates)),
        registry_(registry) {}

  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    if (!requested_) {
      if (!std::holds_alternative<std::monostate>(input))
        return InvalidContinuation();
      requested_ = true;
      return WaitForChoice{owner_, rule_, std::nullopt, std::move(candidates_)};
    }
    const auto* selection = std::get_if<ChoiceSelection>(&input);
    auto* player = state.findPlayer(owner_);
    if (!selection || selection->owner != owner_ ||
        selection->battle != state.stamp.battle ||
        selection->rule.domain != rule_.domain ||
        selection->rule.minCount != rule_.minCount ||
        selection->rule.maxCount != rule_.maxCount || !player ||
        !player->isAlive())
      return InvalidContinuation();
    std::vector<CardInstance*> chosen;
    for (const auto& value : selection->values) {
      const auto* id = std::get_if<CardInstanceId>(&value);
      if (!id || !CanSetCostZero(state, owner_, *id, registry_).value_or(false))
        return InvalidContinuation();
      const auto it =
          std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                       [id](const auto& card) { return card.id == *id; });
      if (it == state.cardInstances.end()) return InvalidContinuation();
      chosen.push_back(&*it);
    }
    // 不把药水选择写入出牌上下文。只冻结之前的卡面并修改本场实例。
    if (!card_detail::FreezeHistory(state, *player, registry_))
      return ActionFault{ActionFaultCode::StateInvariant};
    for (auto* card : chosen)
      card->costChanges.push_back(
          {CardChange::CostFree, ChangeDuration::Battle});
    return StepCompleted{};
  }

 private:
  static ActionFault InvalidContinuation() {
    return {ActionFaultCode::InvalidContinuation};
  }

  PlayerId owner_;
  TargetRule rule_;
  std::vector<CardInstanceId> candidates_;
  const ContentRegistry& registry_;
  bool requested_ = false;
};

class GrantPotionEffect final : public GameAction {
 public:
  GrantPotionEffect(PlayerId owner, PotionRuntimeEffect effect, int amount)
      : owner_(owner), effect_(effect), amount_(amount) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* player = state.findPlayer(owner_);
    if (!player) return Fault();
    if (!player->isAlive()) return StepCompleted{};
    switch (effect_) {
      case PotionRuntimeEffect::ReplayNextCard:
        if (player->potionNextCardReplays < 0 ||
            player->potionNextCardReplays > kMaxPotionReplays - amount_)
          return Fault();
        player->potionNextCardReplays += amount_;
        break;
      case PotionRuntimeEffect::ExtraDrawNextThreeTurns: {
        auto& draws = player->potionDrawAfterNormal;
        const auto extra = static_cast<std::uint32_t>(amount_);
        for (const auto count : draws)
          if (count > std::numeric_limits<std::uint32_t>::max() - extra)
            return Fault();
        for (auto& count : draws) count += extra;
        break;
      }
      case PotionRuntimeEffect::MultiplyBlock: {
        // 追加精确数值，避免普通获盾流程把双盾、敏捷等修正再应用一次。
        const auto added = static_cast<std::int64_t>(player->block) * amount_;
        if (player->block < 0 ||
            added > std::numeric_limits<int>::max() - player->block)
          return Fault();
        if (added > 0) {
          player->block += static_cast<int>(added);
          QueueCardTriggers(context, player->entity, CardTiming::GainedBlock);
        }
        break;
      }
      case PotionRuntimeEffect::RetainHand: {
        const auto rounds = static_cast<std::uint32_t>(amount_);
        if (player->potionRetainRounds >
            std::numeric_limits<std::uint32_t>::max() - rounds)
          return Fault();
        player->potionRetainRounds += rounds;
        break;
      }
      case PotionRuntimeEffect::GrowMaxHp:
        if (player->hp > player->maxHp ||
            player->maxHp > std::numeric_limits<int>::max() - amount_)
          return Fault();
        player->maxHp += amount_;
        player->hp += amount_;
        state.events.Record(HpHealedEvent{player->player, amount_});
        break;
      default:
        return ActionFault{ActionFaultCode::InvalidEffect};
    }
    return StepCompleted{};
  }

 private:
  static ActionFault Fault() { return {ActionFaultCode::StateInvariant}; }

  PlayerId owner_;
  PotionRuntimeEffect effect_;
  int amount_;
};

class PotionTurnAction final : public GameAction {
 public:
  PotionTurnAction(PlayerId owner, bool at_end)
      : owner_(owner), at_end_(at_end) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* player = state.findPlayer(owner_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive()) return StepCompleted{};
    if (at_end_) {
      const auto ritual =
          StatusSystem::Stacks(state, player->entity, kRitualStatus);
      if (!ritual) return ActionFault{ActionFaultCode::StateInvariant};
      if (*ritual > 0)
        context.scheduleFollowUp(std::make_unique<ApplyStatusAction>(
            player->entity, player->entity, kStrengthStatus, *ritual));
    } else {
      auto& draws = player->potionDrawAfterNormal;
      const auto count = draws.front();
      draws = {draws[1], draws[2], 0};
      if (count > 0)
        context.scheduleFollowUp(
            std::make_unique<DrawCardsAction>(player->entity, count));
    }
    return StepCompleted{};
  }

 private:
  PlayerId owner_;
  bool at_end_;
};

}  // namespace

PlayCardResult Prepare(const BattleState& state, PlayerId owner,
                       const PotionDefinition& definition,
                       const std::vector<EntityId>& targets,
                       const ContentRegistry* registry,
                       std::unique_ptr<GameAction>& action) {
  action.reset();
  const auto effect = definition.runtimeEffect;
  const int amount = definition.runtimeAmount;
  if (effect == PotionRuntimeEffect::None ||
      effect == PotionRuntimeEffect::FillSlots)
    return amount == 0 ? PlayCardResult::Resolved
                       : PlayCardResult::InvalidContent;
  if (amount <= 0) return PlayCardResult::InvalidContent;
  const auto* player = state.findPlayer(owner);
  if (!player || !player->isAlive()) return PlayCardResult::InvalidTarget;

  switch (effect) {
    case PotionRuntimeEffect::SetHandCardCostZero: {
      if (!registry || amount > static_cast<int>(CardPiles::kMaxHandSize) ||
          !definition.effects.empty())
        return PlayCardResult::InvalidContent;
      if (!targets.empty()) return PlayCardResult::InvalidTarget;
      if (player->piles.hand.size() > CardPiles::kMaxHandSize)
        return PlayCardResult::InternalFault;
      std::vector<CardInstanceId> candidates;
      for (const auto id : player->piles.hand) {
        const auto valid = CanSetCostZero(state, owner, id, *registry);
        if (!valid) return PlayCardResult::InvalidContent;
        if (*valid) candidates.push_back(id);
      }
      if (candidates.empty()) return PlayCardResult::InvalidTarget;
      action = std::make_unique<SetHandCostZero>(
          owner, static_cast<std::uint8_t>(amount), std::move(candidates),
          *registry);
      return PlayCardResult::Resolved;
    }
    case PotionRuntimeEffect::MultiplyBlock:
      if (!targets.empty()) {
        if (targets.size() != 1) return PlayCardResult::InvalidTarget;
        const auto found = std::find_if(
            state.players.begin(), state.players.end(),
            [&](const auto& seat) { return seat.entity == targets.front(); });
        if (found == state.players.end() || !found->isAlive())
          return PlayCardResult::InvalidTarget;
        player = &*found;
      }
      if (player->block < 0) return PlayCardResult::InternalFault;
      if (static_cast<std::int64_t>(player->block) * amount >
          std::numeric_limits<int>::max() - player->block)
        return PlayCardResult::InvalidTarget;
      break;
    case PotionRuntimeEffect::ReplayNextCard:
      if (amount > kMaxPotionReplays) return PlayCardResult::InvalidContent;
      if (player->potionNextCardReplays > kMaxPotionReplays - amount)
        return PlayCardResult::InvalidTarget;
      break;
    case PotionRuntimeEffect::ExtraDrawNextThreeTurns:
      for (const auto count : player->potionDrawAfterNormal)
        if (count > std::numeric_limits<std::uint32_t>::max() -
                        static_cast<std::uint32_t>(amount))
          return PlayCardResult::InvalidTarget;
      break;
    case PotionRuntimeEffect::RetainHand:
      if (player->potionRetainRounds >
          std::numeric_limits<std::uint32_t>::max() -
              static_cast<std::uint32_t>(amount))
        return PlayCardResult::InvalidTarget;
      break;
    case PotionRuntimeEffect::Ritual: {
      const auto stacks =
          StatusSystem::Stacks(state, player->entity, kRitualStatus);
      if (!stacks) return PlayCardResult::InternalFault;
      if (*stacks > std::numeric_limits<std::int32_t>::max() - amount)
        return PlayCardResult::InvalidTarget;
      action = std::make_unique<ApplyStatusAction>(
          player->entity, player->entity, kRitualStatus, amount);
      return PlayCardResult::Resolved;
    }
    case PotionRuntimeEffect::GrowMaxHp:
      if (player->maxHp > std::numeric_limits<int>::max() - amount)
        return PlayCardResult::InvalidTarget;
      break;
    default:
      return PlayCardResult::InvalidContent;
  }
  action = std::make_unique<GrantPotionEffect>(player->player, effect, amount);
  return PlayCardResult::Resolved;
}

std::unique_ptr<GameAction> AfterNormalDraw(PlayerId owner) {
  return std::make_unique<PotionTurnAction>(owner, false);
}

std::unique_ptr<GameAction> AtTurnEnd(PlayerId owner) {
  return std::make_unique<PotionTurnAction>(owner, true);
}

void ExpireTurn(PlayerState& player) {
  player.potionNextCardReplays = 0;
  if (player.potionRetainRounds > 0) --player.potionRetainRounds;
}

}  // namespace cts::battle::PotionEffectsRuntime
