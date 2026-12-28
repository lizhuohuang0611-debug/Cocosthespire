/***************************************************************************
  文件名称：BossRewards.cpp
  功    能：实现组织首领遗物奖励和牌组调整选项。
  调用关系：RelicInfo、AdventureContent、AdventureResources 引用本文件的实现，
            主要使用 CardRewards 中的声明。
  说    明：对应 BossRewards.h 的接口，文件内辅助逻辑服务于组织首领遗物奖励和牌组调整选项。
 ***************************************************************************/
#include "Content/Relics/BossRewards.h"

#include <algorithm>
#include <utility>

#include "Content/CardRewards.h"

namespace cts::content {
namespace {
using battle::RelicDefinitionId;
constexpr auto kStamp = BossRelicId(StageBoss::Mirror, 3);

/***************************************************************************
  函数名称：Exclusive
  功    能：构造独占首领遗物条目。
  输入参数：boss：当前首领；slot：目标槽位的索引；name：标识对象的名称。
  返 回 值：首领遗物信息。
  说    明：处理过程中调用 BossRelicId。
 ***************************************************************************/
constexpr BossRelicInfo Exclusive(StageBoss boss, std::uint8_t slot,
                                  std::string_view name) {
  return {BossRelicId(boss, slot), name, BossRelicPool::Exclusive, boss};
}
/***************************************************************************
  函数名称：General
  功    能：构造通用首领遗物条目。
  输入参数：number：池内编号；name：标识对象的名称。
  返 回 值：首领遗物信息。
  说    明：处理过程中调用 GeneralBossRelicId。
 ***************************************************************************/
constexpr BossRelicInfo General(std::uint8_t number, std::string_view name) {
  const auto pool = number <= 11 ? BossRelicPool::Costly : BossRelicPool::Free;
  return {GeneralBossRelicId(number), name, pool, std::nullopt};
}

/***************************************************************************
  函数名称：Contains
  功    能：包含。
  输入参数：range：范围；id：待定位的编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于游戏内容中的组织首领遗物奖励和牌组调整选项。
 ***************************************************************************/
template <class Range, class Id>
bool Contains(const Range& range, Id id) {
  return std::find(range.begin(), range.end(), id) != range.end();
}

constexpr std::size_t kDeckLimit = 4096;

/***************************************************************************
  函数名称：IsStampFormAllowed
  功    能：判断是否状态标记卡牌形态允许。
  输入参数：entry：当前记录。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 FindCardInfo、card->CanPlayForm、locked。
 ***************************************************************************/
bool IsStampFormAllowed(battle::DeckEntry entry) {
  const auto* card = FindCardInfo(entry.definition);
  if (!card || !card->CanPlayForm(entry.upgraded) ||
      card->pool == CardPool::Special || card->kind == CardKind::Status ||
      card->kind == CardKind::Curse ||
      (card->rarity == Rarity::Special && card->pool != CardPool::Event))
    return false;
  const auto locked = [](const auto& form) {
    return form.battleOnly || form.deckBound;
  };
  return !locked(card->playable->base) &&
         (!entry.upgraded || !locked(*card->playable->upgraded));
}

/***************************************************************************
  函数名称：CollectStampSlots
  功    能：收集状态标记槽位。
  输入参数：deck：玩家永久牌组。
  返 回 值：首领状态标记目标列表。
  说    明：处理过程中调用 BossStampForm。
 ***************************************************************************/
std::vector<BossStampTarget> CollectStampSlots(
    const std::vector<battle::DeckEntry>& deck) {
  std::vector<BossStampTarget> slots;
  if (deck.size() >= kDeckLimit) return slots;
  for (std::size_t i = 0; i < deck.size(); ++i) {
    if (BossStampForm(deck[i])) slots.push_back({i, deck[i]});
  }
  return slots;
}

// 存档沿用定义白名单，只从首领奖励期间锁定的牌组恢复已发下标。
/***************************************************************************
  函数名称：RestoreStampSlots
  功    能：恢复状态标记槽位。
  输入参数：offer：本次展示的奖励候选；deck：玩家永久牌组。
  返 回 值：首领状态标记目标列表。
  说    明：处理过程中调用 CollectStampSlots。
 ***************************************************************************/
std::vector<BossStampTarget> RestoreStampSlots(
    const BossRelicOffer& offer, const std::vector<battle::DeckEntry>& deck) {
  auto slots = CollectStampSlots(deck);
  slots.erase(std::remove_if(slots.begin(), slots.end(),
                             [&](const auto& slot) {
                               return !Contains(offer.stampTargets,
                                                slot.original.definition);
                             }),
              slots.end());
  return slots;
}

/***************************************************************************
  函数名称：IssuedStampForm
  功    能：取得已发放状态标记卡牌形态。
  输入参数：offer：本次展示的奖励候选；deck：玩家永久牌组；index：目标索引。
  返 回 值：牌组条目，未取得结果时为空。
  说    明：处理过程中调用 offer.stampSlots->begin、offer.stampSlots->end、BossStampForm。
 ***************************************************************************/
std::optional<battle::DeckEntry> IssuedStampForm(
    const BossRelicOffer& offer, const std::vector<battle::DeckEntry>& deck,
    std::size_t index) {
  if (offer.selected || !offer.stampSlots || deck.size() >= kDeckLimit ||
      index >= deck.size()) {
    return std::nullopt;
  }
  const auto slot =
      std::lower_bound(offer.stampSlots->begin(), offer.stampSlots->end(),
                       index, [](const auto& target, std::size_t value) {
                         return target.index < value;
                       });
  const auto entry = deck[index];
  if (slot == offer.stampSlots->end() || slot->index != index ||
      slot->original.definition != entry.definition ||
      slot->original.upgraded != entry.upgraded) {
    return std::nullopt;
  }
  return BossStampForm(entry);
}

/***************************************************************************
  类型名称：DeckTargets
  功    能：保存牌组目标集合相关的可编辑、是否有打击或防御、状态标记。
  说    明：包含 editable、hasStrikeOrDefend、stamp 字段。
 ***************************************************************************/
struct DeckTargets {
  std::size_t editable = 0;
  bool hasStrikeOrDefend = false;
  std::vector<BossStampTarget> stamp;
};

/***************************************************************************
  函数名称：InspectDeck
  功    能：取得检查牌组。
  输入参数：deck：玩家永久牌组。
  返 回 值：牌组目标集合。
  说    明：处理过程中调用 FindCardInfo、CardId、CollectStampSlots。
 ***************************************************************************/
DeckTargets InspectDeck(const std::vector<battle::DeckEntry>& deck) {
  DeckTargets result;
  for (const auto& entry : deck) {
    const auto* card = FindCardInfo(entry.definition);
    if (!card || card->pool == CardPool::Special ||
        card->pool == CardPool::Event || card->rarity == Rarity::Special ||
        card->kind == CardKind::Status || card->kind == CardKind::Curse)
      continue;

    // 现有目录中可删、可变化的永久牌范围相同，按份数计。铃铛的诅咒不计。
    ++result.editable;
    if (card->rarity == Rarity::Basic && (card->id == CardId(card->pool, 1) ||
                                          card->id == CardId(card->pool, 2))) {
      result.hasStrikeOrDefend = true;
    }
  }
  result.stamp = CollectStampSlots(deck);
  return result;
}

/***************************************************************************
  函数名称：Eligible
  功    能：符合条件。
  输入参数：id：遗物定义编号；stage：当前章节；deck：玩家永久牌组。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 GeneralBossRelicId。
 ***************************************************************************/
bool Eligible(RelicDefinitionId id, std::uint8_t stage,
              const DeckTargets& deck) {
  switch (id) {
    case GeneralBossRelicId(4):
      return stage == 1;         // 灵体外质
    case GeneralBossRelicId(1):  // 破碎金冠
    case GeneralBossRelicId(3):  // 诅咒钥匙
    case GeneralBossRelicId(13):
      return stage < 3;  // 黑星
    case GeneralBossRelicId(12):
      return deck.editable >= 3;
    case GeneralBossRelicId(14):
      return deck.editable >= 2;
    case GeneralBossRelicId(15):
      return deck.hasStrikeOrDefend;
    case kStamp:
      return !deck.stamp.empty();
    default:
      return true;
  }
}
}  // namespace

/***************************************************************************
  函数名称：BossStampForm
  功    能：取得首领状态标记卡牌形态。
  输入参数：entry：当前记录。
  返 回 值：牌组条目，未取得结果时为空。
  说    明：处理过程中调用 IsStampFormAllowed、CardId、NextCardUpgrade。
 ***************************************************************************/
std::optional<battle::DeckEntry> BossStampForm(battle::DeckEntry entry) {
  if (!IsStampFormAllowed(entry)) return std::nullopt;
  // T21 的满阶仍用独立定义及普通形态，而不是虚构一个升级布尔形态。
  if (entry.upgraded || entry.definition == CardId(CardPool::Event, 13) ||
      entry.definition == CardId(CardPool::Event, 23))
    return entry;
  const auto next = NextCardUpgrade(entry);
  return next && IsStampFormAllowed(*next) ? next : std::nullopt;
}

/***************************************************************************
  函数名称：BossRelicOffer::ValidStampSlots
  功    能：检查状态标记槽位是否合法。
  输入参数：deck：玩家永久牌组。
  返 回 值：数量列表。
  说    明：处理过程中调用 IssuedStampForm。
 ***************************************************************************/
std::vector<std::size_t> BossRelicOffer::ValidStampSlots(
    const std::vector<battle::DeckEntry>& deck) const {
  std::vector<std::size_t> result;
  if (selected || !stampSlots || deck.size() >= kDeckLimit) return result;
  for (const auto& slot : *stampSlots) {
    if (IssuedStampForm(*this, deck, slot.index)) result.push_back(slot.index);
  }
  return result;
}

/***************************************************************************
  函数名称：BossRelicCatalog
  功    能：取得首领遗物目录。
  输入参数：无。
  返 回 值：array首领遗物信息36的引用。
  说    明：处理过程中调用 Exclusive、General。
 ***************************************************************************/
const std::array<BossRelicInfo, 36>& BossRelicCatalog() {
  static constexpr std::array<BossRelicInfo, 36> catalog = {
      Exclusive(StageBoss::Taotie, 1, "赤铁臼"),
      Exclusive(StageBoss::Taotie, 2, "黑曜胃石"),
      Exclusive(StageBoss::Taotie, 3, "饥饿之口"),
      Exclusive(StageBoss::Medusa, 1, "蛇瞳"),
      Exclusive(StageBoss::Medusa, 2, "石化心脏"),
      Exclusive(StageBoss::Medusa, 3, "蛇发束带"),
      Exclusive(StageBoss::Giant, 1, "壁垒残片"),
      Exclusive(StageBoss::Giant, 2, "迟鸣钟舌"),
      Exclusive(StageBoss::Giant, 3, "巨人的枕石"),
      Exclusive(StageBoss::Mirror, 1, "镀银镜片"),
      Exclusive(StageBoss::Mirror, 2, "倒影棱镜"),
      Exclusive(StageBoss::Mirror, 3, "仿制印章"),
      Exclusive(StageBoss::Minotaur, 1, "断角"),
      Exclusive(StageBoss::Minotaur, 2, "狂怒战旗"),
      Exclusive(StageBoss::Minotaur, 3, "破绽战斧"),
      Exclusive(StageBoss::Angel, 1, "破碎冠冕"),
      Exclusive(StageBoss::Angel, 2, "审判之羽"),
      Exclusive(StageBoss::Angel, 3, "洁白圣衣"), General(1, "破碎金冠"),
      General(2, "咖啡滤杯"), General(3, "诅咒钥匙"), General(4, "灵体外质"),
      General(5, "融合之锤"), General(6, "贤者之石"),
      // BG07 已移除，不复用编号。
      General(8, "添水"), General(9, "天鹅绒颈圈"), General(10, "异蛇之眼"),
      General(11, "召唤铃铛"), General(12, "星盘"), General(13, "黑星"),
      General(14, "空鸟笼"), General(15, "潘多拉魔盒"),
      General(16, "符文金字塔"), General(17, "神圣树皮"),
      General(18, "奴隶贩子颈环"), General(19, "小屋子")};
  return catalog;
}

/***************************************************************************
  函数名称：FindBossRelicInfo
  功    能：查找首领遗物信息。
  输入参数：id：遗物定义编号。
  返 回 值：首领遗物信息指针，未找到时返回 nullptr。
  说    明：处理过程中调用 BossRelicCatalog。
 ***************************************************************************/
const BossRelicInfo* FindBossRelicInfo(RelicDefinitionId id) {
  for (const auto& entry : BossRelicCatalog()) {
    if (entry.id == id) return &entry;
  }
  return nullptr;
}

/***************************************************************************
  函数名称：BossRewards::StageIndex
  功    能：取得章节索引。
  输入参数：boss：当前首领。
  返 回 值：数量，未取得结果时为空。
  说    明：处理过程中调用 StageBosses。
 ***************************************************************************/
std::optional<std::size_t> BossRewards::StageIndex(StageBoss boss) const {
  for (const auto& info : StageBosses()) {
    if (info.boss != boss) continue;
    const std::size_t index = info.stage - 1;
    if (history_[index] && history_[index]->boss != boss) return std::nullopt;
    if (cards_[index] && cards_[index]->boss != boss) return std::nullopt;
    if (index && (!history_[index - 1] || !history_[index - 1]->selected))
      return std::nullopt;
    return index;
  }
  return std::nullopt;  // 最终巨龙和未知编号均不结算。
}

/***************************************************************************
  函数名称：BossRewards::Preview
  功    能：查询首领奖励的预览信息。
  输入参数：boss：当前首领。
  返 回 值：首领奖励预览，未取得结果时为空。
  说    明：处理过程中调用 StageIndex、GeneralBossRelicId。
 ***************************************************************************/
std::optional<BossRewardPreview> BossRewards::Preview(StageBoss boss) const {
  const auto index = StageIndex(boss);
  if (!index) return std::nullopt;
  BossRewardPreview result;
  // 当前这次是在选遗物之前结算，不能被刚选的遗物倒推修改。
  for (std::size_t i = 0; i < *index; ++i) {
    const auto relic = history_[i]->selected;
    if (relic == GeneralBossRelicId(1)) result.rareCardChoices = 1;
    if (relic == GeneralBossRelicId(4)) result.gold = 0;
  }
  return result;
}

/***************************************************************************
  函数名称：BossRewards::OpenCards
  功    能：计算首领牌候选奖励中的打开卡牌。
  输入参数：boss：当前首领；character：角色定义编号；multiplayer：是否为联机模式；
            random：用于候选抽取的随机源。
  返 回 值：首领牌候选奖励指针，未找到时返回 nullptr。
  说    明：处理过程中调用 StageIndex、Preview、SampleDistinct。
 ***************************************************************************/
const BossCardOffer* BossRewards::OpenCards(StageBoss boss, CardPool character,
                                            bool multiplayer,
                                            battle::DecisionRandom& random) {
  const auto index = StageIndex(boss);
  if (!index) return nullptr;
  auto& record = cards_[*index];
  if (record) return &*record;
  if (history_[*index] || character == CardPool::Colorless ||
      character == CardPool::Special) {
    return nullptr;
  }
  const auto count = Preview(boss)->rareCardChoices;
  auto picks = SampleDistinct(RewardCards(character, multiplayer, Rarity::Rare),
                              count, random);
  if (!picks) return nullptr;
  record = BossCardOffer{boss, std::move(*picks), false, std::nullopt};
  return &*record;
}

/***************************************************************************
  函数名称：BossRewards::ResolveCards
  功    能：结算卡牌。
  输入参数：boss：当前首领；index：目标索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 StageIndex、FindCardInfo、card->CanPlayForm。
 ***************************************************************************/
bool BossRewards::ResolveCards(StageBoss boss,
                               std::optional<std::size_t> index) {
  const auto stage = StageIndex(boss);
  if (!stage) return false;
  auto& record = cards_[*stage];
  if (!record || record->resolved ||
      (index && *index >= record->choices.size()))
    return false;
  if (index) {
    const auto& choice = record->choices[*index];
    const auto* card = FindCardInfo(choice.definition);
    if (!card || !card->CanPlayForm(choice.upgraded)) return false;
  }
  record->resolved = true;
  record->selected = index;
  return true;
}

/***************************************************************************
  函数名称：BossRewards::Issued
  功    能：取得已发放。
  输入参数：boss：当前首领。
  返 回 值：首领遗物候选指针，未找到时返回 nullptr。
  说    明：处理过程中调用 StageIndex。
 ***************************************************************************/
const BossRelicOffer* BossRewards::Issued(StageBoss boss) const {
  const auto index = StageIndex(boss);
  if (!index || !history_[*index]) return nullptr;
  return &*history_[*index];
}

/***************************************************************************
  函数名称：BossRewards::HasSeen
  功    能：检查是否存在已见过。
  输入参数：id：遗物定义编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 Contains。
 ***************************************************************************/
bool BossRewards::HasSeen(RelicDefinitionId id) const {
  for (const auto& offer : history_) {
    if (offer && Contains(offer->relics, id)) return true;
  }
  return false;
}

/***************************************************************************
  函数名称：BossRewards::Open
  功    能：为当前首领战生成遗物候选。
  输入参数：boss：当前首领；deck：玩家永久牌组；random：用于候选抽取的随机源；unavailable：不可用。
  返 回 值：借用奖励候选指针，无法开放时返回 nullptr。
  说    明：根据首领、牌组及不可用遗物限制生成选项。
 ***************************************************************************/
const BossRelicOffer* BossRewards::Open(
    StageBoss boss, const std::vector<battle::DeckEntry>& deck,
    battle::DecisionRandom& random,
    const std::vector<RelicDefinitionId>& unavailable) {
  const auto index = StageIndex(boss);
  if (!index) return nullptr;
  if (cards_[*index] && !cards_[*index]->resolved) return nullptr;
  auto& record = history_[*index];
  if (record) {
    if (!record->stampSlots && !record->selected &&
        Contains(record->relics, kStamp)) {
      record->stampSlots = RestoreStampSlots(*record, deck);
    }
    return &*record;
  }

  auto targets = InspectDeck(deck);
  std::array<std::vector<RelicDefinitionId>, 3> pools;
  for (const auto& entry : BossRelicCatalog()) {
    if (entry.boss && *entry.boss != boss) continue;
    if (HasSeen(entry.id) || Contains(unavailable, entry.id) ||
        !Eligible(entry.id, static_cast<std::uint8_t>(*index + 1), targets))
      continue;
    pools[static_cast<std::size_t>(entry.pool)].push_back(entry.id);
  }
  // 三栏齐备才推进随机流。一次性保存整个展示，未选中的两件也立即算已见。
  for (const auto& pool : pools) {
    if (pool.empty()) return nullptr;
  }
  BossRelicOffer offer{boss, {}, {}, std::nullopt, std::nullopt};
  for (std::size_t i = 0; i < pools.size(); ++i) {
    const auto pick =
        random.uniformIndex(static_cast<std::uint32_t>(pools[i].size()));
    if (pick >= pools[i].size()) return nullptr;
    offer.relics[i] = pools[i][pick];
  }
  if (offer.relics[2] == kStamp) {
    for (const auto& slot : targets.stamp) {
      if (!Contains(offer.stampTargets, slot.original.definition)) {
        offer.stampTargets.push_back(slot.original.definition);
      }
    }
    offer.stampSlots = std::move(targets.stamp);
  }
  record = std::move(offer);
  return &*record;
}

/***************************************************************************
  函数名称：BossRewards::Choose
  功    能：确认首领遗物及目标牌。
  输入参数：boss：当前首领；relic：遗物；deck：玩家永久牌组；stampTarget：状态标记目标。
  返 回 值：选择结果，选项无效时为空。
  说    明：检查候选及相关牌组目标。
 ***************************************************************************/
std::optional<BossRelicChoice> BossRewards::Choose(
    StageBoss boss, RelicDefinitionId relic,
    const std::vector<battle::DeckEntry>& deck,
    std::optional<std::size_t> stampTarget) {
  const auto index = StageIndex(boss);
  if (!index) return std::nullopt;
  auto& record = history_[*index];
  if (!record || record->selected || !Contains(record->relics, relic))
    return std::nullopt;
  if ((relic == kStamp) != stampTarget.has_value()) return std::nullopt;
  BossRelicChoice choice{relic, std::nullopt};
  if (stampTarget) {
    choice.upgradedCopy = IssuedStampForm(*record, deck, *stampTarget);
    if (!choice.upgradedCopy) return std::nullopt;
  }
  record->selected = relic;
  return choice;
}

}  // namespace cts::content
