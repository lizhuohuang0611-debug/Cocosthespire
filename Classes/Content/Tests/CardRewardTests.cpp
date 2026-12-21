#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <utility>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/ContentAssembly.h"
#include "Battle/Systems/DrawSystem.h"
#include "Content/BattleContent.h"
#include "Content/CardRewards.h"
#include "Content/Maps/Encounters.h"
#include "Content/Relics/AncientRelics.h"
#include "Content/Relics/BossRewards.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

struct Random : DecisionRandom {
  explicit Random(std::vector<unsigned> values = {}) : choices(std::move(values)) {}
  std::vector<unsigned> choices;
  std::vector<unsigned> bounds;
  std::uint32_t uniformIndex(std::uint32_t count) override {
    const auto i = bounds.size();
    bounds.push_back(count);
    return i < choices.size() ? choices[i] : 0;
  }
};

void ShopAndTransforms() {
  constexpr auto colorless = CardPool::Colorless;
  Check(RewardCards(colorless, false, Rarity::Uncommon).size() == 38 &&
        RewardCards(colorless, true, Rarity::Rare).size() == 20, "无色牌品质池数量错误");
  for (int stage = 1; stage <= 4; ++stage) {
    const unsigned chance = stage == 1 ? 0 : stage == 2 ? 10 : 20;
    Random rolls({37, chance ? chance - 1 : 0, 0, 19, chance, 36});
    const auto shop = ColorlessShop(stage, rolls).value();
    Check(rolls.bounds == std::vector<unsigned>{38, 100, 23, 20, 100, 37}, "商店随机流顺序错误");
    Check(shop[0].card.upgraded == (stage > 1) && shop[0].price == (stage > 1 ? 124 : 99) &&
          !shop[1].card.upgraded && shop[1].price == 198, "升级概率或整金币浮动错误");
    Check(FindCardInfo(shop[0].card.definition)->rarity == Rarity::Uncommon &&
          FindCardInfo(shop[1].card.definition)->rarity == Rarity::Rare, "商店无色栏品质错误");
  }
  for (bool duo : {false, true}) {
    Check(RewardCards(CardPool::Event, duo).empty() &&
          TransformCandidates(CardId(CardPool::Event, 11), duo).empty(), "事件专属牌不得出现在奖励或变化池");
    Check(RewardCards(CardPool::Ironclad, duo, Rarity::Ancient).empty() &&
          RewardCards(CardPool::Special, duo).empty(), "先古牌和特殊牌发布后仍不得进入常规奖励池");
  }
  Random none;
  Check(!ColorlessShop(0, none) && !ColorlessShop(5, none) && none.bounds.empty(), "非法商店阶段");
  Check(TransformCandidates(CardId(colorless, 4), true).size() == 57 &&
        TransformCandidates(CardId(CardPool::Silent, 1), false).size() == 80 &&
        TransformCandidates(CardId(CardPool::Ironclad, 103), true).size() == 84,
        "变化不应保留原牌、跨池或忽略多人限制");
  const auto metal = TransformCandidates(CardId(CardPool::Special, 4), false);
  Check(metal.size() == 1 && metal.front().definition == CardId(CardPool::Special, 5) &&
        !metal.front().upgraded && TransformCandidates(CardId(CardPool::Ronin, 601), false).empty() &&
        TransformCandidates(CardId(CardPool::Special, 7), false).empty(), "特殊牌变化错误");
}

