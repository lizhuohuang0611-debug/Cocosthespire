/***************************************************************************
  文件名称：TurnManager.cpp
  功    能：实现推进回合阶段并协调出牌、用药和敌方行动。
  调用关系：TurnManager作为可信入口；内部Action由同一执行器调度。
  说    明：此阶段使用固定攻击原型；正式敌人策略、状态触发、终局复活和事件发布留待后续。
 ***************************************************************************/

#include "Battle/Systems/TurnManager.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/DrawCardsAction.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/BossMechanics.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Battle/Systems/EnemyCards.h"
#include "Battle/Systems/PotionEffectsRuntime.h"
#include "Battle/Systems/EnemyDefeat.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/AutoPlaySystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/BattleState.h"
#include "Model/CardPiles.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/HookSystem.h"
#include "Battle/Systems/EnemyPlanning.h"
#include "Battle/Systems/PotionSystem.h"

namespace cts::battle {
namespace {

// 内部行为共享本场不可变配置，不复制整个卡库。
/***************************************************************************
  类型名称：Config
  功    能：为配置定义类型别名。
  说    明：对应 std::shared_ptr<const TurnConfig>，用于战斗规则中的配置。
 ***************************************************************************/
using Config = std::shared_ptr<const TurnConfig>;

/***************************************************************************
  函数名称：Hooks
  功    能：共享TurnConfig内的钩子列表。
  输入参数：config：本场只读配置。
  返 回 值：共享只读钩子列表。
  说    明：用于战斗规则中的推进回合阶段并协调出牌、用药和敌方行动。
 ***************************************************************************/
std::shared_ptr<const std::vector<RegisteredHook>> Hooks(const Config& config) {
  return std::shared_ptr<const std::vector<RegisteredHook>>(config,
                                                            &config->hooks);
}

/***************************************************************************
  函数名称：FindUnique
  功    能：从配置或实例列表中按键找唯一元素。
  输入参数：items：按顺序写入的元素列表；key：查找条目使用的键；未命名参数：键。
  返 回 值：唯一匹配的地址，否则nullptr。
  说    明：仅在当前调用中读取返回地址；重复键视为无效。
 ***************************************************************************/
template <typename T, typename Key>
const T* FindUnique(const std::vector<T>& items, Key key, Key T::* member) {
  const T* result = nullptr;
  for (const auto& item : items) {
    if (item.*member == key) {
      if (result) {
        return nullptr;
      }
      result = &item;
    }
  }
  return result;
}

/***************************************************************************
  函数名称：Fault
  功    能：构造内部故障导致的中断结果。
  输入参数：无。
  返 回 值：状态为 Interrupted 的分派结果。
  说    明：调用方据此停止正常结算。
 ***************************************************************************/
StepResult Fault() { return ActionFault{ActionFaultCode::StateInvariant}; }

/***************************************************************************
  函数名称：IsReady
  功    能：判断所有存活席位是否Ready。
  输入参数：state：只读战斗。
  返 回 值：至少一人存活且全部存活者Ready时为true。
  说    明：死亡席位不阻塞推进；空参战集合不可视为就绪。
 ***************************************************************************/
bool IsReady(const BattleState& state) {
  bool living = false;
  for (const auto& player : state.players) {
    if (player.isAlive()) {
      living = true;
      if (!player.ready) {
        return false;
      }
    }
  }
  return living;
}

/***************************************************************************
  函数名称：ValidConfig
  功    能：检查回合原型配置与战斗参战身份。
  输入参数：state：权威状态；config：可信配置。
  返 回 值：满足基本不变量时true。
  说    明：配置覆盖每一席位和敌人；卡牌定义ID不允许重复。
 ***************************************************************************/
bool ValidConfig(const BattleState& state, const TurnConfig& config) {
  if (!HookSystem::Valid(state, config.hooks)) {
    return false;
  }
  if (state.players.empty() || state.players.size() > 2 ||
      state.enemies.empty() || config.seats.size() != state.players.size() ||
      config.enemies.size() != state.enemies.size()) {
    return false;
  }
  std::vector<EntityId> entities;
  std::vector<PlayerId> players;
  bool living_player = false;
  bool living_enemy = false;
  for (const auto& player : state.players) {
    const auto* seat =
        FindUnique(config.seats, player.player, &SeatRoundConfig::player);
    if (!seat || seat->baseEnergy < 0 || player.maxHp <= 0 || player.hp < 0 ||
        player.hp > player.maxHp || player.block < 0 || player.energy < 0 ||
        std::find(players.begin(), players.end(), player.player) !=
            players.end()) {
      return false;
    }
    players.push_back(player.player);
    entities.push_back(player.entity);
    living_player = living_player || player.isAlive();
  }
  for (const auto& enemy : state.enemies) {
    const auto* plan =
        FindUnique(config.enemies, enemy.entity, &EnemyTurnConfig::enemy);
    if (!plan || plan->attack < 0 || enemy.maxHp <= 0 || enemy.hp < 0 ||
        enemy.hp > enemy.maxHp || enemy.block < 0) {
      return false;
    }
    entities.push_back(enemy.entity);
    living_enemy = living_enemy || enemy.isAlive();
  }
  std::sort(entities.begin(), entities.end());
  if (std::adjacent_find(entities.begin(), entities.end()) != entities.end()) {
    return false;
  }
  for (const auto& card : config.cards) {
    if (!FindUnique(config.cards, card.id, &CardDefinition::id)) {
      return false;
    }
  }
  // 入口是稳定结算点：不应残留 Resolving，且所有实例只属于一个牌区。
  std::vector<CardInstanceId> memberships;
  for (const auto& player : state.players) {
    const auto& piles = player.piles;
    if (!piles.resolving.empty() ||
        piles.hand.size() > CardPiles::kMaxHandSize) {
      return false;
    }
    for (const auto* zone :
         {&piles.draw, &piles.hand, &piles.discard, &piles.exhaust}) {
      if (!player.isAlive() && !zone->empty()) {
        return false;
      }
      for (const auto id : *zone) {
        const auto* card =
            FindUnique(state.cardInstances, id, &CardInstance::id);
        if (!card || card->owner != player.player) {
          return false;
        }
        memberships.push_back(id);
      }
    }
  }
  std::sort(memberships.begin(), memberships.end());
  if (memberships.size() != state.cardInstances.size() ||
      std::adjacent_find(memberships.begin(), memberships.end()) !=
          memberships.end()) {
    return false;
  }
  for (const auto& card : state.cardInstances) {
    const auto* definition =
        FindBattleCard(state, config.cards, card.definition);
    if (!definition || (card.upgraded && !definition->upgraded)) {
      return false;
    }
  }
  return living_player && living_enemy;
}

/***************************************************************************
  类型名称：ReadyAction
  功    能：仅登记或撤销一个席位的Ready。
  说    明：true对应EndTurnAction，false对应CancelEndTurnAction；共用实现减少重复。
 ***************************************************************************/
class ReadyAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ReadyAction
    功    能：保存席位与目标Ready值。
    输入参数：player：玩家身份；ready：是否准备就绪。
    返 回 值：无。
    说    明：构造不改变状态。
   ***************************************************************************/
  ReadyAction(PlayerId player, bool ready) : player_(player), ready_(ready) {}

