#include "Battle/Systems/EnemyCards.h"

#include <algorithm>
#include <limits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"

namespace cts::battle::EnemyCards {
namespace {

bool Shatters(const EnemyState& enemy) {
  return enemy.isAlive() && enemy.monster == MonsterMechanic::Shatter;
}

// 哈希查找只用于校验，快照保留实际手牌和牌堆顺序。
bool CopySnapshot(BattleState& state, PlayerState& player) {
  const auto& piles = player.piles;
  const auto count =
      piles.hand.size() + piles.draw.size() + piles.discard.size();
  constexpr auto capacity = CardMutationSystem::kMaxInstances;
  auto& instances = state.cardInstances;
  if (count > capacity || instances.size() > capacity - count ||
      state.nextCardInstanceId == 0 ||
      state.nextCardInstanceId >
          std::numeric_limits<std::uint64_t>::max() - count)
    return false;

  std::unordered_map<CardInstanceId, const CardInstance*> remaining;
  remaining.reserve(instances.size());
  for (const auto& card : instances) {
    if (card.id == CardInstanceId{} ||
        static_cast<std::uint64_t>(card.id) >= state.nextCardInstanceId ||
        !remaining.emplace(card.id, &card).second)
      return false;
  }
  std::vector<CardInstance> copies;
  copies.reserve(count);
  for (const auto& seat : state.players) {
    const auto& p = seat.piles;
    for (const auto* zone :
         {&p.hand, &p.draw, &p.discard, &p.exhaust, &p.resolving}) {
      const bool take =
          &seat == &player && zone != &p.exhaust && zone != &p.resolving;
      for (const auto id : *zone) {
        const auto it = remaining.find(id);
        if (it == remaining.end() || it->second->owner != seat.player)
          return false;
        if (take) {
          auto& copy = copies.emplace_back(*it->second);
          copy.infection = 0;
          auto& costs = copy.costChanges;
          costs.erase(std::remove_if(costs.begin(), costs.end(),
                                     [](const auto& change) {
                                       return change.duration !=
                                              ChangeDuration::Battle;
                                     }),
                      costs.end());
        }
        remaining.erase(it);
      }
    }
  }
  if (!remaining.empty() || copies.size() != count) return false;

  // 为每张副本均匀随机分配位置，再按原顺序填入原牌，总耗时 O(n)，原牌相对顺序不变。
  auto& draw = player.piles.draw;
  std::vector<CardInstanceId> slots(draw.size());
  slots.reserve(draw.size() + count);
  instances.reserve(instances.size() + count);
  for (auto& copy : copies) {
    copy.id = CardInstanceId{state.nextCardInstanceId++};
    slots.push_back(copy.id);
    const auto index =
        card_detail::RandomIndex(player.effectRandom, slots.size());
    std::swap(slots.back(), slots[index]);
    instances.push_back(std::move(copy));
  }
  auto original = draw.begin();
  for (auto& id : slots)
    if (id == CardInstanceId{}) id = *original++;
  draw.swap(slots);
  return true;
}

template <class State>
auto FindCard(State& state, PlayerId owner, CardInstanceId id)
    -> decltype(&state.cardInstances.front()) {
  decltype(&state.cardInstances.front()) found = nullptr;
  for (auto& card : state.cardInstances) {
    if (card.id != id) continue;
    if (found || card.owner != owner) return nullptr;
    found = &card;
  }
  return found;
}

class InfectHandAction final : public GameAction {
 public:
  explicit InfectHandAction(PlayerId player) : player_(player) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* player = state.findPlayer(player_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive() ||
        std::none_of(state.enemies.begin(), state.enemies.end(),
                     [](const EnemyState& e) {
                       return e.isAlive() &&
                              e.monster == MonsterMechanic::Infection;
                     })) {
      return StepCompleted{};
    }
    std::vector<CardInstance*> clean, infected;
    for (const auto id : player->piles.hand) {
      auto* card = FindCard(state, player_, id);
      if (!card || card->infection < 0)
        return ActionFault{ActionFaultCode::StateInvariant};
      auto& group = card->infection == 0 ? clean : infected;
      if (std::find(group.begin(), group.end(), card) != group.end())
        return ActionFault{ActionFaultCode::StateInvariant};
      group.push_back(card);
    }
    auto random = player->effectRandom;
    std::array<CardInstance*, 2> picked{};
    std::size_t count = 0;
    const auto pick = [&](auto& candidates) {
      while (!candidates.empty() && count < picked.size()) {
        const auto i =
            candidates.size() <= picked.size() - count
                ? candidates.size() - 1
                : card_detail::RandomIndex(random, candidates.size());
        picked[count++] = candidates[i];
        std::swap(candidates[i], candidates.back());
        candidates.pop_back();
      }
    };
    pick(clean);
    pick(infected);
    for (const auto* card : picked) {
      if (card && card->infection == std::numeric_limits<std::int32_t>::max())
        return ActionFault{ActionFaultCode::StateInvariant};
    }
    for (auto* card : picked)
      if (card) ++card->infection;
    player->effectRandom = random;
    return StepCompleted{};
  }

