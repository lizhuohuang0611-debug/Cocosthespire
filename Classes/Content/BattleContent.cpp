/***************************************************************************
  文件名称：BattleContent.cpp
  功    能：实现组装战斗注册表并检查玩家入场配置。
  调用关系：GameSession、AdventureContent、AdventureResources 引用本文件的实现，
            主要使用 Dragon、EventBenefits、Monsters 中的声明。
  说    明：对应 BattleContent.h 的接口，文件内辅助逻辑服务于组装战斗注册表并检查玩家入场配置。
 ***************************************************************************/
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

/***************************************************************************
  类型名称：MindsEye
  功    能：组织心智眼睛的评估。
  说    明：继承 IContentRule，实现 evaluate。
 ***************************************************************************/
struct MindsEye final : IContentRule {
  /***************************************************************************
    函数名称：evaluate
    功    能：根据效果上下文计算基础效果序列。
    输入参数：view：待补充的公开视图；args：32 位有符号整数列表参数。
    返 回 值：按执行顺序组织的效果规格列表。
    说    明：由调用方解释生成的规格并执行实际结算。
   ***************************************************************************/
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

/***************************************************************************
  类型名称：Registry
  功    能：组织注册表的查找角色、查找遗物。
  说    明：继承 CardRegistry，实现 findCharacter、findRelic、findRule。
 ***************************************************************************/
class Registry final : public CardRegistry {
 public:
  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：id：待定位的角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：处理过程中调用 FindCharacterInfo。
   ***************************************************************************/
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    const auto* hero = FindCharacterInfo(id);
    return hero && hero->definition ? &*hero->definition : nullptr;
  }

  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：id：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：处理过程中调用 FindBattleRelic、FindEventBenefit。
   ***************************************************************************/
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

  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：id：待定位的内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：处理过程中调用 FindPotionRule、CardRegistry::findRule、FindRelicRule。
   ***************************************************************************/
  const IContentRule* findRule(ContentRuleId id) const override {
    static const MindsEye eye;
    if (id == kMindsEyeRule) return &eye;
    if (const auto* rule = FindPotionRule(id)) return rule;
    if (const auto* rule = CardRegistry::findRule(id)) return rule;
    if (const auto* rule = FindRelicRule(id)) return rule;
    return FindEventBenefitRule(id);
  }

  /***************************************************************************
    函数名称：findPotion
    功    能：按定义编号查找药水。
    输入参数：id：药水定义编号。
    返 回 值：指向对应药水的借用指针，未找到时返回 nullptr。
    说    明：以 FindPotionBattleDefinition(id) 为依据。
   ***************************************************************************/
  const PotionDefinition* findPotion(PotionDefinitionId id) const override {
    return FindPotionBattleDefinition(id);
  }

  /***************************************************************************
    函数名称：canHoldPotion
    功    能：判断能否持有药水。
    输入参数：id：待定位的角色定义编号；potion：药水。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：处理过程中调用 FindCharacterInfo、FindPotionInfo。
   ***************************************************************************/
  bool canHoldPotion(CharacterDefinitionId id,
                     PotionDefinitionId potion) const override {
    const auto* hero = FindCharacterInfo(id);
    const auto* info = FindPotionInfo(static_cast<PotionId>(potion));
    return hero && info && (!info->character || *info->character == hero->pool);
  }

  /***************************************************************************
    函数名称：rollPotion
    功    能：取得随机抽取药水。
    输入参数：id：待定位的角色定义编号；random：用于候选抽取的随机源。
    返 回 值：药水定义编号，未取得结果时为空。
    说    明：处理过程中调用 FindCharacterInfo、RollPotion。
   ***************************************************************************/
  std::optional<PotionDefinitionId> rollPotion(
      CharacterDefinitionId id, DecisionRandom& random) const override {
    const auto* hero = FindCharacterInfo(id);
    if (!hero) return std::nullopt;
    const auto potion = RollPotion(hero->pool, std::nullopt, random);
    return potion ? std::optional<PotionDefinitionId>{static_cast<
                        PotionDefinitionId>(*potion)}
                  : std::nullopt;
  }

  /***************************************************************************
    函数名称：potionWine
    功    能：取得药水葡萄酒。
    输入参数：id：待定位的角色定义编号。
    返 回 值：药水定义编号，未取得结果时为空。
    说    明：处理过程中调用 FindCharacterInfo。
   ***************************************************************************/
  std::optional<PotionDefinitionId> potionWine(
      CharacterDefinitionId id) const override {
    const auto* hero = FindCharacterInfo(id);
    if (!hero || hero->pool != CardPool::Ronin) return std::nullopt;
    return static_cast<PotionDefinitionId>(PotionId::BottleOfWine);
  }

  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：id：待定位的敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    if (const auto* boss = FindBossEnemy(id)) return boss;
    for (const auto* dragon : {DragonDefinition(1), DragonDefinition(2)}) {
      if (dragon && dragon->id == id) return dragon;
    }
    const auto* monster = MonsterForDefinition(id);
    if (!monster) return nullptr;
    return monster->solo.id == id ? &monster->solo : &monster->duo;
  }

  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：id：待定位的敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：处理过程中调用 FindBossPolicy、FindDragonPolicy、Monsters。
   ***************************************************************************/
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

/***************************************************************************
  函数名称：Characters
  功    能：读取角色目录。
  输入参数：无。
  返 回 值：已登记的角色信息。
  说    明：用于角色属性查询和入场装配。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：FindCharacterInfo
  功    能：查找角色信息。
  输入参数：id：待定位的角色定义编号。
  返 回 值：角色信息指针，未找到时返回 nullptr。
  说    明：处理过程中调用 Characters。
 ***************************************************************************/
const CharacterInfo* FindCharacterInfo(battle::CharacterDefinitionId id) {
  for (const auto& hero : Characters()) {
    if (hero.id == id) return &hero;
  }
  return nullptr;
}

/***************************************************************************
  函数名称：BurningBloodHealing
  功    能：取得燃烧鲜血治疗。
  输入参数：hp：当前生命值；maxHp：生命上限。
  返 回 值：燃烧鲜血治疗。
  说    明：用于游戏内容中的组装战斗注册表并检查玩家入场配置。
 ***************************************************************************/
int BurningBloodHealing(int hp, int maxHp) {
  if (hp <= 0 || hp >= maxHp) return 0;
  return std::min(6, maxHp - hp);
}

/***************************************************************************
  函数名称：BattleContent
  功    能：取得战斗内容。
  输入参数：无。
  返 回 值：内容注册表的引用。
  说    明：以 registry 为依据。
 ***************************************************************************/
const battle::ContentRegistry& BattleContent() {
  static const Registry registry;
  return registry;
}

#if defined(CTS_CONTENT_HAS_P5B)
/***************************************************************************
  函数名称：NewPlayer
  功    能：取得新建玩家。
  输入参数：player：玩家身份；character：角色定义编号。
  返 回 值：玩家入场配置结果。
  说    明：处理过程中调用 FindCharacterInfo、PreparePlayer。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：PreparePlayer
  功    能：计算玩家入场配置结果中的准备玩家。
  输入参数：player：玩家入场配置。
  返 回 值：玩家入场配置结果。
  说    明：处理过程中调用 BattleContent、registry.findCharacter、registry.findCard。
 ***************************************************************************/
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
