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
  功    能：公开一项状态的当前值。
  说    明：层数可为负值，持续轮数只在该状态有计时记录时提供。
 ***************************************************************************/
struct StatusView {
  StatusTypeId type;
  std::int32_t stacks;
  std::optional<std::uint32_t> remainingTurns;
};

/***************************************************************************
  类型名称：CombatantView
  功    能：提供玩家或敌人的公开战况。
  说    明：以实体编号关联目标，状态列表保留层数及持续时间，省略施加来源。
 ***************************************************************************/
struct CombatantView {
  EntityId id;
  std::int32_t hp;
  std::int32_t maxHp;
  std::int32_t block;
  std::vector<StatusView> statuses;
};

// 仅投影实例额外获得、并未印在当前形态正面的关键词。
inline constexpr std::uint8_t kAddedEthereal = 1u << 0;
inline constexpr std::uint8_t kAddedExhaust = 1u << 1;
inline constexpr std::uint8_t kAddedRetain = 1u << 2;
inline constexpr std::uint8_t kAddedSly = 1u << 3;
inline constexpr std::uint8_t kMaxCardReplay = 32;

/***************************************************************************
  类型名称：CardView
  功    能：描述卡牌实例的公开牌面。
  说    明：记录实例与定义编号、升级状态、费用及临时关键词，供快照和选择候选使用。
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

// 沿用 F03 的 W1Shield 标识，现用于抵挡第二阶段首次攻击 W2。
/***************************************************************************
  类型名称：DragonRelicEffect
  功    能：标识巨龙战斗相关的遗物机制。
  说    明：按招式、转阶段和轮末伤害等时机处理对应防护。
 ***************************************************************************/
enum class DragonRelicEffect { None, G2Shield, W1Shield, Seal, EndHandGuard };
/***************************************************************************
  类型名称：RelicDefinition
  功    能：声明遗物的战斗钩子及专属效果。
  说    明：内容库按遗物编号提供定义，核心在对应时机处理钩子与特殊规则。
 ***************************************************************************/
struct RelicDefinition {
  RelicDefinitionId id;
  std::vector<HookSpec> hooks;
  DragonRelicEffect dragonEffect = DragonRelicEffect::None;
  bool drawOnFirstHeavyAttack = false;
};

/***************************************************************************
  类型名称：BossMechanic
  功    能：标识首领使用的专属战斗机制。
  说    明：随敌人定义提供，核心据此处理对应的行动和阶段规则。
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
  功    能：标识普通敌人使用的特殊机制。
  说    明：由可信敌人定义指定，决定行动规划和受击等反应。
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
  功    能：指定敌人支援的目标范围。
  说    明：按遭遇站位选择第一位、第二位或其他存活同伴。
 ***************************************************************************/
enum class EnemySupport { None, First, Second, AllOthers };
/***************************************************************************
  类型名称：EnemyAid
  功    能：指定敌人向同伴提供的支援。
  说    明：目标规则决定受益者，格挡和力量分别结算。
 ***************************************************************************/
struct EnemyAid {
  EnemySupport target = EnemySupport::None;
  int block = 0;
  int strength = 0;
};
/***************************************************************************
  类型名称：EnemyDefinition
  功    能：定义敌人的开场属性、行动策略和特殊机制。
  说    明：可配置第二条生命，转阶段时沿用原实体编号和策略。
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
  功    能：指定敌方招式如何选择玩家。
  说    明：固定目标取首个可用对象，指定目标保留全部有效偏好。随机、最低生命和全体策略均只考虑存活席位。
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
  功    能：描述敌人策略为一次行动生成的完整招式。
  说    明：核心按目标策略筛选偏好名单，按声明顺序执行效果，再向符合条件的同伴提供支援。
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
  功    能：标明一条敌人意图预览的类别。
  说    明：攻击和格挡显示数值，状态显示层数，特殊操作可附带状态提示。
 ***************************************************************************/
enum class IntentKind { Attack, Block, Status, Special };

/***************************************************************************
  类型名称：IntentPreview
  功    能：描述一项可公开的招式效果。
  说    明：数值按类别表示伤害、格挡或层数，次数表示重复执行次数。状态编号仅在有对应提示时填写。
 ***************************************************************************/
struct IntentPreview {
  IntentKind kind;
  std::int32_t amount;
  std::uint32_t repetitions;
  std::optional<StatusTypeId> status;
};

