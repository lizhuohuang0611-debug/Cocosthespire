/***************************************************************************
  文件名称：BattleEventDispatcher.cpp
  功    能：记录战斗变化，按发布批次整理卡牌与选择事件。
  调用关系：各系统调用Record；房主在合法结算点BuildBatch、CommitBatch。
  说    明：不会从命令前后快照反推事件。
 ***************************************************************************/
#include "Battle/Systems/BattleEventDispatcher.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "Battle/Systems/CardCostSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {
/***************************************************************************
  函数名称：ReadCard
  功    能：读取当前卡牌实例及真实静态形态，构造值视图。
  输入参数：state：战斗状态；content：提供可信定义和规则的内容库；owner：玩家身份；card：卡牌实例。
  返 回 值：供界面读取的卡牌视图。
  说    明：已验证的战斗实例缺少定义属于内部故障；不猜测费用。
 ***************************************************************************/
CardView ReadCard(const BattleState& state, const ContentRegistry& content,
                  PlayerId owner, const CardInstance* card) {
  if (!card || card->owner != owner) {
    throw std::logic_error("Event card instance missing or wrong owner");
  }
  const auto* definition = content.findCard(card->definition);
  if (!definition || definition->id != card->definition ||
      (card->upgraded && !definition->upgraded)) {
    throw std::logic_error("Event card definition missing");
  }
  const auto* player = state.findPlayer(owner);
  if (!player) throw std::logic_error("Event card owner missing");
  const auto& form = card->upgraded ? *definition->upgraded : definition->base;
  return CardCostSystem::Project(
      *card, form, CardCostSystem::Quote(*player, *card, form, &state));
}

/***************************************************************************
  函数名称：ReadCard
  功    能：读取指定实例的公开牌面。
  输入参数：state：战斗状态；content：提供可信定义和规则的内容库；owner：玩家身份；id：卡牌实例编号。
  返 回 值：供界面读取的卡牌视图。
  说    明：按实例编号定位卡牌，再根据持有者和内容库生成值视图。
 ***************************************************************************/
CardView ReadCard(const BattleState& state, const ContentRegistry& content,
                  PlayerId owner, CardInstanceId id) {
  const auto it =
      std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                   [id](const auto& c) { return c.id == id; });
  return ReadCard(state, content, owner,
                  it == state.cardInstances.end() ? nullptr : &*it);
}
}  // namespace

/***************************************************************************
  函数名称：BattleEventDispatcher::Enable
  功    能：绑定本场内容库。
  输入参数：content：提供可信定义和规则的内容库。
  返 回 值：无。
  说    明：重复启用抛出 std::logic_error，成功后借用内容库。
 ***************************************************************************/
void BattleEventDispatcher::Enable(const ContentRegistry& content) {
  if (content_) throw std::logic_error("Event dispatcher already enabled");
  content_ = &content;
}

/***************************************************************************
  函数名称：BattleEventDispatcher::Record
  功    能：收集已生效值事件。
  输入参数：data：待处理的数据。
  返 回 值：无。
  说    明：启用后将事件移入待发缓冲，发布时才分配序号。
 ***************************************************************************/
void BattleEventDispatcher::Record(BattleEventData data) {
  if (content_) pending_.push_back({std::move(data)});
}

/***************************************************************************
  函数名称：BattleEventDispatcher::RecordCardChange
  功    能：记录牌变化。
  输入参数：data：待处理的数据；reportHidden：是否报告隐藏牌区的变化。
  返 回 值：无。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
void BattleEventDispatcher::RecordCardChange(CardChangedEvent data,
                                             bool reportHidden) {
  if (content_) pending_.push_back({std::move(data), reportHidden});
}

/***************************************************************************
  函数名称：BattleEventDispatcher::RecordCardMove
  功    能：记录卡牌在牌区之间的移动。
  输入参数：state：战斗状态；owner：玩家身份；id：卡牌实例编号；from：起始位置；to：目标位置；
            draw_event：是否记录抽牌事件。
  返 回 值：无。
  说    明：手牌进入结算区由出牌事件单独记录，抽牌按实际移动生成事件。
 ***************************************************************************/
void BattleEventDispatcher::RecordCardMove(const BattleState& state,
                                           PlayerId owner, CardInstanceId id,
                                           CardZone from, CardZone to,
                                           bool draw_event) {
  if (!content_ || (from == CardZone::Hand && to == CardZone::Resolving))
    return;
  const auto card = ReadCard(state, *content_, owner, id);
  if (draw_event && from == CardZone::Draw && to == CardZone::Hand) {
    Record(CardDrawnEvent{owner, card});
  } else {
    Record(CardMovedEvent{owner, card, from, to});
  }
}

