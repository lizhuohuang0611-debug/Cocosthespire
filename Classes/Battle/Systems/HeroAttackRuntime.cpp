/***************************************************************************
  文件名称：HeroAttackRuntime.cpp
  功    能：实现定位正在结算的攻击牌并构造消耗行为。
  调用关系：AdvancedAttack 引用本文件的实现，
            主要使用 ActionContext、AdvancedAttack、BattleLifecycle 中的声明。
  说    明：对应 HeroAttackRuntime.h 的接口，文件内辅助逻辑服务于定位正在结算的攻击牌并构造消耗行为。
 ***************************************************************************/
#include "Battle/Systems/HeroAttackRuntime.h"

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Systems/AdvancedAttack.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/CardTriggers.h"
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
  for (auto& player : state.players)
    if (player.entity == actor) return &player;
  return nullptr;
}

/***************************************************************************
  函数名称：OwnedInstance
  功    能：取得持有的实例。
  输入参数：state：战斗状态，通过引用传入；owner：玩家身份；id：卡牌实例编号。
  返 回 值：卡牌实例指针。
  说    明：用于战斗规则中的定位正在结算的攻击牌并构造消耗行为。
 ***************************************************************************/
CardInstance* OwnedInstance(BattleState& state, PlayerId owner,
                            CardInstanceId id) {
  const auto card =
      std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                   [id](const auto& item) { return item.id == id; });
  return card != state.cardInstances.end() && card->owner == owner ? &*card
                                                                   : nullptr;
}

/***************************************************************************
  函数名称：FirstStaticAttack
  功    能：取得首个静态攻击。
  输入参数：form：卡牌当前形态。
  返 回 值：首个静态攻击。
  说    明：用于战斗规则中的定位正在结算的攻击牌并构造消耗行为。
 ***************************************************************************/
int FirstStaticAttack(const CardForm& form) {
  for (const auto& spec : form.effects) {
    const auto* primitive = std::get_if<PrimitiveEffectSpec>(&spec);
    if (!primitive) continue;
    if (const auto* hit = std::get_if<DealDamageSpec>(&primitive->effect))
      return hit->amount;
    if (const auto* hit = std::get_if<RepeatedAttackSpec>(&primitive->effect))
      return hit->damage;
  }
  // 动态规则的威力不推算；只有动态攻击段的牌仍可以被消耗。
  return 0;
}

/***************************************************************************
  函数名称：Fault
  功    能：构造内部故障导致的中断结果。
  输入参数：无。
  返 回 值：状态为 Interrupted 的分派结果。
  说    明：调用方据此停止正常结算。
 ***************************************************************************/
constexpr ActionFault Fault() { return {ActionFaultCode::StateInvariant}; }

/***************************************************************************
  类型名称：ConsumeAfterHits
  功    能：封装消耗之后命中所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者。
 ***************************************************************************/
class ConsumeAfterHits final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ConsumeAfterHits
    功    能：初始化 ConsumeAfterHits 对象，接收施放者。
    输入参数：actor：发起效果的实体编号。
    返 回 值：无。
    说    明：由 ConsumeAfterHits 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit ConsumeAfterHits(EntityId actor) : actor_(actor) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进消耗之后命中的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、Owner。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    auto* owner = Owner(state, actor_);
    if (!owner || !state.content) return Fault();
    if (!owner->isAlive()) return StepCompleted{};
    auto* resolving = ResolvingAttackInstance(state, *owner);
    if (!resolving) return Fault();

    /***************************************************************************
      类型名称：Candidate
      功    能：保存候选相关的编号、伤害。
      说    明：包含 id、damage 字段。
     ***************************************************************************/
    struct Candidate {
      CardInstanceId id;
      int damage;
    };
    std::vector<Candidate> attacks;
    for (const auto id : owner->piles.hand) {
      const auto* instance = OwnedInstance(state, owner->player, id);
      if (!instance) return Fault();
      const auto* definition = state.content->findCard(instance->definition);
      if (!definition || (instance->upgraded && !definition->upgraded))
        return Fault();
      const auto& form =
          instance->upgraded ? *definition->upgraded : definition->base;
      if (form.cardClass == CardClass::Attack &&
          !CardPileSystem::IsDeckBound(state, *instance))
        attacks.push_back({id, FirstStaticAttack(form)});
    }
    if (attacks.empty()) return StepCompleted{};

    auto random = owner->effectRandom;
    const auto& chosen =
        attacks[card_detail::RandomIndex(random, attacks.size())];
    if (chosen.damage < 0 || resolving->attackGrowth < 0 ||
        resolving->attackGrowth >
            std::numeric_limits<int>::max() - chosen.damage ||
        CardPileSystem::Move(state, owner->player, chosen.id, CardZone::Hand,
                             CardZone::Exhaust) != CardMoveResult::Moved)
      return Fault();
    resolving->attackGrowth += chosen.damage;
    owner->effectRandom = std::move(random);
    OnCardExhausted(context, actor_, chosen.id);
    return StepCompleted{};
  }

 private:
  EntityId actor_;
};

