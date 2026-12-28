/***************************************************************************
  文件名称：CardTriggers.cpp
  功    能：实现安装、匹配及清理卡牌触发器，登记延迟效果。
  调用关系：ChoiceActions、DamageAction、DrawCardsAction 引用本文件的实现，
            主要使用 MissingColorless、ActionContext、ActionExecutor 中的声明。
  说    明：对应 CardTriggers.h 的接口，文件内辅助逻辑服务于安装、匹配及清理卡牌触发器，登记延迟效果。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：When
  功    能：为时机定义类型别名。
  说    明：对应 CardTiming，用于战斗规则中的时机。
 ***************************************************************************/
using When = CardTiming;
/***************************************************************************
  类型名称：Response
  功    能：为响应定义类型别名。
  说    明：对应 CardResponse，用于战斗规则中的响应。
 ***************************************************************************/
using Response = CardResponse;

/***************************************************************************
  函数名称：Owner
  功    能：取得持有者。
  输入参数：state：战斗状态，通过引用传入；id：实体编号。
  返 回 值：玩家状态指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
PlayerState* Owner(BattleState& state, EntityId id) {
  for (auto& p : state.players)
    if (p.entity == id) return &p;
  return nullptr;
}

/***************************************************************************
  函数名称：Form
  功    能：取得卡牌形态。
  输入参数：state：战斗状态；id：卡牌实例编号。
  返 回 值：对应形态的费用和效果配置指针，未找到时返回 nullptr。
  说    明：处理过程中调用 state.content->findCard。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：Increase
  功    能：增加。
  输入参数：value：待处理的值，通过引用传入；amount：本次数值变化量。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool Increase(int& value, int amount) {
  if (amount < 0 || value > std::numeric_limits<int>::max() - amount)
    return false;
  value += amount;
  return true;
}

/***************************************************************************
  函数名称：Valid
  功    能：检查是否合法。
  输入参数：spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 RoninCardRuntime::ValidTrigger、ValidColorlessTrigger、ValidGeneration。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：RestoreSelection
  功    能：封装恢复选择结果所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、选择结果。
 ***************************************************************************/
class RestoreSelection final : public GameAction {
 public:
  /***************************************************************************
    函数名称：RestoreSelection
    功    能：初始化 RestoreSelection 对象，接收玩家。
    输入参数：player：玩家状态，通过引用传入。
    返 回 值：无。
    说    明：由 RestoreSelection 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit RestoreSelection(PlayerState& player)
      : owner_(player.player), selection_(std::move(player.lastSelection)) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进恢复选择结果的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、player->isAlive。
   ***************************************************************************/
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
/***************************************************************************
  类型名称：RestoreDraw
  功    能：封装恢复抽牌所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、卡牌、views。
 ***************************************************************************/
class RestoreDraw final : public ActionFinalizer {
 public:
  /***************************************************************************
    函数名称：RestoreDraw
    功    能：初始化 RestoreDraw 对象，接收玩家。
    输入参数：player：玩家状态，通过引用传入。
    返 回 值：无。
    说    明：由 RestoreDraw 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit RestoreDraw(PlayerState& player)
      : owner_(player.player),
        cards_(std::move(player.lastDrawn)),
        views_(std::exchange(player.lastDrawnBeforeMutation, std::nullopt)) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进恢复抽牌的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 Restore、context.state。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    if (!Restore(context.state()))
      return ActionFault{ActionFaultCode::StateInvariant};
    return StepCompleted{};
  }

  /***************************************************************************
    函数名称：cancel
    功    能：计算取消结果中的取消。
    输入参数：state：战斗状态，通过引用传入。
    返 回 值：取消结果。
    说    明：处理过程中调用 Restore。
   ***************************************************************************/
  CancelResult cancel(BattleState& state) override {
    return Restore(state) ? CancelResult::Unwind : CancelResult::Fault;
  }

