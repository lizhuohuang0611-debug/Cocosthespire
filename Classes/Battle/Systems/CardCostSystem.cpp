/***************************************************************************
  文件名称：CardCostSystem.cpp
  功    能：实现计算牌面费用和实际支付额，管理费用修正及回合清理。
  调用关系：PlayCardAction、AdvancedAttack、AutoPlaySystem 引用本文件的实现，
            主要使用 CardPileSystem、BattleLifecycle、BattleState 中的声明。
  说    明：对应 CardCostSystem.h 的接口，文件内辅助逻辑服务于计算牌面费用和实际支付额，
            管理费用修正及回合清理。
 ***************************************************************************/
#include "Battle/Systems/CardCostSystem.h"

#include "Battle/Systems/CardPileSystem.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <utility>
#include <vector>

#include "Battle/Systems/BattleLifecycle.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {
// 已消耗的牌可能被取回，阵亡席位的牌区也会清空；只按实际消耗历史计数。
/***************************************************************************
  函数名称：TeamExhausted
  功    能：取得队伍已消耗。
  输入参数：state：战斗状态。
  返 回 值：队伍已消耗。
  说    明：用于战斗规则中的计算牌面费用和实际支付额，管理费用修正及回合清理。
 ***************************************************************************/
std::uint64_t TeamExhausted(const BattleState& state) {
  std::uint64_t total = 0;
  for (const auto& seat : state.players) {
    const auto room = std::numeric_limits<std::uint64_t>::max() - total;
    total += std::min(room, seat.battleHistory.cardsExhausted);
  }
  return total;
}

// 手牌、抽牌堆按牌区顺序采样，已选择或抽到的实例即使移动了也按原 ID 寻找。
/***************************************************************************
  函数名称：TargetIds
  功    能：目标编号集合。
  输入参数：player：玩家状态；set：集合；ids：待处理的标识集合。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool TargetIds(const PlayerState& player, CardSet set,
               std::vector<CardInstanceId>& ids) {
  switch (set) {
    case CardSet::Hand:
    case CardSet::RandomPositiveHand:
      ids = player.piles.hand;
      return ids.size() <= CardPiles::kMaxHandSize;
    case CardSet::RandomDrawNoReplay:
      ids = player.piles.draw;
      return true;
    case CardSet::LastSelection:
      if (player.lastSelection) ids = player.lastSelection->cards;
      return true;
    case CardSet::LastDrawn:
      ids = player.lastDrawn;
      return true;
    case CardSet::Resolving: {
      const auto& zone = player.piles.resolving;
      if (!player.resolvingCard ||
          std::find(zone.begin(), zone.end(), *player.resolvingCard) ==
              zone.end())
        return false;
      ids.push_back(*player.resolvingCard);
      return true;
    }
  }
  return false;
}

// 先核对所有来源实例的唯一归属和牌区，再过滤。大抽牌堆不逐张扫描整个战斗。
/***************************************************************************
  函数名称：Collect
  功    能：收集。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态；spec：待解释的效果规格；
            registry：供查找定义和规则的内容注册表；targets：按选择顺序提供的目标集合。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 TargetIds、entries.emplace、ids.resize。
 ***************************************************************************/
