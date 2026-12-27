#include "Battle/Systems/RoninCardRuntime.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ChoiceActions.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace cts::battle::RoninCardRuntime {
namespace {

using FocusMode = EnemyAttackFocusLoss::Mode;

EnemyAttackFocusLoss FocusLossAtHit(const BattleState& state,
                                    const PlayerState& player) {
  if (player.protectFocusRound && player.protectFocusRound == state.stamp.round)
    return {FocusMode::Protected, 0};
  if (player.ronin.flowLoss) return {FocusMode::Reduce, player.ronin.flowLoss};
  return {FocusMode::Clear, 0};
}

class SettleDeferredHits final : public GameAction {
 public:
  explicit SettleDeferredHits(PlayerId id) : id_(id) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* player = state.findPlayer(id_);
    if (!player || state.phase != BattlePhase::EndTurnSettlement)
      return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive()) return StepCompleted{};

    // 本轮效果产生的攻击不在本回合结束时到期。
    auto& pending = player->ronin.deferredHits;
    const auto firstFuture = std::find_if(
        pending.begin(), pending.end(),
        [&](const auto& hit) { return hit.hitRound >= state.stamp.round; });
    for (auto it = pending.begin(); it != firstFuture; ++it) {
      context.scheduleFollowUp(std::make_unique<DamageAction>(
          DamageRequest{it->source, player->entity, it->amount,
                        DamageKind::Attack, it->focusLoss}));
    }
    pending.erase(pending.begin(), firstFuture);
    return StepCompleted{};
  }

 private:
  PlayerId id_;
};

class ApplyFeint final : public GameAction {
 public:
  ApplyFeint(PlayerId id, const ContentRegistry& registry,
             CardGenerationEntry replacement,
             std::optional<CardSelectionRecord> previous)
      : id_(id),
        registry_(registry),
        replacement_(replacement),
        previous_(std::move(previous)) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    if (!CardMutationSystem::Transform(state, registry_, id_, {replacement_}))
      return ActionFault{ActionFaultCode::StateInvariant};
    auto* player = state.findPlayer(id_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    // 回合开始时的选择独立于卡牌的选择上下文。
    player->lastSelection = std::move(previous_);
    return StepCompleted{};
  }

 private:
  PlayerId id_;
  const ContentRegistry& registry_;
  CardGenerationEntry replacement_;
  std::optional<CardSelectionRecord> previous_;
};

class ChooseAttack final : public GameAction {
 public:
  ChooseAttack(PlayerId id, const ContentRegistry& registry,
               CardGenerationEntry replacement)
      : id_(id), registry_(registry), replacement_(replacement) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    const auto* player = state.findPlayer(id_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive()) return StepCompleted{};

    std::vector<CardInstanceId> candidates;
    for (const auto id : player->piles.hand) {
      const auto it =
          std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                       [id](const auto& card) { return card.id == id; });
      if (it == state.cardInstances.end() || it->owner != id_)
        return ActionFault{ActionFaultCode::StateInvariant};
      const auto* definition = registry_.findCard(it->definition);
      if (!definition || definition->id != it->definition ||
          (it->upgraded && !definition->upgraded))
        return ActionFault{ActionFaultCode::StateInvariant};
      const auto& form =
          it->upgraded ? *definition->upgraded : definition->base;
      if (form.cardClass == CardClass::Attack && !form.battleOnly &&
          !definition->base.deckBound && !form.deckBound)
        candidates.push_back(id);
    }
    if (candidates.empty()) return StepCompleted{};
    context.scheduleFollowUp(std::make_unique<RequestChoiceAction>(
        player->entity, TargetRule{TargetDomain::OwnHand, 1, 1}, std::nullopt,
        std::nullopt, std::move(candidates)));
    context.scheduleFollowUp(std::make_unique<ApplyFeint>(
        id_, registry_, replacement_, player->lastSelection));
    return StepCompleted{};
  }

 private:
  PlayerId id_;
  const ContentRegistry& registry_;
  CardGenerationEntry replacement_;
};

class QueueFeints final : public GameAction {
 public:
  QueueFeints(PlayerId id, const ContentRegistry* registry)
      : id_(id), registry_(registry) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    const auto* player = state.findPlayer(id_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive() || player->ronin.feints.empty())
      return StepCompleted{};
    if (!registry_) return ActionFault{ActionFaultCode::StateInvariant};
    // 每份已生效的副本都重新查找选项，先前选中的牌已变成佯攻。
    for (const auto& replacement : player->ronin.feints)
      context.scheduleFollowUp(
          std::make_unique<ChooseAttack>(id_, *registry_, replacement));
    return StepCompleted{};
  }

 private:
  PlayerId id_;
  const ContentRegistry* registry_;
};

}  // namespace

bool ValidTrigger(const CardTriggerSpec& spec,
                  const ContentRegistry& registry) {
  if (spec.timing != CardTiming::Immediate) return false;
  switch (spec.response) {
    case CardResponse::RoninFeint:
      return spec.amount == 1 && ValidTransform({spec.generated}, registry);
    case CardResponse::RoninFlow:
      return spec.amount == 3 || spec.amount == 4;
    case CardResponse::RoninDelay:
      return spec.amount == 1;
    default:
      return false;
  }
}

bool Install(PlayerState& player, const CardTriggerSpec& spec) {
  switch (spec.response) {
    case CardResponse::RoninFeint:
      player.ronin.feints.push_back(spec.generated);
      return true;
    case CardResponse::RoninFlow: {
      if (spec.amount != 3 && spec.amount != 4) return false;
      const auto loss = static_cast<unsigned>(spec.amount);
      auto& current = player.ronin.flowLoss;
      current = current ? std::min(current, loss) : loss;
      return true;
    }
    case CardResponse::RoninDelay:
      player.ronin.delayEnemyAttacks = true;
      return true;
    default:
      return false;
  }
}

bool DeferEnemyAttack(const BattleState& state, PlayerState& player,
                      const DamageRequest& request, int amount) {
  if (!player.ronin.delayEnemyAttacks || amount <= 0 ||
      request.kind != DamageKind::Attack || request.deferredFocusLoss ||
      !request.source || !state.findEnemy(*request.source))
    return false;
  player.ronin.deferredHits.push_back({*request.source, amount,
                                       state.stamp.round,
                                       FocusLossAtHit(state, player)});
  return true;
}

bool ApplyEnemyAttackFocusLoss(BattleState& state, PlayerState& player,
                               const DamageRequest& request) {
  if (!player.isAlive()) return true;
  const auto loss = request.deferredFocusLoss ? *request.deferredFocusLoss
                                              : FocusLossAtHit(state, player);
  if (loss.mode == FocusMode::Protected) return true;
  const auto count = loss.mode == FocusMode::Reduce
                         ? std::optional<std::uint32_t>{loss.stacks}
                         : std::nullopt;
  return StatusSystem::Remove(state, player.entity, kFocusStatus, count) !=
         StatusResult::Fault;
}

std::unique_ptr<GameAction> BeforeTurnCleanup(PlayerId player) {
  return std::make_unique<SettleDeferredHits>(player);
}

std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player,
                                            const ContentRegistry* registry) {
  return std::make_unique<QueueFeints>(player, registry);
}

}  // namespace cts::battle::RoninCardRuntime
