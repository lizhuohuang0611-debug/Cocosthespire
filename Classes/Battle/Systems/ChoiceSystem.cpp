/***************************************************************************
  文件名称：ChoiceSystem.cpp
  功    能：实现建立选择请求，检查答复并移动所选卡牌。
  调用关系：ActionTypes、EventRelicRuntime、BattleEventTests 引用本文件的实现，
            主要使用 BattleLifecycle、CardPileSystem、BattleState 中的声明。
  说    明：拒绝不改变状态；本模块不负责调度或发布事件。
 ***************************************************************************/
#include "Battle/Systems/ChoiceSystem.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <unordered_map>
#include <utility>

#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardPileSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {

/***************************************************************************
  函数名称：Contains
  功    能：检查值是否存在于候选集合。
  输入参数：options：候选列表；value：强类型ID。
  返 回 值：存在则true。
  说    明：variant比较同时检查ID类型和值。
 ***************************************************************************/
bool Contains(const std::vector<ChoiceOption>& options,
              const ChoiceOption& value) {
  return std::find(options.begin(), options.end(), value) != options.end();
}

/***************************************************************************
  函数名称：ValidRule
  功    能：检查支持的选择域和数量约束。
  输入参数：rule：目标约束。
  返 回 值：结构合法则true。
  说    明：None仅允许0/0；Self最多选择一个；其余遵循min<=max。
 ***************************************************************************/
