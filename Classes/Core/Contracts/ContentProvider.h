/***************************************************************************
  文件名称：ContentProvider.h
  功    能：汇总 A-B 内容、敌人策略、只读视图契约。
  调用关系：ContentAssembly、EnemyPlanning 与 B 的内容提供者包含本文件。
  说    明：由接入工具按本地已有定义生成；未重复定义现有公共类型。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTPROVIDER_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTPROVIDER_H_

#include <cstddef>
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
// 仅投影实例额外获得、并未印在当前形态正面的关键词。
inline constexpr std::uint8_t kAddedEthereal = 1u << 0;
inline constexpr std::uint8_t kAddedExhaust = 1u << 1;
inline constexpr std::uint8_t kAddedRetain = 1u << 2;
inline constexpr std::uint8_t kAddedSly = 1u << 3;
inline constexpr std::uint8_t kMaxCardReplay = 32;

struct CardView {
    CardInstanceId id;
    CardDefinitionId definition;
    bool upgraded;
    std::int32_t energyCost;
    std::int32_t infection = 0;
    bool inky = false;
    std::uint8_t addedKeywords = 0;
    std::uint8_t replay = 0;  // 额外执行次数，不含首次执行。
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
// W1Shield is the existing F03 effect identifier; it now protects against phase 2's first attack (W2).
enum class DragonRelicEffect { None, G2Shield, W1Shield, Seal, EndHandGuard };
struct RelicDefinition {
    RelicDefinitionId id;
    std::vector<HookSpec> hooks;
    DragonRelicEffect dragonEffect = DragonRelicEffect::None;
    bool drawOnFirstHeavyAttack = false;
};

/***************************************************************************
  类型名称：EnemyDefinition
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
/***************************************************************************
  类型名称：EnemyDefinition
  功    能：静态敌人定义；可选第二条生命，使用同一策略读取 phase。
  说    明：默认无阶段；第二阶段生命必须为正，转换丢弃溢出伤害。
 ***************************************************************************/
enum class BossMechanic {
    None, Taotie, Hematite, Obsidian, Medusa, Giant, Mirror, Minotaur,
    Angel, CherubA, CherubB, Dragon
};
// 可信内容选择核心支持的普通怪规则；不由客户端或 moveId 分配规则。
enum class MonsterMechanic {
    None, Overload, Probe, Burn, Supply, Demolition, Barrel, Hearing, FeignDeath, Reflection,
    Imitate, Sleep, Bell, Steal, ProtectThief, ShieldBash, Drain, Swordsman, Mirror,
    Pendulum, Shatter, Infection, Enrage, Pride, Escort, Fury, Judgment, Train,
    LifeLink, Champion, Imbalance, Discipline, BatSwarm, InfectionMinion
};
enum class EnemySupport { None, First, Second, AllOthers };
struct EnemyAid {
    EnemySupport target = EnemySupport::None;
    int block = 0;
    int strength = 0;
};
struct EnemyDefinition {
    EnemyDefinitionId id;
    std::int32_t maxHp;
    EnemyPolicyId policy;
    std::optional<std::int32_t> secondPhaseHp;
    BossMechanic mechanic = BossMechanic::None;
    int openingBlock = 0;
    int openingArtifact = 0;
    std::vector<ApplyStatusSpec> openingStatuses{};
    MonsterMechanic monster = MonsterMechanic::None;
    // Multiplayer catalog IDs keep their legacy stats for unclassified setups.
    std::optional<std::int32_t> soloMaxHp;
};

/***************************************************************************
  类型名称：EnemyTargetPolicy
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
enum class EnemyTargetPolicy { Fixed, RandomLiving, LowestHp, Specified, AllLiving };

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
    EnemyAid aid{};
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
struct MonsterFacts {
    std::optional<bool> previousHit;
    std::optional<std::uint32_t> leaderMove;
    std::optional<bool> awakened;
    std::vector<CardDefinitionId> played;
    int reflectedLoss = 0;
    bool crossedThreshold = false;
    bool enraged = false;
    bool skipped = false;
    std::uint32_t firstRound = 1;
    std::optional<int> shieldBeforeClear;
    bool heardThirdCard = false;
    // Only the current display cue, never the host's assigned fuse round.
    enum class BarrelCue { Hidden, Warning, Hissing };
    BarrelCue barrelCue = BarrelCue::Hidden;
};
struct EnemyDecisionView {
    std::uint32_t round;
    EntityId actor;
    DecisionReason reason;
    std::optional<EnemyIntent> previous;
    std::vector<CombatantView> players;
    std::vector<CombatantView> enemies;
    std::uint32_t phase = 1;
    bool phaseOpeningPending = false;
    std::uint32_t lastExecutedMove = 0;
    CardClass lastPlayedClass = CardClass::Other;
    bool napping = false;
    int completedNaps = 0;
    int rage = 0;
    int crowns = 0;
    bool hematiteAlive = false;
    bool obsidianAlive = false;
    std::optional<MonsterFacts> monsterFacts;
};

/***************************************************************************
  类型名称：EffectReadView
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
/***************************************************************************
  类型名称：EffectHistory / DamageReadResult
  功    能：战斗内实际已完成的资源与行为计数，以及最后一段伤害结果。
  说    明：出牌次数含本次已付费出牌；本次付费与卡实例独立提供。
 ***************************************************************************/