void PlayablePools() {
  // 角色稀有牌列出全部正式候选，其余清单保留已验收的最低集合。
  const auto checkPool = [](CardPool pool, Rarity rarity, const std::vector<std::uint16_t>& shared,
                            const std::vector<std::uint16_t>& duoOnly = {}) {
    for (bool multiplayer : {false, true}) {
      std::set<CardDefinitionId> design;
      for (const auto& entry : RewardCards(pool, multiplayer, rarity)) {
        Check(!entry.upgraded && design.insert(entry.definition).second, "设计奖励池重复或错误升级");
      }
      for (bool upgraded : {false, true}) {
        std::set<CardDefinitionId> expected, actual;
        for (const auto& card : CardCatalog()) {
          const bool eligible = card.pool == pool && card.rarity == rarity &&
                                (multiplayer || !card.multiplayerOnly);
          Check((design.count(card.id) != 0) == eligible, "设计奖励池角色、品质或多人限制错误");
          const auto* def = BattleContent().findCard(card.id);
          const bool published = def && (!upgraded || def->upgraded);
          Check(published == card.CanPlayForm(upgraded), "目录和正式注册表发布状态不符");
          if (eligible && published) expected.insert(card.id);
        }
        for (const auto& entry : PlayableRewardCards(pool, multiplayer, rarity, upgraded)) {
          Check(entry.upgraded == upgraded && actual.insert(entry.definition).second,
                "正式奖励池重复或形态错误");
        }
        Check(actual == expected, "正式奖励池遗漏已发布形态或混入未发布牌");
        if (rarity == Rarity::Rare && pool != CardPool::Colorless) {
          Check(actual.size() == shared.size() + (multiplayer ? duoOnly.size() : 0), "角色正式稀有池数量错误");
        }
        for (auto number : shared) Check(actual.count(CardId(pool, number)), "已验收的常规奖励缺失");
        for (auto number : duoOnly) {
          Check((actual.count(CardId(pool, number)) != 0) == multiplayer, "多人限定牌缺失或进入单人池");
        }
      }
    }
  };
  checkPool(CardPool::Ironclad, Rarity::Common,
            {102, 103, 105, 106, 107, 108, 109, 110, 111, 112, 113, 115, 117, 118, 119});
  checkPool(CardPool::Ironclad, Rarity::Uncommon,
            {201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 213, 216, 217, 218, 220,
             221, 223, 224, 227, 229, 231, 232, 233, 234, 235}, {401, 402, 403});
  checkPool(CardPool::Ironclad, Rarity::Rare,
            {301, 302, 303, 304, 305, 306, 308, 309, 310, 311, 312, 313,
             314, 315, 316, 317, 318, 319, 320, 321, 322, 323, 324, 325}, {404, 405});
  checkPool(CardPool::Silent, Rarity::Common,
            {101, 102, 103, 105, 107, 108, 109, 110, 111, 114, 115, 117, 118, 119, 120});
  checkPool(CardPool::Silent, Rarity::Uncommon,
            {202, 203, 205, 206, 209, 211, 212, 214, 215, 217, 220, 221, 223, 224,
             225, 227, 229, 230, 234}, {401, 402, 403});
  checkPool(CardPool::Silent, Rarity::Rare,
            {301, 302, 303, 305, 307, 308, 309, 310, 311, 312, 313,
             314, 315, 316, 317, 318, 319, 320, 321, 322, 323, 325}, {404});
  checkPool(CardPool::Ronin, Rarity::Common, {102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 114, 116});
  checkPool(CardPool::Ronin, Rarity::Uncommon, {201, 202, 205, 206, 207, 212, 213, 215, 216, 217, 221});
  checkPool(CardPool::Ronin, Rarity::Rare, {301, 302, 303, 304, 305, 306, 309, 311, 312});
  checkPool(CardPool::Colorless, Rarity::Uncommon,
            {1, 4, 5, 6, 10, 18, 20, 23, 24, 27, 28, 41, 43, 46, 48, 49, 52, 53});
  checkPool(CardPool::Colorless, Rarity::Rare, {12, 33, 35, 56, 61, 62, 65, 66, 68});
  const auto base = PlayableRewardCards(CardPool::Colorless, false, Rarity::Uncommon, false);
  const auto a = base.front().definition, b = base.back().definition;
  const std::vector<DeckEntry> duplicates{{a, false}, {a, true}, {b, false}, {a, false}};
  Random rng;
  Check(!SampleDistinct(duplicates, 3, rng) && rng.bounds.empty(), "定义不足不能消耗随机数");
  const auto picks = SampleDistinct(duplicates, 2, rng);
  Check(picks && rng.bounds == std::vector<unsigned>{2, 1} &&
        picks->front().definition == a && !picks->front().upgraded && picks->back().definition == b,
        "同名多副本或不同升级形态不能重复出现在一组奖励中");

  // 完整预览可展示未发布卡，但不能锁定它；拒绝后可改选或显式跳过。
  for (const auto pool : {CardPool::Ironclad, CardPool::Silent}) {
    const auto rare = RewardCards(pool, false, Rarity::Rare);
    const auto available = [](const auto& card) { return FindCardInfo(card.definition)->CanPlayForm(false); };
    const auto first = std::find_if(rare.begin(), rare.end(), available);
    const auto pending = std::find_if_not(rare.begin(), rare.end(), available);
    Check(first != rare.end() && pending != rare.end(), "需要一张未发布及一张已发布的稀有牌");
    if (pool == CardPool::Ironclad) {
      Check(rare.size() == 25 && pending->definition == CardId(pool, 307), "战士单人稀有池应仅有痛殴待发布");
    }
    Random rolls({static_cast<unsigned>(pending - rare.begin()),
                  static_cast<unsigned>(first - rare.begin() - (pending < first)), 0});
    BossRewards previews;
    const auto boss = StageBoss::Taotie;
    const auto* offer = previews.OpenCards(boss, pool, false, rolls);
    Check(offer && offer->choices.size() == 3 && offer->choices[0].definition == pending->definition &&
          offer->choices[1].definition == first->definition && !previews.ResolveCards(boss, 0) &&
          !offer->resolved, "不能锁定未发布的牌");
    auto skip = previews;
    Check(previews.ResolveCards(boss, 1) && offer->selected == 1 && !previews.ResolveCards(boss, 1) &&
          skip.ResolveCards(boss, std::nullopt) && !skip.ResolveCards(boss, std::nullopt),
          "拒绝后应允许改选正式候选或跳过一次");
  }
}