bool Collect(BattleState& state, const PlayerState& player,
             const ModifyCardsSpec& spec, const ContentRegistry& registry,
             std::vector<CardInstance*>& targets) {
  std::vector<CardInstanceId> ids;
  if (!TargetIds(player, spec.set, ids)) return false;
  if (ids.empty()) return true;
  /***************************************************************************
    类型名称：Entry
    功    能：保存条目相关的located。
    说    明：包含 located 字段。
   ***************************************************************************/
  struct Entry {
    CardInstance* card = nullptr;
    bool located = false;
  };
  std::map<CardInstanceId, Entry> entries;
  // 同一抽牌链可能弃掉、洗回并再抽到同一实例；修饰只加一次，实抽历史仍逐次保留。
  std::size_t unique = 0;
  for (const auto id : ids) {
    if (entries.emplace(id, Entry{}).second)
      ids[unique++] = id;
    else if (spec.set != CardSet::LastDrawn)
      return false;
  }
  ids.resize(unique);
  for (auto& card : state.cardInstances) {
    const auto it = entries.find(card.id);
    if (it == entries.end()) continue;
    if (it->second.card || card.owner != player.player) return false;
    it->second.card = &card;
  }
  for (const auto& seat : state.players) {
    const auto& p = seat.piles;
    for (const auto* pile :
         {&p.draw, &p.hand, &p.resolving, &p.discard, &p.exhaust}) {
      for (const auto id : *pile) {
        const auto it = entries.find(id);
        if (it == entries.end()) continue;
        if (it->second.located || &seat != &player) return false;
        it->second.located = true;
      }
    }
  }
  for (const auto id : ids) {
    const auto& entry = entries.at(id);
    auto* card = entry.card;
    if (!card || !entry.located || card->replay < 0 ||
        card->replay > kMaxCardReplay)
      return false;
    const auto* def = registry.findCard(card->definition);
    if (!def || def->id != card->definition ||
        (card->upgraded && !def->upgraded))
      return false;
    const auto& form = card->upgraded ? *def->upgraded : def->base;
    const bool fixed = !form.unplayable && !form.xCost;
    if (spec.set == CardSet::RandomPositiveHand &&
        (!fixed || CardCostSystem::Quote(player, *card, form, &state) == 0))
      continue;
    if (spec.set == CardSet::RandomDrawNoReplay &&
        (form.unplayable || card->replay != 0))
      continue;
    if (spec.change == CardChange::Upgrade && !def->upgraded) continue;
    if (spec.change == CardChange::CostCap ||
        spec.change == CardChange::CostFree ||
        spec.change == CardChange::CostReduce) {
      if (!fixed) continue;
      // 封顶只作用于生效时严格高于上限的牌，不能等别的修饰过期后才生效。
      if (spec.change == CardChange::CostCap &&
          CardCostSystem::Quote(player, *card, form, &state) <= spec.amount)
        continue;
    }
    targets.push_back(card);
  }
  return true;
}

// 本场标记覆盖同名的本轮标记；重复赋予本轮标记不缩短已有期限。
/***************************************************************************
  函数名称：Grant
  功    能：赋予标志。
  输入参数：active：是否活跃；turnOnly：是否回合仅；duration：效果持续时间。
  返 回 值：无。
  说    明：用于战斗规则中的计算牌面费用和实际支付额，管理费用修正及回合清理。
 ***************************************************************************/
void Grant(bool& active, bool& turnOnly, ChangeDuration duration) {
  if (!active || duration == ChangeDuration::Battle) {
    active = true;
    turnOnly = duration == ChangeDuration::Turn;
  }
}

/***************************************************************************
  函数名称：Apply
  功    能：应用。
  输入参数：card：卡牌实例；spec：待解释的效果规格；history：历史；team_exhausted：队伍已消耗。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 Grant。
 ***************************************************************************/
bool Apply(CardInstance& card, const ModifyCardsSpec& spec,
           const EffectHistory& history, std::uint64_t team_exhausted) {
  switch (spec.change) {
    case CardChange::Upgrade:
      Grant(card.upgraded, card.upgradeTurn, spec.duration);
      break;
    case CardChange::RetainTurn:
      card.retainTurn = true;
      break;
    case CardChange::Sly:
      card.slyTurn = true;
      break;
    case CardChange::Ethereal:
      Grant(card.ethereal, card.etherealTurn, spec.duration);
      break;
    case CardChange::ExhaustOnPlay:
      Grant(card.exhaustOnPlay, card.exhaustOnPlayTurn, spec.duration);
      break;
    case CardChange::Replay:
      if (card.replay > kMaxCardReplay - spec.amount) return false;
      card.replay += spec.amount;
      break;
    case CardChange::CostFree:
    case CardChange::CostCap:
    case CardChange::CostReduce:
      card.costChanges.push_back({spec.change, spec.duration, spec.amount,
                                  history.attacksPlayed, history.skillsPlayed,
                                  team_exhausted});
      break;
  }
  return true;
}

/***************************************************************************
  函数名称：Expire
  功    能：到期卡牌实例。
  输入参数：card：卡牌实例；duration：效果持续时间。
  返 回 值：无。
  说    明：用于战斗规则中的计算牌面费用和实际支付额，管理费用修正及回合清理。
 ***************************************************************************/
void Expire(CardInstance& card, ChangeDuration duration) {
  auto& changes = card.costChanges;
  changes.erase(std::remove_if(changes.begin(), changes.end(),
                               [duration](const auto& item) {
                                 return item.duration == duration;
                               }),
                changes.end());
}
}  // namespace

/***************************************************************************
  函数名称：CardCostSystem::Quote
  功    能：计算玩家打出指定牌时应付的能量。
  输入参数：player：玩家状态；card：卡牌实例；form：卡牌当前形态；state：战斗状态。
  返 回 值：应用费用修正后的能量值。
  说    明：区分固定费用、X 费用和不可打出的形态，结合实例修正计算。
 ***************************************************************************/
