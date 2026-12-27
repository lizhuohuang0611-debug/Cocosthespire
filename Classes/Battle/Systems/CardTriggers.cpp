#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/MissingColorless.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/ChoiceActions.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Actions/GainBlockAction.h"
#include "Battle/Actions/ResourceActions.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/AutoPlaySystem.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/EnemyDefeat.h"
#include "Battle/Systems/PileOperations.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {
using When = CardTiming;
using Response = CardResponse;

PlayerState* Owner(BattleState& state, EntityId id) {
  for (auto& p : state.players)
    if (p.entity == id) return &p;
  return nullptr;
}

const CardForm* Form(const BattleState& state, CardInstanceId id) {
  if (!state.content) return nullptr;
  for (const auto& instance : state.cardInstances) {
    if (instance.id != id) continue;
    const auto* definition = state.content->findCard(instance.definition);
    if (!definition || (instance.upgraded && !definition->upgraded))
      return nullptr;
    return instance.upgraded ? &*definition->upgraded : &definition->base;
  }
  return nullptr;
}

bool Increase(int& value, int amount) {
  if (amount < 0 || value > std::numeric_limits<int>::max() - amount)
    return false;
  value += amount;
  return true;
}

bool Valid(const CardTriggerSpec& spec, const ContentRegistry& registry) {
  if (spec.timing < When::Immediate || spec.timing > When::AllyAttackSegment ||
      spec.response < Response::Block ||
      spec.response > Response::ExtraCardReward ||
      spec.filter > CardClass::Power || !spec.interval ||
      (spec.delay && spec.thisTurn) ||
      (spec.amount < 0 && spec.response != Response::AdjustDraw &&
       !(spec.timing == When::TurnStart &&
         spec.response == Response::Dexterity && spec.amount == -1)) ||
      spec.growth < 0)
    return false;
  if (spec.timing == When::Immediate && (spec.delay || spec.interval != 1))
    return false;
  if (spec.response == Response::ExtraCardReward)
    return spec.timing == When::Killed && spec.amount == 1;
  if (spec.timing == When::Killed)
    return spec.response == Response::GrowMaxHp ||
           spec.response == Response::NextBattle;
  if (spec.response == Response::GrowMaxHp ||
      spec.response == Response::NextBattle)
    return false;
  switch (spec.response) {
    case Response::ReturnAttack:
      return spec.timing == When::TurnStart && spec.amount == 1;
    case Response::PlayRandomAttack:
      return spec.timing == When::TurnEnd;
    case Response::PlayExhaustedShivs:
      return spec.timing == When::Immediate && spec.amount <= 1;
    case Response::DamageSource:
      return spec.timing == When::AppliedDebuff;
    case Response::DiscardOne:
      return spec.timing == When::AfterDraw;
    case Response::CopyThirdAttack:
      return spec.timing == When::Played && spec.filter == CardClass::Attack;
    case Response::BoundHpLoss:
      return spec.timing == When::Played && spec.thisTurn;
    case Response::WeakenOnAttack:
      return spec.timing == When::EnemyAttacked && spec.thisTurn;
    case Response::PoisonAllyTarget:
      return spec.timing == When::AllyHit && spec.thisTurn;
    case Response::Flank:
      return spec.timing == When::Immediate;
    case Response::ReplayFirstAttack:
      return spec.timing == When::Immediate && spec.amount == 1;
    case Response::WeakTargetAttackBonus:
      return spec.timing == When::Immediate && spec.amount == 50;
    case Response::CardIntangible:
      return spec.timing == When::Immediate &&
             (spec.amount == 2 || spec.amount == 3);
    case Response::RoninFeint:
    case Response::RoninFlow:
    case Response::RoninDelay:
      return RoninCardRuntime::ValidTrigger(spec, registry);
    case Response::Magnetism:
    case Response::Calamity:
    case Response::Entropy:
      return ValidColorlessTrigger(spec);
    default:
      break;
  }
  if (spec.response == Response::AdjustDraw && spec.timing != When::TurnStart)
    return false;
  if (spec.response == Response::Generate)
    return ValidGeneration({{spec.generated}, 1, CardZone::Hand}, registry);
  if (spec.response == Response::AutoPlay)
    return spec.amount > 0 && spec.amount <= 128;
  return true;
}

