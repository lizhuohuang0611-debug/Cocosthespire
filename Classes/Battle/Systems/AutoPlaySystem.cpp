/***************************************************************************
  文件名称：AutoPlaySystem.cpp
  功    能：实现根据触发条件选择卡牌并安排自动打出。
  调用关系：CardTriggers、RuntimeEffectSystem、TurnManager 引用本文件的实现，
            主要使用 ActionContext、BattleLifecycle、CardCostSystem 中的声明。
  说    明：对应 AutoPlaySystem.h 的接口，文件内辅助逻辑服务于根据触发条件选择卡牌并安排自动打出。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：Owner
  功    能：取得持有者。
  输入参数：state：战斗状态，通过引用传入；actor：发起效果的实体编号。
  返 回 值：玩家状态指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：Face
  功    能：标识牌面这一分支。
  说    明：通过类型区分不同的处理路径。
 ***************************************************************************/
struct Face {
  CardInstance& instance;
  const CardDefinition& definition;
  const CardForm& form;
};

/***************************************************************************
  函数名称：Read
  功    能：获取可选牌面。
  输入参数：state：战斗状态，通过引用传入；owner：玩家身份；id：卡牌实例编号。
  返 回 值：牌面，未取得结果时为空。
  说    明：处理过程中调用 state.content->findCard。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：PlayInstance
  功    能：封装出牌实例所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存持有者、牌、来源。
 ***************************************************************************/
class PlayInstance final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PlayInstance
    功    能：初始化 PlayInstance 对象，接收持有者、牌、来源。
    输入参数：owner：玩家身份；card：卡牌实例编号；source：牌区；target：效果作用的目标，
              默认为 std::nullopt。
    返 回 值：无。
    说    明：由 PlayInstance 提供，使用当前实例的状态。
   ***************************************************************************/
  PlayInstance(PlayerId owner, CardInstanceId card, CardZone source,
               std::optional<EntityId> target = std::nullopt)
      : owner_(owner), card_(card), source_(source), target_(target) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进出牌实例的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、PlayCardSystem::QueueAutomatic。
   ***************************************************************************/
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

/***************************************************************************
  类型名称：PlayExhausted
  功    能：封装出牌已消耗所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者、小刀目标、升级。
 ***************************************************************************/
class PlayExhausted final : public GameAction {
 public:
  /***************************************************************************
    函数名称：PlayExhausted
    功    能：初始化 PlayExhausted 对象，接收施放者、小刀目标、升级。
    输入参数：actor：发起效果的实体编号；shiv_target：小刀目标；upgrade：是否采用升级效果。
    返 回 值：无。
    说    明：由 PlayExhausted 提供，使用当前实例的状态。
   ***************************************************************************/
  PlayExhausted(EntityId actor, std::optional<EntityId> shiv_target,
                bool upgrade)
      : actor_(actor), shiv_target_(shiv_target), upgrade_(upgrade) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进出牌已消耗的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、Owner。
   ***************************************************************************/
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

/***************************************************************************
  类型名称：AutoPlayAction
  功    能：封装自动出牌所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者、剩余、使用X值。
 ***************************************************************************/
class AutoPlayAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：AutoPlayAction
    功    能：初始化 AutoPlayAction 对象，接收施放者、数量、使用X值。
    输入参数：actor：发起效果的实体编号；count：本次处理的数量；use_x：是否使用X值；exhaust：是否消耗；
              registry：供查找定义和规则的内容注册表。
    返 回 值：无。
    说    明：由 AutoPlayAction 提供，使用当前实例的状态。
   ***************************************************************************/
  AutoPlayAction(EntityId actor, std::uint64_t count, bool use_x, bool exhaust,
                 const ContentRegistry& registry)
      : actor_(actor),
        remaining_(count),
        use_x_(use_x),
        exhaust_(exhaust),
        registry_(registry) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进自动出牌的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、Owner。
   ***************************************************************************/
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

/***************************************************************************
  函数名称：MakeAutoPlayAction
  功    能：构造自动出牌行为。
  输入参数：actor：发起效果的实体编号；spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的根据触发条件选择卡牌并安排自动打出。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeAutoPlayAction(
    EntityId actor, AutoPlaySpec spec, const ContentRegistry& registry) {
  return std::make_unique<AutoPlayAction>(actor, spec.count, spec.useX,
                                          spec.exhaust, registry);
}

/***************************************************************************
  函数名称：QueueSly
  功    能：队列狡猾。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号。
  返 回 值：无。
  说    明：处理过程中调用 context.state、Owner、owner->isAlive。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：QueueDrawnStrike
  功    能：队列已抽到的牌打击。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号。
  返 回 值：无。
  说    明：处理过程中调用 context.state、Owner、owner->isAlive。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：QueueExhaustedAtEnd
  功    能：队列已消耗位于结束。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号。
  返 回 值：无。
  说    明：处理过程中调用 context.state、context.scheduleFollowUp。
 ***************************************************************************/
void QueueExhaustedAtEnd(ActionContext& context, EntityId actor) {
  if (context.state().content) {
    context.scheduleFollowUp(
        std::make_unique<PlayExhausted>(actor, std::nullopt, false));
  }
}

/***************************************************************************
  函数名称：QueueRandomAttack
  功    能：队列随机攻击。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号。
  返 回 值：无。
  说    明：处理过程中调用 context.state、Owner、owner->isAlive。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：QueueExhaustedShivs
  功    能：队列已消耗小刀。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；target：实体编号；
            upgrade：是否采用升级效果。
  返 回 值：无。
  说    明：处理过程中调用 context.scheduleFollowUp。
 ***************************************************************************/
void QueueExhaustedShivs(ActionContext& context, EntityId actor,
                         EntityId target, bool upgrade) {
  context.scheduleFollowUp(
      std::make_unique<PlayExhausted>(actor, target, upgrade));
}

}  // namespace cts::battle
