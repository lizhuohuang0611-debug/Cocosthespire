#include "Battle/Systems/AutoPlaySystem.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/PlayCardSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

PlayerState* Owner(BattleState& state, EntityId actor) {
  PlayerState* owner = nullptr;
  for (auto& player : state.players) {
    if (player.entity != actor) continue;
    if (owner) return nullptr;
    owner = &player;
  }
  return owner;
}

// 只在本步筛选时读取当前形态。后续行为只保存 ID，不借用实例表或牌堆中的地址。
struct Face {
  CardInstance& instance;
  const CardDefinition& definition;
  const CardForm& form;
};

std::optional<Face> Read(BattleState& state, PlayerId owner,
                         CardInstanceId id) {
  if (!state.content) return std::nullopt;
  const auto it =
      std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                   [id](const auto& card) { return card.id == id; });
  if (it == state.cardInstances.end() || it->owner != owner)
    return std::nullopt;
  const auto* def = state.content->findCard(it->definition);
  if (!def || def->id != it->definition || (it->upgraded && !def->upgraded))
    return std::nullopt;
  return Face{*it, *def, it->upgraded ? *def->upgraded : def->base};
}

// 不在通知时预备整批牌：上一张的重放、选牌、洗牌和归宿都可能改变下一张的执行条件。
class PlayInstance final : public GameAction {
 public:
  PlayInstance(PlayerId owner, CardInstanceId card, CardZone source,
               std::optional<EntityId> target = std::nullopt)
      : owner_(owner), card_(card), source_(source), target_(target) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    const auto* registry = context.state().content;
    if (!registry) return ActionFault{ActionFaultCode::InvalidEffect};
    return PlayCardSystem::QueueAutomatic(context, owner_, card_, source_,
                                          *registry, target_);
  }

 private:
  PlayerId owner_;
  CardInstanceId card_;
  CardZone source_;
  std::optional<EntityId> target_;
};

class PlayExhausted final : public GameAction {
 public:
  PlayExhausted(EntityId actor, std::optional<EntityId> shiv_target,
                bool upgrade)
      : actor_(actor), shiv_target_(shiv_target), upgrade_(upgrade) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* owner = Owner(state, actor_);
    if (!owner) return ActionFault{ActionFaultCode::StateInvariant};
    if (!owner->isAlive()) return StepCompleted{};
    if (!state.content) return ActionFault{ActionFaultCode::InvalidEffect};
    if (shiv_target_) {
      const auto* enemy = state.findEnemy(*shiv_target_);
      if (enemy && enemy->dragonTransitionGuard) return StepCompleted{};
    }
    if (upgrade_ &&
        !card_detail::FreezeHistory(state, *owner, *state.content)) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    // 本步先完成所有升级并锁定原顺序；子牌重新消耗或新加入消耗堆都不扩展本批次。
    for (const auto id : owner->piles.exhaust) {
      const auto face = Read(state, owner->player, id);
      if (!face) return ActionFault{ActionFaultCode::StateInvariant};
      if (shiv_target_ ? !face->form.shivTag : !face->form.playFromExhaustAtEnd)
        continue;
      if (upgrade_ && face->definition.upgraded) {
        face->instance.upgraded = true;
        face->instance.upgradeTurn = false;
      }
      context.scheduleFollowUp(std::make_unique<PlayInstance>(
          owner->player, id, CardZone::Exhaust, shiv_target_));
    }
    return StepCompleted{};
  }

 private:
  EntityId actor_;
  std::optional<EntityId> shiv_target_;
  bool upgrade_;
};

class AutoPlayAction final : public GameAction {
 public:
  AutoPlayAction(EntityId actor, std::uint64_t count, bool use_x, bool exhaust,
                 const ContentRegistry& registry)
      : actor_(actor),
        remaining_(count),
        use_x_(use_x),
        exhaust_(exhaust),
        registry_(registry) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* owner = Owner(state, actor_);
    if (!owner) return ActionFault{ActionFaultCode::StateInvariant};
    if (!owner->isAlive()) return StepCompleted{};
    if (use_x_) {
      if (owner->xValue < 0)
        return ActionFault{ActionFaultCode::StateInvariant};
      remaining_ += static_cast<std::uint64_t>(owner->xValue);
    }
    if (remaining_ == 0) return StepCompleted{};