/***************************************************************************
  函数名称：BattleEventDispatcher::RecordChoiceRequested
  功    能：记录选择请求并补齐卡牌候选视图。
  输入参数：state：战斗状态；choice：本次选择。
  返 回 值：无。
  说    明：生成候选直接发布，实例候选较多时先建索引，再按请求顺序填充。
 ***************************************************************************/
void BattleEventDispatcher::RecordChoiceRequested(const BattleState& state,
                                                  ChoiceView choice) {
  if (!content_) return;
  if (choice.rule.domain == TargetDomain::GeneratedCards) {
    Record(ChoiceRequestedEvent{std::move(choice)});
    return;
  }
  // 候选可能覆盖整个扩充后的抽牌堆。只为卡牌选项建索引，仍按公开候选编号的排序遍历。
  std::unordered_map<CardInstanceId, const CardInstance*> indexed;
  if (choice.options.size() > CardPiles::kMaxHandSize) {
    for (const auto& option : choice.options) {
      if (const auto* id = std::get_if<CardInstanceId>(&option))
        indexed.emplace(*id, nullptr);
    }
    if (!indexed.empty()) {
      for (const auto& card : state.cardInstances) {
        const auto it = indexed.find(card.id);
        if (it != indexed.end()) it->second = &card;
      }
    }
  }
  for (const auto& option : choice.options) {
    if (const auto* id = std::get_if<CardInstanceId>(&option)) {
      choice.cardOptions.push_back(
          indexed.empty()
              ? ReadCard(state, *content_, choice.owner, *id)
              : ReadCard(state, *content_, choice.owner, indexed.at(*id)));
    }
  }
  Record(ChoiceRequestedEvent{std::move(choice)});
}

/***************************************************************************
  函数名称：BattleEventDispatcher::RecordCardPlayed
  功    能：记录实际出牌及支付费用。
  输入参数：state：战斗状态；owner：玩家身份；id：卡牌实例编号；cost：本次所需的费用。
  返 回 值：无。
  说    明：以实付费用覆盖牌面报价，重放时记录零费用。
 ***************************************************************************/
void BattleEventDispatcher::RecordCardPlayed(const BattleState& state,
                                             PlayerId owner, CardInstanceId id,
                                             int cost) {
  if (!content_) return;
  auto card = ReadCard(state, *content_, owner, id);
  card.energyCost = cost;
  Record(CardPlayedEvent{owner, card});
}

/***************************************************************************
  函数名称：BattleEventDispatcher::FinalizeCardChanges
  功    能：按最终牌区整理卡牌变化。
  输入参数：state：战斗状态。
  返 回 值：无。
  说    明：移除失效事件，汇总隐藏牌面并过滤可能泄露身份的同帧移动及抽牌记录。
 ***************************************************************************/
