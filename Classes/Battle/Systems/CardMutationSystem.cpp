/***************************************************************************
  文件名称：CardMutationSystem.cpp
  功    能：实现生成、复制和变换本场卡牌实例。
  调用关系：由RuntimeEffectSystem的行为在真实执行时调用。
  说    明：所有写入先在战斗副本完成，成功才提交实例、牌区、随机流等相关字段。
 ***************************************************************************/
#include "Battle/Systems/CardMutationSystem.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <set>
#include <utility>

#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/ContentAssembly.h"
#include "Model/BattleState.h"

namespace cts::battle {
namespace {
constexpr std::size_t kMaxBatch = 128;

/***************************************************************************
  函数名称：ValidDestination
  功    能：检查去向是否合法。
  输入参数：zone：指定的牌区。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战斗规则中的生成、复制和变换本场卡牌实例。
 ***************************************************************************/
bool ValidDestination(CardZone zone) {
  return zone == CardZone::Hand || zone == CardZone::Draw ||
         zone == CardZone::Discard;
}
/***************************************************************************
  函数名称：Definition
  功    能：查找对应的卡牌定义。
  输入参数：registry：供查找定义和规则的内容注册表；entry：当前记录。
  返 回 值：包含费用、目标规则和效果的卡牌定义指针。
  说    明：处理过程中调用 registry.findCard。
 ***************************************************************************/
const CardDefinition* Definition(const ContentRegistry& registry,
                                 const CardGenerationEntry& entry) {
  const auto* def = registry.findCard(entry.definition);
  return def && def->id == entry.definition &&
                 (!entry.upgraded || def->upgraded)
             ? def
             : nullptr;
}
/***************************************************************************
  函数名称：Form
  功    能：取得卡牌形态。
  输入参数：def：定义；upgraded：是否使用升级形态。
  返 回 值：对应形态的费用和效果配置的引用。
  说    明：用于战斗规则中的生成、复制和变换本场卡牌实例。
 ***************************************************************************/
const CardForm& Form(const CardDefinition& def, bool upgraded) {
  return upgraded ? *def.upgraded : def.base;
}

/***************************************************************************
  函数名称：RegisterDefinition
  功    能：验证完整卡牌形态并在本场登记可信定义副本。
  输入参数：state：战斗状态，通过引用传入；registry：供查找定义和规则的内容注册表；entry：当前记录。
  返 回 值：本场定义副本，失败为nullptr。
  说    明：不递归预执行效果；新定义只有真实造牌/变牌时才加入。
 ***************************************************************************/
const CardDefinition* RegisterDefinition(BattleState& state,
                                         const ContentRegistry& registry,
                                         const CardGenerationEntry& entry) {
  const auto* def = Definition(registry, entry);
  if (!def) return nullptr;
  const auto it = std::find_if(
      state.generatedCardDefinitions.begin(),
      state.generatedCardDefinitions.end(),
      [&](const auto& card) { return card.id == entry.definition; });
  if (it != state.generatedCardDefinitions.end()) {
    return !entry.upgraded || it->upgraded ? &*it : nullptr;
  }
  if (!ContentAssembly::ValidateCardDefinition(*def, registry)) return nullptr;
  state.generatedCardDefinitions.push_back(*def);
  return &state.generatedCardDefinitions.back();
}

/***************************************************************************
  函数名称：RecordCardChange
  功    能：记录牌变化。
  输入参数：staged：暂存的结算数据；player：玩家状态；card：卡牌实例；form：卡牌当前形态；
            zone：指定的牌区；reportHidden：是否报告隐藏牌区的变化；previous：上一，
            默认为 std::nullopt。
  返 回 值：无。
  说    明：处理过程中调用 CardCostSystem::Project、CardCostSystem::Quote、staged.events.RecordCardChange。
 ***************************************************************************/
void RecordCardChange(BattleState& staged, const PlayerState& player,
                      const CardInstance& card, const CardForm& form,
                      CardZone zone, bool reportHidden,
                      std::optional<DeckEntry> previous = std::nullopt) {
  if (zone == CardZone::Draw && !reportHidden) return;
  if (previous && previous->definition == card.definition &&
      previous->upgraded == card.upgraded)
    return;
  const auto kind =
      previous ? CardChangeKind::Transformed : CardChangeKind::Acquired;
  const auto view = CardCostSystem::Project(
      card, form, CardCostSystem::Quote(player, card, form, &staged));
  staged.events.RecordCardChange({player.player, kind, view, zone, previous},
                                 reportHidden);
}

/***************************************************************************
  函数名称：PublicZone
  功    能：取得公开牌区。
  输入参数：piles：玩家各牌区中的实例列表；id：卡牌实例编号。
  返 回 值：牌区。
  说    明：处理过程中调用 contains。
 ***************************************************************************/
CardZone PublicZone(const CardPiles& piles, CardInstanceId id) {
  const auto contains = [id](const auto& zone) {
    return std::find(zone.begin(), zone.end(), id) != zone.end();
  };
  if (contains(piles.hand)) return CardZone::Hand;
  if (contains(piles.discard)) return CardZone::Discard;
  if (contains(piles.exhaust)) return CardZone::Exhaust;
  // 调用方已验证归属并排除结算中的牌。
  return CardZone::Draw;
}

/***************************************************************************
  函数名称：ReplaceInstance
  功    能：替换实例。
  输入参数：staged：暂存的结算数据；player：玩家状态；card：卡牌实例；replacement：用于替换的条目；
            upgraded：是否使用升级形态；targeted：是否标志参数。
  返 回 值：无。
  说    明：处理过程中调用 PublicZone、RecordCardChange、Form。
 ***************************************************************************/
void ReplaceInstance(BattleState& staged, const PlayerState& player,
                     CardInstance& card, const CardDefinition& replacement,
                     bool upgraded, bool targeted) {
  const auto zone = PublicZone(player.piles, card.id);
  const DeckEntry previous{card.definition, card.upgraded};
  // 保留感染和实例标识，清除旧形态的其他修正。
  const auto infection = card.infection;
  card = CardInstance{card.id, replacement.id, card.owner, upgraded};
  card.infection = infection;
  RecordCardChange(staged, player, card, Form(replacement, upgraded), zone,
                   targeted, previous);
}

/***************************************************************************
  函数名称：FindOwned
  功    能：查找持有的。
  输入参数：state：战斗状态；owner：玩家身份；id：卡牌实例编号。
  返 回 值：卡牌实例指针，未找到时返回 nullptr。
  说    明：处理过程中调用 zone->begin、zone->end。
 ***************************************************************************/
const CardInstance* FindOwned(const BattleState& state, PlayerId owner,
                              CardInstanceId id) {
  const CardInstance* found = nullptr;
  for (const auto& card : state.cardInstances) {
    if (card.id != id) continue;
    if (found || card.owner != owner) return nullptr;
    found = &card;
  }
  std::size_t count = 0;
  for (const auto& player : state.players) {
    const auto& p = player.piles;
    for (const auto* zone :
         {&p.draw, &p.hand, &p.resolving, &p.discard, &p.exhaust}) {
      const auto n = std::count(zone->begin(), zone->end(), id);
      if (n && player.player != owner) return nullptr;
      count += static_cast<std::size_t>(n);
    }
  }
  return count == 1 ? found : nullptr;
}
/***************************************************************************
  函数名称：ReadCards
  功    能：计算标志中的读取卡牌。
  输入参数：state：战斗状态；registry：供查找定义和规则的内容注册表；player：玩家状态；
            ids：待处理的标识集合；drawn：是否已抽到的牌；output：输出。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 FindOwned、Definition、Form。
 ***************************************************************************/
bool ReadCards(const BattleState& state, const ContentRegistry& registry,
               const PlayerState& player,
               const std::vector<CardInstanceId>& ids, bool drawn,
               std::vector<CardView>& output) {
  for (const auto id : ids) {
    const auto* card = FindOwned(state, player.player, id);
    if (!card) return false;
    const auto* def = Definition(registry, {card->definition, card->upgraded});
    if (!def) return false;
    const auto& form = Form(*def, card->upgraded);
    // 实抽费用求和只计固定费用；选择卡面则与普通报价一致。
    const int cost = drawn && form.xCost
                         ? 0
                         : CardCostSystem::Quote(player, *card, form, &state);
    output.push_back(CardCostSystem::Project(*card, form, cost));
  }
  return true;
}

/***************************************************************************
  函数名称：AddInstance
  功    能：分配本场单调递增ID并将新牌放入指定牌区。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；definition：卡牌定义；
            upgraded：是否使用升级形态；zone：指定的牌区；randomPosition：是否随机位置；
            inky：是否标志参数；modifier：修正；reportHidden：是否报告隐藏牌区的变化，
            默认为 false。
  返 回 值：成功为true。
  说    明：满手分流至弃牌堆；不经过普通Draw或Move，不增加抽弃消耗统计。
 ***************************************************************************/
bool AddInstance(BattleState& state, PlayerState& player,
                 const CardDefinition& definition, bool upgraded, CardZone zone,
                 bool randomPosition, bool inky,
                 CardMutationSystem::GeneratedModifier modifier =
                     CardMutationSystem::GeneratedModifier::None,
                 bool reportHidden = false) {
  if (state.cardInstances.size() >= CardMutationSystem::kMaxInstances ||
      state.nextCardInstanceId == 0 ||
      state.nextCardInstanceId == std::numeric_limits<std::uint64_t>::max() ||
      player.piles.hand.size() > CardPiles::kMaxHandSize)
    return false;
  const CardInstanceId id{state.nextCardInstanceId};
  if (std::any_of(state.cardInstances.begin(), state.cardInstances.end(),
                  [id](const auto& card) { return card.id == id; }))
    return false;
  if (zone == CardZone::Hand &&
      player.piles.hand.size() == CardPiles::kMaxHandSize) {
    zone = CardZone::Discard;
  }
  auto& destination = zone == CardZone::Draw   ? player.piles.draw
                      : zone == CardZone::Hand ? player.piles.hand
                                               : player.piles.discard;
  auto& card = state.cardInstances.emplace_back(
      CardInstance{id, definition.id, player.player, upgraded});
  card.inky = inky;
  /***************************************************************************
    类型名称：Modifier
    功    能：为修正定义类型别名。
    说    明：对应 CardMutationSystem::GeneratedModifier，用于战斗规则中的修正。
   ***************************************************************************/
  using Modifier = CardMutationSystem::GeneratedModifier;
  if (modifier == Modifier::FreeThisTurn) {
    card.costChanges.push_back({CardChange::CostFree, ChangeDuration::Turn});
  } else if (modifier == Modifier::ExhaustOnPlay) {
    card.exhaustOnPlay = true;
  }
  if (randomPosition) {
    // size()+1 个插槽含堆顶与堆底；已有牌的相对顺序不变。
    const auto position =
        card_detail::RandomIndex(player.effectRandom, destination.size() + 1);
    destination.insert(destination.begin() + position, id);
  } else {
    destination.push_back(id);
  }
  ++state.nextCardInstanceId;
  RecordCardChange(state, player, card, Form(definition, upgraded), zone,
                   reportHidden);
  return true;
}

}  // namespace

namespace card_detail {
// 先读完两组旧卡面再提交；已在抽牌、选牌时冻结的历史不会被覆盖。
/***************************************************************************
  函数名称：FreezeHistory
  功    能：冻结历史。
  输入参数：state：战斗状态；player：玩家状态，通过引用传入；registry：供查找定义和规则的内容注册表。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ReadCards。
 ***************************************************************************/
bool FreezeHistory(const BattleState& state, PlayerState& player,
                   const ContentRegistry& registry) {
  const bool selection =
      player.lastSelection && !player.lastSelection->viewsBeforeMutation;
  const bool drawn =
      !player.lastDrawn.empty() && !player.lastDrawnBeforeMutation;
  std::vector<CardView> selectedCards, drawnCards;
  if (selection &&
      !ReadCards(state, registry, player, player.lastSelection->cards, false,
                 selectedCards))
    return false;
  if (drawn &&
      !ReadCards(state, registry, player, player.lastDrawn, true, drawnCards))
    return false;
  if (selection)
    player.lastSelection->viewsBeforeMutation = std::move(selectedCards);
  if (drawn) player.lastDrawnBeforeMutation = std::move(drawnCards);
  return true;
}

/***************************************************************************
  函数名称：RandomIndex
  功    能：取得随机索引。
  输入参数：random：用于候选抽取的随机源；count：本次处理的数量。
  返 回 值：合法索引。
  说    明：唯一候选不推进随机流；不同玩家独立。
 ***************************************************************************/
std::size_t RandomIndex(std::mt19937_64& random, std::size_t count) {
  if (count == 1) return 0;
  const auto bound = static_cast<std::uint64_t>(count);
  const auto threshold = (std::uint64_t{0} - bound) % bound;
  std::uint64_t value;
  do {
    value = random();
  } while (value < threshold);
  return static_cast<std::size_t>(value % bound);
}
}  // namespace card_detail

namespace {
/***************************************************************************
  函数名称：Commit
  功    能：将已经完整通过验证的副本变化提交到真实状态。
  输入参数：state：战斗状态，通过引用传入；staged：暂存的结算数据。
  返 回 值：无。
  说    明：保留玩家容器地址；事件与实例、牌区同批提交，不改变HP或计数。
 ***************************************************************************/
void Commit(BattleState& state, BattleState& staged) {
  using std::swap;
  swap(state.events, staged.events);
  swap(state.cardInstances, staged.cardInstances);
  swap(state.generatedCardDefinitions, staged.generatedCardDefinitions);
  state.nextCardInstanceId = staged.nextCardInstanceId;
  for (std::size_t i = 0; i < state.players.size(); ++i) {
    auto& player = state.players[i];
    auto& other = staged.players[i];
    swap(player.piles, other.piles);
    swap(player.effectRandom, other.effectRandom);
    swap(player.lastSelection, other.lastSelection);
    swap(player.lastDrawnBeforeMutation, other.lastDrawnBeforeMutation);
  }
}
}  // namespace

/***************************************************************************
  函数名称：FindBattleCard
  功    能：统一查找初始定义与动态定义。
  输入参数：state：战斗状态；initial：初始状态；id：卡牌定义编号。
  返 回 值：可信定义指针或nullptr。
  说    明：相同初始和动态定义允许重合；初始副本优先。
 ***************************************************************************/
const CardDefinition* FindBattleCard(const BattleState& state,
                                     const std::vector<CardDefinition>& initial,
                                     CardDefinitionId id) {
  const CardDefinition* found = nullptr;
  for (const auto& def : initial) {
    if (def.id != id) continue;
    if (found) return nullptr;
    found = &def;
  }
  // 初始牌库与动态登记可包含同一定义；开场可信副本优先。
  if (found) return found;
  for (const auto& def : state.generatedCardDefinitions) {
    if (def.id != id) continue;
    if (found) return nullptr;
    found = &def;
  }
  return found;
}

/***************************************************************************
  函数名称：ValidGeneration
  功    能：验证造牌候选及形态、数量与目标牌区。
  输入参数：spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：结构合法为true。
  说    明：候选重复视为配置错误；不递归展开候选效果。
 ***************************************************************************/
bool ValidGeneration(const GenerateCardsSpec& spec,
                     const ContentRegistry& registry) {
  if (!ValidDestination(spec.destination) ||
      (spec.randomPosition && spec.destination != CardZone::Draw) ||
      spec.count > kMaxBatch || spec.pool.empty() || spec.pool.size() > 4096)
    return false;
  std::set<std::pair<CardDefinitionId, bool>> seen;
  for (const auto& entry : spec.pool) {
    const auto* def = Definition(registry, entry);
    if (!def || def->base.deckBound || Form(*def, entry.upgraded).deckBound ||
        !seen.emplace(entry.definition, entry.upgraded).second)
      return false;
  }
  return true;
}
/***************************************************************************
  函数名称：ValidCopy
  功    能：验证复制来源、数量和目标牌区。
  输入参数：spec：待解释的效果规格。
  返 回 值：合法为true。
  说    明：实际源实例到执行时检查。
 ***************************************************************************/
bool ValidCopy(const CopyCardsSpec& spec) {
  return ValidDestination(spec.destination) && spec.count <= kMaxBatch &&
         (spec.source == CardCopySource::Resolving ||
          spec.source == CardCopySource::LastSelection);
}
/***************************************************************************
  函数名称：ValidTransform
  功    能：检查变化目标对应的可信定义。
  输入参数：spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：合法为true。
  说    明：实际源实例到执行时检查。
 ***************************************************************************/
bool ValidTransform(const TransformSelectedCardsSpec& spec,
                    const ContentRegistry& registry) {
  const auto* def = Definition(registry, spec.replacement);
  return def && !Form(*def, spec.replacement.upgraded).battleOnly &&
         !def->base.deckBound &&
         !Form(*def, spec.replacement.upgraded).deckBound;
}

/***************************************************************************
  函数名称：CardMutationSystem::Generate
  功    能：对目标玩家一次生成完整批次。
  输入参数：state：战斗状态，通过引用传入；registry：供查找定义和规则的内容注册表；owners：玩家身份列表参数；
            spec：待解释的效果规格；modifier：修正。
  返 回 值：批次成功为true。
  说    明：随机流与实例均在暂存副本上推进。
 ***************************************************************************/
bool CardMutationSystem::Generate(BattleState& state,
                                  const ContentRegistry& registry,
                                  const std::vector<PlayerId>& owners,
                                  const GenerateCardsSpec& spec,
                                  GeneratedModifier modifier) {
  if (BattleLifecycle::IsClosed(state) || !ValidGeneration(spec, registry) ||
      owners.size() > 2 ||
      static_cast<std::size_t>(spec.count) * owners.size() > kMaxBatch)
    return false;
  BattleState staged = state;
  std::vector<PlayerId> seen;
  for (const auto owner : owners) {
    if (std::find(seen.begin(), seen.end(), owner) != seen.end()) return false;
    seen.push_back(owner);
    auto* player = staged.findPlayer(owner);
    if (!player || !player->isAlive()) return false;
  }
  if (spec.count == 0 || owners.empty()) return true;
  // 整个候选池先校验，不能随机抽到无效牌后改抽另一张。
  for (const auto& entry : spec.pool) {
    const auto* def = Definition(registry, entry);
    if (!def || !ContentAssembly::ValidateCardDefinition(*def, registry))
      return false;
  }
  for (const auto owner : owners) {
    auto* player = staged.findPlayer(owner);
    for (std::uint32_t i = 0; i < spec.count; ++i) {
      const auto& entry = spec.pool[card_detail::RandomIndex(
          player->effectRandom, spec.pool.size())];
      const auto* def = RegisterDefinition(staged, registry, entry);
      if (!def ||
          !AddInstance(staged, *player, *def, entry.upgraded, spec.destination,
                       spec.randomPosition, spec.inky, modifier,
                       spec.pool.size() > 1 || spec.randomPosition))
        return false;
    }
  }
  Commit(state, staged);
  return true;
}

/***************************************************************************
  函数名称：CardMutationSystem::Copy
  功    能：读取当前源实例并创建独立副本。
  输入参数：state：战斗状态，通过引用传入；registry：供查找定义和规则的内容注册表；owner：玩家身份；
            spec：待解释的效果规格。
  返 回 值：批次成功为true。
  说    明：不自动出牌或重放，不覆盖永久记录。
 ***************************************************************************/
bool CardMutationSystem::Copy(BattleState& state,
                              const ContentRegistry& registry, PlayerId owner,
                              const CopyCardsSpec& spec) {
  if (BattleLifecycle::IsClosed(state) || !ValidCopy(spec)) return false;
  const auto* player = state.findPlayer(owner);
  if (!player || !player->isAlive()) return false;
  std::vector<CardInstanceId> ids;
  if (spec.source == CardCopySource::Resolving) {
    if (!player->resolvingCard ||
        std::find(player->piles.resolving.begin(),
                  player->piles.resolving.end(),
                  *player->resolvingCard) == player->piles.resolving.end())
      return false;
    ids.push_back(*player->resolvingCard);
  } else if (player->lastSelection) {
    ids = player->lastSelection->cards;
  }
  if (ids.empty() || spec.count == 0) return true;
  if (ids.size() > kMaxBatch / spec.count) return false;
  BattleState staged = state;
  auto* dest = staged.findPlayer(owner);
  for (const auto id : ids) {
    const auto* card = FindOwned(state, owner, id);
    const auto* def =
        card ? Definition(registry, {card->definition, card->upgraded})
             : nullptr;
    if (!def) return false;
    if (def->base.deckBound || Form(*def, card->upgraded).deckBound) continue;
    // 墨迹随副本保留；本轮升级、费用、重放等临时修饰不固化到新 ID。
    const CardGenerationEntry entry{card->definition,
                                    card->upgraded && !card->upgradeTurn};
    const auto* registered = RegisterDefinition(staged, registry, entry);
    if (!registered) return false;
    for (std::uint32_t i = 0; i < spec.count; ++i) {
      if (!AddInstance(staged, *dest, *registered, entry.upgraded,
                       spec.destination, false, card->inky))
        return false;
    }
  }
  Commit(state, staged);
  return true;
}

/***************************************************************************
  函数名称：CardMutationSystem::Transform
  功    能：原位替换选中实例的定义及升级标记。
  输入参数：state：战斗状态，通过引用传入；registry：供查找定义和规则的内容注册表；owner：玩家身份；
            spec：待解释的效果规格。
  返 回 值：批次成功为true。
  说    明：保留原位置及编号；冻结实际抽牌和选择历史。
 ***************************************************************************/
bool CardMutationSystem::Transform(BattleState& state,
                                   const ContentRegistry& registry,
                                   PlayerId owner,
                                   const TransformSelectedCardsSpec& spec) {
  if (BattleLifecycle::IsClosed(state) || !ValidTransform(spec, registry))
    return false;
  const auto* player = state.findPlayer(owner);
  if (!player || !player->isAlive()) return false;
  if (!player->lastSelection || player->lastSelection->cards.empty())
    return true;
  const auto& ids = player->lastSelection->cards;
  if (ids.size() > kMaxBatch) return false;
  std::vector<CardInstanceId> changeable;
  for (const auto id : ids) {
    const auto* instance = FindOwned(state, owner, id);
    const auto* def =
        instance
            ? Definition(registry, {instance->definition, instance->upgraded})
            : nullptr;
    if (!def || Form(*def, instance->upgraded).battleOnly ||
        std::find(player->piles.resolving.begin(),
                  player->piles.resolving.end(),
                  id) != player->piles.resolving.end())
      return false;
    if (!def->base.deckBound && !Form(*def, instance->upgraded).deckBound)
      changeable.push_back(id);
  }
  if (changeable.empty()) return true;
  BattleState staged = state;
  auto* target = staged.findPlayer(owner);
  const auto* replacement =
      RegisterDefinition(staged, registry, spec.replacement);
  if (!replacement || !card_detail::FreezeHistory(staged, *target, registry))
    return false;
  for (auto& card : staged.cardInstances) {
    if (std::find(changeable.begin(), changeable.end(), card.id) !=
        changeable.end()) {
      ReplaceInstance(staged, *target, card, *replacement,
                      spec.replacement.upgraded, true);
    }
  }
  Commit(state, staged);
  return true;
}
/***************************************************************************
  函数名称：CardMutationSystem::ReplaceInPiles
  功    能：替换中的牌堆。
  输入参数：state：战斗状态，通过引用传入；registry：供查找定义和规则的内容注册表；owner：玩家身份；
            from：起始位置；to：目标位置；removeFirst：移除首个。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 Definition、BattleLifecycle::IsClosed、state.findPlayer。
 ***************************************************************************/
bool CardMutationSystem::ReplaceInPiles(BattleState& state,
                                        const ContentRegistry& registry,
                                        PlayerId owner, CardDefinitionId from,
                                        CardDefinitionId to,
                                        std::uint32_t removeFirst) {
  const auto* source = Definition(registry, {from, false});
  const auto* replacement = Definition(registry, {to, false});
  if (BattleLifecycle::IsClosed(state) || from == to || !source ||
      source->base.deckBound || !replacement || replacement->base.deckBound ||
      removeFirst > kMaxBatch)
    return false;
  const auto* player = state.findPlayer(owner);
  if (!player || !player->isAlive()) return false;
  const auto& piles = player->piles;
  std::set<CardInstanceId> matches;
  std::set<CardInstanceId> removed;
  // 封住浇口先取手牌，再取抽牌堆、弃牌堆；每区按现有容器顺序。
  for (const auto* pile : {&piles.hand, &piles.draw, &piles.discard}) {
    for (const auto id : *pile) {
      const auto* card = FindOwned(state, owner, id);
      if (!card) return false;
      if (card->definition != from) continue;
      if (card->upgraded && (!source->upgraded || source->upgraded->deckBound))
        return false;
      if (!matches.insert(id).second) return false;
      if (removed.size() < removeFirst) removed.insert(id);
    }
  }
  if (matches.empty()) return true;
  for (const auto* pile : {&piles.exhaust, &piles.resolving}) {
    for (const auto id : *pile)
      if (matches.count(id)) return false;
  }
  BattleState staged = state;
  auto* seat = staged.findPlayer(owner);
  const auto* registered =
      removed.size() < matches.size()
          ? RegisterDefinition(staged, registry, {to, false})
          : replacement;
  if (!registered || !card_detail::FreezeHistory(staged, *seat, registry))
    return false;
  const auto strip = [&](auto& pile) {
    pile.erase(std::remove_if(pile.begin(), pile.end(),
                              [&](auto id) { return removed.count(id) > 0; }),
               pile.end());
  };
  strip(seat->piles.hand);
  strip(seat->piles.draw);
  strip(seat->piles.discard);
  auto& cards = staged.cardInstances;
  cards.erase(std::remove_if(
                  cards.begin(), cards.end(),
                  [&](const auto& card) { return removed.count(card.id) > 0; }),
              cards.end());
  for (auto& card : cards) {
    if (matches.count(card.id))
      ReplaceInstance(staged, *seat, card, *registered, false, false);
  }
  Commit(state, staged);
  return true;
}
}  // namespace cts::battle