  /***************************************************************************
    函数名称：advance
    功    能：在玩家阶段登记或撤销Ready。
    输入参数：context：当前战斗；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成或故障。
    说    明：只改Ready，不清手牌或执行回合结束触发。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    auto* player = state.findPlayer(player_);
    if (state.phase != BattlePhase::PlayerAction ||
        BattleLifecycle::IsClosed(state) || !player || !player->isAlive() ||
        player->ready == ready_) {
      return Fault();
    }
    player->ready = ready_;
    state.events.Record(ReadyChangedEvent{player_, ready_});
    return StepCompleted{};
  }

 private:
  PlayerId player_;
  bool ready_;
};

/***************************************************************************
  类型名称：EndPlayerTurnAction
  功    能：清理一个存活席位的非保留手牌。
  说    明：统一结束结算阶段才执行；当前只读取普通/升级定义上的 retain。
 ***************************************************************************/
/***************************************************************************
  类型名称：DiscardHandAction
  功    能：清理一个存活席位的非保留手牌。
  说    明：执行器通过 advance 推进该行为，成员保存玩家、配置。
 ***************************************************************************/
class DiscardHandAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：DiscardHandAction
    功    能：保存玩家及可信配置。
    输入参数：player：玩家身份；config：共享只读配置。
    返 回 值：无。
    说    明：实际清理时重新查找卡牌实例。
   ***************************************************************************/
  DiscardHandAction(PlayerId player, Config config)
      : player_(player), config_(std::move(config)) {}

  /***************************************************************************
    函数名称：advance
    功    能：按手牌顺序弃置非保留牌。
    输入参数：context：权威状态；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成或故障。
    说    明：先解析保留规则并检查身份，再逐张移牌；死亡席位跳过。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    auto* player = state.findPlayer(player_);
    if (state.phase != BattlePhase::EndTurnSettlement || !player) {
      return Fault();
    }
    if (!player->isAlive()) {
      return StepCompleted{};
    }
    if (!player->piles.resolving.empty()) {
      return Fault();
    }
    std::vector<std::pair<CardInstanceId, CardZone>> destinations;
    // 遍历原手牌而不立即修改，避免 erase 使迭代器失效。
    for (const auto id : player->piles.hand) {
      const auto* card = FindUnique(state.cardInstances, id, &CardInstance::id);
      if (!card || card->owner != player_) {
        return Fault();
      }
      const auto* definition =
          FindBattleCard(state, config_->cards, card->definition);
      if (!definition || (card->upgraded && !definition->upgraded)) {
        return Fault();
      }
      const auto& form =
          card->upgraded ? *definition->upgraded : definition->base;
      if (CardCostSystem::Ethereal(*card, form))
        destinations.emplace_back(id, CardZone::Exhaust);
      else if (player->potionRetainRounds == 0 &&
               player->keepHandRound != state.stamp.round &&
               !CardCostSystem::Retained(*card, form) &&
               !(form.shivTag && player->firstShivBonus > 0) &&
               !EventRelicRuntime::RetainsForCleanup(*player, id,
                                                     state.stamp.round))
        destinations.emplace_back(id, CardZone::Discard);
    }
    for (const auto& [id, destination] : destinations) {
      if (CardPileSystem::Move(state, player_, id, CardZone::Hand,
                               destination) != CardMoveResult::Moved)
        return Fault();
      if (destination == CardZone::Exhaust)
        OnCardExhausted(context, player->entity, id, false);
    }
    PotionEffectsRuntime::ExpireTurn(*player);
    CardCostSystem::EndRound(state, player_);
    return StepCompleted{};
  }

 private:
  PlayerId player_;
  Config config_;
};

/***************************************************************************
  类型名称：EndHandEffects
  功    能：在已安装的结束效果之后、清手之前逐张结算留手惩罚。
  说    明：非攻击伤害由统一伤害行为扣除，终局时取消剩余步骤。
 ***************************************************************************/
class EndHandEffects final : public GameAction {
 public:
  /***************************************************************************
    函数名称：EndHandEffects
    功    能：初始化 EndHandEffects 对象，接收玩家、配置、易伤。
    输入参数：player：玩家身份；config：本次操作的配置；vulnerable：易伤。
    返 回 值：无。
    说    明：由 EndHandEffects 提供，使用当前实例的状态。
   ***************************************************************************/
  EndHandEffects(PlayerId player, Config config,
                 std::shared_ptr<std::vector<int>> vulnerable)
      : player_(player),
        config_(std::move(config)),
        vulnerable_(std::move(vulnerable)) {}
  /***************************************************************************
    函数名称：advance
    功    能：推进结束手牌效果的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、state.findPlayer、Fault。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    const auto* player = state.findPlayer(player_);
    if (!player) return Fault();
    if (!player->isAlive()) return StepCompleted{};
    // 保留只改变清手时的归宿，不免除仍在手牌的状态牌惩罚。
    for (const auto id : player->piles.hand) {
      const auto* card = FindUnique(state.cardInstances, id, &CardInstance::id);
      if (!card || card->owner != player_) return Fault();
      const auto* def = FindBattleCard(state, config_->cards, card->definition);
      if (!def || (card->upgraded && !def->upgraded)) return Fault();
      const auto& form = card->upgraded ? *def->upgraded : def->base;
      if (form.endTurnDamage)
        context.scheduleFollowUp(std::make_unique<DamageAction>(
            std::nullopt, player->entity, form.endTurnDamage,
            DamageKind::NonAttack));
      if (form.endTurnVulnerable)
        vulnerable_->push_back(form.endTurnVulnerable);
    }
    return StepCompleted{};
  }

 private:
  PlayerId player_;
  Config config_;
  std::shared_ptr<std::vector<int>> vulnerable_;
};

/***************************************************************************
  类型名称：ApplyEndHandVulnerable
  功    能：封装应用结束手牌易伤所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存玩家、amounts。
 ***************************************************************************/
class ApplyEndHandVulnerable final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ApplyEndHandVulnerable
    功    能：初始化 ApplyEndHandVulnerable 对象，接收玩家、amounts。
    输入参数：player：实体编号；amounts：共享的const列表int对象参数。
    返 回 值：无。
    说    明：由 ApplyEndHandVulnerable 提供，使用当前实例的状态。
   ***************************************************************************/
  ApplyEndHandVulnerable(EntityId player,
                         std::shared_ptr<const std::vector<int>> amounts)
      : player_(player), amounts_(std::move(amounts)) {}
  /***************************************************************************
    函数名称：advance
    功    能：推进应用结束手牌易伤的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.scheduleFollowUp。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    // 各牌独立施加，人工制品每次只抵消一张；不能让本轮衰减立即消掉新层数。
    for (const int amount : *amounts_)
      context.scheduleFollowUp(std::make_unique<ApplyStatusAction>(
          std::nullopt, player_, kVulnerableStatus, amount));
    return StepCompleted{};
  }

 private:
  EntityId player_;
  std::shared_ptr<const std::vector<int>> amounts_;
};

/***************************************************************************
  类型名称：EndPlayerTurnAction
  功    能：封装结束玩家回合所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存玩家、配置。
 ***************************************************************************/
class EndPlayerTurnAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：EndPlayerTurnAction
    功    能：保存席位和共享配置。
    输入参数：player：玩家身份；config：可信本场配置。
    返 回 值：无。
    说    明：执行时重新读取实体状态。
   ***************************************************************************/
  EndPlayerTurnAction(PlayerId player, Config config)
      : player_(player), config_(std::move(config)) {}

