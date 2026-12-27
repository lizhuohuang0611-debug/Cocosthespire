#include "Battle/Systems/EventRelicRuntime.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/ChoiceSystem.h"
#include "Battle/Systems/DamageResolver.h"
#include "Model/BattleState.h"

namespace cts::battle::EventRelicRuntime {
namespace {

enum Relic : std::uint8_t {
  Lantern = 1 << 0,
  ShiftTag = 1 << 1,
  SaltCrystal = 1 << 2,
  SlowNeedle = 1 << 3,
  Gear = 1 << 4,
  FeatherBrace = 1 << 5,
  AshSeal = 1 << 6
};

bool Has(const PlayerState& player, Relic relic) {
  return (player.eventRelics.owned & relic) != 0;
}

PlayerState* Owner(BattleState& state, EntityId actor) {
  const auto it = std::find_if(
      state.players.begin(), state.players.end(),
      [actor](const auto& player) { return player.entity == actor; });
  return it == state.players.end() ? nullptr : &*it;
}

const CardInstance* Instance(const BattleState& state, PlayerId owner,
                             CardInstanceId id) {
  const auto it =
      std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                   [owner, id](const auto& card) {
                     return card.id == id && card.owner == owner;
                   });
  return it == state.cardInstances.end() ? nullptr : &*it;
}

// 卡池高 16 位 / 局部编号低 16 位。只认战士、猎手、浪人的基础定义，升级沿用同一 ID。
bool IsStarter(CardDefinitionId id, std::uint32_t number) {
  const auto value = static_cast<std::uint32_t>(id);
  const auto pool = value >> 16;
  return pool >= 1 && pool <= 3 && (value & 0xffff) == number;
}

bool IsStatusCard(CardDefinitionId id) {
  // 特殊池 #4～6 是熔化金属、灼伤、诱惑；#1～3 是其他牌，#7 起是诅咒。
  return id == CardDefinitionId{0x00050004} ||
         id == CardDefinitionId{0x00050005} ||
         id == CardDefinitionId{0x00050006};
}

void Block(ActionContext& context, EntityId owner, int amount) {
  context.scheduleFollowUp(std::make_unique<GainBlockAction>(owner, amount));
}

// 走现有选牌会话但不改写 lastSelection：洗牌可嵌套在一张正在使用选择结果的牌中。
class ChooseRelicCard final : public GameAction {
 public:
  explicit ChooseRelicCard(PlayerId owner)
      : owner_(owner), rule_{TargetDomain::OwnHand, 0, 1} {}
  ChooseRelicCard(PlayerId owner, std::vector<CardInstanceId> shuffled)
      : owner_(owner),
        rule_{TargetDomain::OwnDraw, 0, 1},
        shuffled_(std::move(shuffled)) {
    std::sort(shuffled_.begin(), shuffled_.end());
  }

  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* player = state.findPlayer(owner_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    if (!player->isAlive()) return StepCompleted{};

    if (!requested_) {
      if (!std::holds_alternative<std::monostate>(input))
        return BadContinuation();
      requested_ = true;
      if (rule_.domain == TargetDomain::OwnHand)
        return WaitForChoice{owner_, rule_, std::nullopt};
      if (player->piles.hand.size() >= CardPiles::kMaxHandSize)
        return StepCompleted{};
      // 先序检索可能已移走一部分洗回的牌，也可能新加入其他牌。只开放原批次仍在抽堆的实例。
      std::vector<CardInstanceId> candidates;
      for (const auto id : player->piles.draw) {
        if (std::binary_search(shuffled_.begin(), shuffled_.end(), id))
          candidates.push_back(id);
      }
      return WaitForChoice{owner_, rule_, std::nullopt, std::move(candidates)};
    }

    if (std::holds_alternative<ChoiceSkipped>(input)) return StepCompleted{};
    const auto* selection = std::get_if<ChoiceSelection>(&input);
    if (!selection || selection->owner != owner_ ||
        selection->battle != state.stamp.battle ||
        selection->rule.domain != rule_.domain ||
        selection->rule.minCount != rule_.minCount ||
        selection->rule.maxCount != rule_.maxCount ||
        selection->values.size() > rule_.maxCount) {
      return BadContinuation();
    }
    if (selection->values.empty()) return StepCompleted{};
    const auto* id = std::get_if<CardInstanceId>(&selection->values.front());
    if (!id) return BadContinuation();
    if (rule_.domain == TargetDomain::OwnHand) {
      if (!ChoiceSourceCard(state, owner_, *id, CardZone::Hand))
        return BadContinuation();
      player->eventRelics.slowNeedleCard = *id;
    } else if (MoveSelectedHandCards(state, *selection, CardZone::Hand) !=
               ChoiceMoveResult::Moved) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    return StepCompleted{};
  }