bool ValidRule(const TargetRule& rule) {
  if (rule.minCount > rule.maxCount) {
    return false;
  }
  switch (rule.domain) {
    case TargetDomain::GeneratedCards:
      return rule.minCount == 1 && rule.maxCount == 1;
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

}  // namespace

/***************************************************************************
  函数名称：ChoiceSourceCard
  功    能：取得选择来源牌。
  输入参数：state：战斗状态；owner：玩家身份；id：卡牌实例编号；source：牌区。
  返 回 值：卡牌实例指针，未找到时返回 nullptr。
  说    明：处理过程中调用 zone->begin、zone->end。
 ***************************************************************************/
const CardInstance* ChoiceSourceCard(const BattleState& state, PlayerId owner,
                                     CardInstanceId id, CardZone source) {
  const CardInstance* found = nullptr;
  for (const auto& card : state.cardInstances) {
    if (card.id != id) continue;
    if (found || card.owner != owner) return nullptr;
    found = &card;
  }
  std::size_t memberships = 0;
  for (const auto& player : state.players) {
    const auto& p = player.piles;
    for (const auto* zone :
         {&p.draw, &p.hand, &p.resolving, &p.discard, &p.exhaust}) {
      const auto count = std::count(zone->begin(), zone->end(), id);
      if (!count) continue;
      if (player.player != owner ||
          !((source == CardZone::Draw && zone == &p.draw) ||
            (source == CardZone::Hand && zone == &p.hand) ||
            (source == CardZone::Discard && zone == &p.discard) ||
            (source == CardZone::Exhaust && zone == &p.exhaust)))
        return nullptr;
      memberships += static_cast<std::size_t>(count);
    }
  }
  return memberships == 1 ? found : nullptr;
}

namespace {

/***************************************************************************
  函数名称：Candidates
  功    能：筛选当前条件下可用的候选项。
  输入参数：state：真实状态；owner：玩家身份；rule：已检查规则；
            allowed_definitions：允许出现的卡牌定义集合，默认为 std::nullopt；
            allowed_instances：允许选择的实例集合，默认为 std::nullopt；
            exclude_deck_bound：是否排除绑定永久牌组的牌，默认为 false。
  返 回 值：候选列表；nullopt表示内部数据损坏或未知归属。
  说    明：存活席位、敌人站位、本人手牌均保持原顺序。
 ***************************************************************************/
std::optional<std::vector<ChoiceOption>> Candidates(
    const BattleState& state, PlayerId owner, const TargetRule& rule,
    const std::optional<std::vector<CardDefinitionId>>& allowed_definitions =
        std::nullopt,
    const std::optional<std::vector<CardInstanceId>>& allowed_instances =
        std::nullopt,
    bool exclude_deck_bound = false) {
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
  if (!player ||
      std::adjacent_find(entities.begin(), entities.end()) != entities.end()) {
    return std::nullopt;
  }
  std::vector<ChoiceOption> options;
  if (!player->isAlive()) {
    return options;
  }
  switch (rule.domain) {
    case TargetDomain::GeneratedCards:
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
        if (e.canReceiveHostileTarget()) {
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
      const auto& piles = player->piles;
      const auto& source =
          rule.domain == TargetDomain::OwnDraw      ? piles.draw
          : rule.domain == TargetDomain::OwnDiscard ? piles.discard
          : rule.domain == TargetDomain::OwnExhaust ? piles.exhaust
                                                    : piles.hand;
      auto ids = source;
      if (rule.domain == TargetDomain::OwnDraw) {
        // 搜寻不披露实际抽牌顺序；用稳定实例 ID 排列候选。
        std::sort(ids.begin(), ids.end());
      }
      // 单次遍历校验大批候选牌，避免逐张扫描所有实例和牌区。只公开请求指定的来源。
      std::unordered_map<CardInstanceId, const CardInstance*> indexed;
      if (ids.size() > CardPiles::kMaxHandSize) {
        indexed.reserve(ids.size());
        for (const auto id : ids)
          if (!indexed.emplace(id, nullptr).second) return std::nullopt;
        for (const auto& card : state.cardInstances) {
          const auto it = indexed.find(card.id);
          if (it == indexed.end()) continue;
          if (it->second || card.owner != owner) return std::nullopt;
          it->second = &card;
        }
        for (const auto& seat : state.players) {
          const auto& p = seat.piles;
          for (const auto* zone :
               {&p.draw, &p.hand, &p.discard, &p.exhaust, &p.resolving}) {
            if (zone == &source) continue;
            for (const auto id : *zone)
              if (indexed.count(id)) return std::nullopt;
          }
        }
      }
      for (const auto id : ids) {
        const auto* instance =
            indexed.empty() ? ChoiceSourceCard(state, owner, id,
                                               *ChoiceSourceZone(rule.domain))
                            : indexed.at(id);
        if (!instance) return std::nullopt;
        if (exclude_deck_bound && CardPileSystem::IsDeckBound(state, *instance))
          continue;
        if (allowed_instances &&
            std::find(allowed_instances->begin(), allowed_instances->end(),
                      id) == allowed_instances->end())
          continue;
        if (allowed_definitions &&
            std::find(allowed_definitions->begin(), allowed_definitions->end(),
                      instance->definition) == allowed_definitions->end())
          continue;
        options.emplace_back(id);
      }
      break;
    }
  }
  return options;
}

/***************************************************************************
  函数名称：MoveCardBatch
  功    能：构造不携带合法选择的回应。
  输入参数：state：战斗状态，通过引用传入；owner：玩家身份；seen：已见过的条目；source：牌区；
            destination：移动后的目标牌区。
  返 回 值：ChoiceReply。
  说    明：不修改会话。
 ***************************************************************************/
ChoiceMoveResult MoveCardBatch(BattleState& state, PlayerId owner,
                               const std::vector<ChoiceOption>& seen,
                               CardZone source, CardZone destination);

/***************************************************************************
  函数名称：Reject
  功    能：构造一条拒绝命令的内部结果。
  输入参数：result：上一步的处理结果。
  返 回 值：带指定错误码的 Rejected 结果。
  说    明：拒绝分支不请求发布新帧。
 ***************************************************************************/
ChoiceReply Reject(ChoiceReplyResult result) { return {result, std::nullopt}; }

}  // namespace

/***************************************************************************
  函数名称：ChoiceSession::Open
  功    能：建立一次合法选择请求。
  输入参数：state：战斗状态；owner：玩家身份；rule：限制候选和选择数量的规则；
            allowed_definitions：允许出现的卡牌定义集合；
            allowed_instances：允许选择的实例集合；generated_options：生成选项；
            exclude_deck_bound：是否排除绑定永久牌组的牌。
  返 回 值：请求状态。
  说    明：空结果和不足候选不消耗编号；不自动替玩家选择。
 ***************************************************************************/
ChoiceOpenResult ChoiceSession::Open(
    const BattleState& state, PlayerId owner, const TargetRule& rule,
    const std::optional<std::vector<CardDefinitionId>>& allowed_definitions,
    const std::optional<std::vector<CardInstanceId>>& allowed_instances,
    const std::vector<CardView>& generated_options, bool exclude_deck_bound) {
  if (aborted_ || BattleLifecycle::IsClosed(state)) {
    return ChoiceOpenResult::Closed;
  }
  if (state.stamp.battle != battle_) {
    return ChoiceOpenResult::InternalFault;
  }
  if (pending_) {
    return ChoiceOpenResult::Busy;
  }
  const bool generated = rule.domain == TargetDomain::GeneratedCards;
  const bool pile_choice = ChoiceSourceZone(rule.domain).has_value();
  if (!ValidRule(rule) || generated != !generated_options.empty() ||
      ((allowed_definitions || allowed_instances || exclude_deck_bound) &&
       !pile_choice) ||
      (allowed_definitions && allowed_instances) ||
      generated_options.size() > 3) {
    return ChoiceOpenResult::InvalidRule;
  }
  auto options = Candidates(state, owner, rule, allowed_definitions,
                            allowed_instances, exclude_deck_bound);
  if (!options) {
    return ChoiceOpenResult::InternalFault;
  }
  const auto* player = state.findPlayer(owner);
  if (generated) {
    // 候选编号仅在该请求中有效，不能指向实际牌区实例。
    for (std::size_t i = 0; i < generated_options.size(); ++i) {
      const auto& card = generated_options[i];
      if (card.id != CardInstanceId{0x70000000u + i} || !state.content ||
          !state.content->findCard(card.definition) || card.upgraded) {
        return ChoiceOpenResult::InvalidRule;
      }
      options->emplace_back(card.id);
    }
  }
  // 实例清单必须正好是一组不同的本堆实牌，不能默默剔除错误 ID 后继续。
  if (player && player->isAlive() && allowed_instances &&
      options->size() != allowed_instances->size()) {
    return ChoiceOpenResult::InvalidRule;
  }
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
  pending_.emplace(PendingChoice{battle_, ChoiceRequestId{next}, owner, rule,
                                 std::move(*options), allowed_definitions,
                                 allowed_instances, generated_options,
                                 exclude_deck_bound});
  last_request_ = next;
  return ChoiceOpenResult::Opened;
}

/***************************************************************************
  函数名称：ChoiceSession::Submit
  功    能：验证身份、请求、数量、重复值和候选有效性。
  输入参数：state：战斗状态；battle：战斗场次；request：选择请求编号；owner：玩家身份；
            values：按选择顺序提交的选项。
  返 回 值：合法值副本或明确拒绝原因。
  说    明：只有最后一步成功才清空pending；错误回应可重试。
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
  const auto live =
      rule.domain == TargetDomain::GeneratedCards
          ? std::optional<std::vector<ChoiceOption>>{pending_->options}
          : Candidates(state, owner, rule, pending_->allowedDefinitions,
                       pending_->allowedInstances, pending_->excludeDeckBound);
  if (!live) {
    return Reject(ChoiceReplyResult::InternalFault);
  }
  // 等待期间应无普通状态变更；若发生意外变化，不默默重发不同候选。
  const auto* seat = state.findPlayer(owner);
  if (!seat || !seat->isAlive() || *live != pending_->options) {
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
  说    明：原请求不能恢复，后续Open也拒绝。
 ***************************************************************************/
void ChoiceSession::Abort() noexcept {
  pending_.reset();
  aborted_ = true;
}

/***************************************************************************
  函数名称：MoveSelectedHandCards
  功    能：检查已选手牌，借助CardPileSystem准备整批移动。
  输入参数：state：战斗状态，通过引用传入；selection：已确认的选择结果；destination：移动后的目标牌区。
  返 回 值：移动或拒绝/故障。
  说    明：先在战斗副本调用既有Move；只提交本玩家牌区，保留其他字段。
 ***************************************************************************/
ChoiceMoveResult MoveSelectedHandCards(BattleState& state,
                                       const ChoiceSelection& selection,
                                       CardZone destination) {
  if (BattleLifecycle::IsClosed(state)) {
    return ChoiceMoveResult::Closed;
  }
  if (selection.battle != state.stamp.battle ||
      selection.request == ChoiceRequestId{} ||
      !ChoiceSourceZone(selection.rule.domain) || !ValidRule(selection.rule) ||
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
  return MoveCardBatch(state, selection.owner, seen,
                       *ChoiceSourceZone(selection.rule.domain), destination);
}

namespace {
/***************************************************************************
  函数名称：MoveCardBatch
  功    能：将已校验实例按稳定顺序原子地移动到目的牌区。
  输入参数：state：战斗状态，通过引用传入；owner：玩家身份；seen：已见过的条目；source：牌区；
            destination：移动后的目标牌区。
  返 回 值：移动结果。
  说    明：仅可信规则调用；复用单张Move并在成功后提交整批状态。
 ***************************************************************************/
ChoiceMoveResult MoveCardBatch(BattleState& state, PlayerId owner,
                               const std::vector<ChoiceOption>& seen,
                               CardZone source, CardZone destination) {
  if (seen.empty()) return ChoiceMoveResult::Moved;
  auto* player = state.findPlayer(owner);
  if (!player) return ChoiceMoveResult::InternalFault;
  // Draw 的末端为堆顶：按提交顺序放置，最后一张成为新堆顶，不洗牌。
  // 当前 Core 状态是值模型。复制后调用已有受检移动，避免后项失败
  // 留下半批结果；成功后提交牌区、实例与事件缓冲，不覆盖其他玩家或随机数状态。
  BattleState staged = state;
  for (const auto& value : seen) {
    if (CardPileSystem::Move(staged, owner, std::get<CardInstanceId>(value),
                             source, destination,
                             false) != CardMoveResult::Moved) {
      return ChoiceMoveResult::InternalFault;
    }
  }
  auto* staged_player = staged.findPlayer(owner);
  if (!staged_player) {
    return ChoiceMoveResult::InternalFault;
  }
  using std::swap;
  swap(player->piles, staged_player->piles);
  swap(player->roundHistory, staged_player->roundHistory);
  swap(player->battleHistory, staged_player->battleHistory);
  if (source == CardZone::Hand) swap(state.cardInstances, staged.cardInstances);
  // 仅在整批移牌验证成功后提交同一批值事件；原待发事件也随副本保留。
  swap(state.events, staged.events);
  return ChoiceMoveResult::Moved;
}

}  // namespace

/***************************************************************************
  函数名称：ValidAutomaticCardSelection
  功    能：校验自动选牌模式、来源和去向。
  输入参数：spec：可信静态规格。
  返 回 值：合法返回true。
  说    明：All不批量入手，避免未约定的满手截断策略。
 ***************************************************************************/
bool ValidAutomaticCardSelection(const AutomaticCardSelectionSpec& spec) {
  const auto source = ChoiceSourceZone(spec.domain);
  if (!source || (spec.mode != CardSelectionMode::All &&
                  spec.mode != CardSelectionMode::RandomOne))
    return false;
  if (!spec.destination) return true;
  if (*source == *spec.destination) return false;
  switch (*spec.destination) {
    case CardZone::Draw:
    case CardZone::Discard:
    case CardZone::Exhaust:
      return true;
    case CardZone::Hand:
      return spec.mode == CardSelectionMode::RandomOne;
    default:
      return false;
  }
}

/***************************************************************************
  函数名称：ApplyAutomaticCardSelection
  功    能：在当前真实牌区筛选并随机选一张或全部，原子提交移牌。
  输入参数：state：战斗状态，通过引用传入；owner：玩家身份；spec：待解释的效果规格。
  返 回 值：成功、关闭或故障。
  说    明：随机源按席位隔离；0/1候选不消耗随机数；结果按本次覆盖。
 ***************************************************************************/
ChoiceMoveResult ApplyAutomaticCardSelection(
    BattleState& state, PlayerId owner,
    const AutomaticCardSelectionSpec& spec) {
  if (BattleLifecycle::IsClosed(state)) return ChoiceMoveResult::Closed;
  if (!ValidAutomaticCardSelection(spec))
    return ChoiceMoveResult::InvalidSelection;
  auto* player = state.findPlayer(owner);
  if (!player || !player->isAlive()) return ChoiceMoveResult::InvalidSelection;
  auto options = Candidates(state, owner, TargetRule{spec.domain, 0, 0},
                            spec.allowedDefinitions, std::nullopt,
                            spec.destination == CardZone::Exhaust);
  if (!options) return ChoiceMoveResult::InternalFault;
  if (spec.destination == CardZone::Hand) {
    if (player->piles.hand.size() > CardPiles::kMaxHandSize) {
      return ChoiceMoveResult::InternalFault;
    }
    if (player->piles.hand.size() == CardPiles::kMaxHandSize) options->clear();
  }
  // 在副本推进随机源；失败不改变真实随机流。算法与随机敌人一致。
  auto random = player->effectRandom;
  if (spec.mode == CardSelectionMode::RandomOne && options->size() > 1) {
    const auto bound = static_cast<std::uint64_t>(options->size());
    const auto threshold = (std::uint64_t{0} - bound) % bound;
    std::uint64_t value;
    do {
      value = random();
    } while (value < threshold);
    const auto selected = (*options)[value % bound];
    *options = {selected};
  }
  CardSelectionRecord record{
      *ChoiceSourceZone(spec.domain), spec.destination, {}};
  for (const auto& option : *options) {
    const auto* id = std::get_if<CardInstanceId>(&option);
    if (!id) return ChoiceMoveResult::InternalFault;
    record.cards.push_back(*id);
  }
  if (spec.destination) {
    const auto moved =
        MoveCardBatch(state, owner, *options, record.source, *spec.destination);
    if (moved != ChoiceMoveResult::Moved) return moved;
  }
  player->effectRandom = random;
  player->lastSelection = std::move(record);
  return ChoiceMoveResult::Moved;
}

}  // namespace cts::battle
