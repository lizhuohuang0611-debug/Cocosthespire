/***************************************************************************
  文件名称：CardPileSystem.cpp
  功    能：检查并执行实例在牌区之间的移动。
  调用关系：PlayCardAction、CardCostSystem、CardTriggers 引用本文件的实现，
            主要使用 BattleState、CardPiles 中的声明。
  说    明：所有检查在写入前完成；先追加目标再删除来源，防止分配失败丢牌。
 ***************************************************************************/

#include "Battle/Systems/CardPileSystem.h"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "Model/BattleState.h"
#include "Model/CardPiles.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：Zone
  功    能：将牌区枚举映射为实际vector。
  输入参数：piles：玩家牌区；zone：指定牌区。
  返 回 值：容器地址；非法枚举返回nullptr。
  说    明：返回的是原容器，而不是复制品，仅用于当前移牌调用。
 ***************************************************************************/
std::vector<CardInstanceId> *Zone(CardPiles &piles, CardZone zone) {
  switch (zone) {
    case CardZone::Draw:
      return &piles.draw;
    case CardZone::Hand:
      return &piles.hand;
    case CardZone::Resolving:
      return &piles.resolving;
    case CardZone::Discard:
      return &piles.discard;
    case CardZone::Exhaust:
      return &piles.exhaust;
  }
  return nullptr;
}

/***************************************************************************
  函数名称：CountMembership
  功    能：统计一张牌在所有玩家五个牌区出现的次数。
  输入参数：state：只读战斗；card：实例ID。
  返 回 值：出现次数。
  说    明：检查跨玩家重复及同区重复；小规模原型使用线性遍历。
 ***************************************************************************/
std::size_t CountMembership(const BattleState &state, CardInstanceId card) {
  std::size_t count = 0;
  for (const auto &player : state.players) {
    const auto &piles = player.piles;
    for (const auto *zone : {&piles.draw, &piles.hand, &piles.resolving,
                             &piles.discard, &piles.exhaust}) {
      count += static_cast<std::size_t>(
          std::count(zone->begin(), zone->end(), card));
    }
  }
  return count;
}

}  // namespace

/***************************************************************************
  函数名称：CardPileSystem::IsDeckBound
  功    能：判断实例是否受牌组绑定限制。
  输入参数：state：战斗状态；card：卡牌实例。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：查找可信定义并核对绑定标记，缺失定义时返回 false。
 ***************************************************************************/
bool CardPileSystem::IsDeckBound(const BattleState &state,
                                 const CardInstance &card) {
  const auto *definition =
      state.content ? state.content->findCard(card.definition) : nullptr;
  return definition && definition->id == card.definition &&
         (definition->base.deckBound ||
          (card.upgraded && definition->upgraded &&
           definition->upgraded->deckBound));
}

/***************************************************************************
  函数名称：CardPileSystem::Move
  功    能：检查实例归属及牌区，再执行移动。
  输入参数：state：原始状态；owner：玩家身份；card：卡牌实例编号；from：起始位置；to：目标位置；
            draw_event：是否记录抽牌事件。
  返 回 值：Moved或明确的错误值。
  说    明：先检查所有条件；移动时不销毁或复制CardInstance。
 ***************************************************************************/
CardMoveResult CardPileSystem::Move(BattleState &state, PlayerId owner,
                                    CardInstanceId card, CardZone from,
                                    CardZone to, bool draw_event) {
  auto *player = state.findPlayer(owner);
  if (!player) {
    return CardMoveResult::UnknownPlayer;
  }
  auto *source = Zone(player->piles, from);
  auto *destination = Zone(player->piles, to);
  if (!source || !destination || source == destination) {
    return CardMoveResult::InvalidZone;
  }

  // 先查实例表，确认真实存在且唯一，再验证归属。
  CardInstance *instance = nullptr;
  for (auto &candidate : state.cardInstances) {
    if (candidate.id == card) {
      if (instance) {
        return CardMoveResult::DuplicateMembership;
      }
      instance = &candidate;
    }
  }
  if (!instance) {
    return CardMoveResult::UnknownCard;
  }
  if (instance->owner != owner) {
    return CardMoveResult::WrongOwner;
  }
  const auto count = CountMembership(state, card);
  if (count > 1) {
    return CardMoveResult::DuplicateMembership;
  }
  const auto position = std::find(source->begin(), source->end(), card);
  if (position == source->end()) {
    return CardMoveResult::NotInSource;
  }
  if (to == CardZone::Exhaust && IsDeckBound(state, *instance)) {
    return CardMoveResult::CannotExhaust;
  }
  if (to == CardZone::Hand && destination->size() >= CardPiles::kMaxHandSize) {
    return CardMoveResult::HandFull;
  }

  // 两个 vector 是不同的对象；目标扩容不会使源区迭代器失效。
  // 若 push_back 分配失败，来源仍未改变。实例 ID 的删除不抛异常。
  destination->push_back(card);
  source->erase(position);
  if (from == CardZone::Hand) instance->infection = 0;
  // 普通或胜利收尾离开 Resolving 后，本次选择和位置不得流入下一张牌。
  if (from == CardZone::Resolving && player->resolvingCard == card) {
    player->resolvingHandIndex.reset();
    player->lastSelection.reset();
  }
  // 普通出牌归弃牌堆不算弃置；消耗出牌仍是实际消耗。
  if (from == CardZone::Hand && to == CardZone::Discard) {
    ++player->roundHistory.cardsDiscarded;
    ++player->battleHistory.cardsDiscarded;
  }
  if (to == CardZone::Exhaust) {
    ++player->roundHistory.cardsExhausted;
    ++player->battleHistory.cardsExhausted;
  }
  state.events.RecordCardMove(state, owner, card, from, to, draw_event);
  return CardMoveResult::Moved;
}

}  // namespace cts::battle
