#include "Content/BattleContent.h"

#include <algorithm>

#include "Content/Dragon.h"
#include "Content/Events/EventBenefits.h"
#include "Content/Monsters.h"
#include "Content/Potions/PotionCatalog.h"
#include "Content/Relics/BattleRelics.h"
#include "Content/Relics/RelicRegistry.h"

namespace cts::content {
namespace {
using namespace cts::battle;

constexpr ContentRuleId kMindsEyeRule{5010};

struct MindsEye final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (!args.empty() || view.hook != HookPoint::AfterNormalDraw ||
        view.stamp.round < 2 ||
        view.previousRoundHistory.enemyAttackHpLost != 0)
      return {};
    return {{TargetBinding::Actor, DrawCardsSpec{1}}};
  }
};

class Registry final : public CardRegistry {
 public:
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    const auto* hero = FindCharacterInfo(id);
    return hero && hero->definition ? &*hero->definition : nullptr;
  }

  const RelicDefinition* findRelic(RelicDefinitionId id) const override {
    // 开战抽牌和每轮正常抽牌独立，不能把猎手的每轮抽牌改为 7。
    static const RelicDefinition ring{
        kSnakeRing,
        {{HookPoint::BattleStarted,
          0,
          {PrimitiveEffectSpec{TargetBinding::Actor, DrawCardsSpec{2}}}}}};
    static const RelicDefinition eye{kMindsEye,
                                     {{HookPoint::AfterNormalDraw,
                                       0,
                                       {CustomEffectSpec{kMindsEyeRule, {}}}}}};
    if (id == ring.id) return &ring;
    if (id == eye.id) return &eye;
    if (const auto* relic = FindBattleRelic(id)) return relic;
    return FindEventBenefit(id);
  }

  const IContentRule* findRule(ContentRuleId id) const override {
    static const MindsEye eye;
    if (id == kMindsEyeRule) return &eye;
    if (const auto* rule = FindPotionRule(id)) return rule;
    if (const auto* rule = CardRegistry::findRule(id)) return rule;
    if (const auto* rule = FindRelicRule(id)) return rule;
    return FindEventBenefitRule(id);
  }

  const PotionDefinition* findPotion(PotionDefinitionId id) const override {
    return FindPotionBattleDefinition(id);
  }

  bool canHoldPotion(CharacterDefinitionId id,
                     PotionDefinitionId potion) const override {
    const auto* hero = FindCharacterInfo(id);
    const auto* info = FindPotionInfo(static_cast<PotionId>(potion));
    return hero && info && (!info->character || *info->character == hero->pool);
  }

  std::optional<PotionDefinitionId> rollPotion(
      CharacterDefinitionId id, DecisionRandom& random) const override {
    const auto* hero = FindCharacterInfo(id);
    if (!hero) return std::nullopt;
    const auto potion = RollPotion(hero->pool, std::nullopt, random);
    return potion ? std::optional<PotionDefinitionId>{static_cast<
                        PotionDefinitionId>(*potion)}
                  : std::nullopt;
  }

  std::optional<PotionDefinitionId> potionWine(
      CharacterDefinitionId id) const override {
    const auto* hero = FindCharacterInfo(id);
    if (!hero || hero->pool != CardPool::Ronin) return std::nullopt;
    return static_cast<PotionDefinitionId>(PotionId::BottleOfWine);
  }

  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    if (const auto* boss = FindBossEnemy(id)) return boss;
    for (const auto* dragon : {DragonDefinition(1), DragonDefinition(2)}) {
      if (dragon && dragon->id == id) return dragon;
    }
    const auto* monster = MonsterForDefinition(id);
    if (!monster) return nullptr;
    return monster->solo.id == id ? &monster->solo : &monster->duo;
  }

  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    if (const auto* boss = FindBossPolicy(id)) return boss;
    if (const auto* dragon = FindDragonPolicy(id)) return dragon;
    for (const auto& monster : Monsters()) {
      if (monster.solo.policy == id) return &monster;
    }
    return nullptr;
  }
};
}  // namespace

const std::array<CharacterInfo, 3>& Characters() {
  static const std::array<CharacterInfo, 3> heroes{
      {{kIroncladCharacter, CardPool::Ironclad, "铁甲战士", kBurningBlood,
        "燃烧之血", 99,
        battle::CharacterDefinition{
            kIroncladCharacter, 80, 3, 5, StarterDeck(CardPool::Ironclad), {}}},
       {kSilentCharacter, CardPool::Silent, "静默猎手", kSnakeRing, "蛇之戒指",
        99,
        battle::CharacterDefinition{
            kSilentCharacter, 70, 3, 5, StarterDeck(CardPool::Silent), {}}},
       {kRoninCharacter, CardPool::Ronin, "浪人", kMindsEye, "心眼",
        kRoninStartingGold,
        battle::CharacterDefinition{kRoninCharacter,
                                    kRoninMaxHp,
                                    kRoninBaseEnergy,
                                    kRoninDrawPerTurn,
                                    StarterDeck(CardPool::Ronin),
                                    {}}}}};
  return heroes;
}

const CharacterInfo* FindCharacterInfo(battle::CharacterDefinitionId id) {
  for (const auto& hero : Characters()) {
    if (hero.id == id) return &hero;
  }
  return nullptr;
}

int BurningBloodHealing(int hp, int maxHp) {
  if (hp <= 0 || hp >= maxHp) return 0;
  return std::min(6, maxHp - hp);
}

const battle::ContentRegistry& BattleContent() {
  static const Registry registry;
  return registry;
}

#if defined(CTS_CONTENT_HAS_P5B)
PlayerSetupResult NewPlayer(battle::PlayerId player,
                            battle::CharacterDefinitionId character) {
  const auto* hero = FindCharacterInfo(character);
  if (!hero || !hero->definition) return PlayerSetupIssue::CharacterUnavailable;
  const auto& def = *hero->definition;
  return PreparePlayer({player,
                        character,
                        def.baseMaxHp,
                        def.baseMaxHp,
                        def.starterDeck,
                        {hero->starterRelic}});
}

PlayerSetupResult PreparePlayer(battle::PlayerSetup player) {
  const auto& registry = BattleContent();
  if (!registry.findCharacter(player.character))
    return PlayerSetupIssue::CharacterUnavailable;
  if (player.hp <= 0 || player.hp > player.maxHp)
    return PlayerSetupIssue::InvalidHp;
  if (player.permanentDeck.size() > 4096)
    return PlayerSetupIssue::CardUnavailable;
  for (const auto& entry : player.permanentDeck) {
    const auto* card = registry.findCard(entry.definition);
    if (!card || (entry.upgraded && !card->upgraded))
      return PlayerSetupIssue::CardUnavailable;
    const auto& form = entry.upgraded ? *card->upgraded : card->base;
    if (form.battleOnly) return PlayerSetupIssue::CardUnavailable;
  }
  // 战士的初始遗物只参与战后结算；不能用空钩子绕过 GameState 的入场校验。
  auto& relics = player.relics;
  if (player.character == kIroncladCharacter) {
    relics.erase(std::remove(relics.begin(), relics.end(), kBurningBlood),
                 relics.end());
  }
  const auto* hero = FindCharacterInfo(player.character);
  for (const auto id : relics) {
    const auto* item = LookupRelic(id);
    if (!item || item->support != RelicSupport::Battle ||
        (item->character && item->character != hero->pool))
      return PlayerSetupIssue::RelicUnavailable;
  }
  return player;
}
#endif

}  // namespace cts::content
