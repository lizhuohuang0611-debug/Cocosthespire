/***************************************************************************
  文件名称：ChoiceSystem.cpp
  功    能：实现确定性候选生成、一次性回应校验与选牌移动。
  调用关系：ChoiceSession 与未来 RequestChoiceAction、MoveChosenCardsAction。
  说    明：拒绝不改变状态；本模块不负责调度或发布事件。
 ***************************************************************************/
#include "Battle/Systems/ChoiceSystem.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <utility>

#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：Contains
  功    能：检查值是否存在于候选集合。
  输入参数：options：候选列表；value：强类型 ID。
  返 回 值：存在则 true。
  说    明：variant 比较同时检查 ID 类型和值。
 ***************************************************************************/
bool Contains(const std::vector<ChoiceOption>& options,
              const ChoiceOption& value) {
  return std::find(options.begin(), options.end(), value) != options.end();
}

/***************************************************************************
  函数名称：ValidRule
  功    能：检查支持的选择域和数量约束。
  输入参数：rule：目标约束。
  返 回 值：结构合法则 true。
  说    明：None 仅允许 0/0；Self 最多选择一个；其余遵循 min <= max。
 ***************************************************************************/
bool ValidRule(const TargetRule& rule) {
  if (rule.minCount > rule.maxCount) {
    return false;
  }
  switch (rule.domain) {
    case TargetDomain::None:
      return rule.maxCount == 0;
    case TargetDomain::Self:
      return rule.maxCount <= 1;
    case TargetDomain::LivingPlayers:
    case TargetDomain::LivingEnemies:
    case TargetDomain::OwnHand:
    case TargetDomain::OwnDiscard:
    case TargetDomain::OwnExhaust:
    case TargetDomain::OwnDraw:
    case TargetDomain::OtherLivingPlayers:
      return true;
  }
  return false;
}

/***************************************************************************
  函数名称：ValidHandCard
  功    能：确认实例唯一、属于指定玩家且只在其手牌中出现。
  输入参数：state：战斗；owner：席位；id：实际卡牌实例 ID。
  返 回 值：所有身份和归属约束满足则 true。
  说    明：跨玩家、跨牌区重复也属于内部数据错误。
 ***************************************************************************/
bool ValidHandCard(const BattleState& state, PlayerId owner,
                   CardInstanceId id, CardZone source) {
  std::size_t records = 0;
  for (const auto& card : state.cardInstances) {
    if (card.id == id) {
      if (card.owner != owner) {
        return false;
      }
      ++records;
    }
  }
  std::size_t memberships = 0;
  std::size_t own_hand = 0;
  for (const auto& player : state.players) {
    const auto& p = player.piles;
    for (const auto* zone : {&p.draw, &p.hand, &p.resolving, &p.discard,
                            &p.exhaust}) {
      memberships += static_cast<std::size_t>(
          std::count(zone->begin(), zone->end(), id));
    }
    if (player.player == owner) {
      const auto* selected = &p.hand;
      if (source == CardZone::Draw) selected = &p.draw;
      if (source == CardZone::Discard) selected = &p.discard;
      if (source == CardZone::Exhaust) selected = &p.exhaust;
      own_hand += static_cast<std::size_t>(std::count(selected->begin(), selected->end(), id));
    }
  }
  return records == 1 && memberships == 1 && own_hand == 1;
}

/***************************************************************************
  函数名称：Candidates
  功    能：根据最新状态生成有序候选，检测相关数据不变量。
  输入参数：state：真实状态；owner：归属；rule：已检查规则。
  返 回 值：候选列表；nullopt 表示内部数据损坏或未知归属。
  说    明：存活席位、敌人站位、本人手牌均保持原顺序。
 ***************************************************************************/
