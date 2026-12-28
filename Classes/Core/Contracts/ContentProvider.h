/***************************************************************************
  文件名称：ContentProvider.h
  功    能：描述战斗核心从内容库读取的角色、敌人、策略及规则。
  调用关系：ContentAssembly 从注册表查找定义，EnemyPlanning 通过策略接口生成行动计划。
  说    明：定义和策略由内容模块提供，核心负责验证及执行。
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
  功    能：标识角色的静态定义。
  说    明：与玩家席位 ID 分离，用于查找初始属性及牌组。
 ***************************************************************************/
enum class CharacterDefinitionId : std::uint32_t {};

/***************************************************************************
  类型名称：EnemyDefinitionId
  功    能：标识敌人种类的静态定义。
  说    明：同类敌人可以共用定义，各自拥有独立实体编号。
 ***************************************************************************/
enum class EnemyDefinitionId : std::uint32_t {};

/***************************************************************************
  类型名称：RelicDefinitionId
  功    能：标识注册表中的遗物定义。
  说    明：由入场配置引用，用于查找遗物效果。
 ***************************************************************************/
enum class RelicDefinitionId : std::uint32_t {};

/***************************************************************************
  类型名称：EnemyPolicyId
  功    能：标识对应的敌人决策策略。
  说    明：注册表据此定位实现 IEnemyPolicy 的对象。
 ***************************************************************************/
enum class EnemyPolicyId : std::uint32_t {};

/***************************************************************************
  类型名称：StatusView
  功    能：公开状态效果的类型、层数及持续信息。
  说    明：供客户端展示，权威状态由核心维护。
 ***************************************************************************/
struct StatusView {
  StatusTypeId type;
  std::int32_t stacks;
  std::optional<std::uint32_t> remainingTurns;
};

/***************************************************************************
  类型名称：CombatantView
  功    能：提供参战实体的生命、格挡及状态视图。
  说    明：用于构建公开快照，隐藏内部规则状态。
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

/***************************************************************************
  类型名称：CardView
  功    能：将卡面数据绘制为可交互节点。
  说    明：继承 cocos2d::Node，缓存基础布局和交互标记，手牌区通过这些状态控制视觉反馈。
 ***************************************************************************/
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
  功    能：描述角色的开场属性与初始牌组。
  说    明：内容库保存定义，入场时按玩家席位构建独立状态。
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
// 沿用 F03 的 W1Shield 标识，现用于抵挡第二阶段首次攻击 W2。
/***************************************************************************
  类型名称：DragonRelicEffect
  功    能：区分巨龙遗物效果的取值。
  说    明：取值包括 None、G2Shield、W1Shield、Seal、EndHandGuard。
 ***************************************************************************/
enum class DragonRelicEffect { None, G2Shield, W1Shield, Seal, EndHandGuard };
/***************************************************************************
  类型名称：RelicDefinition
  功    能：保存遗物定义相关的编号、钩子、巨龙效果。
  说    明：包含 id、hooks、dragonEffect、drawOnFirstHeavyAttack 字段。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：BossMechanic
  功    能：静态敌人定义；可选第二条生命，使用同一策略读取phase。
  说    明：默认无阶段；第二阶段生命必须为正，转换丢弃溢出伤害。
 ***************************************************************************/
enum class BossMechanic {
  None,
  Taotie,
  Hematite,
  Obsidian,
  Medusa,
  Giant,
  Mirror,
  Minotaur,
  Angel,
  CherubA,
  CherubB,
  Dragon
};
// 可信内容选择核心支持的普通怪规则；不由客户端或 moveId 分配规则。
/***************************************************************************
  类型名称：MonsterMechanic
  功    能：区分怪物机制的取值。
  说    明：取值包括 None、Overload、Probe、Burn、Supply 等。
 ***************************************************************************/
enum class MonsterMechanic {
  None,
  Overload,
  Probe,
  Burn,
  Supply,
  Demolition,
  Barrel,
  Hearing,
  FeignDeath,
  Reflection,
  Imitate,
  Sleep,
  Bell,
  Steal,
  ProtectThief,
  ShieldBash,
  Drain,
  Swordsman,
  Mirror,
  Pendulum,
  Shatter,
  Infection,
  Enrage,
  Pride,
  Escort,
  Fury,
  Judgment,
  Train,
  LifeLink,
  Champion,
  Imbalance,
  Discipline,
  BatSwarm,
  InfectionMinion
};
/***************************************************************************
  类型名称：EnemySupport
  功    能：区分敌人支援的取值。
  说    明：取值包括 None、First、Second、AllOthers。
 ***************************************************************************/
enum class EnemySupport { None, First, Second, AllOthers };
/***************************************************************************
  类型名称：EnemyAid
  功    能：保存敌人支援相关的目标、格挡、力量。
  说    明：包含 target、block、strength 字段。
 ***************************************************************************/
struct EnemyAid {
  EnemySupport target = EnemySupport::None;
  int block = 0;
  int strength = 0;
};
/***************************************************************************
  类型名称：EnemyDefinition
  功    能：保存敌人定义相关的编号、最大生命值、策略。
  说    明：包含 id、maxHp、policy、secondPhaseHp、mechanic 等字段。
 ***************************************************************************/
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
  // 未分类配置中的多人目录编号沿用旧属性。
  std::optional<std::int32_t> soloMaxHp;
};