  /***************************************************************************
    函数名称：advance
    功    能：登记结束触发、清理和衰减的顺序计划。
    输入参数：context：权威状态；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：死亡席位跳过；前序钩子抽到的牌也参与本轮清理。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    const auto* player = state.findPlayer(player_);
    if (state.phase != BattlePhase::EndTurnSettlement || !player) {
      return Fault();
    }
    if (!player->isAlive()) {
      return StepCompleted{};
    }
    context.scheduleFollowUp(std::make_unique<HookDispatchAction>(
        Hooks(config_), HookPoint::TurnEnding, player->entity));
    QueueCardTriggers(context, player->entity, CardTiming::TurnEnd);
    QueueExhaustedAtEnd(context, player->entity);
    QueuePlating(context, player->entity);
    context.scheduleFollowUp(PotionEffectsRuntime::AtTurnEnd(player_));
    BossMechanics::BeforeHandDamage(context, player_);
    auto vulnerable = std::make_shared<std::vector<int>>();
    context.scheduleFollowUp(
        std::make_unique<EndHandEffects>(player_, config_, vulnerable));
    EventRelicRuntime::QueueEndTurn(context, player_);
    context.scheduleFollowUp(RoninCardRuntime::BeforeTurnCleanup(player_));
    context.scheduleFollowUp(
        std::make_unique<DiscardHandAction>(player_, config_));
    context.scheduleFollowUp(
        std::make_unique<DecayTimedStatusesAction>(player->entity));
    context.scheduleFollowUp(std::make_unique<ApplyEndHandVulnerable>(
        player->entity, std::move(vulnerable)));
    return StepCompleted{};
  }

 private:
  PlayerId player_;
  Config config_;
};

/***************************************************************************
  类型名称：StartPlayerTurnAction
  功    能：完成一个存活玩家的轮初准备。
  说    明：先处理轮初资源与触发效果，随后读取最终常规抽牌数。
 ***************************************************************************/
/***************************************************************************
  类型名称：NormalDrawAction
  功    能：轮初钩子完成后读取最终常规抽牌请求，并交给已有抽牌行为。
  说    明：只处理本席位；额外抽牌不经过此入口。
 ***************************************************************************/
class NormalDrawAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：NormalDrawAction
    功    能：初始化 NormalDrawAction 对象，接收玩家。
    输入参数：player：玩家身份。
    返 回 值：无。
    说    明：由 NormalDrawAction 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit NormalDrawAction(PlayerId player) : player_(player) {}
  /***************************************************************************
    函数名称：advance
    功    能：推进常规抽牌的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findPlayer。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* player = state.findPlayer(player_);
    if (!player) return Fault();
    if (!player->isAlive()) {
      player->normalDrawPending.reset();
      return StepCompleted{};
    }
    if (!player->normalDrawPending ||
        *player->normalDrawPending >
            std::numeric_limits<std::uint32_t>::max()) {
      return Fault();
    }
    // 石化只作用于本次常规补牌，不扣除遗物或卡牌的额外抽牌。
    const auto petrify =
        StatusSystem::EffectiveStacks(state, player->entity, kPetrifyStatus);
    if (!petrify) return Fault();
    const auto count =
        *player->normalDrawPending > *petrify
            ? static_cast<std::uint32_t>(*player->normalDrawPending - *petrify)
            : 0u;
    player->normalDrawPending.reset();
    context.scheduleFollowUp(
        std::make_unique<DrawCardsAction>(player->entity, count, true));
    return StepCompleted{};
  }

 private:
  PlayerId player_;
};

/***************************************************************************
  类型名称：FinishStartPlayerTurnAction
  功    能：封装结束开始玩家回合所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存玩家、配置。
 ***************************************************************************/
class FinishStartPlayerTurnAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：FinishStartPlayerTurnAction
    功    能：保存玩家及轮初配置。
    输入参数：player：玩家身份；config：共享只读配置。
    返 回 值：无。
    说    明：构造不修改战斗。
   ***************************************************************************/
  FinishStartPlayerTurnAction(PlayerId player, Config config)
      : player_(player), config_(std::move(config)) {}

  /***************************************************************************
    函数名称：advance
    功    能：完成轮初准备并登记抽牌。
    输入参数：context：执行环境；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成或故障。
    说    明：能量恢复为基础值而非累加；保留手牌占用容量。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    auto* player = state.findPlayer(player_);
    const auto* seat =
        FindUnique(config_->seats, player_, &SeatRoundConfig::player);
    if ((state.phase != BattlePhase::Initialization &&
         state.phase != BattlePhase::NextRound) ||
        !player || !seat || seat->baseEnergy < 0) {
      return Fault();
    }
    if (!player->isAlive()) {
      return StepCompleted{};
    }
    EventRelicRuntime::OnTurnStarting(state, *player, config_->cards);
    // 抽牌动作及其所有洗牌续接都结束后，才轮到下一席位。
    context.scheduleFollowUp(std::make_unique<HookDispatchAction>(
        Hooks(config_), HookPoint::TurnStarting, player->entity));
    QueueCardTriggers(context, player->entity, CardTiming::TurnStart);
    context.scheduleFollowUp(std::make_unique<NormalDrawAction>(player_));
    context.scheduleFollowUp(EnemyCards::AfterNormalDraw(player_));
    context.scheduleFollowUp(
        RoninCardRuntime::AfterNormalDraw(player_, config_->registry));
    context.scheduleFollowUp(PotionEffectsRuntime::AfterNormalDraw(player_));
    context.scheduleFollowUp(std::make_unique<HookDispatchAction>(
        Hooks(config_), HookPoint::AfterNormalDraw, player->entity));
    QueueCardTriggers(context, player->entity, CardTiming::AfterDraw);
    // 格挡已在毒伤前由 StartPlayerTurnAction 清除。
    player->energy = EnemyReactions::BaseEnergy(state, seat->baseEnergy);
    player->normalDrawPending = seat->drawPerTurn;
    return StepCompleted{};
  }

 private:
  PlayerId player_;
  Config config_;
};

/***************************************************************************
  类型名称：StartPlayerTurnAction
  功    能：清除普通格挡、结算中毒，再准备存活玩家的能量与手牌。
  说    明：用后续步骤检查毒伤后的真实存活状态，不提前抽牌。
 ***************************************************************************/
/***************************************************************************
  类型名称：DecayIntangibleAction
  功    能：玩家轮初减少1层无实体。
  说    明：无实体覆盖其后的敌方行动；敌方行动结束、新轮开始时才衰减，不能沿用回合末衰减导致刚获得的1层立刻消失。
 ***************************************************************************/
class DecayIntangibleAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：DecayIntangibleAction
    功    能：初始化 DecayIntangibleAction 对象，接收目标。
    输入参数：target：实体编号。
    返 回 值：无。
    说    明：由 DecayIntangibleAction 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit DecayIntangibleAction(EntityId target) : target_(target) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进衰减无实体的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、StatusSystem::Stacks。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    if (!StatusSystem::Stacks(state, target_, kIntangibleStatus)) {
      return Fault();
    }
    if (StatusSystem::Decay(state, target_, kIntangibleStatus) ==
            StatusResult::Fault ||
        StatusSystem::Decay(state, target_, kCardIntangibleStatus) ==
            StatusResult::Fault) {
      return Fault();
    }
    return StepCompleted{};
  }

