/***************************************************************************
  文件名称：HeroAttackRuntime.cpp
  功    能：定位正在结算的攻击牌并构造消耗行为。
  调用关系：AdvancedAttack 引用本文件的实现，
            主要使用 ActionContext、AdvancedAttack、BattleLifecycle 中的声明。
  说    明：只在攻击实例位于结算区栈顶时读取或累积该实例的增伤。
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
  功    能：按行动者实体编号查找玩家。
  输入参数：state：战斗状态，通过引用传入；actor：发起效果的实体编号。
  返 回 值：玩家状态指针，未找到时返回 nullptr。
  说    明：返回值借用玩家容器，未命中时为空指针。
 ***************************************************************************/
PlayerState* Owner(BattleState& state, EntityId actor) {
  for (auto& player : state.players)
    if (player.entity == actor) return &player;
  return nullptr;
}

/***************************************************************************
  函数名称：OwnedInstance
  功    能：按实例编号查找指定玩家的牌。
  输入参数：state：战斗状态，通过引用传入；owner：玩家身份；id：卡牌实例编号。
  返 回 值：卡牌实例指针。
  说    明：先定位实例，再校验归属。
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
  功    能：读取牌面首个攻击效果的基础伤害。
  输入参数：form：卡牌当前形态。
  返 回 值：首个攻击的基础伤害，无匹配时为零。
  说    明：按效果顺序查找直接攻击或多段攻击，忽略其他规格。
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
  功    能：在攻击命中后消耗手牌。
  说    明：按选中牌的基础伤害增加当前实例的累计增伤。
 ***************************************************************************/
class ConsumeAfterHits final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ConsumeAfterHits
    功    能：保存待处理的攻击者。
    输入参数：actor：发起效果的实体编号。
    返 回 值：无。
    说    明：结算时读取当前手牌和正在执行的实例。
   ***************************************************************************/
  explicit ConsumeAfterHits(EntityId actor) : actor_(actor) {}

  /***************************************************************************
    函数名称：advance
    功    能：在命中后消耗一张攻击牌并累积伤害。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：随机选择手牌候选，成功移至消耗区后更新当前实例增伤和随机流。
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
      功    能：记录可消耗的攻击牌及其基础伤害。
      说    明：按实例编号区分同名牌，伤害取首个静态攻击效果。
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
  功    能：执行可累积伤害的攻击牌。
  说    明：命中后安排消耗其他攻击牌的行为。
 ***************************************************************************/
class ConsumeAttack final : public GameAction {
 public:
  /***************************************************************************
    函数名称：ConsumeAttack
    功    能：保存攻击者、目标和基础伤害。
    输入参数：actor：发起效果的实体编号；target：实体编号；damage：本次伤害。
    返 回 值：无。
    说    明：实例的累计增伤在实际执行时读取。
   ***************************************************************************/
  ConsumeAttack(EntityId actor, EntityId target, int damage)
      : actor_(actor), target_(target), damage_(damage) {}

  /***************************************************************************
    函数名称：advance
    功    能：执行带累计增伤的攻击。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：校验目标和结算实例，再按当前增伤构造命中行为。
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
  功    能：查找正在结算的攻击牌实例。
  输入参数：state：战斗状态，通过引用传入；owner：玩家状态。
  返 回 值：借用的实例指针，条件不符时返回 nullptr。
  说    明：须同时匹配出牌类别、当前编号和结算区栈顶。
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
  功    能：构造消耗攻击牌的行为。
  输入参数：actor：发起效果的实体编号；target：实体编号；damage：本次伤害。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：执行时读取当前攻击实例的累计增伤，并在命中后处理消耗。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeConsumeAttack(EntityId actor, EntityId target,
                                              int damage) {
  return std::make_unique<ConsumeAttack>(actor, target, damage);
}

}  // namespace cts::battle