/***************************************************************************
  类型名称：EnemyTargetPolicy
  功    能：约定敌方计划选择目标的方式。
  说    明：由敌方规划逻辑解释，目标失效时重新核对。
 ***************************************************************************/
enum class EnemyTargetPolicy {
  Fixed,
  RandomLiving,
  LowestHp,
  Specified,
  AllLiving
};

/***************************************************************************
  类型名称：EnemyPlan
  功    能：保存敌方计划的招式、目标及效果。
  说    明：核心执行前重新核对目标，公开意图只提供展示所需的信息。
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
  功    能：区分攻击、格挡、状态和特殊意图。
  说    明：供界面选择相应的展示方式。
 ***************************************************************************/
enum class IntentKind { Attack, Block, Status, Special };

/***************************************************************************
  类型名称：IntentPreview
  功    能：保存意图中可公开的数值提示。
  说    明：与完整行动计划分开，供客户端展示。
 ***************************************************************************/
struct IntentPreview {
  IntentKind kind;
  std::int32_t amount;
  std::uint32_t repetitions;
  std::optional<StatusTypeId> status;
};

/***************************************************************************
  类型名称：EnemyIntent
  功    能：表示向玩家公开的敌人行动意图。
  说    明：由敌人计划生成，内容随快照或意图变更事件发布。
 ***************************************************************************/
struct EnemyIntent {
  std::uint32_t moveId;
  std::vector<EntityId> targets;
  std::vector<IntentPreview> previews;
};

/***************************************************************************
  类型名称：DecisionReason
  功    能：标记敌方规划的触发原因。
  说    明：区分轮初规划、场面变化和行动前检查。
 ***************************************************************************/
enum class DecisionReason { RoundPlanning, BoardChanged, BeforeAction };

/***************************************************************************
  类型名称：EnemyDecisionView
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
/***************************************************************************
  类型名称：MonsterFacts
  功    能：汇总怪物策略需要读取的战斗事实。
  说    明：决策时以值传递规则所需信息，避免直接修改战斗模型。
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
  // 只公开当前提示，隐藏房主指定的引爆轮次。
  /***************************************************************************
    类型名称：BarrelCue
    功    能：区分火药桶提示的取值。
    说    明：取值包括 Hidden、Warning、Hissing。
   ***************************************************************************/
  enum class BarrelCue { Hidden, Warning, Hissing };
  BarrelCue barrelCue = BarrelCue::Hidden;
};
/***************************************************************************
  类型名称：EnemyDecisionView
  功    能：提供敌人决策的读取视图。
  说    明：包含 round、actor、reason、previous、players 等字段。
 ***************************************************************************/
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
  类型名称：EffectHistory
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
/***************************************************************************
  类型名称：DamageReadResult
  功    能：汇总伤害读取的处理结果。
  说    明：包含 target、kind、blockAbsorbed、hpLost、depletedHp 等字段。
 ***************************************************************************/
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
  说    明：destination为空表示仅选择；cards保持提交顺序。
 ***************************************************************************/
struct CardSelectionReadResult {
  CardZone source = CardZone::Hand;
  std::optional<CardZone> destination;
  std::vector<CardView> cards;
};
/***************************************************************************
  类型名称：EffectReadView
  功    能：提供效果读取的读取视图。
  说    明：包含 stamp、phase、actor、hook、targets 等字段。
 ***************************************************************************/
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
  功    能：约定敌方策略使用的随机索引接口。
  说    明：由核心控制随机源，策略通过虚函数取得结果。
 ***************************************************************************/
class DecisionRandom {
 public:
  /***************************************************************************
    函数名称：~DecisionRandom
    功    能：结束 DecisionRandom 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由编译器生成默认实现。
   ***************************************************************************/
  virtual ~DecisionRandom() = default;
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：纯虚接口，具体行为由派生类提供。
   ***************************************************************************/
  virtual std::uint32_t uniformIndex(std::uint32_t count) = 0;
};

/***************************************************************************
  类型名称：IEnemyPolicy
  功    能：约定敌人如何根据只读战况生成行动计划。
  说    明：具体策略实现 plan，核心提供随机输入并校验计划。
 ***************************************************************************/
class IEnemyPolicy {
 public:
  /***************************************************************************
    函数名称：~IEnemyPolicy
    功    能：结束 IEnemyPolicy 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由编译器生成默认实现。
   ***************************************************************************/
  virtual ~IEnemyPolicy() = default;
  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：未命名参数：用于规划的只读敌方决策视图；未命名参数：由核心提供的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：由派生类实现，核心按当前战况调用。
   ***************************************************************************/
  virtual EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const = 0;
};

/***************************************************************************
  类型名称：IContentRule
  功    能：约定特殊内容规则的求值接口。
  说    明：实现类读取效果上下文并返回基础效果规格，由核心执行。
 ***************************************************************************/
