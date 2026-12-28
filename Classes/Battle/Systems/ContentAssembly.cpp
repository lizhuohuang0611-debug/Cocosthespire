/***************************************************************************
  文件名称：ContentAssembly.cpp
  功    能：校验内容引用，装配玩家、敌人及开场战斗数据。
  调用关系：可信开战装配层在建堆后、首轮之前调用。
  说    明：拒绝尚未支持的卡牌效果；没有对BattleState的写入。
 ***************************************************************************/
#include "Battle/Systems/ContentAssembly.h"

#include <algorithm>
#include <utility>

#include "Battle/Systems/EffectResolver.h"
#include "Battle/Systems/HookSystem.h"
#include "Model/BattleState.h"
#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Core/Contracts/StatusIds.h"

namespace cts::battle {
namespace {
/***************************************************************************
  函数名称：Unique
  功    能：按成员键查找唯一绑定。
  输入参数：items：绑定列表；key：查找条目使用的键；member：用于比较的成员指针。
  返 回 值：唯一匹配的地址，否则nullptr。
  说    明：只在本次组装内读取。
 ***************************************************************************/
template <typename T, typename Key>
const T* Unique(const std::vector<T>& items, Key key, Key T::* member) {
  const T* result = nullptr;
  for (const auto& item : items) {
    if (item.*member == key) {
      if (result) {
        return nullptr;
      }
      result = &item;
    }
  }
  return result;
}

/***************************************************************************
  函数名称：ValidForm
  功    能：预检查卡牌费用、目标规则与已支持的基础效果。
  输入参数：form：普通或升级形态；registry：供查找定义和规则的内容注册表。
  返 回 值：支持则true。
  说    明：占位ID仅用于解析器形状检查；不创建真实状态、不执行行为。
 ***************************************************************************/
bool ValidForm(const CardForm& form, const ContentRegistry& registry) {
  // 只接受核心已知的条件；不在装配时判断尚未开始的牌堆状态。
  if (form.playCondition != PlayCondition::None &&
      form.playCondition != PlayCondition::OwnDrawEmpty) {
    return false;
  }
  const auto& rule = form.playTargets;
  if (form.energyCost < 0 || form.energyOnDraw < 0 ||
      form.energyOnExhaust < 0 || form.endTurnDamage < 0 ||
      form.endTurnVulnerable < 0 || form.cardClass > CardClass::Power ||
      form.reduction > CostReduction::TeamExhausted ||
      (form.xCost && (form.energyCost != 0 || form.unplayable ||
                      form.reduction != CostReduction::None)) ||
      (form.unplayable &&
       (!form.effects.empty() || rule.domain != TargetDomain::None)) ||
      (form.cardClass == CardClass::Power && form.exhaustOnPlay) ||
      rule.minCount > rule.maxCount || rule.maxCount > 1) {
    return false;
  }
  switch (rule.domain) {
    case TargetDomain::None:
      if (rule.minCount != 0 || rule.maxCount != 0) return false;
      break;
    case TargetDomain::Self:
    case TargetDomain::LivingPlayers:
    case TargetDomain::OtherLivingPlayers:
    case TargetDomain::LivingEnemies:
      if (rule.minCount != 1 || rule.maxCount != 1) return false;
      break;
    default:
      return false;
  }
  const std::vector<EntityId> targets =
      rule.maxCount == 0 ? std::vector<EntityId>{}
                         : std::vector<EntityId>{EntityId{2}};
  return !std::holds_alternative<ActionFault>(RuntimeEffectSystem::Resolve(
      form.effects, EntityId{1}, targets, &registry, std::nullopt, true));
}
}  // namespace

/***************************************************************************
  函数名称：ContentAssembly::ValidateCardDefinition
  功    能：复用正式开场的形态检查，验证新登记的卡牌定义。
  输入参数：definition：卡牌定义；registry：供查找定义和规则的内容注册表。
  返 回 值：普通形态及存在的升级形态全部合法为true。
  说    明：只做解析预检，不改变RNG、资源或行为队列。
 ***************************************************************************/
bool ContentAssembly::ValidateCardDefinition(const CardDefinition& definition,
                                             const ContentRegistry& registry) {
  return ValidForm(definition.base, registry) &&
         (!definition.upgraded || ValidForm(*definition.upgraded, registry));
}

/***************************************************************************
  函数名称：ContentAssembly::Build
  功    能：在正式开场前将内容定义组装为TurnConfig。
  输入参数：state：战斗状态；registry：供查找定义和规则的内容注册表；seats：各席位的角色和初始资源；
            enemies：敌人；seed：用于复现随机序列的种子。
  返 回 值：完整配置或nullopt。
  说    明：按权威席位顺序注册角色钩子，再按遗物输入顺序注册。
 ***************************************************************************/
std::optional<TurnConfig> ContentAssembly::Build(
    const BattleState& state, const ContentRegistry& registry,
    const std::vector<SeatContentBinding>& seats,
    const std::vector<EnemyContentBinding>& enemies, std::uint64_t seed) {
  if (state.phase != BattlePhase::Initialization || state.stamp.round != 0 ||
      state.players.empty() || state.players.size() > 2 ||
      state.enemies.empty() || seats.size() != state.players.size() ||
      enemies.size() != state.enemies.size()) {
    return std::nullopt;
  }
  TurnConfig config;
  // CTS_P48B_ASSEMBLY：注册表由可信装配者保持整场有效。
  config.registry = &registry;
  config.enemyDecisionSeed = seed;
  std::vector<PlayerId> players;
  std::vector<EntityId> entities;
  for (const auto& player : state.players) {
    if (std::find(players.begin(), players.end(), player.player) !=
        players.end()) {
      return std::nullopt;
    }
    players.push_back(player.player);
    entities.push_back(player.entity);
    const auto* binding =
        Unique(seats, player.player, &SeatContentBinding::player);
    if (!binding) return std::nullopt;
    const auto* character = registry.findCharacter(binding->character);
    if (!character || character->id != binding->character ||
        character->baseMaxHp <= 0 || character->baseEnergy < 0) {
      return std::nullopt;
    }
    config.seats.push_back(
        {player.player, character->baseEnergy, character->drawPerTurn});
    for (const auto& hook : character->hooks) {
      config.hooks.push_back({player.entity, hook, &registry});
    }
    for (const auto id : binding->relics) {
      const auto* relic = registry.findRelic(id);
      if (!relic || relic->id != id ||
          relic->dragonEffect > DragonRelicEffect::EndHandGuard)
        return std::nullopt;
      if (relic->dragonEffect != DragonRelicEffect::None) {
        config.seats.back().dragonEffects.push_back(relic->dragonEffect);
      }
      if (relic->drawOnFirstHeavyAttack)
        config.seats.back().drawOnFirstHeavyAttack = true;
      EventRelicRuntime::Install(config.seats.back().eventRelics, id);
      for (const auto& hook : relic->hooks) {
        config.hooks.push_back({player.entity, hook, &registry});
      }
    }
  }
  std::optional<EntityId> taotie, angel;
  for (const auto& enemy : state.enemies) {
    entities.push_back(enemy.entity);
    const auto* binding =
        Unique(enemies, enemy.entity, &EnemyContentBinding::enemy);
    if (!binding) return std::nullopt;
    const auto* definition = registry.findEnemy(binding->definition);
    if (!definition || definition->id != binding->definition ||
        definition->maxHp <= 0 || definition->mechanic > BossMechanic::Dragon ||
        definition->monster > MonsterMechanic::InfectionMinion ||
        (definition->mechanic != BossMechanic::None &&
         definition->monster != MonsterMechanic::None) ||
        definition->openingBlock < 0 || definition->openingArtifact < 0 ||
        (definition->secondPhaseHp && *definition->secondPhaseHp <= 0)) {
      return std::nullopt;
    }
    std::vector<StatusTypeId> openingTypes;
    for (const auto& status : definition->openingStatuses) {
      if (status.stacks <= 0 || status.status == kArtifactStatus ||
          !StatusSystem::CanApply(status.status, status.stacks) ||
          std::find(openingTypes.begin(), openingTypes.end(), status.status) !=
              openingTypes.end()) {
        return std::nullopt;
      }
      openingTypes.push_back(status.status);
    }
    const auto* policy = registry.findEnemyPolicy(definition->policy);
    if (!policy && definition->mechanic != BossMechanic::Hematite &&
        definition->mechanic != BossMechanic::Obsidian)
      return std::nullopt;
    // 每个随从归属其前方最近的对应本体；孤立随从不是合法遭遇。
    std::optional<EntityId> parent;
    switch (definition->mechanic) {
      case BossMechanic::Taotie:
        taotie = enemy.entity;
        break;
      case BossMechanic::Angel:
        angel = enemy.entity;
        break;
      case BossMechanic::Hematite:
      case BossMechanic::Obsidian:
        if (!taotie) return std::nullopt;
        parent = taotie;
        break;
      case BossMechanic::CherubA:
      case BossMechanic::CherubB:
        if (!angel) return std::nullopt;
        parent = angel;
        break;
      default:
        break;
    }
    const auto multiplier = state.enemyScalingMultiplier;
    auto secondPhaseHp = definition->secondPhaseHp;
    if (secondPhaseHp)
      *secondPhaseHp = ScaleEnemyValue(*secondPhaseHp, multiplier);
    auto openingStatuses = definition->openingStatuses;
    for (auto& status : openingStatuses) {
      if (status.status == kMetallicizeStatus)
        status.stacks = ScaleEnemyValue(status.stacks, multiplier);
    }
    config.enemies.push_back(
        {enemy.entity, 0, policy, definition->mechanic,
         ScaleEnemyValue(definition->openingBlock, multiplier),
         ScaleEnemyValue(definition->openingArtifact, multiplier),
         secondPhaseHp, parent, std::move(openingStatuses),
         definition->monster});
  }
  std::sort(entities.begin(), entities.end());
  if (std::adjacent_find(entities.begin(), entities.end()) != entities.end()) {
    return std::nullopt;
  }
  for (const auto& instance : state.cardInstances) {
    if (std::find(players.begin(), players.end(), instance.owner) ==
        players.end()) {
      return std::nullopt;
    }
    const auto it = std::find_if(
        config.cards.begin(), config.cards.end(),
        [&](const auto& card) { return card.id == instance.definition; });
    if (it != config.cards.end()) {
      if (instance.upgraded && !it->upgraded) return std::nullopt;
      continue;
    }
    const auto* definition = registry.findCard(instance.definition);
    if (!definition || definition->id != instance.definition ||
        !ValidateCardDefinition(*definition, registry) ||
        (instance.upgraded && !definition->upgraded)) {
      return std::nullopt;
    }
    config.cards.push_back(*definition);
  }
  if (!HookSystem::Valid(state, config.hooks)) return std::nullopt;
  return config;
}
}  // namespace cts::battle