// 洗牌检索有自己的选择组。即使等待过玩家输入，也只恢复外层选择，不回滚牌区。
class RestoreSelection final : public GameAction {
 public:
  explicit RestoreSelection(PlayerState& player)
      : owner_(player.player), selection_(std::move(player.lastSelection)) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto* player = context.state().findPlayer(owner_);
    if (!player) return ActionFault{ActionFaultCode::StateInvariant};
    if (player->isAlive()) player->lastSelection = std::move(selection_);
    return StepCompleted{};
  }

 private:
  PlayerId owner_;
  std::optional<CardSelectionRecord> selection_;
};

// 洗牌奖励可插入原抽牌动作的两次实抽之间；只恢复原抽牌记录，不回滚实际抽牌。
class RestoreDraw final : public ActionFinalizer {
 public:
  explicit RestoreDraw(PlayerState& player)
      : owner_(player.player),
        cards_(std::move(player.lastDrawn)),
        views_(std::exchange(player.lastDrawnBeforeMutation, std::nullopt)) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    if (!Restore(context.state()))
      return ActionFault{ActionFaultCode::StateInvariant};
    return StepCompleted{};
  }

  CancelResult cancel(BattleState& state) override {
    return Restore(state) ? CancelResult::Unwind : CancelResult::Fault;
  }

 private:
  bool Restore(BattleState& state) {
    auto* player = state.findPlayer(owner_);
    if (!player) return false;
    if (player->isAlive()) {
      // 触发链可能移除能力牌实例；实抽时冻结的卡面仍属于原抽牌记录。
      cards_.erase(std::remove_if(cards_.begin(), cards_.end(),
                                  [&](CardInstanceId id) {
                                    return std::none_of(
                                        state.cardInstances.begin(),
                                        state.cardInstances.end(),
                                        [id](const auto& card) {
                                          return card.id == id;
                                        });
                                  }),
                   cards_.end());
      player->lastDrawn = std::move(cards_);
      player->lastDrawnBeforeMutation = std::move(views_);
    }
    return true;
  }

  PlayerId owner_;
  std::vector<CardInstanceId> cards_;
  std::optional<std::vector<CardView>> views_;
};