class IContentRule {
 public:
  /***************************************************************************
    函数名称：~IContentRule
    功    能：结束 IContentRule 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由编译器生成默认实现。
   ***************************************************************************/
  virtual ~IContentRule() = default;
  /***************************************************************************
    函数名称：evaluate
    功    能：根据效果上下文计算基础效果序列。
    输入参数：未命名参数：求值时可读取的战斗信息；arguments：随效果规格传入的整数参数列表。
    返 回 值：按执行顺序组织的效果规格列表。
    说    明：由派生类实现，核心按当前战况调用。
   ***************************************************************************/
  virtual std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView&,
      const std::vector<std::int32_t>& arguments) const = 0;
};

/***************************************************************************
  类型名称：ContentRegistry
  功    能：沿用 core-api.md 中 A-B 公共值类型或接口。
  说    明：仅当本地尚未定义该类型时补齐。
 ***************************************************************************/
/***************************************************************************
  类型名称：ColorlessPool
  功    能：区分无色牌的候选池。
  说    明：由内容库提供生成候选，战斗核心负责具体抽取。
 ***************************************************************************/
enum class ColorlessPool {
  Discovery,
  AllColorless,
  Attacks,
  Jackpot,
  Transform
};

/***************************************************************************
  类型名称：ContentRegistry
  功    能：组织内容注册表的查找牌、查找角色。
  说    明：通过 findCard、findCharacter、findRelic 提供相关操作。
 ***************************************************************************/
class ContentRegistry {
 public:
  /***************************************************************************
    函数名称：~ContentRegistry
    功    能：结束 ContentRegistry 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由编译器生成默认实现。
   ***************************************************************************/
  virtual ~ContentRegistry() = default;
  /***************************************************************************
    函数名称：findCard
    功    能：按定义编号查找牌。
    输入参数：未命名参数：卡牌定义编号。
    返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
    说    明：纯虚接口，具体行为由派生类提供。
   ***************************************************************************/
  virtual const CardDefinition* findCard(CardDefinitionId) const = 0;
  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：未命名参数：角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：纯虚接口，具体行为由派生类提供。
   ***************************************************************************/
  virtual const CharacterDefinition* findCharacter(
      CharacterDefinitionId) const = 0;
  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：未命名参数：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：纯虚接口，具体行为由派生类提供。
   ***************************************************************************/
  virtual const RelicDefinition* findRelic(RelicDefinitionId) const = 0;
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：未命名参数：敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  virtual const EnemyDefinition* findEnemy(EnemyDefinitionId) const = 0;
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：未命名参数：敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：纯虚接口，具体行为由派生类提供。
   ***************************************************************************/
  virtual const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId) const = 0;
  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：未命名参数：内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：纯虚接口，具体行为由派生类提供。
   ***************************************************************************/
  virtual const IContentRule* findRule(ContentRuleId) const = 0;
  /***************************************************************************
    函数名称：findPotion
    功    能：按定义编号查找药水。
    输入参数：未命名参数：药水定义编号。
    返 回 值：指向对应药水的借用指针，未找到时返回 nullptr。
    说    明：以 nullptr 为依据。
   ***************************************************************************/
  virtual const PotionDefinition* findPotion(PotionDefinitionId) const {
    return nullptr;
  }
  /***************************************************************************
    函数名称：canHoldPotion
    功    能：判断能否持有药水。
    输入参数：未命名参数：角色定义编号；id：药水定义编号。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：以 findPotion(id) != nullptr 为依据，返回值随当前状态变化。
   ***************************************************************************/
  virtual bool canHoldPotion(CharacterDefinitionId,
                             PotionDefinitionId id) const {
    return findPotion(id) != nullptr;
  }
  /***************************************************************************
    函数名称：rollPotion
    功    能：取得随机抽取药水。
    输入参数：未命名参数：角色定义编号；未命名参数：由核心提供的随机源。
    返 回 值：药水定义编号，未取得结果时为空。
    说    明：以 std::nullopt 为依据。
   ***************************************************************************/
  virtual std::optional<PotionDefinitionId> rollPotion(CharacterDefinitionId,
                                                       DecisionRandom&) const {
    return std::nullopt;
  }
  /***************************************************************************
    函数名称：potionWine
    功    能：取得药水葡萄酒。
    输入参数：未命名参数：角色定义编号。
    返 回 值：药水定义编号，未取得结果时为空。
    说    明：以 std::nullopt 为依据。
   ***************************************************************************/
  virtual std::optional<PotionDefinitionId> potionWine(
      CharacterDefinitionId) const {
    return std::nullopt;
  }
  /***************************************************************************
    函数名称：colorlessPool
    功    能：取得无色牌候选池。
    输入参数：未命名参数：无色牌候选池；未命名参数：角色定义编号；未命名参数：标志；未命名参数：卡牌定义编号。
    返 回 值：牌生成条目列表。
    说    明：由 ContentRegistry 提供，使用当前实例的状态。
   ***************************************************************************/
  virtual std::vector<CardGenerationEntry> colorlessPool(
      ColorlessPool, CharacterDefinitionId, bool, CardDefinitionId = {}) const {
    return {};
  }
};

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTPROVIDER_H_