std::optional<std::vector<ChoiceOption>> Candidates(
    const BattleState& state, PlayerId owner, const TargetRule& rule) {
  const PlayerState* player = nullptr;
  std::vector<EntityId> entities;
  std::vector<PlayerId> seats;
  for (const auto& p : state.players) {
    if (std::find(seats.begin(), seats.end(), p.player) != seats.end()) {
      return std::nullopt;
    }
    seats.push_back(p.player);
    entities.push_back(p.entity);
    if (p.player == owner) {
      player = &p;
    }
  }
  for (const auto& e : state.enemies) {
    entities.push_back(e.entity);
  }
  std::sort(entities.begin(), entities.end());
  if (!player || std::adjacent_find(entities.begin(), entities.end()) !=
                     entities.end()) {
    return std::nullopt;
  }
  std::vector<ChoiceOption> options;
  if (!player->isAlive()) {
    return options;
  }
  switch (rule.domain) {
    case TargetDomain::None:
      break;
    case TargetDomain::Self:
      options.emplace_back(player->entity);
      break;
    case TargetDomain::LivingPlayers:
      for (const auto& p : state.players) {
        if (p.isAlive()) {
          options.emplace_back(p.entity);
        }
      }
      break;
    case TargetDomain::LivingEnemies:
      for (const auto& e : state.enemies) {
        if (e.isAlive()) {
          options.emplace_back(e.entity);
        }
      }
      break;
    case TargetDomain::OtherLivingPlayers:
      for (const auto& p : state.players) {
        if (p.isAlive() && p.player != owner) options.emplace_back(p.entity);
      }
      break;
    case TargetDomain::OwnHand:
    case TargetDomain::OwnDiscard:
    case TargetDomain::OwnExhaust:
    case TargetDomain::OwnDraw: {
      auto ids = player->piles.hand;
      if (rule.domain == TargetDomain::OwnDiscard) ids = player->piles.discard;
      if (rule.domain == TargetDomain::OwnExhaust) ids = player->piles.exhaust;
      if (rule.domain == TargetDomain::OwnDraw) {
        ids = player->piles.draw;
        // 搜寻不披露实际抽牌顺序；用稳定实例 ID 排列候选。
        std::sort(ids.begin(), ids.end());
      }
      for (const auto id : ids) {
        if (!ValidHandCard(state, owner, id, *ChoiceSourceZone(rule.domain))) return std::nullopt;
        options.emplace_back(id);
      }
      break;
    }
  }
  return options;
}

/***************************************************************************
  函数名称：Reject
  功    能：构造不携带合法选择的回应。
  输入参数：result：拒绝原因。
  返 回 值：ChoiceReply。
  说    明：不修改会话。
 ***************************************************************************/
ChoiceReply Reject(ChoiceReplyResult result) {
  return {result, std::nullopt};
}

}  // namespace

/***************************************************************************
  函数名称：ChoiceSession::Open
  功    能：建立一次合法选择请求。
  输入参数：state、owner、rule。
  返 回 值：请求状态。
  说    明：空结果和不足候选不消耗编号；不自动替玩家选择。
 ***************************************************************************/
ChoiceOpenResult ChoiceSession::Open(const BattleState& state, PlayerId owner,
                                     const TargetRule& rule) {
  if (aborted_ || BattleLifecycle::IsClosed(state)) {
    return ChoiceOpenResult::Closed;
  }
  if (state.stamp.battle != battle_) {
    return ChoiceOpenResult::InternalFault;
  }
  if (pending_) {
    return ChoiceOpenResult::Busy;
  }
  if (!ValidRule(rule)) {
    return ChoiceOpenResult::InvalidRule;
  }
  auto options = Candidates(state, owner, rule);
  if (!options) {
    return ChoiceOpenResult::InternalFault;
  }
  const auto* player = state.findPlayer(owner);
  if (!player || !player->isAlive() || options->size() < rule.minCount) {
    return ChoiceOpenResult::Unavailable;
  }
  if (rule.maxCount == 0 || options->empty()) {
    return ChoiceOpenResult::Empty;
  }
  if (last_request_ == std::numeric_limits<std::uint64_t>::max()) {
    return ChoiceOpenResult::InternalFault;
  }
  const auto next = last_request_ + 1;
  pending_.emplace(PendingChoice{battle_, ChoiceRequestId{next}, owner,
                                 rule, std::move(*options)});
  last_request_ = next;
  return ChoiceOpenResult::Opened;
}

/***************************************************************************
  函数名称：ChoiceSession::Submit
  功    能：验证身份、请求、数量、重复值和候选有效性。
  输入参数：state、battle、request、owner、values。
  返 回 值：合法值副本或明确拒绝原因。
  说    明：只有最后一步成功才清空 pending；错误回应可重试。
 ***************************************************************************/
