/***************************************************************************
  文件名称：EventEffects.cpp
  功    能：实现校验事件选择并计算资源和牌组变化。
  调用关系：由游戏内容模块编译，主要使用 EventRun、CardRewards、EventBenefits 中的声明。
  说    明：本文件属于游戏内容模块，负责校验事件选择并计算资源和牌组变化。
 ***************************************************************************/
#include "Content/Events/EventRun.h"

#include <algorithm>
#include <limits>

#include "Content/CardRewards.h"
#include "Content/Events/EventBenefits.h"
#include "Content/Relics/RelicRegistry.h"
#include "Content/Relics/RelicPool.h"

namespace cts::content {
namespace {
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 EventId，用于游戏内容中的编号。
 ***************************************************************************/
using Id = EventId;
using battle::DeckEntry;
/***************************************************************************
  类型名称：Random
  功    能：为随机定义类型别名。
  说    明：对应 map_detail::Random，用于游戏内容中的随机。
 ***************************************************************************/
using Random = map_detail::Random;

// 事件直接选牌不经过战后奖励接口，也不消费本场的普通战利品。
/***************************************************************************
  类型名称：OfferRule
  功    能：保存候选奖励规则相关的候选池、稀有度、升级。
  说    明：包含 pool、rarity、upgraded、groups、kind 字段。
 ***************************************************************************/
struct OfferRule {
  CardPool pool;
  Rarity rarity;
  bool upgraded = false;
  int groups = 1;
  std::optional<CardKind> kind;
};

/***************************************************************************
  函数名称：OfferFor
  功    能：取得候选奖励对应。
  输入参数：id：待定位的编号；option：选项下标；pool：可选条目的候选池。
  返 回 值：候选奖励规则，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
 ***************************************************************************/
std::optional<OfferRule> OfferFor(Id id, std::size_t option, CardPool pool) {
  if ((id == Id::T03 && option == 1) || (id == Id::Y07 && option == 0)) {
    return OfferRule{pool, Rarity::Uncommon};
  }
  if ((id == Id::T07 && option == 0) || (id == Id::Z04 && option == 1)) {
    return OfferRule{CardPool::Colorless, Rarity::Uncommon};
  }
  if (id == Id::T07) return OfferRule{pool, Rarity::Common, false, 2};
  if ((id == Id::T10 || id == Id::T08) && option == 1)
    return OfferRule{pool, Rarity::Common, true};
  if (id == Id::T09 && option < 2)
    return OfferRule{pool, Rarity::Uncommon, false, 1,
                     option == 0 ? CardKind::Attack : CardKind::Skill};
  if ((id == Id::T17 && option == 1) || (id == Id::D06 && option == 0)) {
    return OfferRule{pool, Rarity::Rare};
  }
  if (id == Id::Y06)
    return OfferRule{pool, Rarity::Common, true, 1,
                     option == 0 ? CardKind::Attack : CardKind::Skill};
  if (id == Id::D01 && option == 1)
    return OfferRule{CardPool::Colorless, Rarity::Rare};
  if (id == Id::D04 && option == 1)
    return OfferRule{pool, Rarity::Uncommon, true};
  return std::nullopt;
}

/***************************************************************************
  函数名称：Choices
  功    能：获取选择信息。
  输入参数：rule：限制候选和选择数量的规则；duo：是否双人。
  返 回 值：牌组条目列表。
  说    明：处理过程中调用 PlayableRewardCards。
 ***************************************************************************/
std::vector<DeckEntry> Choices(const OfferRule& rule, bool duo) {
  auto pool = PlayableRewardCards(rule.pool, duo, rule.rarity, rule.upgraded);
  if (rule.kind) {
    pool.erase(std::remove_if(pool.begin(), pool.end(),
                              [&](const auto& e) {
                                return FindCardInfo(e.definition)->kind !=
                                       *rule.kind;
                              }),
               pool.end());
  }
  return pool;
}

/***************************************************************************
  类型名称：EventRandom
  功    能：组织事件随机的均匀索引。
  说    明：继承 battle::DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
class EventRandom final : public battle::DecisionRandom {
 public:
  /***************************************************************************
    函数名称：EventRandom
    功    能：初始化 EventRandom 对象，接收随机。
    输入参数：random：用于候选抽取的随机源。
    返 回 值：无。
    说    明：由 EventRandom 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit EventRandom(Random& random) : random_(random) {}
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：n：32 位无符号整数参数。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：以 random_.Below(static_cast<int>(n)) 为依据。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t n) override {
    return random_.Below(static_cast<int>(n));
  }

 private:
  Random& random_;
};

/***************************************************************************
  类型名称：Edit
  功    能：区分编辑的取值。
  说    明：取值包括 None、Remove、RemoveCurse、Upgrade、Basic 等。
 ***************************************************************************/
enum class Edit {
  None,
  Remove,
  RemoveCurse,
  Upgrade,
  Basic,
  Attack,
  Skill,
  Common,
  Advanced,
  Copy,
  Transform,
  TransformUpgraded,
  Sell
};

/***************************************************************************
  函数名称：TargetFor
  功    能：取得目标对应。
  输入参数：id：待定位的编号；option：选项下标；round：当前轮次。
  返 回 值：编辑。
  说    明：用于游戏内容中的校验事件选择并计算资源和牌组变化。
 ***************************************************************************/
Edit TargetFor(Id id, std::size_t option, std::uint32_t round) {
  if (id == Id::T02 && option < 2)
    return option ? Edit::Transform : Edit::Basic;
  if (id == Id::Y04 && option == 1) return Edit::Skill;
  if (id == Id::Z05 && option < 2)
    return option ? Edit::TransformUpgraded : Edit::Common;
  if (id == Id::T25 && option == 0) return Edit::Sell;
  if (id == Id::T05 && option < 2) return option ? Edit::Skill : Edit::Attack;
  if (id == Id::T19) return option ? Edit::Common : Edit::Remove;
  if ((id == Id::Y03 || id == Id::T15) && option == 1) return Edit::Upgrade;
  if (option != 0) return Edit::None;
  switch (id) {
    case Id::T13:
    case Id::D03:
      return Edit::Remove;
    case Id::T18:
      return Edit::RemoveCurse;
    case Id::T22:
      return round && round <= 3 ? Edit::Upgrade : Edit::None;
    case Id::Y05:
      return round ? Edit::Common : Edit::None;
    case Id::Z08:
      return Edit::Advanced;
    case Id::Z04:
      return Edit::Copy;
    case Id::T10:
      return Edit::Transform;
    case Id::D08:
      return Edit::TransformUpgraded;
    case Id::D04:
      return Edit::Upgrade;
    default:
      return Edit::None;
  }
}

/***************************************************************************
  函数名称：Replacements
  功    能：计算牌组条目列表中的替换项。
  输入参数：card：牌组条目；duo：是否双人；upgraded：是否使用升级形态。
  返 回 值：牌组条目列表。
  说    明：处理过程中调用 TransformCandidates。
 ***************************************************************************/
std::vector<DeckEntry> Replacements(const DeckEntry& card, bool duo,
                                    bool upgraded) {
  auto pool = TransformCandidates(card.definition, duo);
  for (auto& replacement : pool) replacement.upgraded = upgraded;
  pool.erase(
      std::remove_if(
          pool.begin(), pool.end(),
          [](const auto& item) {
            return !FindCardInfo(item.definition)->CanPlayForm(item.upgraded);
          }),
      pool.end());
  return pool;
}

/***************************************************************************
  函数名称：LegalTarget
  功    能：合法目标。
  输入参数：edit：编辑；p：玩家冒险数据参数；entry：当前记录；duo：是否双人。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 FindCardInfo、card->CanPlayForm、CanUpgradeEventCard。
 ***************************************************************************/
bool LegalTarget(Edit edit, const EventPlayer& p, const DeckEntry& entry,
                 bool duo) {
  const auto* card = FindCardInfo(entry.definition);
  if (!card || !card->CanPlayForm(entry.upgraded)) return false;
  const bool upgrade =
      CanUpgradeEventCard(entry) && NextCardUpgrade(entry).has_value();
  switch (edit) {
    case Edit::Remove:
      return CanRemoveEventCard(entry);
    case Edit::RemoveCurse:
      return card->kind == CardKind::Curse && CanRemoveEventCard(entry);
    case Edit::Upgrade:
      return upgrade;
    case Edit::Basic:
      return upgrade && card->rarity == Rarity::Basic &&
             card->pool == p.character;
    case Edit::Sell:
      return EventSalePrice(p, entry, duo) > 0;
    case Edit::Attack:
      return upgrade && card->kind == CardKind::Attack;
    case Edit::Skill:
      return upgrade && card->kind == CardKind::Skill;
    case Edit::Common:
      return upgrade && card->rarity == Rarity::Common;
    case Edit::Advanced:
      return upgrade && card->pool == p.character &&
             (card->rarity == Rarity::Uncommon || card->rarity == Rarity::Rare);
    case Edit::Copy:
      return p.canAddCard && p.deck.size() < 4096 &&
             card->pool == p.character && card->rarity == Rarity::Common;
    case Edit::Transform:
    case Edit::TransformUpgraded:
      return card->pool == p.character && card->rarity != Rarity::Special &&
             !Replacements(entry, duo, edit == Edit::TransformUpgraded).empty();
    default:
      return false;
  }
}

/***************************************************************************
  函数名称：EditDeck
  功    能：编辑牌组。
  输入参数：room：房间标识；p：玩家冒险数据参数；duo：是否双人；indices：数量列表参数；rng：随机参数；
            change：本次变化。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 TargetFor、change.changedDeck.emplace、LegalTarget。
 ***************************************************************************/
bool EditDeck(const EventRoom& room, const EventPlayer& p, bool duo,
              const std::vector<std::size_t>& indices, Random& rng,
              EventChange& change) {
  const auto id = room.id;
  const auto edit = TargetFor(id, change.option, room.victoryRound);
  if (edit == Edit::None) return indices.empty();
  const bool optional =
      edit == Edit::Common && (id == Id::T19 || id == Id::Z05);
  const bool bonus = id == Id::T22 || id == Id::Y05;
  if (indices.empty()) {
    if (optional || id == Id::T22) return true;
    return bonus &&
           std::none_of(p.deck.begin(), p.deck.end(), [&](const auto& e) {
             return LegalTarget(edit, p, e, duo);
           });
  }
  if (indices.size() > (optional ? 2u : 1u) ||
      (indices.size() == 2 && indices[0] == indices[1]))
    return false;
  auto& deck = change.changedDeck.emplace(p.deck);
  for (const auto i : indices) {
    if (i >= p.deck.size() || !LegalTarget(edit, p, p.deck[i], duo))
      return false;
    if (edit == Edit::Sell) {
      change.soldCard = i;
      change.goldDelta = EventSalePrice(p, p.deck[i], duo);
    }
    if (edit == Edit::Remove || edit == Edit::RemoveCurse || edit == Edit::Sell)
      deck.erase(deck.begin() + i);
    else if (edit == Edit::Copy)
      deck.push_back(p.deck[i]);
    else if (edit == Edit::Transform || edit == Edit::TransformUpgraded) {
      auto pool = Replacements(p.deck[i], duo, edit == Edit::TransformUpgraded);
      deck[i] = pool[rng.Below(static_cast<int>(pool.size()))];
    } else
      deck[i] = NextCardUpgrade(deck[i]).value();
  }
  return true;
}

// 只处理已确认的分支，随机结果不能在预览或投票时掷出。
/***************************************************************************
  函数名称：ApplyBranch
  功    能：应用分支。
  输入参数：room：房间标识；p：玩家冒险数据参数；rng：随机参数；c：事件变化参数。
  返 回 值：无。
  说    明：处理过程中调用 EventRelics、heal、grow。
 ***************************************************************************/
void ApplyBranch(const EventRoom& room, const EventPlayer& p, Random& rng,
                 EventChange& c) {
  const auto id = room.id;
  const auto option = c.option;
  const auto heal = [&](int n) { c.hpDelta = std::min(n, p.maxHp - p.hp); };
  const auto grow = [&](int n) { c.hpDelta = c.maxHpDelta = n; };
  const auto gold = [&](int n) {
    if (p.canGainGold) c.goldDelta = n;
  };
  const auto potion = [&] {
    if (p.canGainPotion) c.request = EventRequest::Potion;
  };
  if (option == 0) {
    for (const auto& relic : EventRelics()) {
      if (relic.source == id) {
        c.eventRelic = relic.id;
        return;
      }
    }
  }
  switch (id) {
    case Id::T01:
      if (option == 0)
        heal(14);
      else
        grow(4);
      break;
    case Id::T03:
      if (option == 0) gold(25);
      break;
    case Id::T04:
      if (option < 2)
        potion();
      else
        c.request = EventRequest::NextBattle;
      break;
    case Id::T05:
      if (option == 2) c.request = EventRequest::NextBattle;
      break;
    case Id::T06:
      if (option == 0) gold(20);
      break;
    case Id::T24:
      if (option == 0) {
        c.goldDelta = -kCommonTradePrice;
        c.request = EventRequest::CommonRelic;
      } else if (option == 1) {
        c.goldDelta = -kUncommonTradePrice;
        c.request = EventRequest::UncommonRelic;
      }
      break;
    case Id::T26:
      if (option == 0) {
        c.maxHpDelta = -kPactCost;
        c.hpDelta = std::min(0, p.maxHp - kPactCost - p.hp);
        c.request = EventRequest::UncommonRelic;
      }
      break;
    case Id::T27:
      if (option == 0) c.request = EventRequest::UncommonRelic;
      break;
    case Id::T08:
      if (option == 0) c.request = EventRequest::CommonRelic;
      break;
    case Id::T21:
      if (option < 2) {
        c.goldDelta = option == 0 ? -50 : -25;
        c.changedDeck = p.deck;
        c.changedDeck->push_back(
            {CardId(CardPool::Event, option == 0 ? 11 : 21), false});
      }
      break;
    case Id::T07:
    case Id::T10:
    case Id::T19:
    case Id::Z04:
    case Id::Y03:
    case Id::D01:
    case Id::D03:
    case Id::D04:
      break;
    case Id::T11:
      if (option == 0)
        heal(p.maxHp / 5);
      else if (option == 1)
        c.request = EventRequest::NextBattle;
      break;
    case Id::T12:
      if (option == 0)
        grow(3);
      else
        c.request = EventRequest::NextBattle;
      break;
    case Id::T13:
      if (option == 0) c.goldDelta = -45;
      break;
    case Id::T14:
      if (option == 0) {
        c.hpDelta = -8;
        potion();
      }
      break;
    case Id::T15:
      c.hpDelta = option == 0 ? -6 : -10;
      if (option == 0) c.request = EventRequest::NextBattle;
      break;
    case Id::T16:
      if (option == 0) {
        if (rng.Below(100) < 65)
          gold(70);
        else
          c.hpDelta = -10;
      }
      break;
    case Id::T17:
      if (option == 0) gold(45);
      break;
    case Id::T18:
      if (option == 1) grow(7);
      break;
    case Id::T20:
      c.hpDelta = option == 0 ? -5 : -3;
      if (option == 0)
        gold(35);
      else
        c.request = EventRequest::NextBattle;
      break;
    case Id::T22:
    case Id::Y05:
    case Id::Y07:
      if (option == 1) c.request = EventRequest::NextBattle;
      break;
    case Id::T23:
      if (option == 0) {
        if (room.rematch)
          c.request = EventRequest::UncommonRelic;
        else
          gold(45);
      }
      break;
    case Id::Y01:
      gold(55);
      break;
    case Id::Y02:
      heal(6);
      break;
    case Id::Y06:
      break;
    case Id::Y08:
      c.hpDelta = option == 0 ? -4 : -12;
      gold(option == 0 ? 60 : 100);
      break;
    case Id::Z02:
      gold(25);
      break;
    case Id::Z03:
      heal(18);
      break;
    case Id::Z06:
      if (option == 0)
        potion();
      else
        c.request = EventRequest::NextBattle;
      break;
    case Id::Z08:
      if (option == 0) {
        c.goldDelta = -65;
        potion();
      }
      break;
    case Id::D05:
      if (option == 0)
        gold(40);
      else
        c.request = EventRequest::NextBattle;
      break;
    case Id::D07:
      if (option == 0)
        gold(60);
      else
        c.request = EventRequest::NextBattle;
      break;
    case Id::D08:
      if (option == 0)
        c.hpDelta = -12;
      else
        heal(10);
      break;
    case Id::F01:
    case Id::F02:
    case Id::F03:
    case Id::F04:
    case Id::F05:
      c.request = EventRequest::DragonPreparation;
      break;
    case Id::T02:
    case Id::T09:
    case Id::T25:
    case Id::Z05:
      break;
    case Id::Y04:
      if (option == 0) c.request = EventRequest::NextBattle;
      break;
    case Id::D06:
      if (option == 1) c.request = EventRequest::NextBattle;
      break;
    case Id::Z01:
    case Id::Z07:
    case Id::D02:
      c.request = EventRequest::NextBattle;
      break;
  }
}
}  // namespace

/***************************************************************************
  函数名称：EventTargetRuleFor
  功    能：取得事件目标规则对应。
  输入参数：id：事件编号；option：选项下标；victoryRound：胜利轮次；player：玩家冒险数据；
            duo：是否双人。
  返 回 值：事件目标规则。
  说    明：处理过程中调用 TargetFor。
 ***************************************************************************/
EventTargetRule EventTargetRuleFor(EventId id, std::size_t option,
                                   std::uint32_t victoryRound,
                                   const EventPlayer& player, bool duo) {
  EventTargetRule rule;
  if (id == Id::T27 && option == 0) {
    rule.relicTrade = true;
    return rule;
  }
  const auto edit = TargetFor(id, option, victoryRound);
  if (edit == Edit::None) return rule;
  rule.deck = EventDeckTargetMode::Required;
  rule.minCount = 1;
  rule.maxCount = 1;
  const bool optional =
      edit == Edit::Common && (id == Id::T19 || id == Id::Z05);
  if (optional) {
    rule.deck = EventDeckTargetMode::Optional;
    rule.minCount = 0;
    rule.maxCount = 2;
  } else if (id == Id::T22) {
    rule.deck = EventDeckTargetMode::Optional;
    rule.minCount = 0;
    rule.maxCount = 1;
  } else if (id == Id::Y05) {
    const bool any = std::any_of(player.deck.begin(), player.deck.end(),
                                 [&](const auto& entry) {
                                   return LegalTarget(edit, player, entry, duo);
                                 });
    if (!any) {
      rule.deck = EventDeckTargetMode::Optional;
      rule.minCount = 0;
      rule.maxCount = 1;
    }
  }
  return rule;
}

/***************************************************************************
  函数名称：LegalEventDeckTargets
  功    能：取得合法事件牌组目标集合。
  输入参数：id：事件编号；option：选项下标；victoryRound：胜利轮次；player：玩家冒险数据；
            duo：是否双人。
  返 回 值：数量列表。
  说    明：处理过程中调用 TargetFor、LegalTarget。
 ***************************************************************************/
std::vector<std::size_t> LegalEventDeckTargets(EventId id, std::size_t option,
                                               std::uint32_t victoryRound,
                                               const EventPlayer& player,
                                               bool duo) {
  std::vector<std::size_t> result;
  const auto edit = TargetFor(id, option, victoryRound);
  if (edit == Edit::None) return result;
  for (std::size_t i = 0; i < player.deck.size(); ++i) {
    if (LegalTarget(edit, player, player.deck[i], duo)) result.push_back(i);
  }
  return result;
}

/***************************************************************************
  函数名称：EventRun::ValidOption
  功    能：检查选项是否合法。
  输入参数：room：房间标识；option：选项下标；players：参与本局的玩家列表。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 FindEvent、rooms_.Current、rooms_.Map。
 ***************************************************************************/
bool EventRun::ValidOption(const EventRoom& room, std::size_t option,
                           const std::vector<EventPlayer>& players) const {
  const auto id = room.id;
  const auto* event = FindEvent(id);
  const bool duo = players.size() == 2;
  if (!event || option >= event->options.size()) return false;
  if (id == Id::T12 && option == 1 && rooms_.Current()) {
    const auto& map = rooms_.Map();
    auto next = map.nodes.at(*rooms_.Current()).next;
    std::vector<bool> visited(map.nodes.size());
    bool futureBattle = false;
    while (!next.empty() && !futureBattle) {
      const auto node = next.back();
      next.pop_back();
      if (node >= map.nodes.size() || visited[node]) continue;
      visited[node] = true;
      const auto& candidate = map.nodes[node];
      futureBattle = candidate.type == RoomType::Monster ||
                     candidate.type == RoomType::Elite ||
                     candidate.type == RoomType::Boss ||
                     candidate.type == RoomType::Dragon ||
                     (candidate.type == RoomType::Event && map.stage < 4);
      next.insert(next.end(), candidate.next.begin(), candidate.next.end());
    }
    if (!futureBattle) return false;
  }
  if (playableOnly_) {
    if (id >= Id::F01 && id <= Id::F05 && !EventBenefitRelic(id, option, true))
      return false;
    if (option == 1 &&
        (id == Id::T11 || id == Id::Y07 || id == Id::Z07 || id == Id::D06) &&
        !EventBenefitRelic(id, option, false))
      return false;
    if (option == 0) {
      for (const auto& relic : EventRelics()) {
        if (relic.source != id) continue;
        const auto* item = LookupRelic(relic.id);
        if (!item || item->support == RelicSupport::CatalogOnly ||
            item->support == RelicSupport::Partial) {
          return false;
        }
      }
    }
  }
  // 入池条件不是离开条件。例如等候删牌时金币不足，仍可离开。
  if (id == Id::T21) {
    if (players.size() != 1) return false;
    const auto& buyer = players.front();
    return option == 2 || (buyer.canAddCard && buyer.deck.size() < 4096 &&
                           buyer.gold >= (option == 0 ? 50 : 25));
  }
  const auto edit = TargetFor(id, option, 0);
  bool anyBenefit = false;
  for (const auto& p : players) {
    if (id == Id::T23 && room.phase == EventPhase::Rematch) {
      if (option ? !p.hasUncommonRelic : !p.canGainGold) return false;
    } else if (option == 0) {
      if ((id == Id::T13 && p.gold < 45) || (id == Id::Z08 && p.gold < 65) ||
          (id == Id::T14 && (p.hp < 13 || !p.canGainPotion)) ||
          (id == Id::T16 && (p.hp < 15 || !p.canGainGold)) ||
          (id == Id::D08 && p.hp < 21) ||
          (id == Id::T23 && (!p.canGainGold || !p.hasUncommonRelic)))
        return false;
    }
    if (id == Id::T08 && option == 0 && !p.hasCommonRelic) return false;
    if ((id == Id::T15 && p.hp < 16) || (id == Id::T20 && p.hp < 18) ||
        (id == Id::Y08 && (p.hp < 17 || !p.canGainGold)))
      return false;
    // “至多两张”允许提交空选择，不要求存在可升级目标。
    const bool optionalEdit =
        (id == Id::T19 && option == 1) || (id == Id::Z05 && option == 0);
    if (edit != Edit::None && !optionalEdit &&
        std::none_of(p.deck.begin(), p.deck.end(), [&](const auto& card) {
          return LegalTarget(edit, p, card, duo);
        }))
      return false;
    if (const auto offer = OfferFor(id, option, p.character)) {
      if (!p.canAddCard || p.deck.size() >= 4096 ||
          Choices(*offer, duo).size() < 3)
        return false;
    }
    if ((option == 0 &&
         (id == Id::T03 || id == Id::T17 || id == Id::T20 || id == Id::D07)) ||
        (option == 1 && (id == Id::Y01 || id == Id::Z02)))
      anyBenefit |= p.canGainGold;
    else if (id == Id::T04 && option < 2)
      anyBenefit |= p.canGainPotion;
    else
      anyBenefit = true;
  }
  return anyBenefit;
}

/***************************************************************************
  函数名称：EventRun::ResolveEventEffects
  功    能：结算事件效果。
  输入参数：room：房间标识；players：参与本局的玩家列表；targets：按选择顺序提供的目标集合；
            tradeIns：本次交易交出的遗物；random：用于候选抽取的随机源。
  返 回 值：事件结果，未取得结果时为空。
  说    明：处理过程中调用 CanTradeInRelic、EditDeck、OfferFor。
 ***************************************************************************/
std::optional<EventResult> EventRun::ResolveEventEffects(
    const EventRoom& room, const std::vector<EventPlayer>& players,
    const EventTargets& targets, const EventRelicTargets& tradeIns,
    Random& random) {
  EventResult result{room.id, room.choice, {}};
  EventRandom picks(random);
  for (const auto& p : players) {
    EventChange change{p.player};
    change.option = room.choice ? *room.choice : room.votes.at(p.player);
    const auto item = tradeIns.find(p.player);
    if (room.id == Id::T27 && change.option == 0) {
      if (item == tradeIns.end() || !CanTradeInRelic(item->second) ||
          !p.tradeableRelics.count(item->second))
        return std::nullopt;
      change.tradedRelic = item->second;
    } else if (item != tradeIns.end())
      return std::nullopt;
    const auto it = targets.find(p.player);
    const std::vector<std::size_t> empty;
    if (!EditDeck(room, p, players.size() == 2,
                  it == targets.end() ? empty : it->second, random, change))
      return std::nullopt;
    if (auto rule = OfferFor(room.id, change.option, p.character)) {
      const auto pool = Choices(*rule, players.size() == 2);
      for (int i = 0; i < rule->groups; ++i) {
        auto group = SampleDistinct(pool, 3, picks);
        if (!group) return std::nullopt;
        change.cardOffers.push_back(std::move(*group));
      }
    }
    ApplyBranch(room, p, random, change);
    if (change.goldDelta < -p.gold ||
        change.maxHpDelta > std::numeric_limits<int>::max() - p.maxHp ||
        change.goldDelta > std::numeric_limits<int>::max() - p.gold)
      return std::nullopt;
    result.changes.push_back(std::move(change));
  }
  return result;
}
}  // namespace cts::content