 private:
  EntityId target_;
};

/***************************************************************************
  类型名称：StartPlayerTurnAction
  功    能：封装开始玩家回合所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存玩家、配置。
 ***************************************************************************/
class StartPlayerTurnAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：StartPlayerTurnAction
    功    能：保存席位及配置。
    输入参数：player：玩家身份；config：本场配置。
    返 回 值：无。
    说    明：构造不修改状态。
   ***************************************************************************/
  StartPlayerTurnAction(PlayerId player, Config config)
      : player_(player), config_(std::move(config)) {}

  /***************************************************************************
    函数名称：advance
    功    能：清除格挡并登记毒伤和轮初后续工作。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：若毒伤只杀死本席位，后续步骤跳过该席位，其他席位继续。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    auto* player = state.findPlayer(player_);
    if ((state.phase != BattlePhase::Initialization &&
         state.phase != BattlePhase::NextRound) ||
        !player) {
      return Fault();
    }
    if (!player->isAlive()) {
      return StepCompleted{};
    }
    context.scheduleFollowUp(
        std::make_unique<PoisonTickAction>(player->entity));
    context.scheduleFollowUp(
        std::make_unique<DecayIntangibleAction>(player->entity));
    context.scheduleFollowUp(
        std::make_unique<FinishStartPlayerTurnAction>(player_, config_));
    player->blockBeforeTurn = player->block;
    if (!KeepBlock(state, *player)) player->block = 0;
    // 防御性效果覆盖上轮敌方行动，不能在玩家点击结束时提前失效。
    if (state.stamp.round > 1)
      ExpireCardTriggers(*player, state.stamp.round - 1);
    player->xValue = 0;
    player->flankedEnemies.clear();
    player->thirdAttackExecution = 0;
    player->playDamage.clear();
    player->previousRoundHistory = player->roundHistory;
    player->roundHistory = {};
    player->resolvingCard.reset();
    player->paidEnergy = 0;
    player->lastDrawn.clear();
    player->lastDrawnBeforeMutation.reset();
    player->lastDamage.reset();
    return StepCompleted{};
  }

 private:
  PlayerId player_;
  Config config_;
};

/***************************************************************************
  类型名称：OpenPlayerPhaseAction
  功    能：首轮或新一轮准备结束后开放玩家行动。
  说    明：必须是所有准备行为的最后一个兄弟步骤。
 ***************************************************************************/
class OpenPlayerPhaseAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：advance
    功    能：将准备阶段切换为PlayerAction。
    输入参数：context：权威状态；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：不重置能量，不重复抽牌。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    if (state.phase != BattlePhase::Initialization &&
        state.phase != BattlePhase::NextRound) {
      return Fault();
    }
    state.phase = BattlePhase::PlayerAction;
    state.events.Record(PhaseChangedEvent{state.phase, state.stamp.round});
    return StepCompleted{};
  }
};

/***************************************************************************
  类型名称：PrepareRoundAction
  功    能：开始首轮或下一轮准备。
  说    明：一次递增轮次，清除存活席位Ready，按固定席位登记轮初行为。
 ***************************************************************************/
class PrepareRoundAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PrepareRoundAction
    功    能：保存配置及首轮标志。
    输入参数：config：可信配置；first：是否首轮。
    返 回 值：无。
    说    明：后续由执行器推进所有准备动作。
   ***************************************************************************/
  PrepareRoundAction(Config config, bool first)
      : config_(std::move(config)), first_(first) {}

  /***************************************************************************
    函数名称：advance
    功    能：提交轮初阶段并登记各席位准备。
    输入参数：context：权威状态；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：从轮次0开始，防止uint32_t溢出；死亡者仍满足Ready。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    if ((first_ && (state.phase != BattlePhase::Initialization ||
                    state.stamp.round != 0)) ||
        (!first_ &&
         (state.phase != BattlePhase::EnemyAction || state.stamp.round == 0)) ||
        state.stamp.round == std::numeric_limits<std::uint32_t>::max()) {
      return Fault();
    }
    for (const auto& player : state.players) {
      context.scheduleFollowUp(
          std::make_unique<StartPlayerTurnAction>(player.player, config_));
    }
    // CTS_P48_PLAN：所有席位准备完成后再规划本轮意图。
    context.scheduleFollowUp(std::make_unique<RefreshEnemyPlansAction>(
        config_, DecisionReason::RoundPlanning));
    context.scheduleFollowUp(std::make_unique<OpenPlayerPhaseAction>());
    if (!first_) {
      state.phase = BattlePhase::NextRound;
    }
    ++state.stamp.round;
    BossMechanics::BeginRound(state);
    EnemyReactions::BeginRound(state);
    // PhaseChanged 同时携带轮次：首轮 Initialization 的轮次变化也记录。
    state.events.Record(PhaseChangedEvent{state.phase, state.stamp.round});
    for (auto& player : state.players) {
      const bool next_ready = !player.isAlive();
      if (player.ready != next_ready) {
        player.ready = next_ready;
        state.events.Record(ReadyChangedEvent{player.player, next_ready});
      }
    }
    return StepCompleted{};
  }

 private:
  Config config_;
  bool first_;
};

/***************************************************************************
  类型名称：BeginBattleHooksAction
  功    能：在首轮准备前运行BattleStarted钩子。
  说    明：仅从Initialization调用；假设实例已建堆及初始洗牌。
 ***************************************************************************/
class BeginBattleHooksAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：BeginBattleHooksAction
    功    能：保存本场只读配置。
    输入参数：config：可信配置。
    返 回 值：无。
    说    明：同一场首轮入口只能成功调用一次。
   ***************************************************************************/
  explicit BeginBattleHooksAction(Config config) : config_(std::move(config)) {}

  /***************************************************************************
    函数名称：advance
    功    能：先登记开战触发，后登记首轮准备。
    输入参数：context：权威战斗；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成或内部故障。
    说    明：所有开战触发完整执行后才进行轮初。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    const auto& state = context.state();
    if (state.phase != BattlePhase::Initialization || state.stamp.round != 0 ||
        BattleLifecycle::IsClosed(state)) {
      return Fault();
    }
    // CTS_P48_SEED：独立于每席位洗牌的敌人决策流。
    context.state().content = config_->registry;
    context.state().enemyDecisionRandom.seed(config_->enemyDecisionSeed ^
                                             0x454E454D59524E47ULL);
    if (!BossMechanics::Initialize(context.state(), *config_) ||
        !EnemyDefeat::Initialize(context.state()))
      return Fault();
    for (const auto& seat : config_->seats) {
      auto* player = context.state().findPlayer(seat.player);
      if (!player) return Fault();
      player->eventRelics = seat.eventRelics;
    }
    context.scheduleFollowUp(std::make_unique<HookDispatchAction>(
        Hooks(config_), HookPoint::BattleStarted, std::nullopt));
    context.scheduleFollowUp(
        std::make_unique<PrepareRoundAction>(config_, true));
    return StepCompleted{};
  }

 private:
  Config config_;
};

// 招式的作用域覆盖其排队中的攻击段及后续响应。
/***************************************************************************
  类型名称：FinishEnemyMove
  功    能：封装结束敌人移动所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，通过上下文访问当前战斗。
 ***************************************************************************/
class FinishEnemyMove final : public ActionFinalizer {
 public:
  /***************************************************************************
    函数名称：advance
    功    能：推进结束敌人移动的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    context.state().actingEnemy.reset();
    return StepCompleted{};
  }

  /***************************************************************************
    函数名称：cancel
    功    能：计算取消结果中的取消。
    输入参数：state：战斗状态，通过引用传入。
    返 回 值：取消结果。
    说    明：以 CancelResult::Unwind 为依据。
   ***************************************************************************/
  CancelResult cancel(BattleState& state) override {
    state.actingEnemy.reset();
    return CancelResult::Unwind;
  }
};

/***************************************************************************
  类型名称：EnemyAction
  功    能：执行一个敌人的固定攻击原型。
  说    明：执行固定攻击时重新选择存活玩家，伤害和死亡由相应行为处理。
 ***************************************************************************/
/***************************************************************************
  类型名称：PerformEnemyAttackAction
  功    能：执行一个敌人的固定攻击原型。
  说    明：执行器通过 advance 推进该行为，成员保存敌人、配置。
 ***************************************************************************/
class PerformEnemyAttackAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PerformEnemyAttackAction
    功    能：保存敌人身份和可信配置。
    输入参数：enemy：敌人实体；config：本场配置。
    返 回 值：无。
    说    明：不缓存目标；之前的敌人可能已使目标死亡。
   ***************************************************************************/
  PerformEnemyAttackAction(EntityId enemy, Config config)
      : enemy_(enemy), config_(std::move(config)) {}

  /***************************************************************************
    函数名称：advance
    功    能：检查存活、选择目标、清格挡并登记伤害。
    输入参数：context：执行环境；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、state.findEnemy。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    auto* enemy = state.findEnemy(enemy_);
    const auto* plan =
        FindUnique(config_->enemies, enemy_, &EnemyTurnConfig::enemy);
    if (state.phase != BattlePhase::EnemyAction || !enemy || !plan ||
        plan->attack < 0) {
      return Fault();
    }
    if (!enemy->isAlive()) {
      return StepCompleted{};
    }
    const auto target = std::find_if(state.players.begin(), state.players.end(),
                                     [](const auto& p) { return p.isAlive(); });
    if (target == state.players.end()) {
      return Fault();
    }
    // CTS_P48_EXECUTE：正式策略走完整计划；保留 P3 固定攻击原型。
    if (enemy->defeat.skipAction) {
      context.scheduleFollowUp(
          std::make_unique<DecayTimedStatusesAction>(enemy_));
      return StepCompleted{};
    }
    if (state.actingEnemy ||
        state.enemyActionSequence == std::numeric_limits<std::uint64_t>::max())
      return Fault();
    state.actingEnemy = enemy_;
    ++state.enemyActionSequence;
    if (plan->policy) {
      context.scheduleFollowUp(
          std::make_unique<ExecuteEnemyPlanAction>(enemy_, config_));
    } else {
      for (auto player = target; player != state.players.end(); ++player) {
        if (!player->isAlive()) continue;
        context.scheduleFollowUp(std::make_unique<StatusDamageAction>(
            enemy_, player->entity, plan->attack));
        if (!state.enemyHitsAllPlayers) break;
      }
    }
    context.scheduleFollowUp(std::make_unique<FinishEnemyMove>());
    context.scheduleFollowUp(
        std::make_unique<DecayTimedStatusesAction>(enemy_));
    return StepCompleted{};
  }

 private:
  EntityId enemy_;
  Config config_;
};

/***************************************************************************
  类型名称：EnemyAction
  功    能：在该敌人实际行动前清除普通格挡并结算中毒。
  说    明：毒伤后再进入PerformEnemyAttackAction选择目标，已死亡敌人跳过；终局仍由旧伤害行为锁定。
 ***************************************************************************/
class EnemyAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：EnemyAction
    功    能：保存敌人实体和可信配置。
    输入参数：enemy：实体编号；config：本场配置；greedBlock：贪婪格挡。
    返 回 值：无。
    说    明：不保存目标玩家指针。
   ***************************************************************************/
  EnemyAction(EntityId enemy, Config config, int greedBlock)
      : enemy_(enemy), config_(std::move(config)), greedBlock_(greedBlock) {}

  /***************************************************************************
    函数名称：advance
    功    能：登记行动起点毒伤与实际攻击续接。
    输入参数：context：真实战斗；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：中毒致死不会执行后续攻击；前一个敌人的全部子链先完成。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    auto* enemy = state.findEnemy(enemy_);
    if (state.phase != BattlePhase::EnemyAction || !enemy) {
      return Fault();
    }
    const auto begin = EnemyDefeat::BeginAction(context, enemy_);
    if (!std::holds_alternative<StepCompleted>(begin)) return begin;
    if (!enemy->isAlive()) {
      return StepCompleted{};
    }
    const auto barricade =
        StatusSystem::Stacks(state, enemy_, kBarricadeStatus);
    if (!barricade) return Fault();
    if (enemy->monster == MonsterMechanic::ShieldBash)
      enemy->monsterShieldBeforeClear = enemy->block;
    if (*barricade == 0) enemy->block = 0;
    BossMechanics::QueueDragonGreedBlock(context, *enemy, greedBlock_);
    context.scheduleFollowUp(std::make_unique<PoisonTickAction>(enemy_));
    // 已召唤的矿石可正常吃毒，但没有主动招式或意图。
    if (BossMechanics::IsOre(enemy->mechanic)) {
      context.scheduleFollowUp(
          std::make_unique<DecayTimedStatusesAction>(enemy_));
    } else {
      context.scheduleFollowUp(
          std::make_unique<PerformEnemyAttackAction>(enemy_, config_));
    }
    return StepCompleted{};
  }

 private:
  EntityId enemy_;
  Config config_;
  int greedBlock_;
};

/***************************************************************************
  类型名称：EnemySequenceAction
  功    能：保存敌人阶段的当前站位游标。
  说    明：每次只登记一个敌人及其后续游标，前一个敌人的派生伤害先完整执行。
 ***************************************************************************/
class EnemySequenceAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：EnemySequenceAction
    功    能：保存当前游标。
    输入参数：config：本场配置；index：固定敌人站位；greedBlock：贪婪格挡。
    返 回 值：无。
    说    明：不保存vector元素指针。
   ***************************************************************************/
  EnemySequenceAction(Config config, std::size_t index, int greedBlock)
      : config_(std::move(config)), index_(index), greedBlock_(greedBlock) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进当前站位，或安排下一轮。
    输入参数：context：真实状态；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：敌人站位vector在本阶段保持不变；死亡敌人由EnemyAction跳过。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    if (state.phase != BattlePhase::EnemyAction ||
        index_ > state.enemies.size()) {
      return Fault();
    }
    if (index_ == state.enemies.size()) {
      context.scheduleFollowUp(
          std::make_unique<PrepareRoundAction>(config_, false));
    } else {
      context.scheduleFollowUp(std::make_unique<EnemyAction>(
          state.enemies[index_].entity, config_, greedBlock_));
      context.scheduleFollowUp(std::make_unique<EnemySequenceAction>(
          config_, index_ + 1, greedBlock_));
    }
    return StepCompleted{};
  }

 private:
  Config config_;
  std::size_t index_;
  int greedBlock_;
};

/***************************************************************************
  类型名称：BeginEnemyPhaseAction
  功    能：结束玩家清理后提交敌人阶段。
  说    明：登记从站位0开始的敌人序列。
 ***************************************************************************/
class BeginEnemyPhaseAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：BeginEnemyPhaseAction
    功    能：保存共享配置。
    输入参数：config：本场配置；greedBlock：贪婪格挡。
    返 回 值：无。
    说    明：等待前面的玩家清理完成。
   ***************************************************************************/
  BeginEnemyPhaseAction(Config config, int greedBlock)
      : config_(std::move(config)), greedBlock_(greedBlock) {}

  /***************************************************************************
    函数名称：advance
    功    能：提交EnemyAction阶段并登记序列。
    输入参数：context：权威状态；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：不预先选择所有敌人目标。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) {
      return StepCancelChain{};
    }
    if (state.phase != BattlePhase::EndTurnSettlement) {
      return Fault();
    }
    state.phase = BattlePhase::EnemyAction;
    state.events.Record(PhaseChangedEvent{state.phase, state.stamp.round});
    const auto begin = EnemyDefeat::BeginPhase(context);
    if (!std::holds_alternative<StepCompleted>(begin)) return begin;
    context.scheduleFollowUp(
        std::make_unique<EnemySequenceAction>(config_, 0, greedBlock_));
    return StepCompleted{};
  }

 private:
  Config config_;
  int greedBlock_;
};

/***************************************************************************
  类型名称：BeginEndTurnAction
  功    能：提交统一回合结束阶段。
  说    明：所有存活席位Ready时执行；提交后撤销窗口关闭。
 ***************************************************************************/
class BeginEndTurnAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：BeginEndTurnAction
    功    能：保存本场配置。
    输入参数：config：共享配置。
    返 回 值：无。
    说    明：不提前移动任何牌。
   ***************************************************************************/
  explicit BeginEndTurnAction(Config config) : config_(std::move(config)) {}

  /***************************************************************************
    函数名称：advance
    功    能：登记每个席位清理及后续敌方阶段。
    输入参数：context：权威状态；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成或故障。
    说    明：先创建后续计划，再提交阶段；具体清理在各子行为发生。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (state.phase != BattlePhase::PlayerAction ||
        BattleLifecycle::IsClosed(state) || !IsReady(state)) {
      return Fault();
    }
    state.phase = BattlePhase::EndTurnSettlement;
    state.events.Record(PhaseChangedEvent{state.phase, state.stamp.round});
    // 只在全员确认时读取实际余能和手牌；格挡待敌方行动清掉旧盾后才加。
    const auto greedBlock = BossMechanics::SettleDragonGreed(state);
    if (!greedBlock) return Fault();
    for (const auto& player : state.players) {
      context.scheduleFollowUp(
          std::make_unique<EndPlayerTurnAction>(player.player, config_));
    }
    context.scheduleFollowUp(
        std::make_unique<BeginEnemyPhaseAction>(config_, *greedBlock));
    return StepCompleted{};
  }

 private:
  Config config_;
};

/***************************************************************************
  函数名称：CheckEntry
  功    能：检查同步执行器及普通操作阶段。
  输入参数：executor：当前执行器；phase：所需阶段。
  返 回 值：Applied表示通过，否则明确拒绝。
  说    明：内部故障优先，终局不允许普通操作。
 ***************************************************************************/
TurnResult CheckEntry(ActionExecutor& executor, BattlePhase phase) {
  if (executor.lastFault()) {
    return TurnResult::InternalFault;
  }
  if (!executor.canBegin()) {
    return TurnResult::Busy;
  }
  const auto& state = executor.state();
  if (BattleLifecycle::IsClosed(state)) {
    return TurnResult::BattleClosed;
  }
  return state.phase == phase ? TurnResult::Applied : TurnResult::WrongPhase;
}

/***************************************************************************
  函数名称：StopFault
  功    能：通知执行器停止。
  输入参数：executor：空闲的执行器。
  返 回 值：InternalFault。
  说    明：用于入口发现可信配置或核心状态损坏。
 ***************************************************************************/
TurnResult StopFault(ActionExecutor& executor) {
  executor.stopForFault(ActionFaultCode::StateInvariant);
  return TurnResult::InternalFault;
}

/***************************************************************************
  函数名称：Run
  功    能：运行一条已受理的同步回合根链。
  输入参数：executor：绑定当前战斗的行为执行器；root：本轮执行的根行为，按值移交所有权；
            success：非终局成功结果。
  返 回 值：成功结果、终局或内部故障。
  说    明：终局取消后不再提交普通行为。
 ***************************************************************************/