// 先按登记顺序截取本次应执行的响应，再在各自的行动步骤重验存活与目标。
// 子链新增的能力不能追溯触发父事件；本轮次数和一次性资格在入队前消费。
class Respond final : public GameAction {
 public:
  Respond(EntityId owner, CardTriggerSpec spec, CardInstanceId source,
          EntityId other = {})
      : owner_(owner), spec_(spec), source_(source), other_(other) {}

  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* p = Owner(state, owner_);
    if (!p || !p->isAlive()) return StepCompleted{};
    const int n = spec_.amount;
    const auto round = state.stamp.round;
    const auto next = [&](std::unique_ptr<GameAction> action) {
      context.scheduleFollowUp(std::move(action));
    };
    const auto gain = [&](StatusTypeId type, int amount) {
      next(std::make_unique<ApplyStatusAction>(owner_, owner_, type, amount));
    };
    const auto invalid = ActionFault{ActionFaultCode::InvalidEffect};
    switch (spec_.response) {
      case Response::Block:
      case Response::BlockStored:
      case Response::BlockOnDefend:
        next(std::make_unique<GainBlockAction>(owner_, n));
        break;
      case Response::Energy:
        next(std::make_unique<GainEnergyAction>(owner_, n));
        break;
      case Response::Draw: {
        auto restore = spec_.timing == When::Shuffled
                           ? std::make_unique<RestoreDraw>(*p)
                           : nullptr;
        next(std::make_unique<DrawCardsAction>(owner_, n));
        if (restore) next(std::move(restore));
        break;
      }
      case Response::Heal:
        next(std::make_unique<HealAction>(owner_, n));
        break;
      case Response::LoseHp:
        next(std::make_unique<DamageAction>(owner_, owner_, n,
                                            DamageKind::HpLoss));
        break;
      case Response::Strength:
        gain(kStrengthStatus, n);
        break;
      case Response::Dexterity:
        gain(kDexterityStatus, n);
        break;
      case Response::Focus:
        gain(kFocusStatus, n);
        break;
      case Response::Vulnerable:
        gain(kVulnerableStatus, n);
        break;
      case Response::ClearFocus:
        next(std::make_unique<RemoveStatusAction>(owner_, kFocusStatus,
                                                  std::nullopt));
        break;
      case Response::AdjustDraw:
        next(std::make_unique<AdjustNormalDrawAction>(owner_, n));
        break;
      case Response::MultiplyFocus: {
        const auto focus = StatusSystem::Stacks(state, owner_, kFocusStatus);
        if (!focus || n < 1 ||
            static_cast<std::int64_t>(*focus) * n >
                std::numeric_limits<int>::max())
          return invalid;
        gain(kFocusStatus, *focus * (n - 1));
        break;
      }
      case Response::DrawIfFocused:
        if (StatusSystem::Stacks(state, owner_, kFocusStatus).value_or(0) >= n)
          next(std::make_unique<DrawCardsAction>(owner_, 1));
        break;
      case Response::HandSizeBlock:
        next(std::make_unique<GainBlockAction>(
            owner_, static_cast<int>(p->piles.hand.size()), true));
        break;
      case Response::RememberBlock: {
        if (round == UINT32_MAX) return invalid;
        CardTriggerSpec delayed{When::TurnStart, Response::BlockStored,
                                p->block};
        delayed.once = true;
        p->triggers.push_back(
            {delayed, source_, round + 1, p->executionNumber});
        break;
      }
      case Response::DamageAll:
      case Response::DamageRandom:
      case Response::PoisonAll: {
        std::vector<EntityId> targets;
        for (const auto& e : state.enemies)
          if (e.canReceiveHostileTarget()) targets.push_back(e.entity);
        if (spec_.response == Response::DamageRandom && targets.size() > 1) {
          const auto target = targets[card_detail::RandomIndex(p->effectRandom,
                                                               targets.size())];
          targets.assign(1, target);
        }
        if (spec_.response == Response::DamageAll) {
          std::vector<std::unique_ptr<GameAction>> hits;
          hits.reserve(targets.size());
          for (const auto target : targets)
            hits.push_back(std::make_unique<DamageAction>(
                owner_, target, n, DamageKind::NonAttack));
          EnemyDefeat::ScheduleBatch(context, std::move(hits));
        } else {
          for (const auto target : targets) {
            if (spec_.response == Response::PoisonAll)
              next(std::make_unique<ApplyStatusAction>(owner_, target,
                                                       kPoisonStatus, n));
            else
              next(std::make_unique<DamageAction>(owner_, target, n,
                                                  DamageKind::NonAttack));
          }
        }
        break;
      }
      case Response::PoisonSource:
      case Response::RendSource:
      case Response::ReduceAttacker:
      case Response::LoseStrength:
      case Response::Retaliate: {
        const auto* enemy = state.findEnemy(other_);
        if (!enemy || !enemy->canReceiveHostileTarget()) break;
        if (spec_.response == Response::Retaliate) {
          next(std::make_unique<DamageAction>(owner_, other_, n,
                                              DamageKind::Retaliation));
        } else {
          const auto type =
              spec_.response == Response::PoisonSource ? kPoisonStatus
              : spec_.response == Response::RendSource ? kRendStatus
                                                       : kStrengthStatus;
          next(std::make_unique<ApplyStatusAction>(
              owner_, other_, type, type == kStrengthStatus ? -n : n));
        }
        break;
      }
      case Response::Generate:
        if (!state.content ||
            !CardMutationSystem::Generate(state, *state.content, {p->player},
                                          {{spec_.generated},
                                           static_cast<std::uint32_t>(n),
                                           CardZone::Hand,
                                           false,
                                           spec_.generatedInky}))
          return invalid;
        break;
      case Response::ReturnCard:
      case Response::RandomDiscardReturn: {
        auto& pile = p->piles;
        const bool full = pile.hand.size() >= CardPiles::kMaxHandSize;
        auto from = CardZone::Discard;
        auto id = source_;
        if (spec_.response == Response::RandomDiscardReturn) {
          if (full || pile.discard.empty()) break;
          id = pile.discard[card_detail::RandomIndex(p->effectRandom,
                                                     pile.discard.size())];
        } else if (std::find(pile.discard.begin(), pile.discard.end(), id) ==
                   pile.discard.end()) {
          // 原牌可能已被置顶或洗回；不取回已消耗的牌，也不占用常规抽牌次数。
          if (std::find(pile.draw.begin(), pile.draw.end(), id) ==
              pile.draw.end())
            break;
          from = CardZone::Draw;
        }
        const auto to = full ? CardZone::Discard : CardZone::Hand;
        if (from != to && CardPileSystem::Move(state, p->player, id, from, to,
                                               false) != CardMoveResult::Moved)
          return invalid;
        break;
      }
      case Response::AutoPlay:
        if (!state.content) return invalid;
        next(MakeAutoPlayAction(owner_,
                                {static_cast<std::uint32_t>(n), false, false},
                                *state.content));
        break;
      case Response::DrawOnShuffle:
        next(std::make_unique<RequestChoiceAction>(
            owner_, TargetRule{TargetDomain::OwnDraw, 1, 1}, CardZone::Hand));
        next(std::make_unique<RestoreSelection>(*p));
        break;
      case Response::KeepBlock:
        if (spec_.timing == When::Immediate) {
          if (p->keepBlockRound == UINT32_MAX || round == UINT32_MAX)
            return invalid;
          p->keepBlockRound = std::max(round, p->keepBlockRound) + 1;
        }
        break;
      case Response::KeepHand:
        p->keepHandRound = round;
        break;
      case Response::NoDraw:
        p->noDrawRound = round;
        break;
      case Response::NoCardBlock:
        if (n <= 0 || round > UINT32_MAX - static_cast<unsigned>(n - 1))
          return invalid;
        p->noCardBlockUntil =
            std::max(p->noCardBlockUntil, round + static_cast<unsigned>(n - 1));
        break;
      case Response::DoubleBlock:
        p->doubleBlockRound = round;
        break;
      case Response::AttackBoost:
        p->attackBoostRound = round;
        break;
      case Response::PreventFocusLoss:
        p->protectFocusRound = round;
        break;
      case Response::FreeAttack:
        if (!Increase(p->freeAttacks, n)) return invalid;
        break;
      case Response::FreeSkill:
        if (!Increase(p->freeSkills, n)) return invalid;
        break;
      case Response::ReplayAttack:
        if (!Increase(p->replayAttacks, n)) return invalid;
        break;
      case Response::ReplayFirstAttack:
        p->replayFirstAttack = true;
        break;
      case Response::ReplaySkill:
        if (!Increase(p->replaySkills, n)) return invalid;
        break;
      case Response::SlySkills:
        p->slySkills = true;
        break;
      case Response::ReturnFirstCard:
        p->returnFirstCard = true;
        break;
      case Response::AutoPlayStrikes:
        p->autoPlayStrikes = true;
        break;
      case Response::PlayRandomAttack:
        QueueRandomAttack(context, owner_);
        break;
      case Response::PlayExhaustedShivs:
        QueueExhaustedShivs(context, owner_, other_, n != 0);
        break;
      case Response::ReturnAttack:
        if (!state.content) return invalid;
        next(MakePileOperation(owner_, {PileOperation::ReturnAttack, 1},
                               *state.content));
        break;
      case Response::AttackDexterity:
        if (!Increase(p->attackDexterity, n)) return invalid;
        break;
      case Response::Cruelty:
        if (!Increase(p->crueltyPercent, n)) return invalid;
        break;
      case Response::FirstCardBlock:
        p->firstCardBlock = true;
        break;
      case Response::Bodyguard:
        p->bodyguard = true;
        break;
      case Response::Colossus:
        p->colossusRound = round;
        break;
      case Response::Flank:
        if (std::find(p->flankedEnemies.begin(), p->flankedEnemies.end(),
                      other_) == p->flankedEnemies.end())
          p->flankedEnemies.push_back(other_);
        break;
      case Response::Corruption:
        p->corruption = true;
        break;
      case Response::ShivBonus:
        if (!Increase(p->shivBonus, n)) return invalid;
        break;
      case Response::FirstShivBonus:
        if (!Increase(p->firstShivBonus, n)) return invalid;
        break;
      case Response::ExtraPoisonTicks:
        if (!Increase(p->extraPoisonTicks, n)) return invalid;
        break;
      case Response::DamageSource:
      case Response::BoundHpLoss:
      case Response::WeakenOnAttack:
      case Response::PoisonAllyTarget: {
        const auto* enemy = state.findEnemy(other_);
        if (!enemy || !enemy->canReceiveHostileTarget()) break;
        if (spec_.response == Response::WeakenOnAttack)
          next(std::make_unique<ApplyStatusAction>(
              owner_, other_, kTemporaryStrengthStatus, -n));
        else if (spec_.response == Response::PoisonAllyTarget)
          next(std::make_unique<ApplyStatusAction>(owner_, other_,
                                                   kPoisonStatus, n));
        else
          next(std::make_unique<DamageAction>(
              owner_, other_, n,
              spec_.response == Response::BoundHpLoss ? DamageKind::HpLoss
                                                      : DamageKind::NonAttack));
        break;
      }
      case Response::DiscardOne:
        next(std::make_unique<RequestChoiceAction>(
            owner_, TargetRule{TargetDomain::OwnHand, 1, 1},
            CardZone::Discard));
        next(std::make_unique<RestoreSelection>(*p));
        break;
      case Response::CopyThirdAttack:
        if (!state.content ||
            !CardMutationSystem::Copy(
                state, *state.content, p->player,
                {CardCopySource::Resolving, 1, CardZone::Hand}))
          return invalid;
        break;
      case Response::WeakTargetAttackBonus:
        if (!Increase(p->weakTargetAttackBonus, n)) return invalid;
        break;
      case Response::CardIntangible:
        gain(kCardIntangibleStatus, n);
        break;
      case Response::RoninFeint:
      case Response::RoninFlow:
      case Response::RoninDelay:
        if (!RoninCardRuntime::Install(*p, spec_)) return invalid;
        break;
      case Response::Magnetism:
      case Response::Calamity:
      case Response::Entropy:
        return RunColorlessTrigger(context, *p, spec_);
      case Response::GrowMaxHp:
      case Response::NextBattle:
      case Response::ExtraCardReward:
        return invalid;  // 击杀在终局锁定之前记账。
    }
    return StepCompleted{};
  }

 private:
  EntityId owner_;
  CardTriggerSpec spec_;
  CardInstanceId source_;
  EntityId other_;
};