ChoiceReply ChoiceSession::Submit(const BattleState& state, BattleId battle,
                                  ChoiceRequestId request, PlayerId owner,
                                  const std::vector<ChoiceOption>& values) {
  if (aborted_ || BattleLifecycle::IsClosed(state)) {
    return Reject(ChoiceReplyResult::Closed);
  }
  if (battle != battle_ || state.stamp.battle != battle_) {
    return Reject(ChoiceReplyResult::WrongBattle);
  }
  if (!pending_) {
    return Reject(ChoiceReplyResult::NoPending);
  }
  if (request != pending_->request) {
    return Reject(ChoiceReplyResult::WrongRequest);
  }
  if (owner != pending_->owner) {
    return Reject(ChoiceReplyResult::WrongOwner);
  }
  const auto& rule = pending_->rule;
  if (values.size() < rule.minCount || values.size() > rule.maxCount) {
    return Reject(ChoiceReplyResult::InvalidCount);
  }
  std::vector<ChoiceOption> seen;
  for (const auto& value : values) {
    if (Contains(seen, value)) {
      return Reject(ChoiceReplyResult::DuplicateOption);
    }
    if (!Contains(pending_->options, value)) {
      return Reject(ChoiceReplyResult::InvalidOption);
    }
    seen.push_back(value);
  }
  const auto live = Candidates(state, owner, rule);
  if (!live) {
    return Reject(ChoiceReplyResult::InternalFault);
  }
  // 等待期间应无普通状态变更；若发生意外变化，不默默重发不同候选。
  if (!state.findPlayer(owner)->isAlive() || *live != pending_->options) {
    return Reject(ChoiceReplyResult::StaleOptions);
  }
  ChoiceReply reply{ChoiceReplyResult::Accepted,
                    ChoiceSelection{battle_, request, owner, rule, values}};
  pending_.reset();
  return reply;
}

/***************************************************************************
  函数名称：ChoiceSession::Abort
  功    能：关闭会话并清除未消费请求。
  输入参数：无。
  返 回 值：无。
  说    明：原请求不能恢复，后续 Open 也拒绝。
 ***************************************************************************/
void ChoiceSession::Abort() noexcept {
  pending_.reset();
  aborted_ = true;
}

/***************************************************************************
  函数名称：MoveSelectedHandCards
  功    能：检查已选手牌，借助 CardPileSystem 准备整批移动。
  输入参数：state、selection、destination。
  返 回 值：移动或拒绝/故障。
  说    明：先在战斗副本调用既有 Move；只提交本玩家牌区，保留其他字段。
 ***************************************************************************/
ChoiceMoveResult MoveSelectedHandCards(BattleState& state,
                                      const ChoiceSelection& selection,
                                      CardZone destination) {
  if (BattleLifecycle::IsClosed(state)) {
    return ChoiceMoveResult::Closed;
  }
  if (selection.battle != state.stamp.battle ||
      selection.request == ChoiceRequestId{} ||
      !IsCardChoiceDomain(selection.rule.domain) ||
      !ValidRule(selection.rule) ||
      selection.values.size() < selection.rule.minCount ||
      selection.values.size() > selection.rule.maxCount ||
      (destination != CardZone::Discard && destination != CardZone::Exhaust &&
       destination != CardZone::Draw && destination != CardZone::Hand) ||
      ChoiceSourceZone(selection.rule.domain) == destination) {
    return ChoiceMoveResult::InvalidSelection;
  }
  auto* player = state.findPlayer(selection.owner);
  if (!player || !player->isAlive()) {
    return ChoiceMoveResult::InvalidSelection;
  }
  const auto candidates = Candidates(state, selection.owner, selection.rule);
  if (!candidates) {
    return ChoiceMoveResult::InternalFault;
  }
  std::vector<ChoiceOption> seen;
  for (const auto& value : selection.values) {
    if (!std::holds_alternative<CardInstanceId>(value) ||
        Contains(seen, value) || !Contains(*candidates, value)) {
      return ChoiceMoveResult::InvalidSelection;
    }
    seen.push_back(value);
  }
  if (seen.empty()) {
    return ChoiceMoveResult::Moved;
  }
  // Draw 的末端为堆顶：按提交顺序放置，最后一张成为新堆顶，不洗牌。
  // 当前 Core 状态是值模型。复制后调用已有受检移动，避免后项失败
  // 留下半批结果；成功后提交牌区与事件缓冲，不复制其他玩家或随机数状态。
  BattleState staged = state;
  for (const auto& value : seen) {
    if (CardPileSystem::Move(staged, selection.owner,
                             std::get<CardInstanceId>(value), *ChoiceSourceZone(selection.rule.domain),
                             destination, false) != CardMoveResult::Moved) {
      return ChoiceMoveResult::InternalFault;
    }
  }
  auto* staged_player = staged.findPlayer(selection.owner);
  if (!staged_player) {
    return ChoiceMoveResult::InternalFault;
  }
  using std::swap;
  swap(player->piles, staged_player->piles);
  swap(player->roundHistory, staged_player->roundHistory);
  swap(player->battleHistory, staged_player->battleHistory);
  // 仅在整批移牌验证成功后提交同一批值事件；原待发事件也随副本保留。
  swap(state.events, staged.events);
  return ChoiceMoveResult::Moved;
}

}  // namespace cts::battle