struct EffectHistory {
    std::uint64_t cardsPlayed = 0;
    std::uint64_t normalDrawn = 0;
    std::uint64_t extraDrawn = 0;
    std::uint64_t cardsDiscarded = 0;
    std::uint64_t cardsExhausted = 0;
    std::uint64_t hpLost = 0;
    std::uint64_t enemyAttackHpLost = 0;
    std::uint64_t attacksPlayed = 0, skillsPlayed = 0, powersPlayed = 0;
    std::uint64_t hpLossCount = 0, kills = 0;
};
struct DamageReadResult {
    EntityId target{};
    DamageKind kind = DamageKind::Attack;
    std::int32_t blockAbsorbed = 0;
    std::int32_t hpLost = 0;
    bool depletedHp = false;  // 归零不等于真正击杀（可能转阶段）。
    bool killed = false;
    bool causedGhoulFeign = false;  // 仅本次直接打入食尸鬼假死，不是通用击杀。
};
/***************************************************************************
  类型名称：CardSelectionReadResult
  功    能：描述本次选牌步骤实际选中或移动的卡牌。
  说    明：destination 为空表示仅选择；cards 保持提交顺序。
 ***************************************************************************/
struct CardSelectionReadResult {
    CardZone source = CardZone::Hand;
    std::optional<CardZone> destination;
    std::vector<CardView> cards;
};
struct EffectReadView {
    BattleViewStamp stamp;
    BattlePhase phase;
    EntityId actor;
    std::optional<HookPoint> hook;
    std::vector<EntityId> targets;
    std::vector<CombatantView> combatants;
    std::vector<CardView> ownHand;
    // 分阵营视图与本人资源，均在实际规则执行时复制。
    std::vector<CombatantView> players;
    std::vector<CombatantView> enemies;
    std::int32_t ownEnergy = 0;
    std::int32_t blockBeforeTurn = 0;
    std::optional<std::int64_t> normalDrawPending;
    std::size_t ownDrawCount = 0;
    std::size_t ownDiscardCount = 0;
    std::size_t ownExhaustCount = 0;
    EffectHistory roundHistory;
    EffectHistory previousRoundHistory;
    EffectHistory battleHistory;
    std::optional<CardInstanceId> resolvingCard;
    std::int32_t paidEnergy = 0;
    std::vector<CardInstanceId> lastDrawn;
    std::vector<CardView> lastDrawnCards;
    std::vector<CardView> ownDraw;
    std::vector<CardView> ownDiscard;
    std::vector<CardView> ownExhaust;
    std::optional<DamageReadResult> lastDamage;
    // 仅在本张牌结算期间有效；原手牌位置从 0 开始。
    std::optional<std::size_t> resolvingHandIndex;
    std::optional<CardSelectionReadResult> lastSelection;
    int xValue = 0;  // 自动打出时可与实付费用不同。
    std::vector<DamageReadResult> playDamage;
    std::uint64_t teamExhausted = 0;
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
enum class ColorlessPool { Discovery, AllColorless, Attacks, Jackpot, Transform };

class ContentRegistry {
public:
    virtual ~ContentRegistry() = default;
    virtual const CardDefinition* findCard(CardDefinitionId) const = 0;
    virtual const CharacterDefinition* findCharacter(CharacterDefinitionId) const = 0;
    virtual const RelicDefinition* findRelic(RelicDefinitionId) const = 0;
    virtual const EnemyDefinition* findEnemy(EnemyDefinitionId) const = 0;
    virtual const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId) const = 0;
    virtual const IContentRule* findRule(ContentRuleId) const = 0;
    virtual const PotionDefinition* findPotion(PotionDefinitionId) const { return nullptr; }
    virtual bool canHoldPotion(CharacterDefinitionId, PotionDefinitionId id) const { return findPotion(id) != nullptr; }
    virtual std::optional<PotionDefinitionId> rollPotion(CharacterDefinitionId, DecisionRandom&) const { return std::nullopt; }
    virtual std::optional<PotionDefinitionId> potionWine(CharacterDefinitionId) const { return std::nullopt; }
    virtual std::vector<CardGenerationEntry> colorlessPool(
        ColorlessPool, CharacterDefinitionId, bool, CardDefinitionId = {}) const { return {}; }
};

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTPROVIDER_H_
