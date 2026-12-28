/***************************************************************************
  文件名称：DrawSystem.cpp
  功    能：实现管理洗牌随机流、抽牌和手牌溢出。
  调用关系：DrawCardsAction检查并移动堆顶牌；ReshuffleAction调用Reshuffle。
  说    明：每个玩家拥有自己的随机引擎；使用Fisher–Yates和拒绝采样避免取模偏差。
 ***************************************************************************/

#include "Battle/Systems/DrawSystem.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Battle/Systems/EnemyCards.h"
#include "Model/BattleState.h"
#include "Model/CardPiles.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：UniformIndex
  功    能：生成[0,count)内均匀分布的索引。
  输入参数：engine：本人的随机引擎；count：正整数上界。
  返 回 值：随机索引。
  说    明：mt19937_64输出覆盖64位范围；拒绝不足整倍数的一段后再取模。只用于count>=2。
 ***************************************************************************/
std::size_t UniformIndex(std::mt19937_64& engine, std::size_t count) {
  const auto bound = static_cast<std::uint64_t>(count);
  // 无符号减法按 2^64 取模，因此 threshold 等于 2^64 % bound。
  const std::uint64_t threshold = (std::uint64_t{0} - bound) % bound;
  std::uint64_t value;
  do {
    value = engine();
  } while (value < threshold);
  return static_cast<std::size_t>(value % bound);
}

/***************************************************************************
  函数名称：Shuffle
  功    能：原地随机排列一个牌堆。
  输入参数：cards：待洗牌堆；engine：该玩家独占的随机引擎。
  返 回 值：无。
  说    明：从最后位置向前选择交换对象；0或1张牌不消耗随机数。
 ***************************************************************************/
void Shuffle(std::vector<CardInstanceId>& cards, std::mt19937_64& engine) {
  for (std::size_t i = cards.size(); i > 1; --i) {
    const std::size_t j = UniformIndex(engine, i);
    std::swap(cards[i - 1], cards[j]);
  }
}

/***************************************************************************
  函数名称：ValidPile
  功    能：检查待洗牌的每张实例及其唯一归属。
  输入参数：state：全部战斗数据；player：归属玩家；pile：参与洗牌的牌堆。
  返 回 值：全部实例有效且各出现一次时为true。
  说    明：小牌组使用线性遍历，覆盖本区及跨席位重复；检查期间不修改任何数据。
 ***************************************************************************/
