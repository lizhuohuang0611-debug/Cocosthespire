/***************************************************************************
  文件名称：BattleEventDispatcher.cpp
  功    能：实现事实收集、牌面读取及公开事件序号分配。
  调用关系：各系统调用 Record；房主在合法结算点 BuildBatch、CommitBatch。
  说    明：不会从命令前后快照反推事件。
 ***************************************************************************/
#include "Battle/Systems/BattleEventDispatcher.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include "Battle/Systems/CardCostSystem.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {
/***************************************************************************
  函数名称：ReadCard
  功    能：读取当前卡牌实例及真实静态形态，构造值视图。
  输入参数：state、content、owner、id。
  返 回 值：CardView。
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
  return CardCostSystem::Project(*card, form, CardCostSystem::Quote(*player, *card, form, &state));
}

CardView ReadCard(const BattleState& state, const ContentRegistry& content,
                  PlayerId owner, CardInstanceId id) {
  const auto it = std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                               [id](const auto& c) { return c.id == id; });
  return ReadCard(state, content, owner, it == state.cardInstances.end() ? nullptr : &*it);
}
}  // namespace

/***************************************************************************
  函数名称：Enable
  功    能：绑定本场内容库。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
void BattleEventDispatcher::Enable(const ContentRegistry& content) {
  if (content_) throw std::logic_error("Event dispatcher already enabled");
  content_ = &content;
}

/***************************************************************************
  函数名称：Record
  功    能：收集已生效值事件。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
void BattleEventDispatcher::Record(BattleEventData data) {
  if (content_) pending_.push_back(std::move(data));
}

/***************************************************************************
  函数名称：RecordCardMove
  功    能：按牌区生成唯一对应事件。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
void BattleEventDispatcher::RecordCardMove(const BattleState& state,
    PlayerId owner, CardInstanceId id, CardZone from, CardZone to, bool draw_event) {
  if (!content_ || (from == CardZone::Hand && to == CardZone::Resolving)) return;
  const auto card = ReadCard(state, *content_, owner, id);
  if (draw_event && from == CardZone::Draw && to == CardZone::Hand) {
    Record(CardDrawnEvent{owner, card});
  } else {
    Record(CardMovedEvent{owner, card, from, to});
  }
}

/***************************************************************************
  函数名称：RecordCardPlayed
  功    能：在实际扣费后记录出牌。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
void BattleEventDispatcher::RecordChoiceRequested(const BattleState& state, ChoiceView choice) {
  if (!content_) return;
  if (choice.rule.domain == TargetDomain::GeneratedCards) {
    Record(ChoiceRequestedEvent{std::move(choice)});
    return;
  }
  // The rule can offer an entire enlarged draw pile. Index only card options;
  // iteration still follows the public, sorted candidate IDs, not the deck.
  std::unordered_map<CardInstanceId, const CardInstance*> indexed;
  if (choice.options.size() > CardPiles::kMaxHandSize) {
    for (const auto& option : choice.options) {
      if (const auto* id = std::get_if<CardInstanceId>(&option)) indexed.emplace(*id, nullptr);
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
      choice.cardOptions.push_back(indexed.empty() ? ReadCard(state, *content_, choice.owner, *id)
          : ReadCard(state, *content_, choice.owner, indexed.at(*id)));
    }
  }
  Record(ChoiceRequestedEvent{std::move(choice)});
}

void BattleEventDispatcher::RecordCardPlayed(const BattleState& state,
    PlayerId owner, CardInstanceId id, int cost) {
  if (!content_) return;
  auto card = ReadCard(state, *content_, owner, id);
  card.energyCost = cost;
  Record(CardPlayedEvent{owner, card});
}

void BattleEventDispatcher::FilterHiddenCardChanges(const BattleState& state) {
  if (std::none_of(pending_.begin(), pending_.end(), [](const auto& event) {
        return std::holds_alternative<CardChangedEvent>(event);
      })) return;

  // Index visible instances once; enemy replacement effects can change a whole pile.
  std::unordered_map<CardInstanceId, PlayerId> visible;
  for (const auto& player : state.players) {
    for (const auto* pile : {&player.piles.hand, &player.piles.discard, &player.piles.exhaust}) {
      for (const auto id : *pile) visible.emplace(id, player.player);
    }
  }
  pending_.erase(std::remove_if(pending_.begin(), pending_.end(), [&](const auto& event) {
    const auto* changed = std::get_if<CardChangedEvent>(&event);
    if (!changed) return false;
    const auto it = visible.find(changed->card.id);
    return it == visible.end() || it->second != changed->player;
  }), pending_.end());
}

/***************************************************************************
  函数名称：BuildBatch
  功    能：构造可发布的连续事件批次。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
std::vector<BattleEvent> BattleEventDispatcher::BuildBatch(BattleViewStamp stamp) const {
  if (pending_.size() > std::numeric_limits<EventSequence>::max() - last_published_) {
    throw std::overflow_error("Event sequence exhausted");
  }
  std::vector<BattleEvent> batch;
  batch.reserve(pending_.size());
  auto sequence = last_published_;
  for (const auto& data : pending_) {
    batch.push_back({stamp.battle, stamp.version, ++sequence, data});
  }
  return batch;
}

/***************************************************************************
  函数名称：CommitBatch
  功    能：提交事件序号并清空待发数据。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
void BattleEventDispatcher::CommitBatch() noexcept {
  // BuildBatch 已验证边界；两次调用之间不得再追加事件。
  last_published_ += static_cast<EventSequence>(pending_.size());
  pending_.clear();
}

/***************************************************************************
  函数名称：Discard
  功    能：丢弃未发布事件。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
void BattleEventDispatcher::Discard() noexcept { pending_.clear(); }

/***************************************************************************
  函数名称：SameIntent
  功    能：逐字段比较公开意图。
  输入参数：见同名头文件声明。
  返 回 值：见同名头文件声明。
  说    明：保留既有公共契约，由可信调用方按声明使用。
 ***************************************************************************/
bool SameIntent(const std::optional<EnemyIntent>& a,
                const std::optional<EnemyIntent>& b) {
  if (a.has_value() != b.has_value()) return false;
  if (!a) return true;
  if (a->moveId != b->moveId || a->targets != b->targets ||
      a->previews.size() != b->previews.size()) return false;
  for (std::size_t i = 0; i < a->previews.size(); ++i) {
    const auto& x = a->previews[i];
    const auto& y = b->previews[i];
    if (x.kind != y.kind || x.amount != y.amount ||
        x.repetitions != y.repetitions || x.status != y.status) return false;
  }
  return true;
}
}  // namespace cts::battle
