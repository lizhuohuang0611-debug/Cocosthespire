/***************************************************************************
  文件名称：EnemyCards.cpp
  功    能：处理敌方机制引起的卡牌感染和洗牌反应。
  调用关系：PlayCardAction、DrawSystem、TurnManager 引用本文件的实现，
            主要使用 ActionContext、DamageAction、BattleLifecycle 中的声明。
  说    明：感染在离手前记录相邻实例，碎裂反应在洗牌时处理。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：Shatters
  功    能：判断敌人能否触发碎裂反应。
  输入参数：enemy：敌人状态。
  返 回 值：存活且机制为碎裂时为 true。
  说    明：已死亡的碎裂敌人不参与洗牌反应。
 ***************************************************************************/
bool Shatters(const EnemyState& enemy) {
  return enemy.isAlive() && enemy.monster == MonsterMechanic::Shatter;
}

// 哈希查找只用于校验，快照保留实际手牌和牌堆顺序。
/***************************************************************************
  函数名称：CopySnapshot
  功    能：复制指定玩家的牌区快照。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入。
  返 回 值：快照复制成功时为 true，容量或实例校验失败时为 false。
  说    明：校验容量和归属，再为手牌、抽牌堆和弃牌堆中的实例生成副本。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：FindCard
  功    能：按所有者和编号查找实例。
  输入参数：state：状态的当前状态，通过引用传入；owner：玩家身份；id：卡牌实例编号。
  返 回 值：自动。
  说    明：归属不符或编号重复时返回空指针。
 ***************************************************************************/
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

/***************************************************************************
  类型名称：InfectHandAction
  功    能：处理常规抽牌后的感染。
  说    明：仅在存在对应存活敌人时选择手牌。
 ***************************************************************************/
class InfectHandAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：InfectHandAction
    功    能：保存待处理的席位。
    输入参数：player：玩家身份。
    返 回 值：无。
    说    明：执行时从该席位的当前手牌取候选。
   ***************************************************************************/
  explicit InfectHandAction(PlayerId player) : player_(player) {}

  /***************************************************************************
    函数名称：advance
    功    能：为玩家手牌添加感染。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：优先选择未感染的牌，最多选两张，全部校验后增加感染层数。
   ***************************************************************************/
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

/***************************************************************************
  类型名称：InfectionPlayAction
  功    能：处理感染牌出牌时的传播。
  说    明：使用离手前记录的相邻实例定位目标。
 ***************************************************************************/
class InfectionPlayAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：InfectionPlayAction
    功    能：保存感染记录和持有者。
    输入参数：player：玩家身份；infection：感染效果。
    返 回 值：无。
    说    明：出牌后根据原层数和相邻实例结算。
   ***************************************************************************/
  InfectionPlayAction(PlayerId player, HandInfection infection)
      : player_(player), infection_(infection) {}

  /***************************************************************************
    函数名称：advance
    功    能：处理感染牌打出后的传播与伤害。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；input：首次执行标记、选择结果或跳过标记。
    返 回 值：完成、取消或故障。
    说    明：以离手前记录的相邻实例为目标，校验后增加感染并结算伤害。
   ***************************************************************************/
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

/***************************************************************************
  函数名称：HasShatter
  功    能：判断场上是否有存活的碎裂敌人。
  输入参数：state：战斗状态。
  返 回 值：至少有一名时为 true。
  说    明：据此选择是否需要在临时状态中处理洗牌。
 ***************************************************************************/
bool HasShatter(const BattleState& state) {
  return std::any_of(state.enemies.begin(), state.enemies.end(), Shatters);
}

/***************************************************************************
  函数名称：CardPileShuffled
  功    能：处理洗牌后的碎裂反应。
  输入参数：staged：暂存的结算数据；player：玩家状态，通过引用传入。
  返 回 值：状态施加及复制均成功时为 true，否则为 false。
  说    明：先为存活的碎裂敌人施加状态，再复制指定玩家的牌区快照。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：AfterNormalDraw
  功    能：构造常规抽牌后的感染行为。
  输入参数：player：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：执行时按玩家手牌和敌人存活情况筛选目标。
 ***************************************************************************/
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player) {
  return std::make_unique<InfectHandAction>(player);
}

/***************************************************************************
  函数名称：CaptureInfection
  功    能：记录离手前的感染层数和相邻实例。
  输入参数：state：战斗状态；player：玩家状态；handIndex：手牌索引。
  返 回 值：感染记录，未感染时层数为零，索引或实例非法时为负。
  说    明：使用原手牌位置定位相邻牌，离手后牌区顺序可能改变。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：ScheduleInfection
  功    能：登记感染牌的出牌反应。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；player：玩家身份；infection：感染效果。
  返 回 值：无。
  说    明：层数为零时跳过，其他情况交由行为校验并结算。
 ***************************************************************************/
void ScheduleInfection(ActionContext& context, PlayerId player,
                       HandInfection infection) {
  if (infection.layers != 0)
    context.scheduleFollowUp(
        std::make_unique<InfectionPlayAction>(player, infection));
}

}  // namespace cts::battle::EnemyCards