/***************************************************************************
  类型名称：ConsumeAttack
  功    能：封装消耗攻击所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存施放者、伤害。
 ***************************************************************************/
class ConsumeAttack final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ConsumeAttack
    功    能：初始化 ConsumeAttack 对象，接收施放者、目标、伤害。
    输入参数：actor：发起效果的实体编号；target：实体编号；damage：本次伤害。
    返 回 值：无。
    说    明：由 ConsumeAttack 提供，使用当前实例的状态。
   ***************************************************************************/
  ConsumeAttack(EntityId actor, EntityId target, int damage)
      : actor_(actor), target_(target), damage_(damage) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进消耗攻击的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.state、BattleLifecycle::IsClosed、Owner。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    auto& state = context.state();
    if (BattleLifecycle::IsClosed(state)) return StepCancelChain{};
    const auto* owner = Owner(state, actor_);
    if (!owner || !state.findEnemy(target_)) return Fault();
    if (!owner->isAlive()) return StepCompleted{};
    const auto* card = ResolvingAttackInstance(state, *owner);
    if (!card || damage_ < 0 || card->attackGrowth < 0 ||
        card->attackGrowth > std::numeric_limits<int>::max() - damage_)
      return Fault();
    const int damage = damage_ + card->attackGrowth;
    // 两段锁定同一实例基础值，但每段重新结算属性、格挡、死亡及其派生效果。
    const PrimitiveEffectSpec twoHits{
        TargetBinding::CommandTargets,
        RepeatedAttackSpec{RepeatSource::Fixed, damage, 2, {}, {}}};
    auto hits = MakeAdvancedAttack(actor_, {target_}, twoHits, true);
    if (!hits) return Fault();
    context.scheduleFollowUp(std::move(hits));
    context.scheduleFollowUp(std::make_unique<ConsumeAfterHits>(actor_));
    return StepCompleted{};
  }

 private:
  EntityId actor_, target_;
  int damage_;
};

}  // namespace

/***************************************************************************
  函数名称：ResolvingAttackInstance
  功    能：取得正在结算的攻击实例。
  输入参数：state：战斗状态，通过引用传入；owner：玩家状态。
  返 回 值：卡牌实例指针，未找到时返回 nullptr。
  说    明：处理过程中调用 OwnedInstance。
 ***************************************************************************/
CardInstance* ResolvingAttackInstance(BattleState& state,
                                      const PlayerState& owner) {
  if (owner.resolvingClass != CardClass::Attack || !owner.resolvingCard ||
      owner.piles.resolving.empty() ||
      owner.piles.resolving.back() != *owner.resolvingCard)
    return nullptr;
  return OwnedInstance(state, owner.player, *owner.resolvingCard);
}

/***************************************************************************
  函数名称：MakeConsumeAttack
  功    能：构造消耗攻击。
  输入参数：actor：发起效果的实体编号；target：实体编号；damage：本次伤害。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的定位正在结算的攻击牌并构造消耗行为。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeConsumeAttack(EntityId actor, EntityId target,
                                              int damage) {
  return std::make_unique<ConsumeAttack>(actor, target, damage);
}

}  // namespace cts::battle
