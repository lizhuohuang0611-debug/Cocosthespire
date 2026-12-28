/***************************************************************************
  文件名称：AncientRelics.cpp
  功    能：实现组织先古遗物候选、预览和选择确认。
  调用关系：RelicInfo、RelicPool、AncientPlayableTests 引用本文件的实现，
            主要使用 CardRewards、RelicRegistry、RelicPool 中的声明。
  说    明：对应 AncientRelics.h 的接口，文件内辅助逻辑服务于组织先古遗物候选、预览和选择确认。
 ***************************************************************************/
#include "Content/Relics/AncientRelics.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <set>
#include <utility>

#include "Content/CardRewards.h"
#include "Content/Relics/RelicRegistry.h"
#include "Content/Relics/RelicPool.h"

namespace cts::content {
using namespace ancient;
using battle::DecisionRandom;
using battle::DeckEntry;
using battle::RelicDefinitionId;

/***************************************************************************
  函数名称：AncientPools
  功    能：取得先古遗物候选池。
  输入参数：无。
  返 回 值：array先古遗物候选池3的引用。
  说    明：用于游戏内容中的组织先古遗物候选、预览和选择确认。
 ***************************************************************************/
const std::array<AncientPool, 3>& AncientPools() {
  static constexpr std::array<AncientPool, 3> pools = {
      AncientPool{{
          {A01, "旧书页", "两组罕见角色牌三选一，可分别跳过"},
          {A02, "遗物匣", "获得展示的常规遗物"},
          {A03, "无字书", "从三张无色牌中获得一张"},
          {A04, "金色书页", "获得展示的稀有角色牌"},
          {A05, "精装手册", "两组已升级普通角色牌三选一，可分别跳过"},
          {A06, "复写纸", "复制全部初始牌，当前和最大生命各增加 30"},
          {A07, "磨损的剑柄", "获得究极打击"},
          {A08, "磨损的盾牌", "获得究极防御"},
      }},
      AncientPool{{
          {B01, "橡皮擦", "删除一张初始牌", 0, 0, 1},
          {B02, "染色剂", "变化一张初始牌", 0, 0, 1},
          {B03, "剪刀", "删除两张初始牌", 0, 15, 2},
          {B04, "试剂瓶", "独立变化两张初始牌", 15, 0, 2},
          {B05, "修订稿", "删除一张初始牌，变化另一张", 0, 5, 2},
          {B06, "磨刀石", "升级一张初始牌", 0, 0, 1},
          {B07, "双面砥石", "升级两张初始牌", 20, 0, 2},
          {B08, "基础训练手册", "删除独特初始牌，升级全部打击和防御", 30},
      }},
      AncientPool{{
          {C01, "钱袋", "获得 150 金币"},
          {C02, "悬赏令", "每次击败精英额外获得 50 金币"},
          {C03, "备用钥匙", "常规宝箱展示两件常规遗物，至多选一件"},
          {C04, "补给箱", "获得一瓶罕见药水，每次打开常规宝箱获得 35 金币"},
          {C05, "会员卡", "商店删牌基础价格降至 25 金币"},
          {C06, "批注本",
           "跳过普通或精英战后选牌后，后续此类奖励全部升级直到拿牌"},
          {C07, "余温石", "每次火堆休息额外增加 7 点最大生命"},
          {C08, "随身药箱", "增加一个药水栏，每张常规地图入口获得一瓶普通药水"},
      }},
  };
  return pools;
}

namespace {

/***************************************************************************
  函数名称：Roll
  功    能：取得随机抽取。
  输入参数：random：用于候选抽取的随机源；count：本次处理的数量。
  返 回 值：数量，未取得结果时为空。
  说    明：处理过程中调用 random.uniformIndex。
 ***************************************************************************/
std::optional<std::size_t> Roll(DecisionRandom& random, std::size_t count) {
  if (!count || count > std::numeric_limits<std::uint32_t>::max())
    return std::nullopt;
  const auto index = random.uniformIndex(static_cast<std::uint32_t>(count));
  if (index >= count) return std::nullopt;
  return index;
}

/***************************************************************************
  函数名称：ValidRegularPool
  功    能：检查常规候选池是否合法。
  输入参数：regular：常规候选。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 LookupRelic。
 ***************************************************************************/
bool ValidRegularPool(const std::vector<RegularRelicCandidate>& regular) {
  std::set<RelicDefinitionId> ids;
  for (const auto& item : regular) {
    const auto id = static_cast<std::uint32_t>(item.id);
    if (!id || !ids.insert(item.id).second || item.id == kRelicPlaceholder)
      return false;
    const auto* info = LookupRelic(item.id);
    // 保留旧版调用方自有的低位常规编号，项目分段则必须来自已登记的常规池。
    if (!info && id >= 1000) return false;
    if (info &&
        (info->family != RelicFamily::Regular || info->rarity != item.rarity))
      return false;
    if (item.rarity != Rarity::Common && item.rarity != Rarity::Uncommon &&
        item.rarity != Rarity::Rare)
      return false;
  }
  return !regular.empty();
}

/***************************************************************************
  函数名称：Playable
  功    能：可执行。
  输入参数：entry：当前记录。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 card && card->CanPlayForm(entry.upgraded) 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool Playable(DeckEntry entry) {
  const auto* card = FindCardInfo(entry.definition);
  return card && card->CanPlayForm(entry.upgraded);
}

/***************************************************************************
  函数名称：FilterForms
  功    能：取得筛选形态。
  输入参数：cards：参与处理的卡牌集合；playable：是否具有可执行定义。
  返 回 值：牌组条目列表。
  说    明：用于游戏内容中的组织先古遗物候选、预览和选择确认。
 ***************************************************************************/
std::vector<DeckEntry> FilterForms(std::vector<DeckEntry> cards,
                                   bool playable) {
  if (playable) {
    cards.erase(std::remove_if(cards.begin(), cards.end(),
                               [](auto entry) { return !Playable(entry); }),
                cards.end());
  }
  return cards;
}

/***************************************************************************
  函数名称：PreviewPool
  功    能：取得预览候选池。
  输入参数：id：遗物定义编号；character：角色定义编号；multiplayer：是否为联机模式；
            playable：是否具有可执行定义。
  返 回 值：牌组条目列表。
  说    明：处理过程中调用 FilterForms、RewardCards、PlayableRewardCards。
 ***************************************************************************/
std::vector<DeckEntry> PreviewPool(RelicDefinitionId id, CardPool character,
                                   bool multiplayer, bool playable) {
  if (id == A03)
    return FilterForms(RewardCards(CardPool::Colorless, multiplayer), playable);
  const auto rarity = id == A01   ? Rarity::Uncommon
                      : id == A04 ? Rarity::Rare
                                  : Rarity::Common;
  if (playable)
    return PlayableRewardCards(character, multiplayer, rarity, id == A05);
  auto cards = RewardCards(character, multiplayer, rarity);
  if (id == A05)
    for (auto& card : cards) card.upgraded = true;
  return cards;
}

/***************************************************************************
  函数名称：FixedGift
  功    能：取得固定礼物。
  输入参数：id：遗物定义编号。
  返 回 值：对应的永久牌组条目。
  说    明：处理过程中调用 CardId。
 ***************************************************************************/
DeckEntry FixedGift(RelicDefinitionId id) {
  return {CardId(CardPool::Colorless, id == A07 ? 53 : 52), false};
}

/***************************************************************************
  函数名称：StrikeOrDefend
  功    能：打击或防御。
  输入参数：entry：当前记录；character：角色定义编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 CardId。
 ***************************************************************************/
bool StrikeOrDefend(DeckEntry entry, CardPool character) {
  return entry.definition == CardId(character, 1) ||
         entry.definition == CardId(character, 2);
}

/***************************************************************************
  函数名称：Unavailable
  功    能：取得不可用。
  输入参数：character：角色定义编号；multiplayer：是否为联机模式；starters：初始牌；
            hasRegular：是否有常规。
  返 回 值：集合遗物定义编号。
  说    明：处理过程中调用 PreviewPool、Playable、FixedGift。
 ***************************************************************************/
std::set<RelicDefinitionId> Unavailable(CardPool character, bool multiplayer,
                                        const std::vector<DeckEntry>& starters,
                                        bool hasRegular) {
  std::set<RelicDefinitionId> excluded;
  if (!hasRegular) excluded.insert(A02);
  for (auto id : {A01, A03, A04, A05}) {
    // 目录中每个定义只出现一次；跨组可重复，A04 只展示一张。
    const auto cards = PreviewPool(id, character, multiplayer, true);
    if (cards.size() < (id == A04 ? 1u : 3u)) excluded.insert(id);
  }
  for (auto id : {A07, A08})
    if (!Playable(FixedGift(id))) excluded.insert(id);

  // B 项按原始牌组下标任选，所有可指定的实例都必须能兑现，预检不掷变化结果。
  std::set<battle::CardDefinitionId> checked;
  for (const auto& entry : starters) {
    if (!checked.insert(entry.definition).second) continue;
    if (FilterForms(TransformCandidates(entry.definition, multiplayer), true)
            .empty()) {
      excluded.insert({B02, B04, B05});
    }
    if (!NextCardUpgrade(entry)) {
      excluded.insert({B06, B07});
      if (StrikeOrDefend(entry, character)) excluded.insert(B08);
    }
  }
  return excluded;
}

/***************************************************************************
  函数名称：AdjustStarters
  功    能：调整初始牌。
  输入参数：result：上一步的处理结果，通过引用传入；indices：数量列表参数；character：角色定义编号；
            multiplayer：是否为联机模式；playable：是否具有可执行定义；
            random：用于候选抽取的随机源。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 FilterForms、TransformCandidates、Roll。
 ***************************************************************************/
bool AdjustStarters(AncientResult& result,
                    const std::vector<std::size_t>& indices, CardPool character,
                    bool multiplayer, bool playable, DecisionRandom& random) {
  const auto id = result.id;
  auto& deck = result.deck;
  // 先按原始下标变化，最后删除，避免 B05 的删除使另一张牌错位。
  if (id == B02 || id == B04 || id == B05) {
    for (std::size_t i = id == B05 ? 1 : 0; i < indices.size(); ++i) {
      auto& entry = deck[indices[i]];
      const auto pool = FilterForms(
          TransformCandidates(entry.definition, multiplayer), playable);
      const auto index = Roll(random, pool.size());
      if (!index) return false;
      entry = pool[*index];
    }
  }
  if (id == B01 || id == B05) {
    deck.erase(deck.begin() + indices[0]);
  } else if (id == B03) {
    deck.erase(deck.begin() + std::max(indices[0], indices[1]));
    deck.erase(deck.begin() + std::min(indices[0], indices[1]));
  } else if (id == B06 || id == B07) {
    for (auto index : indices) deck[index].upgraded = true;
  } else if (id == B08) {
    deck.erase(std::remove_if(deck.begin(), deck.end(),
                              [character](const DeckEntry& entry) {
                                return !StrikeOrDefend(entry, character);
                              }),
               deck.end());
    for (auto& entry : deck) entry.upgraded = true;
  }
  return true;
}

}  // namespace

/***************************************************************************
  函数名称：AncientOffer::AncientOffer
  功    能：初始化 AncientOffer 对象，接收角色、联机、可执行。
  输入参数：character：角色定义编号；multiplayer：是否为联机模式；playable：是否具有可执行定义。
  返 回 值：无。
  说    明：由 AncientOffer 提供，使用当前实例的状态。
 ***************************************************************************/
AncientOffer::AncientOffer(CardPool character, bool multiplayer, bool playable)
    : character_(character),
      multiplayer_(multiplayer),
      playable_(playable),
      starters_(StarterDeck(character)) {}

/***************************************************************************
  函数名称：AncientOffer::DrawPlayable
  功    能：抽牌可执行。
  输入参数：character：角色定义编号；multiplayer：是否为联机模式；random：用于候选抽取的随机源。
  返 回 值：先古遗物候选奖励，未取得结果时为空。
  说    明：处理过程中调用 offer.Prepare。
 ***************************************************************************/
std::optional<AncientOffer> AncientOffer::DrawPlayable(CardPool character,
                                                       bool multiplayer,
                                                       DecisionRandom& random) {
  AncientOffer offer(character, multiplayer, true);
  const auto& deck = offer.starters_;
  if (deck.empty() || !std::all_of(deck.begin(), deck.end(), Playable))
    return std::nullopt;
  const RelicSet owned;
  const auto regular =
      RelicPool{}.Candidates({character, deck, owned}, RelicSource::Regular);
  if (!offer.Prepare(random, regular)) return std::nullopt;
  return offer;
}

/***************************************************************************
  函数名称：AncientOffer::Draw
  功    能：抽取先古遗物及关联候选。
  输入参数：character：角色定义编号；multiplayer：是否为联机模式；random：用于候选抽取的随机源；
            regular：常规候选。
  返 回 值：先古选择预览，无法生成时为空。
  说    明：结合角色、联机模式和常规遗物候选进行抽取。
 ***************************************************************************/
std::optional<AncientOffer> AncientOffer::Draw(
    CardPool character, bool multiplayer, DecisionRandom& random,
    const std::vector<RegularRelicCandidate>& regular) {
  AncientOffer offer(character, multiplayer, false);
  if (offer.starters_.empty() || !offer.Prepare(random, regular))
    return std::nullopt;
  return offer;
}

/***************************************************************************
  函数名称：AncientOffer::Prepare
  功    能：准备。
  输入参数：random：用于候选抽取的随机源；regular：常规候选。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 Unavailable、AncientPools、Roll。
 ***************************************************************************/
bool AncientOffer::Prepare(DecisionRandom& random,
                           const std::vector<RegularRelicCandidate>& regular) {
  const auto excluded = playable_ ? Unavailable(character_, multiplayer_,
                                                starters_, !regular.empty())
                                  : std::set<RelicDefinitionId>{};
  // A、C 都不收费。按原编号压缩后每池只抽一次，再揭示 A 项内容。
  for (std::size_t i = 0; i < preview_.candidates.size(); ++i) {
    auto pool = AncientPools()[i];
    const auto end = std::remove_if(
        pool.begin(), pool.end(),
        [&](const auto& item) { return excluded.count(item.id) != 0; });
    const auto index = Roll(random, end - pool.begin());
    if (!index) return false;
    preview_.candidates[i] = pool[*index];
  }

  const auto id = preview_.candidates[0].id;
  if (id == A02) {
    if (!ValidRegularPool(regular)) return false;
    for (const auto& candidate : regular) {
      const auto* info = FindRelicInfo(candidate.id);
      if (info && info->character && info->character != character_)
        return false;
    }
    const auto index = Roll(random, regular.size());
    if (!index) return false;
    preview_.shownRelic = regular[*index].id;
  } else if (id == A06) {
    preview_.gifts = starters_;
  } else if (id == A07 || id == A08) {
    preview_.gifts.push_back(FixedGift(id));
  } else {
    const auto pool = PreviewPool(id, character_, multiplayer_, playable_);
    if (id == A04) {
      const auto index = Roll(random, pool.size());
      if (!index) return false;
      preview_.gifts.push_back(pool[*index]);
    } else {
      preview_.groups.resize(id == A03 ? 1 : 2);
      for (auto& group : preview_.groups) {
        const auto picks = SampleDistinct(pool, group.size(), random);
        if (!picks) return false;
        std::copy(picks->begin(), picks->end(), group.begin());
      }
    }
  }
  return true;
}

/***************************************************************************
  函数名称：AncientOffer::CanConfirm
  功    能：判断能否确认。
  输入参数：choice：本次选择；hp：当前生命值；maxHp：生命上限。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 preview_.CanSkipGroups。
 ***************************************************************************/
bool AncientOffer::CanConfirm(const AncientChoice& choice, int hp,
                              int maxHp) const {
  const auto id = choice.id;
  const auto& candidates = preview_.candidates;
  const auto it =
      std::find_if(candidates.begin(), candidates.end(),
                   [id](const auto& item) { return item.id == id; });
  if (starters_.empty() || it == candidates.end() || hp > maxHp ||
      hp <= it->hpCost || maxHp <= it->maxHpCost ||
      (id == A06 && maxHp > std::numeric_limits<int>::max() - 30)) {
    return false;
  }
  const auto& indices = choice.starters;
  if (indices.size() != it->starterCount ||
      (indices.size() == 2 && indices[0] == indices[1])) {
    return false;
  }
  for (auto index : indices)
    if (index >= starters_.size()) return false;
  const bool takeA = id == candidates[0].id;
  if (choice.picks.size() != (takeA ? preview_.groups.size() : 0)) return false;
  for (std::size_t i = 0; i < choice.picks.size(); ++i) {
    const auto pick = choice.picks[i];
    if (pick ? *pick >= preview_.groups[i].size() : !preview_.CanSkipGroups())
      return false;
  }
  return true;
}

/***************************************************************************
  函数名称：AncientOffer::Confirm
  功    能：根据预览确认先古遗物选择。
  输入参数：choice：本次选择；hp：当前生命值；maxHp：生命上限；random：用于候选抽取的随机源。
  返 回 值：可应用的选择结果，条件不符时为空。
  说    明：按选择内容、生命值及上限校验代价。
 ***************************************************************************/
std::optional<AncientResult> AncientOffer::Confirm(const AncientChoice& choice,
                                                   int hp, int maxHp,
                                                   DecisionRandom& random) {
  if (!CanConfirm(choice, hp, maxHp)) return std::nullopt;
  const auto id = choice.id;
  const auto& candidates = preview_.candidates;
  const auto it =
      std::find_if(candidates.begin(), candidates.end(),
                   [id](const auto& item) { return item.id == id; });
  const bool takeA = id == candidates[0].id;
  maxHp -= it->maxHpCost;
  AncientResult result{id, starters_, std::min(hp - it->hpCost, maxHp), maxHp};
  result.shownRelic = preview_.shownRelic;
  if (takeA) {
    result.gainedRelic = preview_.shownRelic;
    result.deck.insert(result.deck.end(), preview_.gifts.begin(),
                       preview_.gifts.end());
    if (id == A06) {
      result.hp += 30;
      result.maxHp += 30;
    }
    for (std::size_t i = 0; i < choice.picks.size(); ++i) {
      const auto pick = choice.picks[i];
      if (pick) result.deck.push_back(preview_.groups[i][*pick]);
    }
  } else if (id == candidates[1].id) {
    if (!AdjustStarters(result, choice.starters, character_, multiplayer_,
                        playable_, random))
      return std::nullopt;
  } else if (id == C01) {
    result.goldBonus = 150;
  } else if (id == C04) {
    result.potionRequest = Rarity::Uncommon;
  } else if (id == C08) {
    result.extraPotionSlots = 1;
  }
  if (playable_ && !result.HasPlayableDeck()) return std::nullopt;
  starters_.clear();  // 消耗本次选择权；失败路径既不改初始牌，也不锁死选择。
  return result;
}

/***************************************************************************
  函数名称：AncientResult::HasPlayableDeck
  功    能：检查是否存在可执行牌组。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：由 AncientResult 提供，使用当前实例的状态。
 ***************************************************************************/
bool AncientResult::HasPlayableDeck() const {
  return std::all_of(deck.begin(), deck.end(), Playable);
}

/***************************************************************************
  函数名称：AncientEventBonus
  功    能：取得先古遗物事件加成。
  输入参数：id：遗物定义编号；event：当前事件。
  返 回 值：先古遗物加成。
  说    明：用于游戏内容中的组织先古遗物候选、预览和选择确认。
 ***************************************************************************/
AncientBonus AncientEventBonus(RelicDefinitionId id, AncientEvent event) {
  if (id == C02 && event == AncientEvent::EliteVictory) return {50, 0};
  if (id == C04 && event == AncientEvent::RegularChest) return {35, 0};
  if (id == C07 && event == AncientEvent::Rest) return {0, 7};
  return {};  // 正常掉落、休息回血等仍按原节点规则计算。
}

/***************************************************************************
  函数名称：AncientRemovalPrice
  功    能：取得先古遗物移除价格。
  输入参数：id：遗物定义编号；priorPurchases：prior购买。
  返 回 值：数值，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
 ***************************************************************************/
std::optional<int> AncientRemovalPrice(RelicDefinitionId id,
                                       int priorPurchases) {
  const int base = id == C05 ? 25 : 75;
  if (priorPurchases < 0 ||
      priorPurchases > (std::numeric_limits<int>::max() - base) / 25) {
    return std::nullopt;
  }
  return base + 25 * priorPurchases;
}

/***************************************************************************
  函数名称：AncientMapPotion
  功    能：取得先古遗物地图药水。
  输入参数：id：遗物定义编号；mapNumber：地图编号；firstEntry：是否首个条目。
  返 回 值：稀有度，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
 ***************************************************************************/
std::optional<Rarity> AncientMapPotion(RelicDefinitionId id, int mapNumber,
                                       bool firstEntry) {
  if (id == C08 && firstEntry && mapNumber >= 1 && mapNumber <= 3)
    return Rarity::Common;
  return std::nullopt;
}

/***************************************************************************
  函数名称：DrawC03Chest
  功    能：抽牌C03宝箱。
  输入参数：regular：常规候选；random：用于候选抽取的随机源。
  返 回 值：array遗物定义编号2，未取得结果时为空。
  说    明：处理过程中调用 ValidRegularPool、DrawRegularRelic。
 ***************************************************************************/
std::optional<std::array<RelicDefinitionId, 2>> DrawC03Chest(
    const std::vector<RegularRelicCandidate>& regular, DecisionRandom& random) {
  if (!regular.empty() && !ValidRegularPool(regular)) return std::nullopt;
  auto remaining = regular;
  std::array<RelicDefinitionId, 2> shown{};
  for (auto& id : shown) {
    const auto pick = DrawRegularRelic(RelicRoom::Chest, remaining, random);
    if (!pick) return std::nullopt;
    id = *pick;
    remaining.erase(std::remove_if(remaining.begin(), remaining.end(),
                                   [id](const auto& item) {
                                     return item.id == id ||
                                            (id == CommonRelic(29) &&
                                             item.id == UncommonRelic(26)) ||
                                            (id == UncommonRelic(26) &&
                                             item.id == CommonRelic(29));
                                   }),
                    remaining.end());
  }
  return shown;
}

/***************************************************************************
  函数名称：PrepareAncientReward
  功    能：准备先古遗物奖励。
  输入参数：id：遗物定义编号；event：当前事件；pending：是否当前等待的选择请求；cards：参与处理的卡牌集合。
  返 回 值：先古遗物牌奖励。
  说    明：处理过程中调用 FindCardInfo。
 ***************************************************************************/
AncientCardReward PrepareAncientReward(RelicDefinitionId id, AncientEvent event,
                                       bool pending,
                                       std::vector<DeckEntry> cards) {
  if (id != C06 || (event != AncientEvent::NormalVictory &&
                    event != AncientEvent::EliteVictory)) {
    return {std::move(cards), pending, pending};
  }
  if (pending) {
    for (auto& entry : cards) {
      const auto* card = FindCardInfo(entry.definition);
      if (card && card->upgradedCost) entry.upgraded = true;
    }
  }
  return {std::move(cards), true, false};
}

}  // namespace cts::content