    if (owner->piles.draw.empty()) {
      if (owner->piles.discard.empty()) return StepCompleted{};
      std::vector<CardInstanceId> moved;
      if (DrawSystem::ShuffleDiscard(state, owner->player, &moved) !=
          ShuffleResult::Shuffled) {
        return ActionFault{ActionFaultCode::StateInvariant};
      }
      // 洗牌触发可能取走堆顶甚至打开选择，必须在它们完成后重新读取牌堆。
      if (!owner->triggers.empty())
        QueueCardTriggers(context, actor_, CardTiming::Shuffled);
      EventRelicRuntime::QueueAfterReshuffle(context, owner->player, moved);
    } else {
      const auto result = PlayCardSystem::QueueTopCard(context, owner->player,
                                                       exhaust_, registry_);
      if (!std::holds_alternative<StepCompleted>(result)) return result;
      --remaining_;
    }
    // 子牌所有效果、重放与收尾均早于下一次尝试；实际张数只在首次读取 X。
    if (remaining_ > 0) {
      context.scheduleFollowUp(std::make_unique<AutoPlayAction>(
          actor_, remaining_, false, exhaust_, registry_));
    }
    return StepCompleted{};
  }

 private:
  EntityId actor_;
  std::uint64_t remaining_;
  bool use_x_, exhaust_;
  const ContentRegistry& registry_;
};

}  // namespace

std::unique_ptr<GameAction> MakeAutoPlayAction(
    EntityId actor, AutoPlaySpec spec, const ContentRegistry& registry) {
  return std::make_unique<AutoPlayAction>(actor, spec.count, spec.useX,
                                          spec.exhaust, registry);
}

void QueueSly(ActionContext& context, EntityId actor, CardInstanceId card) {
  auto& state = context.state();
  const auto* owner = Owner(state, actor);
  if (!owner || !owner->isAlive()) return;
  const auto face = Read(state, owner->player, card);
  if (face &&
      (face->form.sly || face->instance.sly || face->instance.slyTurn)) {
    context.scheduleFollowUp(
        std::make_unique<PlayInstance>(owner->player, card, CardZone::Discard));
  }
}

void QueueDrawnStrike(ActionContext& context, EntityId actor,
                      CardInstanceId card) {
  auto& state = context.state();
  const auto* owner = Owner(state, actor);
  if (!owner || !owner->isAlive() || !owner->autoPlayStrikes) return;
  const auto face = Read(state, owner->player, card);
  if (face && face->form.strikeTag) {
    context.scheduleFollowUp(
        std::make_unique<PlayInstance>(owner->player, card, CardZone::Hand));
  }
}

void QueueExhaustedAtEnd(ActionContext& context, EntityId actor) {
  if (context.state().content) {
    context.scheduleFollowUp(
        std::make_unique<PlayExhausted>(actor, std::nullopt, false));
  }
}

void QueueRandomAttack(ActionContext& context, EntityId actor) {
  auto& state = context.state();
  auto* owner = Owner(state, actor);
  if (!owner || !owner->isAlive()) return;
  std::vector<CardInstanceId> attacks;
  for (auto id : owner->piles.hand) {
    const auto face = Read(state, owner->player, id);
    if (face && face->form.cardClass == CardClass::Attack)
      attacks.push_back(id);
  }
  if (attacks.empty()) return;
  const auto card =
      attacks[card_detail::RandomIndex(owner->effectRandom, attacks.size())];
  context.scheduleFollowUp(
      std::make_unique<PlayInstance>(owner->player, card, CardZone::Hand));
}

void QueueExhaustedShivs(ActionContext& context, EntityId actor,
                         EntityId target, bool upgrade) {
  context.scheduleFollowUp(
      std::make_unique<PlayExhausted>(actor, target, upgrade));
}

}  // namespace cts::battle