class PaidFixedCard final : public GameAction {
 public:
  explicit PaidFixedCard(EntityId actor) : actor_(actor) {}
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    QueueCardTriggers(context, actor_, When::PaidFixedCard);
    return StepCompleted{};
  }

 private:
  EntityId actor_;
};

class Played final : public GameAction {
 public:
  Played(EntityId actor, CardClass kind, CardInstanceId card)
      : actor_(actor), kind_(kind), card_(card) {}
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    QueueCardTriggers(context, actor_, When::Played, {}, kind_, card_);
    return StepCompleted{};
  }

 private:
  EntityId actor_;
  CardClass kind_;
  CardInstanceId card_;
};

class CardRuleAction final : public GameAction {
 public:
  CardRuleAction(EntityId actor, EntityId target, PrimitiveEffect effect,
                 const ContentRegistry& registry)
      : actor_(actor),
        target_(target),
        effect_(std::move(effect)),
        registry_(registry) {}
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* p = Owner(state, actor_);
    if (!p) return ActionFault{ActionFaultCode::StateInvariant};
    if (!p->isAlive()) return StepCompleted{};
    const auto fault = ActionFault{ActionFaultCode::InvalidEffect};
    if (const auto* rule = std::get_if<CardTriggerSpec>(&effect_)) {
      if (rule->response == Response::Flank ||
          rule->response == Response::BoundHpLoss) {
        const auto* enemy = state.findEnemy(target_);
        if (enemy && enemy->dragonTransitionGuard) return StepCompleted{};
      }
      const auto round = state.stamp.round;
      if (rule->delay > UINT32_MAX - round) return fault;
      const auto source = p->resolvingCard.value_or(CardInstanceId{});
      if (rule->timing == When::Immediate) {
        context.scheduleFollowUp(
            std::make_unique<Respond>(actor_, *rule, source, target_));
      } else {
        p->triggers.push_back({*rule, source, round + rule->delay,
                               p->executionNumber, 0, target_});
      }
    } else if (const auto* change = std::get_if<ModifyCardsSpec>(&effect_)) {
      if (!CardCostSystem::Modify(state, actor_, *change, registry_))
        return fault;
    } else if (const auto* weaken = std::get_if<WeakenXSpec>(&effect_)) {
      if (p->xValue < 0 ||
          p->xValue > std::numeric_limits<int>::max() - weaken->extra)
        return fault;
      const int amount = p->xValue + weaken->extra;
      if (amount) {
        context.scheduleFollowUp(std::make_unique<ApplyStatusAction>(
            actor_, target_, kStrengthStatus, -amount));
        context.scheduleFollowUp(std::make_unique<ApplyStatusAction>(
            actor_, target_, kWeakStatus, amount));
      }
    } else if (std::holds_alternative<ShuffleDiscardSpec>(effect_)) {
      std::vector<CardInstanceId> moved;
      const auto result = DrawSystem::ShuffleDiscard(state, p->player, &moved);
      if (result == ShuffleResult::Fault) return fault;
      if (result == ShuffleResult::Shuffled) {
        QueueCardTriggers(context, actor_, When::Shuffled);
        EventRelicRuntime::QueueAfterReshuffle(context, p->player, moved);
      }
    } else
      return fault;
    return StepCompleted{};
  }

 private:
  EntityId actor_, target_;
  PrimitiveEffect effect_;
  const ContentRegistry& registry_;
};
}  // namespace