TurnResult Run(ActionExecutor& executor, std::unique_ptr<GameAction> root,
               TurnResult success) {
  executor.begin(std::move(root));
  const auto execution = executor.runUntilBlocked();
  if (execution == ExecutorState::WaitingForChoice &&
      success == TurnResult::Advanced)
    return TurnResult::WaitingForInput;
  if (execution != ExecutorState::Idle) {
    if (execution != ExecutorState::Stopped) {
      executor.stopForFault(ActionFaultCode::InvalidContinuation);
    }
    return TurnResult::InternalFault;
  }
  const auto& state = executor.state();
  if (state.phase == BattlePhase::Defeat) {
    return TurnResult::Defeat;
  }
  if (state.phase == BattlePhase::VictorySettlement ||
      state.phase == BattlePhase::Victory) {
    return TurnResult::VictoryLocked;
  }
  if (success == TurnResult::Advanced &&
      state.phase != BattlePhase::PlayerAction) {
    return StopFault(executor);
  }
  return success;
}

}  // namespace

/***************************************************************************
  函数名称：TurnManager::TurnManager
  功    能：绑定权威执行器并保存配置。
  输入参数：executor：现有执行器；config：可信回合配置。
  返 回 值：无。
  说    明：使用共享不可变配置，确保子行为的生命周期安全。
 ***************************************************************************/
TurnManager::TurnManager(ActionExecutor& executor, TurnConfig config)
    : executor_(executor),
      config_(std::make_shared<const TurnConfig>(std::move(config))) {}

/***************************************************************************
  函数名称：TurnManager::StartFirstRound
  功    能：从已准备的战斗进入首轮。
  输入参数：无。
  返 回 值：Advanced或拒绝/故障。
  说    明：开始前验证回合配置；初始牌堆及随机数由开战方准备。
 ***************************************************************************/
TurnResult TurnManager::StartFirstRound() {
  const auto entry = CheckEntry(executor_, BattlePhase::Initialization);
  if (entry != TurnResult::Applied) {
    return entry;
  }
  const auto& state = executor_.state();
  if (state.stamp.round != 0 || !ValidConfig(state, *config_)) {
    return StopFault(executor_);
  }
  return Run(executor_, std::make_unique<BeginBattleHooksAction>(config_),
             TurnResult::Advanced);
}

/***************************************************************************
  函数名称：TurnManager::EndTurn
  功    能：验证席位并登记Ready。
  输入参数：player：已认证玩家。
  返 回 值：Applied、Advanced或拒绝/故障。
  说    明：未到最后一个Ready前不清牌，不执行敌人。
 ***************************************************************************/
TurnResult TurnManager::EndTurn(PlayerId player) {
  const auto entry = CheckEntry(executor_, BattlePhase::PlayerAction);
  if (entry != TurnResult::Applied) {
    return entry;
  }
  const auto& state = executor_.state();
  const auto* owner = state.findPlayer(player);
  if (!owner) {
    return TurnResult::UnknownPlayer;
  }
  if (!owner->isAlive()) {
    return TurnResult::PlayerDead;
  }
  if (owner->ready) {
    return TurnResult::AlreadyReady;
  }
  if (state.stamp.round == 0 || !ValidConfig(state, *config_)) {
    return StopFault(executor_);
  }
  const auto ready = Run(executor_, std::make_unique<ReadyAction>(player, true),
                         TurnResult::Applied);
  if (ready != TurnResult::Applied) {
    return ready;
  }
  const auto result = AdvanceIfReady();
  return result == TurnResult::NoTransition ? TurnResult::Applied : result;
}

/***************************************************************************
  函数名称：TurnManager::CancelEndTurn
  功    能：撤销本人的Ready。
  输入参数：player：已认证玩家。
  返 回 值：Applied或明确拒绝。
  说    明：处理过程中调用 CheckEntry、executor_.state、owner->isAlive。
 ***************************************************************************/
TurnResult TurnManager::CancelEndTurn(PlayerId player) {
  const auto entry = CheckEntry(executor_, BattlePhase::PlayerAction);
  if (entry != TurnResult::Applied) {
    return entry;
  }
  const auto* owner = executor_.state().findPlayer(player);
  if (!owner) {
    return TurnResult::UnknownPlayer;
  }
  if (!owner->isAlive()) {
    return TurnResult::PlayerDead;
  }
  if (!owner->ready) {
    return TurnResult::NotReady;
  }
  // 正常入口不会留下全员 Ready 的稳定状态；不允许越过提交边界。
  if (IsReady(executor_.state())) {
    return TurnResult::WrongPhase;
  }
  return Run(executor_, std::make_unique<ReadyAction>(player, false),
             TurnResult::Applied);
}

/***************************************************************************
  函数名称：TurnManager::AdvanceIfReady
  功    能：检查稳定点是否应推进回合。
  输入参数：无。
  返 回 值：NoTransition、Advanced或故障/终局。
  说    明：死亡者视为就绪；所有存活玩家Ready才提交统一结束阶段。
 ***************************************************************************/
TurnResult TurnManager::AdvanceIfReady() {
  const auto entry = CheckEntry(executor_, BattlePhase::PlayerAction);
  if (entry != TurnResult::Applied) {
    return entry;
  }
  const auto& state = executor_.state();
  if (!IsReady(state)) {
    return TurnResult::NoTransition;
  }
  if (state.stamp.round == 0 || !ValidConfig(state, *config_)) {
    return StopFault(executor_);
  }
  return Run(executor_, std::make_unique<BeginEndTurnAction>(config_),
             TurnResult::Advanced);
}

/***************************************************************************
  函数名称：TurnManager::TryPlay
  功    能：受理普通出牌并检查回合门槛。
  输入参数：player：玩家身份；card：卡牌实例编号；targets：目标实体。
  返 回 值：出牌结果，必要时转换为后续回合的终局或故障。
  说    明：定义来自本场可信配置；不让客户端提交费用与效果。
 ***************************************************************************/