void GenerationPools() {
  Random rng;
  const auto discover = GenerateCardChoices(Generation::Discovery, CardPool::Silent, true, true, rng).value();
  Check(rng.bounds == std::vector<unsigned>{85, 84, 83} && discover.size() == 3 &&
        discover[0].definition != discover[1].definition && !discover[2].upgraded, "发现候选错误");
  Random rolls;
  const auto first = GenerateCardChoices(Generation::RandomColorless, CardPool::Ronin, false, true, rolls).value();
  const auto second = GenerateCardChoices(Generation::Magnetism, CardPool::Ronin, false, true, rolls).value();
  Check(rolls.bounds == std::vector<unsigned>{58, 58, 58} && first.size() == 2 && second.size() == 1 &&
        first[0].definition == first[1].definition && first[0].definition == second[0].definition,
        "随机无色应允许同名、磁力升级不增加张数");
  Random zero({0, 2, 5});
  const auto jackpot = GenerateCardChoices(Generation::Jackpot, CardPool::Ronin, false, true, zero).value();
  Check(zero.bounds == std::vector<unsigned>{6, 6, 6}, "大奖不能使用升级后的费用筛选");
  for (auto item : jackpot) {
    const auto* card = FindCardInfo(item.definition);
    Check(item.upgraded && card->pool == CardPool::Ronin && card->baseCost == 0, "大奖应先筛再升级");
  }
  Random attack;
  const auto picks = GenerateCardChoices(Generation::RandomAttack, CardPool::Ironclad, false, true, attack);
  Check(picks && picks->size() == 1 && attack.bounds.front() == 34 &&
        FindCardInfo(picks->front().definition)->kind == CardKind::Attack, "劫难不能取基础/多人或非攻击牌");
  Check(!GenerateCardChoices(Generation::Discovery, CardPool::Colorless, false, false, attack),
        "无色池不是角色奖励池");
}