std::unique_ptr<GameAction> MakeCardRuleAction(
    EntityId actor, const std::vector<EntityId>& targets,
    const PrimitiveEffectSpec& effect, const ContentRegistry& registry) {
  if (const auto* rule = std::get_if<CardTriggerSpec>(&effect.effect)) {
    if (!Valid(*rule, registry)) return nullptr;
    if (rule->response == Response::BoundHpLoss ||
        rule->response == Response::WeakenOnAttack ||
        rule->response == Response::PoisonAllyTarget ||
        rule->response == Response::Flank ||
        rule->response == Response::PlayExhaustedShivs) {
      if (effect.targets != TargetBinding::CommandTargets ||
          targets.size() != 1 || targets.front() == actor)
        return nullptr;
      return std::make_unique<CardRuleAction>(actor, targets.front(),
                                              effect.effect, registry);
    }
  } else if (const auto* change =
                 std::get_if<ModifyCardsSpec>(&effect.effect)) {
    if (!CardCostSystem::Valid(*change)) return nullptr;
  } else if (const auto* weaken = std::get_if<WeakenXSpec>(&effect.effect)) {
    if (weaken->extra < 0 || targets.size() != 1 ||
        effect.targets != TargetBinding::CommandTargets)
      return nullptr;
    return std::make_unique<CardRuleAction>(actor, targets.front(),
                                            effect.effect, registry);
  } else if (!std::holds_alternative<ShuffleDiscardSpec>(effect.effect))
    return nullptr;
  if (effect.targets != TargetBinding::Actor) return nullptr;
  return std::make_unique<CardRuleAction>(actor, EntityId{}, effect.effect,
                                          registry);
}

