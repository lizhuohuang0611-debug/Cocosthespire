/***************************************************************************
  文件名称：ContentProvider.h
  功    能：汇总 A-B 内容、敌人策略、只读视图契约。
  调用关系：ContentAssembly、EnemyPlanning 与 B 的内容提供者包含本文件。
  说    明：由接入工具按本地已有定义生成；未重复定义现有公共类型。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTPROVIDER_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTPROVIDER_H_

#include <cstdint>
#include <optional>
#include <vector>

#include "Common/Ids.h"
#include "Core/Contracts/BattleTypes.h"
#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {

/***************************************************************************
  类型名称：CharacterDefinitionId
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
enum class CharacterDefinitionId : std::uint32_t {};

/***************************************************************************
  类型名称：EnemyDefinitionId
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
enum class EnemyDefinitionId : std::uint32_t {};

/***************************************************************************
  类型名称：RelicDefinitionId
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
enum class RelicDefinitionId : std::uint32_t {};

/***************************************************************************
  类型名称：EnemyPolicyId
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
enum class EnemyPolicyId : std::uint32_t {};

/***************************************************************************
  类型名称：StatusView
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct StatusView {
    StatusTypeId type;
    std::int32_t stacks;
    std::optional<std::uint32_t> remainingTurns;
};

/***************************************************************************
  类型名称：CombatantView
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct CombatantView {
    EntityId id;
    std::int32_t hp;
    std::int32_t maxHp;
    std::int32_t block;
    std::vector<StatusView> statuses;
};

/***************************************************************************
  类型名称：CardView
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct CardView {
    CardInstanceId id;
    CardDefinitionId definition;
    bool upgraded;
    std::int32_t energyCost;
};

/***************************************************************************
  类型名称：CharacterDefinition
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct CharacterDefinition {
    CharacterDefinitionId id;
    std::int32_t baseMaxHp;
    std::int32_t baseEnergy;
    std::uint32_t drawPerTurn;
    std::vector<DeckEntry> starterDeck;
    std::vector<HookSpec> hooks;
};

/***************************************************************************
  类型名称：RelicDefinition
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct RelicDefinition { RelicDefinitionId id; std::vector<HookSpec> hooks; };

/***************************************************************************
  类型名称：EnemyDefinition
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct EnemyDefinition { EnemyDefinitionId id; std::int32_t maxHp; EnemyPolicyId policy; };

/***************************************************************************
  类型名称：EnemyTargetPolicy
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
enum class EnemyTargetPolicy { Fixed, RandomLiving, LowestHp, Specified };

/***************************************************************************
  类型名称：EnemyPlan
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct EnemyPlan {
    std::uint32_t moveId;
    EnemyTargetPolicy targetPolicy;
    std::vector<EntityId> preferredTargets;
    std::vector<EffectSpec> effects;
};

/***************************************************************************
  类型名称：IntentKind
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
enum class IntentKind { Attack, Block, Status, Special };

/***************************************************************************
  类型名称：IntentPreview
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct IntentPreview {
    IntentKind kind;
    std::int32_t amount;
    std::uint32_t repetitions;
    std::optional<StatusTypeId> status;
};

/***************************************************************************
  类型名称：EnemyIntent
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct EnemyIntent {
    std::uint32_t moveId;
    std::vector<EntityId> targets;
    std::vector<IntentPreview> previews;
};

/***************************************************************************
  类型名称：DecisionReason
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
enum class DecisionReason { RoundPlanning, BoardChanged, BeforeAction };

/***************************************************************************
  类型名称：EnemyDecisionView
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct EnemyDecisionView {
    std::uint32_t round;
    EntityId actor;
    DecisionReason reason;
    std::optional<EnemyIntent> previous;
    std::vector<CombatantView> players;
    std::vector<CombatantView> enemies;
};

/***************************************************************************
  类型名称：EffectReadView
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
struct EffectReadView {
    BattleViewStamp stamp;
    BattlePhase phase;
    EntityId actor;
    std::optional<HookPoint> hook;
    std::vector<EntityId> targets;
    std::vector<CombatantView> combatants;
    std::vector<CardView> ownHand;
};

/***************************************************************************
  类型名称：DecisionRandom
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
class DecisionRandom {
public:
    virtual ~DecisionRandom() = default;
    virtual std::uint32_t uniformIndex(std::uint32_t count) = 0;
};

/***************************************************************************
  类型名称：IEnemyPolicy
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
class IEnemyPolicy {
public:
    virtual ~IEnemyPolicy() = default;
    virtual EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const = 0;
};

/***************************************************************************
  类型名称：IContentRule
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
class IContentRule {
public:
    virtual ~IContentRule() = default;
    virtual std::vector<PrimitiveEffectSpec> evaluate(
        const EffectReadView&, const std::vector<std::int32_t>& arguments) const = 0;
};

/***************************************************************************
  类型名称：ContentRegistry
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
class ContentRegistry {
public:
    virtual ~ContentRegistry() = default;
    virtual const CardDefinition* findCard(CardDefinitionId) const = 0;
    virtual const CharacterDefinition* findCharacter(CharacterDefinitionId) const = 0;
    virtual const RelicDefinition* findRelic(RelicDefinitionId) const = 0;
    virtual const EnemyDefinition* findEnemy(EnemyDefinitionId) const = 0;
    virtual const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId) const = 0;
    virtual const IContentRule* findRule(ContentRuleId) const = 0;
};

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTPROVIDER_H_