 private:
  static ActionFault BadContinuation() {
    return {ActionFaultCode::InvalidContinuation};
  }

  PlayerId owner_;
  TargetRule rule_;
  std::vector<CardInstanceId> shuffled_;
  bool requested_ = false;
};

class FinishGearAttack final : public GameAction {
 public:
  FinishGearAttack(PlayerId owner, std::uint64_t execution)
      : owner_(owner), execution_(execution) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* player = state.findPlayer(owner_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    auto& relics = player->eventRelics;
    auto& attacks = relics.gearAttacks;
    const auto it = std::find_if(
        attacks.begin(), attacks.end(),
        [&](const auto& attack) { return attack.execution == execution_; });
    if (it == attacks.end()) return StepCompleted{};
    const auto count = it->count;
    attacks.erase(it);
    const auto round = state.stamp.round;
    if (count == 2 && player->isAlive() && round && relics.gearRound != round) {
      relics.gearRound = round;
      Block(context, player->entity, 5);
    }
    return StepCompleted{};
  }

 private:
  PlayerId owner_;
  std::uint64_t execution_;
};

}  // namespace

void Install(EventRelicState& relics, RelicDefinitionId id) {
  switch (static_cast<std::uint32_t>(id)) {
    case 4001:
      relics.owned |= Lantern;
      break;
    case 4002:
      relics.owned |= ShiftTag;
      break;
    case 4003:
      relics.owned |= SaltCrystal;
      break;
    case 4004:
      relics.owned |= SlowNeedle;
      break;
    case 4005:
      relics.owned |= Gear;
      break;
    case 4007:
      relics.owned |= FeatherBrace;
      break;
    case 4009:
      relics.owned |= AshSeal;
      break;
    default:
      break;
  }
}

void QueueAfterReshuffle(ActionContext& context, PlayerId owner,
                         const std::vector<CardInstanceId>& shuffled) {
  auto* player = context.state().findPlayer(owner);
  if (!player || !player->isAlive() || !Has(*player, Lantern) ||
      player->eventRelics.lanternUsed || shuffled.empty())
    return;
  // 跳过/满手/候选被先序取空，都不会把首次资格留到下次洗回。
  player->eventRelics.lanternUsed = true;
  context.scheduleFollowUp(std::make_unique<ChooseRelicCard>(owner, shuffled));
}

void OnEnergyPaid(ActionContext& context, PlayerState& player, int before,
                  int after) {
  if (!Has(player, FeatherBrace) || player.eventRelics.featherBraceUsed ||
      before <= 0 || after != 0)
    return;
  player.eventRelics.featherBraceUsed = true;
  Block(context, player.entity, 10);
}

void OnCardExecutionStarted(ActionContext& context, PlayerState& player,
                            CardInstanceId card, CardClass kind) {
  auto& relics = player.eventRelics;
  if (kind == CardClass::Attack && relics.saltCrystalReady) {
    relics.saltCrystalReady = false;
    relics.saltCrystalExecution = player.executionNumber;
  }
  if (!Has(player, ShiftTag) ||
      relics.shiftTag == EventRelicState::ShiftTag::Spent)
    return;
  const auto* instance = Instance(context.state(), player.player, card);
  if (!instance) return;
  if (relics.shiftTag == EventRelicState::ShiftTag::WaitingForStrike &&
      IsStarter(instance->definition, 1)) {
    relics.shiftTag = EventRelicState::ShiftTag::WaitingForDefend;
  } else if (relics.shiftTag == EventRelicState::ShiftTag::WaitingForDefend &&
             IsStarter(instance->definition, 2)) {
    relics.shiftTag = EventRelicState::ShiftTag::Spent;
    Block(context, player.entity, 6);
  }
}

void QueueCardExecutionFinished(ActionContext& context,
                                const PlayerState& player, CardClass kind) {
  if (kind == CardClass::Attack && Has(player, Gear) &&
      context.state().stamp.round &&
      player.eventRelics.gearRound != context.state().stamp.round) {
    context.scheduleFollowUp(std::make_unique<FinishGearAttack>(
        player.player, player.executionNumber));
  }
}