void BattleEventDispatcher::FinalizeCardChanges(const BattleState& state) {
  if (std::none_of(pending_.begin(), pending_.end(), [](const auto& event) {
        return std::holds_alternative<CardChangedEvent>(event.data);
      }))
    return;
  const bool reportHidden = std::any_of(
      pending_.begin(), pending_.end(),
      [](const auto& event) { return event.reportHiddenCardChange; });

  // 为最终牌区统一建索引，公布牌面时避免按牌堆顺序遍历。
  std::unordered_map<CardInstanceId, std::pair<PlayerId, CardZone>> zones;
  for (const auto& player : state.players) {
    const auto index = [&](const auto& pile, CardZone zone) {
      for (const auto id : pile)
        zones.emplace(id, std::pair{player.player, zone});
    };
    index(player.piles.hand, CardZone::Hand);
    index(player.piles.discard, CardZone::Discard);
    index(player.piles.exhaust, CardZone::Exhaust);
    if (reportHidden) index(player.piles.draw, CardZone::Draw);
  }
  // 生成的牌若在提交前离开抽牌堆，即可公开身份。
  for (auto& event : pending_) {
    auto* changed = std::get_if<CardChangedEvent>(&event.data);
    if (!changed || changed->zone != CardZone::Draw) continue;
    const auto it = zones.find(changed->card.id);
    if (it != zones.end() && it->second.first == changed->player)
      changed->zone = it->second.second;
  }
  PrivateCardChangeEvent summary;
  std::unordered_multimap<CardInstanceId, DeckEntry> hidden;
  pending_.erase(
      std::remove_if(
          pending_.begin(), pending_.end(),
          [&](const auto& event) {
            const auto* changed = std::get_if<CardChangedEvent>(&event.data);
            if (!changed) return false;
            const auto it = zones.find(changed->card.id);
            if (it == zones.end() || it->second.first != changed->player)
              return true;
            if (it->second.second != CardZone::Draw) return false;
            if (event.reportHiddenCardChange) {
              const DeckEntry result{changed->card.definition,
                                     changed->card.upgraded};
              hidden.emplace(changed->card.id, result);
              summary.outcomes.push_back(
                  {changed->player, changed->kind, result});
            }
            return true;
          }),
      pending_.end());
  if (summary.outcomes.empty()) return;

  // 同一帧内移动或抽取受保护的牌时，继续隐藏牌面和编号，其他牌照常处理。
  const auto hiddenFace = [&](const CardView& card) {
    const auto [begin, end] = hidden.equal_range(card.id);
    return std::any_of(begin, end, [&](const auto& entry) {
      return entry.second.definition == card.definition &&
             entry.second.upgraded == card.upgraded;
    });
  };
  pending_.erase(
      std::remove_if(
          pending_.begin(), pending_.end(),
          [&](const auto& event) {
            if (const auto* moved = std::get_if<CardMovedEvent>(&event.data))
              return hiddenFace(moved->card);
            if (const auto* drawn = std::get_if<CardDrawnEvent>(&event.data))
              return hiddenFace(drawn->card);
            return false;
          }),
      pending_.end());
  const auto key = [](const auto& change) {
    return std::tie(change.player, change.kind, change.result.definition,
                    change.result.upgraded);
  };
  std::sort(
      summary.outcomes.begin(), summary.outcomes.end(),
      [&](const auto& lhs, const auto& rhs) { return key(lhs) < key(rhs); });
  Record(std::move(summary));
}

/***************************************************************************
  函数名称：BattleEventDispatcher::BuildBatch
  功    能：构造可发布的连续事件批次。
  输入参数：stamp：观察到的战斗标记。
  返 回 值：带场次、版本和序号的事件列表。
  说    明：先检查序号溢出，再从上次发布序号之后连续编号，保留原缓冲。
 ***************************************************************************/
std::vector<BattleEvent> BattleEventDispatcher::BuildBatch(
    BattleViewStamp stamp) const {
  if (pending_.size() >
      std::numeric_limits<EventSequence>::max() - last_published_) {
    throw std::overflow_error("Event sequence exhausted");
  }
  std::vector<BattleEvent> batch;
  batch.reserve(pending_.size());
  auto sequence = last_published_;
  for (const auto& event : pending_) {
    batch.push_back({stamp.battle, stamp.version, ++sequence, event.data});
  }
  return batch;
}

/***************************************************************************
  函数名称：BattleEventDispatcher::CommitBatch
  功    能：提交事件序号并清空待发数据。
  输入参数：无。
  返 回 值：无。
  说    明：按待发事件数推进最后发布序号，再清空缓冲。
 ***************************************************************************/
void BattleEventDispatcher::CommitBatch() noexcept {
  // BuildBatch 已验证边界；两次调用之间不得再追加事件。
  last_published_ += static_cast<EventSequence>(pending_.size());
  pending_.clear();
}

/***************************************************************************
  函数名称：BattleEventDispatcher::Discard
  功    能：丢弃未发布事件。
  输入参数：无。
  返 回 值：无。
  说    明：只清除待发事件，保留最后发布序号。
 ***************************************************************************/
void BattleEventDispatcher::Discard() noexcept { pending_.clear(); }

/***************************************************************************
  函数名称：SameIntent
  功    能：逐字段比较公开意图。
  输入参数：a：第一个比较对象；b：第二个比较对象。
  返 回 值：两者均为空或所有公开字段相同时为 true。
  说    明：先比较空值和招式，再逐项核对目标及预览。
 ***************************************************************************/
bool SameIntent(const std::optional<EnemyIntent>& a,
                const std::optional<EnemyIntent>& b) {
  if (a.has_value() != b.has_value()) return false;
  if (!a) return true;
  if (a->moveId != b->moveId || a->targets != b->targets ||
      a->previews.size() != b->previews.size())
    return false;
  for (std::size_t i = 0; i < a->previews.size(); ++i) {
    const auto& x = a->previews[i];
    const auto& y = b->previews[i];
    if (x.kind != y.kind || x.amount != y.amount ||
        x.repetitions != y.repetitions || x.status != y.status)
      return false;
  }
  return true;
}
}  // namespace cts::battle
