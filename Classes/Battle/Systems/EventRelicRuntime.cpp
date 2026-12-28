/***************************************************************************
  文件名称：EventRelicRuntime.cpp
  功    能：实现维护事件遗物的战斗内计数及触发效果。
  调用关系：StatusActions、TurnManager、PlayerState 引用本文件的实现，
            主要使用 ActionContext、GainBlockAction、BattleLifecycle 中的声明。
  说    明：对应 EventRelicRuntime.h 的接口，文件内辅助逻辑服务于维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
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

/***************************************************************************
  类型名称：Relic
  功    能：区分遗物的取值。
  说    明：取值包括 Lantern、ShiftTag、SaltCrystal、SlowNeedle、Gear 等。
 ***************************************************************************/
enum Relic : std::uint8_t {
  Lantern = 1 << 0,
  ShiftTag = 1 << 1,
  SaltCrystal = 1 << 2,
  SlowNeedle = 1 << 3,
  Gear = 1 << 4,
  FeatherBrace = 1 << 5,
  AshSeal = 1 << 6
};

/***************************************************************************
  函数名称：Has
  功    能：检查是否存在。
  输入参数：player：玩家状态；relic：遗物。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：以 (player.eventRelics.owned & relic) != 0 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool Has(const PlayerState& player, Relic relic) {
  return (player.eventRelics.owned & relic) != 0;
}

/***************************************************************************
  函数名称：Owner
  功    能：取得持有者。
  输入参数：state：战斗状态，通过引用传入；actor：发起效果的实体编号。
  返 回 值：玩家状态指针。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
PlayerState* Owner(BattleState& state, EntityId actor) {
  const auto it = std::find_if(
      state.players.begin(), state.players.end(),
      [actor](const auto& player) { return player.entity == actor; });
  return it == state.players.end() ? nullptr : &*it;
}

/***************************************************************************
  函数名称：Instance
  功    能：查找指定席位的卡牌实例。
  输入参数：state：战斗状态；owner：玩家身份；id：卡牌实例编号。
  返 回 值：卡牌实例指针。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：IsStarter
  功    能：判断是否初始。
  输入参数：id：卡牌定义编号；number：池内编号。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
bool IsStarter(CardDefinitionId id, std::uint32_t number) {
  const auto value = static_cast<std::uint32_t>(id);
  const auto pool = value >> 16;
  return pool >= 1 && pool <= 3 && (value & 0xffff) == number;
}

/***************************************************************************
  函数名称：IsStatusCard
  功    能：判断是否状态牌。
  输入参数：id：卡牌定义编号。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
bool IsStatusCard(CardDefinitionId id) {
  // 特殊池 #4～6 是熔化金属、灼伤、诱惑；#1～3 是其他牌，#7 起是诅咒。
  return id == CardDefinitionId{0x00050004} ||
         id == CardDefinitionId{0x00050005} ||
         id == CardDefinitionId{0x00050006};
}

/***************************************************************************
  函数名称：Block
  功    能：格挡。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：实体编号；amount：本次数值变化量。
  返 回 值：无。
  说    明：处理过程中调用 context.scheduleFollowUp。
 ***************************************************************************/
void Block(ActionContext& context, EntityId owner, int amount) {
  context.scheduleFollowUp(std::make_unique<GainBlockAction>(owner, amount));
}

// 走现有选牌会话但不改写 lastSelection：洗牌可嵌套在一张正在使用选择结果的牌中。
/***************************************************************************
  类型名称：ChooseRelicCard
  功    能：封装选择遗物牌所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、规则、洗牌。
 ***************************************************************************/
class ChooseRelicCard final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ChooseRelicCard
    功    能：初始化 ChooseRelicCard 对象，接收持有者。
    输入参数：owner：玩家身份。
    返 回 值：无。
    说    明：由 ChooseRelicCard 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit ChooseRelicCard(PlayerId owner)
      : owner_(owner), rule_{TargetDomain::OwnHand, 0, 1} {}
  /***************************************************************************
    函数名称：ChooseRelicCard
    功    能：初始化 ChooseRelicCard 对象，接收持有者、洗牌。
    输入参数：owner：玩家身份；shuffled：是否发生洗牌。
    返 回 值：无。
    说    明：由 ChooseRelicCard 提供，使用当前实例的状态。
   ***************************************************************************/
  ChooseRelicCard(PlayerId owner, std::vector<CardInstanceId> shuffled)
      : owner_(owner),
        rule_{TargetDomain::OwnDraw, 0, 1},
        shuffled_(std::move(shuffled)) {
    std::sort(shuffled_.begin(), shuffled_.end());
  }

  /***************************************************************************
    函数名称：advance
    功    能：推进选择遗物牌的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；input：首次执行标记、选择结果或跳过标记。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
   ***************************************************************************/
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
  /***************************************************************************
    函数名称：BadContinuation
    功    能：取得错误续执行。
    输入参数：无。
    返 回 值：内部故障及其原因。
    说    明：由 ChooseRelicCard 提供，调用时无需实例。
   ***************************************************************************/
  static ActionFault BadContinuation() {
    return {ActionFaultCode::InvalidContinuation};
  }

  PlayerId owner_;
  TargetRule rule_;
  std::vector<CardInstanceId> shuffled_;
  bool requested_ = false;
};