bool ValidPile(const BattleState& state, const PlayerState& player,
               const std::vector<CardInstanceId>& pile) {
  for (const auto id : pile) {
    std::size_t instances = 0;
    for (const auto& card : state.cardInstances) {
      if (card.id == id) {
        if (card.owner != player.player) {
          return false;
        }
        ++instances;
      }
    }
    if (instances != 1) {
      return false;
    }

    std::size_t memberships = 0;
    for (const auto& seat : state.players) {
      const auto& piles = seat.piles;
      for (const auto* zone : {&piles.draw, &piles.hand, &piles.resolving,
                               &piles.discard, &piles.exhaust}) {
        memberships += static_cast<std::size_t>(
            std::count(zone->begin(), zone->end(), id));
      }
    }
    if (memberships != 1) {
      return false;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：Refill
  功    能：补充战斗状态。
  输入参数：state：战斗状态，通过引用传入；owner：玩家状态，通过引用传入。
  返 回 值：无。
  说    明：处理过程中调用 Shuffle、state.events.Record。
 ***************************************************************************/
void Refill(BattleState& state, PlayerState& owner) {
  auto& draw = owner.piles.draw;
  auto& discard = owner.piles.discard;
  // 事件只统计从弃牌堆移入的牌，排除原抽牌堆和副本。
  const auto moved = static_cast<std::uint32_t>(discard.size());
  if (draw.empty()) {
    draw.swap(discard);
  } else {
    draw.insert(draw.end(), discard.begin(), discard.end());
    discard.clear();
  }
  Shuffle(draw, owner.shuffleRandom);
  state.events.Record(PileReshuffledEvent{owner.player, moved});
}

/***************************************************************************
  函数名称：RefillWithShatter
  功    能：取得补充带有碎裂。
  输入参数：state：战斗状态，通过引用传入；owner：玩家状态，通过引用传入。
  返 回 值：洗牌结果。
  说    明：处理过程中调用 staged.findPlayer、Refill、EnemyCards::CardPileShuffled。
 ***************************************************************************/
ShuffleResult RefillWithShatter(BattleState& state, PlayerState& owner) {
  // 暂存整个反应及其随机数和事件。容量不足或状态无效时取消整次洗牌，避免部分提交。
  BattleState staged = state;
  auto& player = *staged.findPlayer(owner.player);
  Refill(staged, player);
  if (!EnemyCards::CardPileShuffled(staged, player))
    return ShuffleResult::Fault;
  owner.piles.draw.swap(player.piles.draw);
  owner.piles.discard.clear();
  owner.shuffleRandom = player.shuffleRandom;
  owner.effectRandom = player.effectRandom;
  state.cardInstances.swap(staged.cardInstances);
  state.nextCardInstanceId = staged.nextCardInstanceId;
  for (std::size_t i = 0; i < state.enemies.size(); ++i) {
    state.enemies[i].statuses.swap(staged.enemies[i].statuses);
  }
  state.events = std::move(staged.events);
  return ShuffleResult::Shuffled;
}

}  // namespace

/***************************************************************************
  函数名称：DrawSystem::SeedShuffleRandom
  功    能：派生每个玩家的独立洗牌流。
  输入参数：player：原始状态；battle_seed：64位种子；seat：固定席位。
  返 回 值：无。
  说    明：seed_seq混合种子的高低32位、席位及洗牌领域标签。
 ***************************************************************************/
void DrawSystem::SeedShuffleRandom(PlayerState& player,
                                   std::uint64_t battle_seed,
                                   std::uint32_t seat) {
  std::seed_seq seed{static_cast<std::uint32_t>(battle_seed),
                     static_cast<std::uint32_t>(battle_seed >> 32), seat,
                     std::uint32_t{0x44524157}};
  player.shuffleRandom.seed(seed);
  std::seed_seq effect_seed{static_cast<std::uint32_t>(battle_seed),
                            static_cast<std::uint32_t>(battle_seed >> 32), seat,
                            std::uint32_t{0x45464658}};
  player.effectRandom.seed(effect_seed);
}

/***************************************************************************
  函数名称：DrawSystem::Inspect
  功    能：查看本次抽牌的下一步。
  输入参数：state：战斗状态；player：玩家身份；remaining：剩余请求；
            allow_overflow：可溢出的额外抽牌。
  返 回 值：下一步决策。
  说    明：零请求和终局最先退出；未知玩家或非法超限手牌为内部故障。
 ***************************************************************************/
DrawStep DrawSystem::Inspect(const BattleState& state, PlayerId player,
                             std::uint32_t remaining, bool allow_overflow) {
  if (remaining == 0 || BattleLifecycle::IsClosed(state)) {
    return DrawStep::Stop;
  }
  const auto* owner = state.findPlayer(player);
  if (!owner) {
    return DrawStep::Fault;
  }
  if (!owner->isAlive()) {
    return DrawStep::Stop;
  }
  const auto& piles = owner->piles;
  if (piles.hand.size() > CardPiles::kMaxHandSize) {
    return DrawStep::Fault;
  }
  if (piles.hand.size() == CardPiles::kMaxHandSize) {
    // 溢出时可以消耗现有堆顶牌，但不补充抽牌堆。
    return allow_overflow && state.phase == BattlePhase::PlayerAction &&
                   !piles.draw.empty()
               ? DrawStep::DiscardOverflow
               : DrawStep::Stop;
  }
  if (!piles.draw.empty()) {
    return DrawStep::DrawOne;
  }
  return piles.discard.empty() ? DrawStep::Stop : DrawStep::Reshuffle;
}

/***************************************************************************
  函数名称：DrawSystem::DrawOne
  功    能：移动当前抽牌堆末端的实例。
  输入参数：state：战斗状态，通过引用传入；player：玩家身份。
  返 回 值：实际移入手牌则为true。
  说    明：Move统一检查实例存在、归属及唯一性；失败不扣减请求。
 ***************************************************************************/
bool DrawSystem::DrawOne(BattleState& state, PlayerId player) {
  if (Inspect(state, player, 1) != DrawStep::DrawOne) {
    return false;
  }
  const auto id = state.findPlayer(player)->piles.draw.back();
  return CardPileSystem::Move(state, player, id, CardZone::Draw,
                              CardZone::Hand) == CardMoveResult::Moved;
}

/***************************************************************************
  函数名称：DrawSystem::DiscardOverflow
  功    能：弃牌溢出。
  输入参数：state：战斗状态，通过引用传入；player：玩家身份。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 Inspect、state.findPlayer、CardPileSystem::Move。
 ***************************************************************************/
bool DrawSystem::DiscardOverflow(BattleState& state, PlayerId player) {
  if (Inspect(state, player, 1, true) != DrawStep::DiscardOverflow) {
    return false;
  }
  const auto id = state.findPlayer(player)->piles.draw.back();
  return CardPileSystem::Move(state, player, id, CardZone::Draw,
                              CardZone::Discard) == CardMoveResult::Moved;
}

/***************************************************************************
  函数名称：DrawSystem::Reshuffle
  功    能：洗入弃牌堆且只更新本人的随机状态。
  输入参数：state：战斗状态，通过引用传入；player：玩家身份；moved：移动。
  返 回 值：实际洗牌、正常跳过或内部故障。
  说    明：所有来源验证通过才交换容器；空抽牌堆与非空弃牌堆是必要前置条件。
 ***************************************************************************/
ShuffleResult DrawSystem::Reshuffle(BattleState& state, PlayerId player,
                                    std::vector<CardInstanceId>* moved) {
  const auto step = Inspect(state, player, 1);
  if (step == DrawStep::Stop) {
    return ShuffleResult::Skipped;
  }
  if (step != DrawStep::Reshuffle) {
    return ShuffleResult::Fault;
  }
  return ShuffleDiscard(state, player, moved);
}

/***************************************************************************
  函数名称：DrawSystem::ShuffleDiscard
  功    能：计算洗牌结果中的洗牌弃牌。
  输入参数：state：战斗状态，通过引用传入；player：玩家身份；moved：移动。
  返 回 值：洗牌结果。
  说    明：处理过程中调用 BattleLifecycle::IsClosed、state.findPlayer、owner->isAlive。
 ***************************************************************************/
ShuffleResult DrawSystem::ShuffleDiscard(BattleState& state, PlayerId player,
                                         std::vector<CardInstanceId>* moved) {
  if (BattleLifecycle::IsClosed(state)) return ShuffleResult::Skipped;
  auto* owner = state.findPlayer(player);
  if (!owner) return ShuffleResult::Fault;
  const auto& draw = owner->piles.draw;
  const auto& discard = owner->piles.discard;
  if (!owner->isAlive() || discard.empty()) return ShuffleResult::Skipped;
  auto original = moved ? discard : std::vector<CardInstanceId>{};
  if (EnemyCards::HasShatter(state)) {
    const auto result = RefillWithShatter(state, *owner);
    if (result == ShuffleResult::Shuffled && moved)
      *moved = std::move(original);
    return result;
  }
  if (!ValidPile(state, *owner, draw) || !ValidPile(state, *owner, discard)) {
    return ShuffleResult::Fault;
  }
  Refill(state, *owner);
  if (moved) *moved = std::move(original);
  return ShuffleResult::Shuffled;
}

/***************************************************************************
  函数名称：DrawSystem::ShuffleInitialDeck
  功    能：复用同一确定性洗牌算法排列初始抽牌堆。
  输入参数：player：已播种且已建堆的玩家。
  返 回 值：无。
  说    明：不通过普通抽牌需求触发，不改变其他牌区。
 ***************************************************************************/
void DrawSystem::ShuffleInitialDeck(PlayerState& player) {
  Shuffle(player.piles.draw, player.shuffleRandom);
}

}  // namespace cts::battle