std::unique_ptr<GameAction> MakePlayedTrigger(EntityId actor, CardClass kind,
                                              CardInstanceId card) {
  return std::make_unique<Played>(actor, kind, card);
}

std::unique_ptr<GameAction> MakePaidFixedCardTrigger(EntityId actor) {
  return std::make_unique<PaidFixedCard>(actor);
}

void QueueCardTriggers(ActionContext& context, EntityId actor,
                       CardTiming timing, EntityId other, CardClass kind,
                       CardInstanceId card, EntityId attacker) {
  auto& state = context.state();
  auto* p = Owner(state, actor);
  if (!p || !p->isAlive() || BattleLifecycle::IsClosed(state)) return;
  const auto round = state.stamp.round;
  for (auto it = p->triggers.begin(); it != p->triggers.end();) {
    const auto& rule = it->spec;
    if (rule.timing != timing || it->startRound > round ||
        (rule.thisTurn && it->startRound != round) ||
        (timing == When::Played &&
         (it->installedAt >= p->executionNumber ||
          (rule.filter != CardClass::Other && rule.filter != kind)))) {
      ++it;
      continue;
    }
    if ((timing == When::EnemyAttacked && it->boundTarget != other) ||
        (timing == When::AllyHit && it->boundTarget != attacker) ||
        (rule.response == Response::CopyThirdAttack &&
         p->executionNumber != p->thirdAttackExecution)) {
      ++it;
      continue;
    }
    if (rule.response == Response::BlockOnDefend) {
      const auto* form = Form(state, card);
      if (!form || !form->defendTag) {
        ++it;
        continue;
      }
    }
    if (timing == When::LostHp && state.phase == BattlePhase::EnemyAction) {
      ++it;
      continue;
    }
    if (timing == When::Attacked && rule.response == Response::RendSource) {
      // 完全格挡的攻击段也计数，每招的限制只针对当前响应。
      if (state.actingEnemy != other ||
          it->lastEnemyAction == state.enemyActionSequence) {
        ++it;
        continue;
      }
      it->lastEnemyAction = state.enemyActionSequence;
    }
    ++it->occurrences;
    if (it->occurrences % rule.interval != 0) {
      ++it;
      continue;
    }
    CardTriggerSpec effect = rule;
    if (rule.growth) {
      const auto prior = it->occurrences / rule.interval - 1;
      const auto limit =
          (std::numeric_limits<int>::max() - rule.amount) / rule.growth;
      if (prior > static_cast<std::uint64_t>(limit))
        throw std::overflow_error("触发器数值溢出");
      effect.amount += static_cast<int>(prior) * rule.growth;
    }
    const auto target =
        rule.response == Response::BoundHpLoss ? it->boundTarget : other;
    context.scheduleFollowUp(
        std::make_unique<Respond>(actor, effect, it->source, target));
    if (rule.once)
      it = p->triggers.erase(it);
    else
      ++it;
  }
}