/***************************************************************************
  类型名称：FinishGearAttack
  功    能：封装结束齿轮攻击所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、执行。
 ***************************************************************************/
class FinishGearAttack final : public GameAction {
 public:
  /***************************************************************************
    函数名称：FinishGearAttack
    功    能：初始化 FinishGearAttack 对象，接收持有者、执行。
    输入参数：owner：玩家身份；execution：执行。
    返 回 值：无。
    说    明：由 FinishGearAttack 提供，使用当前实例的状态。
   ***************************************************************************/
  FinishGearAttack(PlayerId owner, std::uint64_t execution)
      : owner_(owner), execution_(execution) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进结束齿轮攻击的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
   ***************************************************************************/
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

/***************************************************************************
  函数名称：Install
  功    能：安装事件遗物状态。
  输入参数：relics：遗物；id：遗物定义编号。
  返 回 值：无。
  说    明：用于战斗规则中的维护事件遗物的战斗内计数及触发效果。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：QueueAfterReshuffle
  功    能：队列之后重洗。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份；shuffled：是否发生洗牌。
  返 回 值：无。
  说    明：处理过程中调用 context.state、player->isAlive、Has。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：OnEnergyPaid
  功    能：处理能量已支付时的回调。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态，通过引用传入；
            before：变化前的数据；after：变化后的数据。
  返 回 值：无。
  说    明：处理过程中调用 Has、Block。
 ***************************************************************************/
void OnEnergyPaid(ActionContext& context, PlayerState& player, int before,
                  int after) {
  if (!Has(player, FeatherBrace) || player.eventRelics.featherBraceUsed ||
      before <= 0 || after != 0)
    return;
  player.eventRelics.featherBraceUsed = true;
  Block(context, player.entity, 10);
}

/***************************************************************************
  函数名称：OnCardExecutionStarted
  功    能：处理牌执行开始时的回调。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态，通过引用传入；
            card：卡牌实例编号；kind：本次操作的类别。
  返 回 值：无。
  说    明：处理过程中调用 Has、Instance、context.state。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：QueueCardExecutionFinished
  功    能：队列牌执行完成。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家状态；kind：本次操作的类别。
  返 回 值：无。
  说    明：处理过程中调用 Has、context.state、context.scheduleFollowUp。
 ***************************************************************************/
void QueueCardExecutionFinished(ActionContext& context,
                                const PlayerState& player, CardClass kind) {
  if (kind == CardClass::Attack && Has(player, Gear) &&
      context.state().stamp.round &&
      player.eventRelics.gearRound != context.state().stamp.round) {
    context.scheduleFollowUp(std::make_unique<FinishGearAttack>(
        player.player, player.executionNumber));
  }
}

/***************************************************************************
  函数名称：CardAttackDamage
  功    能：取得牌攻击伤害。
  输入参数：state：战斗状态，通过引用传入；actor：发起效果的实体编号；target：实体编号；
            amount：本次数值变化量。
  返 回 值：牌攻击伤害。
  说    明：处理过程中调用 Owner、player->isAlive、Has。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：OnDamageResolved
  功    能：处理伤害结算完成时的回调。
  输入参数：state：战斗状态，通过引用传入；request：本次请求；result：上一步的处理结果。
  返 回 值：无。
  说    明：处理过程中调用 Owner、player->isAlive、Has。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：QueueEndTurn
  功    能：队列结束回合。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家身份。
  返 回 值：无。
  说    明：处理过程中调用 context.state、state.findPlayer、player->isAlive。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：RetainsForCleanup
  功    能：保留对应清理。
  输入参数：player：玩家状态；card：卡牌实例编号；round：当前轮次。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 round == 2 && player.eventRelics.slowNeedleCard == card 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool RetainsForCleanup(const PlayerState& player, CardInstanceId card,
                       std::uint32_t round) {
  return round == 2 && player.eventRelics.slowNeedleCard == card;
}

/***************************************************************************
  函数名称：OnTurnStarting
  功    能：处理回合开始时的回调。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：处理过程中调用 FindBattleCard。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：OnActiveExhaust
  功    能：处理活跃消耗时的回调。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号。
  返 回 值：无。
  说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、Owner。
 ***************************************************************************/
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