int CardAttackDamage(BattleState& state, EntityId actor, EntityId target,
                     int amount) {
  auto* player = Owner(state, actor);
  if (!player || !player->eventRelics.owned || !player->isAlive() ||
      !player->resolvingCard || player->resolvingClass != CardClass::Attack ||
      !player->executionNumber || amount < 0)
    return amount;
  auto& relics = player->eventRelics;
  const auto execution = player->executionNumber;
  const bool crystal = relics.saltCrystalExecution == execution;
  const bool gear = Has(*player, Gear) && state.stamp.round &&
                    relics.gearRound != state.stamp.round;
  if (!crystal && !gear) return amount;
  const auto* enemy = state.findEnemy(target);
  if (!enemy || !enemy->isAlive()) return amount;
  if (gear) {
    auto& attacks = relics.gearAttacks;
    const auto it = std::find_if(attacks.begin(), attacks.end(),
                                 [execution](const auto& attack) {
                                   return attack.execution == execution;
                                 });
    if (it == attacks.end()) attacks.push_back({execution, 1});
    // 只需要区分 0 / 1 / 2 / 3+，不受任意次数或嵌套出牌影响。
    else if (it->count < 3)
      ++it->count;
  }
  if (!crystal) return amount;
  relics.saltCrystalExecution = 0;
  constexpr int bonus = 8;
  return amount + std::min(bonus, std::numeric_limits<int>::max() - amount);
}

void OnDamageResolved(BattleState& state, const DamageRequest& request,
                      const DamageResult& result) {
  if (request.kind != DamageKind::Attack || result.skipped ||
      request.amount <= 0 || result.block_absorbed != request.amount ||
      result.hp_lost != 0)
    return;
  auto* player = Owner(state, request.target);
  if (!player || !player->isAlive() || !Has(*player, SaltCrystal) ||
      player->eventRelics.saltCrystalUsed)
    return;
  player->eventRelics.saltCrystalUsed = true;
  player->eventRelics.saltCrystalReady = true;
}

void QueueEndTurn(ActionContext& context, PlayerId owner) {
  auto& state = context.state();
  if (state.stamp.round != 2) return;
  // 调用本函数时前序轮末行为可能还未执行；选择动作自己读取最终手牌。
  auto* player = state.findPlayer(owner);
  if (!player || !player->isAlive() || !Has(*player, SlowNeedle) ||
      player->eventRelics.slowNeedleOffered)
    return;
  player->eventRelics.slowNeedleOffered = true;
  context.scheduleFollowUp(std::make_unique<ChooseRelicCard>(owner));
}

bool RetainsForCleanup(const PlayerState& player, CardInstanceId card,
                       std::uint32_t round) {
  return round == 2 && player.eventRelics.slowNeedleCard == card;
}

void OnTurnStarting(BattleState& state, PlayerState& player,
                    const std::vector<CardDefinition>& cards) {
  if (state.stamp.round != 3) return;
  const auto selected =
      std::exchange(player.eventRelics.slowNeedleCard, std::nullopt);
  if (!selected || std::find(player.piles.hand.begin(), player.piles.hand.end(),
                             *selected) == player.piles.hand.end())
    return;
  const auto it =
      std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                   [&](const auto& card) {
                     return card.id == *selected && card.owner == player.player;
                   });
  if (it == state.cardInstances.end()) return;
  const auto* def = FindBattleCard(state, cards, it->definition);
  if (!def || (it->upgraded && !def->upgraded)) return;
  const auto& form = it->upgraded ? *def->upgraded : def->base;
  if (!form.xCost && !form.unplayable)
    it->costChanges.push_back(
        {CardChange::CostReduce, ChangeDuration::Turn, 2});
}

void OnActiveExhaust(ActionContext& context, EntityId actor,
                     CardInstanceId card) {
  auto& state = context.state();
  const auto round = state.stamp.round;
  if (!round || state.phase == BattlePhase::EnemyAction ||
      BattleLifecycle::IsClosed(state))
    return;
  auto* player = Owner(state, actor);
  if (!player || !player->isAlive() || !Has(*player, AshSeal) ||
      player->eventRelics.ashSealRound == round ||
      std::find(player->piles.exhaust.begin(), player->piles.exhaust.end(),
                card) == player->piles.exhaust.end())
    return;
  const auto* instance = Instance(state, player->player, card);
  if (!instance || !IsStatusCard(instance->definition)) return;
  player->eventRelics.ashSealRound = round;
  Block(context, player->entity, 6);
}

}  // namespace cts::battle::EventRelicRuntime