 private:
  /***************************************************************************
    函数名称：Restore
    功    能：恢复。
    输入参数：state：战斗状态，通过引用传入。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 state.findPlayer、player->isAlive。
   ***************************************************************************/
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
/***************************************************************************
  类型名称：Respond
  功    能：封装回应所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、规格、来源。
 ***************************************************************************/
class Respond final : public GameAction {
 public:
  /***************************************************************************
    函数名称：Respond
    功    能：初始化 Respond 对象，接收持有者、规格、来源。
    输入参数：owner：实体编号；spec：待解释的效果规格；source：卡牌实例编号；other：参与操作的另一个对象，
              默认为 {}。
    返 回 值：无。
    说    明：由 Respond 提供，使用当前实例的状态。
   ***************************************************************************/
  Respond(EntityId owner, CardTriggerSpec spec, CardInstanceId source,
          EntityId other = {})
      : owner_(owner), spec_(spec), source_(source), other_(other) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进回应的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、Owner。
   ***************************************************************************/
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

/***************************************************************************
  类型名称：PaidFixedCard
  功    能：封装已支付固定牌所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者。
 ***************************************************************************/
class PaidFixedCard final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PaidFixedCard
    功    能：初始化 PaidFixedCard 对象，接收施放者。
    输入参数：actor：发起效果的实体编号。
    返 回 值：无。
    说    明：由 PaidFixedCard 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit PaidFixedCard(EntityId actor) : actor_(actor) {}
  /***************************************************************************
    函数名称：advance
    功    能：推进已支付固定牌的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 QueueCardTriggers。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    QueueCardTriggers(context, actor_, When::PaidFixedCard);
    return StepCompleted{};
  }

 private:
  EntityId actor_;
};

/***************************************************************************
  类型名称：Played
  功    能：封装已打出的牌所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者、类别、牌。
 ***************************************************************************/
class Played final : public GameAction {
 public:
  /***************************************************************************
    函数名称：Played
    功    能：初始化 Played 对象，接收施放者、类别、牌。
    输入参数：actor：发起效果的实体编号；kind：本次操作的类别；card：卡牌实例编号。
    返 回 值：无。
    说    明：由 Played 提供，使用当前实例的状态。
   ***************************************************************************/
  Played(EntityId actor, CardClass kind, CardInstanceId card)
      : actor_(actor), kind_(kind), card_(card) {}
  /***************************************************************************
    函数名称：advance
    功    能：推进已打出的牌的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 QueueCardTriggers。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    QueueCardTriggers(context, actor_, When::Played, {}, kind_, card_);
    return StepCompleted{};
  }

 private:
  EntityId actor_;
  CardClass kind_;
  CardInstanceId card_;
};

/***************************************************************************
  类型名称：CardRuleAction
  功    能：封装牌规则所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者、效果。
 ***************************************************************************/
class CardRuleAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：CardRuleAction
    功    能：初始化 CardRuleAction 对象，接收施放者、目标、效果。
    输入参数：actor：发起效果的实体编号；target：实体编号；effect：当前效果；
              registry：供查找定义和规则的内容注册表。
    返 回 值：无。
    说    明：由 CardRuleAction 提供，使用当前实例的状态。
   ***************************************************************************/
  CardRuleAction(EntityId actor, EntityId target, PrimitiveEffect effect,
                 const ContentRegistry& registry)
      : actor_(actor),
        target_(target),
        effect_(std::move(effect)),
        registry_(registry) {}
  /***************************************************************************
    函数名称：advance
    功    能：推进牌规则的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、Owner。
   ***************************************************************************/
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

/***************************************************************************
  函数名称：MakeCardRuleAction
  功    能：根据基础效果规格构造卡牌规则行为。
  输入参数：actor：发起效果的实体编号；targets：按选择顺序提供的目标集合；effect：当前效果；
            registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方接管的行为对象。
  说    明：通过内容库核对规则与效果参数。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：MakePlayedTrigger
  功    能：构造出牌时触发的行为。
  输入参数：actor：发起效果的实体编号；kind：本次操作的类别；card：卡牌实例编号。
  返 回 值：由调用方接管的行为对象。
  说    明：以施放者、卡牌类别和实例编号关联本次出牌。
 ***************************************************************************/
std::unique_ptr<GameAction> MakePlayedTrigger(EntityId actor, CardClass kind,
                                              CardInstanceId card) {
  return std::make_unique<Played>(actor, kind, card);
}

/***************************************************************************
  函数名称：MakePaidFixedCardTrigger
  功    能：构造支付固定费用后的触发行为。
  输入参数：actor：发起效果的实体编号。
  返 回 值：由调用方接管的行为对象。
  说    明：由出牌过程安排执行。
 ***************************************************************************/
std::unique_ptr<GameAction> MakePaidFixedCardTrigger(EntityId actor) {
  return std::make_unique<PaidFixedCard>(actor);
}

/***************************************************************************
  函数名称：QueueCardTriggers
  功    能：匹配当前触发时机并登记符合条件的卡牌效果。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；timing：触发时机；
            other：参与操作的另一个对象；kind：本次操作的类别；card：卡牌实例编号；
            attacker：攻击者。
  返 回 值：无。
  说    明：按安装顺序检查触发器，结合出牌类别和关联实体筛选。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：OnCardExhausted
  功    能：处理卡牌进入消耗区后的触发效果。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号；
            active：是否活跃。
  返 回 值：无。
  说    明：按来源牌及是否主动消耗区分处理路径。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：OnSelectionMoved
  功    能：处理选择结果中的卡牌移动。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家状态。
  返 回 值：无。
  说    明：使用玩家当前的选择记录。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：OnRealDraw
  功    能：处理实际抽到一张牌时的触发效果。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家状态，通过引用传入；id：卡牌实例编号。
  返 回 值：无。
  说    明：以被抽到的实例为来源，区分实际抽牌和其他移牌操作。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：RecordKillReward
  功    能：登记本次出牌触发的击杀奖励。
  输入参数：owner：玩家状态，通过引用传入。
  返 回 值：写入成功或无需登记时为 true，累加失败时为 false。
  说    明：同时核对来源牌和执行序号，避免把其他出牌的击杀计入本次。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：KeepBlock
  功    能：判断本轮清理时是否保留格挡。
  输入参数：state：战斗状态；owner：玩家状态。
  返 回 值：保留轮次有效或存在已生效的保留触发器时为 true。
  说    明：先检查持续轮次，再查找匹配的状态。
 ***************************************************************************/
bool KeepBlock(const BattleState& state, const PlayerState& owner) {
  if (owner.keepBlockRound >= state.stamp.round && owner.keepBlockRound)
    return true;
  return std::any_of(owner.triggers.begin(), owner.triggers.end(),
                     [&](const auto& active) {
                       return active.spec.response == Response::KeepBlock &&
                              active.startRound <= state.stamp.round;
                     });
}

/***************************************************************************
  函数名称：ExpireCardTriggers
  功    能：清除已过期的卡牌触发器。
  输入参数：owner：玩家状态，通过引用传入；round：当前轮次。
  返 回 值：无。
  说    明：删除击杀和本回合到期的规则，再处理跨轮次触发器。
 ***************************************************************************/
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