int CardCostSystem::Quote(const PlayerState& player, const CardInstance& card,
                          const CardForm& form, const BattleState* state) {
  if (form.unplayable) return 0;
  if (form.xCost) {
    // 仅生成时显式赋予实例的本轮免费能免除 X 支付；X 值仍由出牌动作取支付前能量。
    for (const auto& change : card.costChanges) {
      if (change.change == CardChange::CostFree &&
          change.duration == ChangeDuration::Turn)
        return 0;
    }
    return std::max(0, player.energy);
  }
  if ((form.cardClass == CardClass::Attack && player.freeAttacks > 0) ||
      (form.cardClass == CardClass::Skill &&
       (player.corruption || player.freeSkills > 0)))
    return 0;

  // 只有封顶后新增的动态减费才能继续降低封顶价。全队消耗基线不随回合清零。
  const auto count = [&](const CardCostChange* cap) -> std::uint64_t {
    if (form.reduction == CostReduction::AttacksThisRound)
      return cap ? cap->attacksBefore : player.roundHistory.attacksPlayed;
    if (form.reduction == CostReduction::SkillsThisRound)
      return cap ? cap->skillsBefore : player.roundHistory.skillsPlayed;
    if (form.reduction == CostReduction::TeamExhausted) {
      if (cap) return cap->teamExhaustedBefore;
      return state ? TeamExhausted(*state)
                   : player.battleHistory.cardsExhausted;
    }
    return 0;
  };
  const auto total = count(nullptr);
  std::uint64_t applied = 0;
  std::uint64_t cost = std::max<int>(0, form.energyCost);
  for (const auto& change : card.costChanges) {
    if (change.change == CardChange::CostFree) return 0;
    const auto amount = static_cast<std::uint64_t>(change.amount);
    if (change.change == CardChange::CostReduce) {
      cost -= std::min(cost, amount);
    } else if (change.change == CardChange::CostCap) {
      const auto before = std::min(total, count(&change));
      if (before > applied) {
        cost -= std::min(cost, before - applied);
        applied = before;
      }
      cost = std::min(cost, amount);
    }
  }
  return static_cast<int>(cost - std::min(cost, total - applied));
}

/***************************************************************************
  函数名称：CardCostSystem::Project
  功    能：将卡牌实例和费用转换为显示视图。
  输入参数：card：卡牌实例；form：卡牌当前形态；cost：本次所需的费用。
  返 回 值：包含实例编号、升级状态、费用及临时关键词的卡面。
  说    明：将实例新增的虚无、消耗、保留和狡猾标记与基础形态分开。
 ***************************************************************************/
CardView CardCostSystem::Project(const CardInstance& card, const CardForm& form,
                                 int cost) {
  std::uint8_t keywords = 0;
  if (Ethereal(card, form) && !form.ethereal) keywords |= kAddedEthereal;
  if (!form.deckBound && card.exhaustOnPlay && !form.exhaustOnPlay)
    keywords |= kAddedExhaust;
  if (Retained(card, form) && !form.retain) keywords |= kAddedRetain;
  if ((card.sly || card.slyTurn) && !form.sly) keywords |= kAddedSly;
  return {card.id,        card.definition,
          card.upgraded,  cost,
          card.infection, card.inky,
          keywords,       static_cast<std::uint8_t>(card.replay)};
}

/***************************************************************************
  函数名称：CardCostSystem::Paid
  功    能：清除仅对下一次出牌有效的费用修正。
  输入参数：card：卡牌实例。
  返 回 值：无。
  说    明：支付费用后移除 NextPlay 类型的修正。
 ***************************************************************************/
void CardCostSystem::Paid(CardInstance& card) {
  Expire(card, ChangeDuration::NextPlay);
}

/***************************************************************************
  函数名称：CardCostSystem::Retained
  功    能：保留。
  输入参数：card：卡牌实例；form：卡牌当前形态。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 card.retainTurn || form.retain 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool CardCostSystem::Retained(const CardInstance& card, const CardForm& form) {
  return card.retainTurn || form.retain;
}

/***************************************************************************
  函数名称：CardCostSystem::Ethereal
  功    能：虚无。
  输入参数：card：卡牌实例；form：卡牌当前形态。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 !form.deckBound && (card.ethereal || form.ethereal) 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool CardCostSystem::Ethereal(const CardInstance& card, const CardForm& form) {
  return !form.deckBound && (card.ethereal || form.ethereal);
}

/***************************************************************************
  函数名称：CardCostSystem::EndRound
  功    能：结束轮次。
  输入参数：state：战斗状态，通过引用传入；owner：玩家身份。
  返 回 值：无。
  说    明：处理过程中调用 Expire。
 ***************************************************************************/