PlayCardResult TurnManager::TryPlay(PlayerId player, CardInstanceId card,
                                    const std::vector<EntityId>& targets) {
  if (executor_.lastFault()) {
    return PlayCardResult::InternalFault;
  }
  if (!executor_.canBegin()) {
    return PlayCardResult::Busy;
  }
  const auto& state = executor_.state();
  if (BattleLifecycle::IsClosed(state)) {
    return PlayCardResult::BattleClosed;
  }
  if (state.phase != BattlePhase::PlayerAction) {
    return PlayCardResult::WrongPhase;
  }
  const auto* owner = state.findPlayer(player);
  if (!owner) {
    return PlayCardResult::UnknownPlayer;
  }
  if (!owner->isAlive()) {
    return PlayCardResult::PlayerDead;
  }
  if (owner->ready) {
    return PlayCardResult::AlreadyReady;
  }
  if (state.stamp.round == 0 || !ValidConfig(state, *config_)) {
    StopFault(executor_);
    return PlayCardResult::InternalFault;
  }
  // 查找实例之前区分真正缺失与重复 ID，后者属于核心数据损坏。
  const CardInstance* instance = nullptr;
  for (const auto& candidate : state.cardInstances) {
    if (candidate.id == card) {
      if (instance) {
        StopFault(executor_);
        return PlayCardResult::InternalFault;
      }
      instance = &candidate;
    }
  }
  if (!instance) {
    return PlayCardResult::UnknownCard;
  }
  const auto* definition =
      FindBattleCard(state, config_->cards, instance->definition);
  if (!definition) {
    StopFault(executor_);
    return PlayCardResult::InternalFault;
  }
  std::unique_ptr<GameAction> after_finish;
  const auto actor = owner->entity;
  const bool has_hook = std::any_of(
      config_->hooks.begin(), config_->hooks.end(), [&](const auto& entry) {
        return entry.owner == actor &&
               entry.hook.point == HookPoint::CardResolved;
      });
  if (has_hook) {
    after_finish = std::make_unique<HookDispatchAction>(
        Hooks(config_), HookPoint::CardResolved, actor);
  }
  return AfterPlay(PlayCardSystem::TryPlay(executor_, player, card, *definition,
                                           targets, config_->registry,
                                           std::move(after_finish)));
}

/***************************************************************************
  函数名称：TurnManager::UsePotion
  功    能：受理药水使用并检查回合门槛。
  输入参数：player：玩家身份；definition：可信定义；targets：目标实体；slot：目标槽位的索引。
  返 回 值：药水结果，必要时转换为后续回合的终局或故障。
  说    明：定义来自内容注册表；不让客户端提交费用与效果。
 ***************************************************************************/
PlayCardResult TurnManager::UsePotion(PlayerId player,
                                      const PotionDefinition& definition,
                                      const std::vector<EntityId>& targets,
                                      std::optional<std::uint32_t> slot) {
  if (executor_.lastFault()) {
    return PlayCardResult::InternalFault;
  }
  if (!executor_.canBegin()) {
    return PlayCardResult::Busy;
  }
  const auto& state = executor_.state();
  if (BattleLifecycle::IsClosed(state)) {
    return PlayCardResult::BattleClosed;
  }
  if (state.phase != BattlePhase::PlayerAction) {
    return PlayCardResult::WrongPhase;
  }
  const auto* owner = state.findPlayer(player);
  if (!owner) {
    return PlayCardResult::UnknownPlayer;
  }
  if (!owner->isAlive()) {
    return PlayCardResult::PlayerDead;
  }
  if (owner->ready) {
    return PlayCardResult::AlreadyReady;
  }
  if (state.stamp.round == 0 || !ValidConfig(state, *config_)) {
    StopFault(executor_);
    return PlayCardResult::InternalFault;
  }
  return AfterPlay(PotionSystem::TryUse(executor_, player, definition, targets,
                                        config_->registry, slot));
}

/***************************************************************************
  函数名称：TurnManager::ResumePlay
  功    能：通过原出牌入口恢复并处理结算后的门槛。
  输入参数：battle：战斗场次；request：选择请求编号；owner：玩家身份；values：按选择顺序提交的选项。
  返 回 值：回应和出牌状态。
  说    明：等待或拒绝不触发意图刷新。
 ***************************************************************************/
PlayResumeResult TurnManager::ResumePlay(
    BattleId battle, ChoiceRequestId request, PlayerId owner,
    const std::vector<ChoiceOption>& values) {
  // 常规抽牌后的自动打出、洗牌检索也可能暂停；恢复原回合根链，不能再次扣费或重新开轮。
  if (!executor_.hasPlayContinuation() && !executor_.hasPotionContinuation() &&
      executor_.pendingChoice()) {
    const auto reply = executor_.submitChoice(battle, request, owner, values);
    if (reply != ChoiceReplyResult::Accepted) return {reply, std::nullopt};
    const auto execution = executor_.runUntilBlocked();
    if (execution == ExecutorState::WaitingForChoice)
      return {reply, PlayCardResult::WaitingForChoice};
    if (execution != ExecutorState::Idle)
      return {reply, PlayCardResult::InternalFault};
    const auto phase = executor_.state().phase;
    if (phase == BattlePhase::VictorySettlement ||
        phase == BattlePhase::Victory)
      return {reply, PlayCardResult::VictoryLocked};
    if (phase == BattlePhase::Defeat) return {reply, PlayCardResult::Defeat};
    return {reply, phase == BattlePhase::PlayerAction
                       ? PlayCardResult::Resolved
                       : PlayCardResult::InternalFault};
  }
  auto result =
      PlayCardSystem::Resume(executor_, battle, request, owner, values);
  if (result.play) result.play = AfterPlay(*result.play);
  return result;
}

/***************************************************************************
  函数名称：TurnManager::AfterPlay
  功    能：只在原出牌根链完成后刷新意图及检查Ready。
  输入参数：result：实际出牌结果。
  返 回 值：最终出牌结果。
  说    明：等待不进入稳定点检查；CardResolved已在根链尾部。
 ***************************************************************************/
PlayCardResult TurnManager::AfterPlay(PlayCardResult result) {
  if (result != PlayCardResult::Resolved &&
      result != PlayCardResult::ActorDied) {
    return result;
  }
  // CTS_P48_REFRESH：完整出牌和 CardResolved 后、Ready 门槛前更新失效意图。
  if (std::any_of(config_->enemies.begin(), config_->enemies.end(),
                  [](const auto& entry) { return entry.policy != nullptr; })) {
    const auto refresh = Run(executor_,
                             std::make_unique<RefreshEnemyPlansAction>(
                                 config_, DecisionReason::BoardChanged),
                             TurnResult::Applied);
    if (refresh == TurnResult::Defeat) return PlayCardResult::Defeat;
    if (refresh == TurnResult::VictoryLocked)
      return PlayCardResult::VictoryLocked;
    if (refresh != TurnResult::Applied) return PlayCardResult::InternalFault;
  }
  const auto next = AdvanceIfReady();
  if (next == TurnResult::WaitingForInput)
    return PlayCardResult::WaitingForChoice;
  if (next == TurnResult::InternalFault) {
    return PlayCardResult::InternalFault;
  }
  if (next == TurnResult::Defeat) {
    return PlayCardResult::Defeat;
  }
  if (next == TurnResult::VictoryLocked) {
    return PlayCardResult::VictoryLocked;
  }
  if (next != TurnResult::NoTransition && next != TurnResult::Advanced) {
    StopFault(executor_);
    return PlayCardResult::InternalFault;
  }
  return result;
}

}  // namespace cts::battle