void StageRewards() {
  BossRewards rewards;
  Random random;
  const auto first = StageBoss::Medusa;
  const auto* cards = rewards.OpenCards(first, CardPool::Silent, false, random);
  Check(cards && cards->choices.size() == 3 && random.bounds == std::vector<unsigned>{25, 24, 23},
        "首领稀有奖励必须来自独立角色池");
  Check(!rewards.OpenCards(StageBoss::Taotie, CardPool::Silent, false, random) &&
        !rewards.Open(first, {}, random) && !rewards.ResolveCards(first, 3) &&
        rewards.OpenCards(first, CardPool::Silent, false, random) == cards && random.bounds.size() == 3,
        "未处理选牌时不能更换 Boss、越界、提前选遗物或重抽");
  const auto published = PlayableRewardCards(CardPool::Silent, false, Rarity::Rare, false);
  Check(published.size() == 22, "猎手单人正式稀有池应有 22 种，足额支持问号牌");
  for (std::size_t i = 0; i < cards->choices.size(); ++i) {
    const auto& entry = cards->choices[i];
    const auto* card = FindCardInfo(entry.definition);
    Check(card && card->pool == CardPool::Silent && card->rarity == Rarity::Rare && !entry.upgraded &&
          entry.definition == published[i].definition && card->CanPlayForm(false),
          "首项脚本应展示三张已发布、未升级的猎手稀有牌");
  }
  Check(rewards.ResolveCards(first, 0) && cards->resolved && cards->selected == 0 &&
        !rewards.ResolveCards(first, std::nullopt), "已发布的稀有牌只能锁定一次");
  const auto* offer = rewards.Open(first, StarterDeck(CardPool::Silent), random);
  Check(offer && rewards.Choose(first, GeneralBossRelicId(1)), "破碎金冠应能确认");
  const auto next = StageBoss::Giant;
  const auto* reduced = rewards.OpenCards(next, CardPool::Silent, false, random);
  Check(reduced && reduced->choices.size() == 1 && rewards.ResolveCards(next, std::nullopt) &&
        reduced->resolved && !reduced->selected && rewards.Open(next, {}, random),
        "金冠仅减少稀有选牌，跳过后仍应展示遗物");
}

void FirstEncounter() {
  // 验证 B08 的特殊开局确实应用了扣血、删牌和升级，而非回退到默认初始牌组。
  Random draws({6, 7, 0});
  auto offer = AncientOffer::Draw(CardPool::Silent, false, draws).value();
  auto start = offer.Confirm({ancient::B08}, 70, 70, draws).value();
  Check(start.hp == 40 && start.HasPlayableDeck(), "基础训练手册开局错误");
  const auto map = GenerateStageMap(1, 1234).value();
  const auto* definition = BossDefinition(map.boss.value(), 1);
  const auto& registry = BattleContent();
  const auto& hero = *FindCharacterInfo(kSilentCharacter);
  BattleState state;
  auto& player = state.players.emplace_back();
  player.player = PlayerId{1};
  player.entity = EntityId{10};
  player.hp = start.hp;
  player.maxHp = start.maxHp;
  DrawSystem::SeedShuffleRandom(player, 1234, 0);
  for (auto card : start.deck) {
    const auto id = static_cast<CardInstanceId>(state.cardInstances.size() + 1);
    state.cardInstances.push_back({id, card.definition, player.player, card.upgraded});
    player.piles.draw.push_back(id);
  }
  state.nextCardInstanceId = state.cardInstances.size() + 1;
  state.content = &registry;
  auto& enemy = state.enemies.emplace_back();
  enemy.entity = EntityId{20};
  enemy.hp = enemy.maxHp = definition->maxHp;
  auto config = ContentAssembly::Build(state, registry, {{player.player, hero.id, {hero.starterRelic}}},
                                       {{enemy.entity, definition->id}}, 1234);
  ActionExecutor executor(state);
  TurnManager turns(executor, std::move(config.value()));
  Check(turns.StartFirstRound() == TurnResult::Advanced && player.piles.hand.size() == 7 &&
        player.energy == 3 && enemy.intent && enemy.intent->moveId / 100 == static_cast<unsigned>(*map.boss),
        "从开局、地图、角色和遗物到正式 Boss 战斗的接入失败");
}
}  // namespace

int main() {
  try {
    ShopAndTransforms();
    PlayablePools();
    GenerationPools();
    StageRewards();
    FirstEncounter();
    std::cout << "[PASS] 无色商店、生成候选、阶段选牌和猎手开局联调\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
  }
}