void CardCostSystem::EndRound(BattleState& state, PlayerId owner) {
  for (auto& card : state.cardInstances) {
    if (card.owner != owner) continue;
    card.retainTurn = false;
    card.slyTurn = false;
    if (card.upgradeTurn) card.upgraded = card.upgradeTurn = false;
    if (card.etherealTurn) card.ethereal = card.etherealTurn = false;
    if (card.exhaustOnPlayTurn)
      card.exhaustOnPlay = card.exhaustOnPlayTurn = false;
    Expire(card, ChangeDuration::Turn);
    for (auto& change : card.costChanges) {
      change.attacksBefore = change.skillsBefore = 0;
    }
  }
}

/***************************************************************************
  函数名称：CardCostSystem::Valid
  功    能：检查牌费用系统是否合法。
  输入参数：spec：待解释的效果规格。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool CardCostSystem::Valid(const ModifyCardsSpec& spec) {
  switch (spec.set) {
    case CardSet::Hand:
    case CardSet::LastSelection:
    case CardSet::LastDrawn:
    case CardSet::RandomPositiveHand:
    case CardSet::Resolving:
    case CardSet::RandomDrawNoReplay:
      break;
    default:
      return false;
  }
  const bool ordinary = spec.duration == ChangeDuration::Battle ||
                        spec.duration == ChangeDuration::Turn;
  switch (spec.change) {
    case CardChange::Upgrade:
    case CardChange::Ethereal:
    case CardChange::ExhaustOnPlay:
      return ordinary && spec.amount == 0;
    case CardChange::RetainTurn:
      return spec.duration == ChangeDuration::Turn && spec.amount == 0;
    case CardChange::Sly:
      return spec.set == CardSet::LastSelection &&
             spec.duration == ChangeDuration::Turn && spec.amount == 0;
    case CardChange::CostCap:
      return ordinary && spec.amount >= 0;
    case CardChange::CostReduce:
      return ordinary && spec.amount > 0;
    case CardChange::CostFree:
      return (ordinary || spec.duration == ChangeDuration::NextPlay) &&
             spec.amount == 0;
    case CardChange::Replay:
      return spec.duration == ChangeDuration::Battle && spec.amount > 0 &&
             spec.amount <= kMaxCardReplay;
  }
  return false;
}

/***************************************************************************
  函数名称：CardCostSystem::Modify
  功    能：修改。
  输入参数：state：战斗状态，通过引用传入；actor：发起效果的实体编号；spec：待解释的效果规格；
            registry：供查找定义和规则的内容注册表。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 Valid、BattleLifecycle::IsClosed、seat.isAlive。
 ***************************************************************************/
bool CardCostSystem::Modify(BattleState& state, EntityId actor,
                            const ModifyCardsSpec& spec,
                            const ContentRegistry& registry) {
  if (!Valid(spec) || BattleLifecycle::IsClosed(state)) return false;
  PlayerState* player = nullptr;
  for (auto& seat : state.players) {
    if (seat.entity != actor) continue;
    if (player || !seat.isAlive()) return false;
    player = &seat;
  }
  if (!player) return false;
  std::vector<CardInstance*> targets;
  if (!Collect(state, *player, spec, registry, targets)) return false;
  if (targets.empty()) return true;

  // 只暂存命中的实例和效果随机流。任一实例越界或读取失败，整批不提交。
  auto random = player->effectRandom;
  if (spec.set == CardSet::RandomPositiveHand ||
      spec.set == CardSet::RandomDrawNoReplay) {
    const auto index = card_detail::RandomIndex(random, targets.size());
    targets.front() = targets[index];
    targets.resize(1);
  }
  std::vector<CardInstance> staged;
  staged.reserve(targets.size());
  const auto team_exhausted =
      spec.change == CardChange::CostCap ? TeamExhausted(state) : 0;
  for (const auto* card : targets) {
    staged.push_back(*card);
    if ((spec.change == CardChange::Ethereal ||
         spec.change == CardChange::ExhaustOnPlay) &&
        CardPileSystem::IsDeckBound(state, *card))
      continue;
    if (!Apply(staged.back(), spec, player->roundHistory, team_exhausted))
      return false;
  }
  if (!card_detail::FreezeHistory(state, *player, registry)) return false;
  for (std::size_t i = 0; i < targets.size(); ++i)
    *targets[i] = std::move(staged[i]);
  player->effectRandom = random;
  return true;
}
}  // namespace cts::battle