void OnCardExhausted(ActionContext& context, EntityId actor,
                     CardInstanceId card, bool active) {
  if (active) EventRelicRuntime::OnActiveExhaust(context, actor, card);
  const auto* form = Form(context.state(), card);
  if (form && form->energyOnExhaust)
    context.scheduleFollowUp(
        std::make_unique<GainEnergyAction>(actor, form->energyOnExhaust));
  QueueCardTriggers(context, actor, When::Exhausted, {}, CardClass::Other,
                    card);
}

void OnSelectionMoved(ActionContext& context, const PlayerState& owner) {
  if (!owner.lastSelection) return;
  const auto& selection = *owner.lastSelection;
  for (auto id : selection.cards) {
    if (selection.destination == CardZone::Exhaust)
      OnCardExhausted(context, owner.entity, id);
    if (selection.source == CardZone::Hand &&
        selection.destination == CardZone::Discard) {
      QueueCardTriggers(context, owner.entity, When::Discarded, {},
                        CardClass::Other, id);
      QueueSly(context, owner.entity, id);
    }
  }
}

void OnRealDraw(ActionContext& context, PlayerState& owner, CardInstanceId id) {
  auto& state = context.state();
  const auto* form = Form(state, id);
  if (form) {
    const auto it =
        std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                     [id](const auto& c) { return c.id == id; });
    const int cost = form->xCost || form->unplayable
                         ? 0
                         : CardCostSystem::Quote(owner, *it, *form, &state);
    if (!owner.lastDrawnBeforeMutation) owner.lastDrawnBeforeMutation.emplace();
    owner.lastDrawnBeforeMutation->push_back(
        CardCostSystem::Project(*it, *form, cost));
    if (form->energyOnDraw)
      context.scheduleFollowUp(
          std::make_unique<GainEnergyAction>(owner.entity, form->energyOnDraw));
  }
  QueueCardTriggers(context, owner.entity, When::Drew, {},
                    form ? form->cardClass : CardClass::Other, id);
  if (state.phase == BattlePhase::PlayerAction)
    QueueCardTriggers(context, owner.entity, When::PlayerDrew);
  if (form && form->strikeTag && owner.autoPlayStrikes)
    QueueDrawnStrike(context, owner.entity, id);
}