 private:
  PlayerId player_;
};

class InfectionPlayAction final : public GameAction {
 public:
  InfectionPlayAction(PlayerId player, HandInfection infection)
      : player_(player), infection_(infection) {}

  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override {
    auto& state = context.state();
    auto* player = state.findPlayer(player_);
    if (!player || infection_.layers < 0)
      return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive() || BattleLifecycle::IsClosed(state))
      return StepCancelChain{};
    // 传播与实损无关：只更新出牌前捕获、现在仍在手中的原实例。
    std::array<CardInstance*, 2> neighbors{};
    const auto& hand = player->piles.hand;
    for (std::size_t i = 0; i < infection_.neighbors.size(); ++i) {
      const auto id = infection_.neighbors[i];
      if (id == CardInstanceId{} ||
          std::find(hand.begin(), hand.end(), id) == hand.end())
        continue;
      auto* card = FindCard(state, player_, id);
      if (!card || card->infection < 0 ||
          card->infection == std::numeric_limits<std::int32_t>::max() ||
          (i == 1 && neighbors[0] == card))
        return ActionFault{ActionFaultCode::StateInvariant};
      neighbors[i] = card;
    }
    for (auto* card : neighbors)
      if (card) ++card->infection;
    DamageAction hit(std::nullopt, player->entity, infection_.layers,
                     DamageKind::NonAttack);
    return hit.advance(context, input);
  }

 private:
  PlayerId player_;
  HandInfection infection_;
};

}  // namespace

bool HasShatter(const BattleState& state) {
  return std::any_of(state.enemies.begin(), state.enemies.end(), Shatters);
}

bool CardPileShuffled(BattleState& staged, PlayerState& player) {
  for (const auto& enemy : staged.enemies) {
    if (!Shatters(enemy)) continue;
    if (StatusSystem::Apply(staged, enemy.entity, enemy.entity, kShatterStatus,
                            1) != StatusResult::Changed ||
        StatusSystem::Apply(staged, enemy.entity, enemy.entity, kStrengthStatus,
                            2) != StatusResult::Changed) {
      return false;
    }
  }
  return CopySnapshot(staged, player);
}

std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player) {
  return std::make_unique<InfectHandAction>(player);
}

HandInfection CaptureInfection(const BattleState& state,
                               const PlayerState& player,
                               std::size_t handIndex) {
  const auto& hand = player.piles.hand;
  if (handIndex >= hand.size()) return {-1, {}};
  const auto* card = FindCard(state, player.player, hand[handIndex]);
  if (!card) return {-1, {}};
  if (!card->infection) return {};
  return {
      card->infection,
      {handIndex > 0 ? hand[handIndex - 1] : CardInstanceId{},
       handIndex + 1 < hand.size() ? hand[handIndex + 1] : CardInstanceId{}}};
}

void ScheduleInfection(ActionContext& context, PlayerId player,
                       HandInfection infection) {
  if (infection.layers != 0)
    context.scheduleFollowUp(
        std::make_unique<InfectionPlayAction>(player, infection));
}

}  // namespace cts::battle::EnemyCards