/***************************************************************************
  类型名称：EnemyIntent
  功    能：公开敌人准备执行的招式及其实际目标。
  说    明：目标列表由核心筛选，预览按效果顺序生成。绑定目标的效果在无合法目标时省略。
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
    功    能：表示玩家能看到的火药桶引信提示。
    说    明：区分隐藏、警告和嘶响，具体引爆轮次由房主保留。
   ***************************************************************************/
  enum class BarrelCue { Hidden, Warning, Hissing };
  BarrelCue barrelCue = BarrelCue::Hidden;
};
/***************************************************************************
  类型名称：EnemyDecisionView
  功    能：向敌人策略提供本次规划所需的战况。
  说    明：策略可按决策原因和上一条意图调整招式，通过双方的实体视图判断可选目标。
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
  功    能：记录一次伤害结算的实际结果。
  说    明：区分格挡吸收量和生命损失，供后续效果读取实际命中结果。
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
  功    能：提供内容规则求值时的战况副本。
  说    明：按当前执行步骤读取手牌、资源和历史记录，规则返回效果规格，由核心安排实际结算。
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
    返 回 值：从零到候选数量减一之间的下标。
    说    明：调用者须提供正的候选数量，抽取会推进核心提供的随机流。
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
    说    明：按当前战况选择招式，核心验证计划并确定实际目标，校验失败时丢弃本次随机进度。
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
    说    明：使用传入的战况和整数参数计算效果，按返回顺序由核心解析和执行。
   ***************************************************************************/
  virtual std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView&,
      const std::vector<std::int32_t>& arguments) const = 0;
};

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
  功    能：约定核心查找卡牌、角色、敌人、遗物和规则的接口。
  说    明：通过虚函数访问内容库，返回的定义和策略由提供方持有。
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
    功    能：按定义编号查找卡牌。
    输入参数：未命名参数：卡牌定义编号。
    返 回 值：借用的卡牌定义指针，未找到时返回 nullptr。
    说    明：定义由内容库持有，同一张牌的多个实例可共用该定义。
   ***************************************************************************/
  virtual const CardDefinition* findCard(CardDefinitionId) const = 0;
  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：未命名参数：角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：入场时读取角色的初始属性和牌组，结果由内容库持有。
   ***************************************************************************/
  virtual const CharacterDefinition* findCharacter(
      CharacterDefinitionId) const = 0;
  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：未命名参数：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：按入场记录中的遗物编号查找效果，结果由内容库持有。
   ***************************************************************************/
  virtual const RelicDefinition* findRelic(RelicDefinitionId) const = 0;
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人配置。
    输入参数：未命名参数：敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：返回内容库持有的静态定义，战斗实例通过实体编号另行查找。
   ***************************************************************************/
  virtual const EnemyDefinition* findEnemy(EnemyDefinitionId) const = 0;
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：未命名参数：敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：返回内容库持有的策略，供敌人规划使用，借用期间须保持有效。
   ***************************************************************************/
  virtual const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId) const = 0;
  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：未命名参数：内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：按自定义效果的规则编号查找实现，内容库负责维持对象生命周期。
   ***************************************************************************/
  virtual const IContentRule* findRule(ContentRuleId) const = 0;
  /***************************************************************************
    函数名称：findPotion
    功    能：按定义编号查找药水。
    输入参数：未命名参数：药水定义编号。
    返 回 值：指向对应药水的借用指针，未找到时返回 nullptr。
    说    明：默认实现不提供药水。派生类返回的定义由内容库持有。
   ***************************************************************************/
  virtual const PotionDefinition* findPotion(PotionDefinitionId) const {
    return nullptr;
  }
  /***************************************************************************
    函数名称：canHoldPotion
    功    能：判断能否持有药水。
    输入参数：未命名参数：角色定义编号；id：药水定义编号。
    返 回 值：该角色可持有此药水时为 true。
    说    明：默认仅检查定义是否存在，派生类可增加角色限制。
   ***************************************************************************/
  virtual bool canHoldPotion(CharacterDefinitionId,
                             PotionDefinitionId id) const {
    return findPotion(id) != nullptr;
  }
  /***************************************************************************
    函数名称：rollPotion
    功    能：从角色可用的药水池随机抽取一种药水。
    输入参数：角色编号；用于抽取的随机源，抽取时推进其状态。
    返 回 值：抽中的定义编号，无可用候选时为空。
    说    明：默认实现不消耗随机数，返回空值。
   ***************************************************************************/
  virtual std::optional<PotionDefinitionId> rollPotion(CharacterDefinitionId,
                                                       DecisionRandom&) const {
    return std::nullopt;
  }
  /***************************************************************************
    函数名称：potionWine
    功    能：查询该角色的葡萄酒效果对应的药水。
    输入参数：未命名参数：角色定义编号。
    返 回 值：药水定义编号，未取得结果时为空。
    说    明：默认实现不指定药水。
   ***************************************************************************/
  virtual std::optional<PotionDefinitionId> potionWine(
      CharacterDefinitionId) const {
    return std::nullopt;
  }
  /***************************************************************************
    函数名称：colorlessPool
    功    能：获取角色可用的无色牌候选。
    输入参数：候选池类别；角色编号；是否为多人战斗；原卡牌定义编号，缺省时使用空编号。
    返 回 值：可生成的定义及形态列表。
    说    明：默认实现返回空列表，派生类按候选池和角色规则提供内容。
   ***************************************************************************/
  virtual std::vector<CardGenerationEntry> colorlessPool(
      ColorlessPool, CharacterDefinitionId, bool, CardDefinitionId = {}) const {
    return {};
  }
};

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTPROVIDER_H_