bool RecordKillReward(PlayerState& owner) {
  for (auto it = owner.triggers.begin(); it != owner.triggers.end();) {
    const auto& rule = it->spec;
    if (rule.timing != When::Killed || owner.resolvingCard != it->source ||
        it->installedAt != owner.executionNumber) {
      ++it;
      continue;
    }
    if (rule.response == Response::GrowMaxHp) {
      if (!Increase(owner.earnedMaxHp, rule.amount)) return false;
    } else if (rule.response == Response::NextBattle) {
      if (!Increase(owner.nextBattleDraw, rule.amount) ||
          !Increase(owner.nextBattleEnergy, 1))
        return false;
    } else if (rule.response == Response::ExtraCardReward) {
      if (!Increase(owner.extraCardGroups, rule.amount)) return false;
    }
    it = owner.triggers.erase(it);
  }
  return true;
}

bool KeepBlock(const BattleState& state, const PlayerState& owner) {
  if (owner.keepBlockRound >= state.stamp.round && owner.keepBlockRound)
    return true;
  return std::any_of(owner.triggers.begin(), owner.triggers.end(),
                     [&](const auto& active) {
                       return active.spec.response == Response::KeepBlock &&
                              active.startRound <= state.stamp.round;
                     });
}

void ExpireCardTriggers(PlayerState& owner, std::uint32_t round) {
  auto& all = owner.triggers;
  all.erase(std::remove_if(all.begin(), all.end(),
                           [round](const auto& active) {
                             return active.spec.timing == When::Killed ||
                                    (active.spec.thisTurn &&
                                     active.startRound <= round);
                           }),
            all.end());
  for (auto& active : all) {
    if (active.spec.timing == When::Played && active.spec.interval > 1)
      active.occurrences = 0;
  }
  owner.replayAttacks = owner.replaySkills = 0;
  owner.replayFirstAttack = false;
}
}  // namespace cts::battle
