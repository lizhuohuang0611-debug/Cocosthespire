/***************************************************************************
  文件名称：ContentTypes.h
  功    能：描述卡牌、药水及触发器的效果参数和目标约束。
  调用关系：内容模块装配卡牌和药水定义，EffectResolver 读取效果规格。
  说    明：用 variant 区分效果种类，目标绑定和效果参数由核心解释。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTTYPES_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTTYPES_H_

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "Common/Ids.h"
#include "Core/Contracts/BattleTypes.h"

namespace cts::battle {

/***************************************************************************
  类型名称：TargetDomain
  功    能：描述卡牌合法目标的范围与数量。
  说    明：内容库提供目标规则，出牌入口按规则校验。
 ***************************************************************************/
enum class TargetDomain {
  None,
  Self,
  LivingPlayers,
  LivingEnemies,
  OwnHand,
  OwnDiscard,
  OwnExhaust,
  OwnDraw,
  OtherLivingPlayers,
  GeneratedCards
};
/***************************************************************************
  函数名称：IsCardChoiceDomain
  功    能：判断目标域是否要求选择卡牌。
  输入参数：domain：允许选择的目标范围。
  返 回 值：属于本人牌区或生成候选时为 true，否则为 false。
  说    明：生成的候选牌也属于卡牌选择域。
 ***************************************************************************/
inline bool IsCardChoiceDomain(TargetDomain domain) {
  return domain == TargetDomain::OwnHand ||
         domain == TargetDomain::OwnDiscard ||
         domain == TargetDomain::OwnExhaust ||
         domain == TargetDomain::OwnDraw ||
         domain == TargetDomain::GeneratedCards;
}
/***************************************************************************
  函数名称：ChoiceSourceZone
  功    能：取得选择来源牌区。
  输入参数：domain：允许选择的目标范围。
  返 回 值：本人牌区对应的枚举值，其他目标域返回空值。
  说    明：生成候选没有来源牌区，实体目标也不映射到牌区。
 ***************************************************************************/
inline std::optional<CardZone> ChoiceSourceZone(TargetDomain domain) {
  switch (domain) {
    case TargetDomain::OwnHand:
      return CardZone::Hand;
    case TargetDomain::OwnDiscard:
      return CardZone::Discard;
    case TargetDomain::OwnExhaust:
      return CardZone::Exhaust;
    case TargetDomain::OwnDraw:
      return CardZone::Draw;
    default:
      return std::nullopt;
  }
}
/***************************************************************************
  类型名称：TargetRule
  功    能：限制一次出牌所选对象的范围与数量。
  说    明：minCount和maxCount表示允许的最少与最多目标数。
 ***************************************************************************/
struct TargetRule {
  TargetDomain domain = TargetDomain::None;
  std::uint8_t minCount = 0;
  std::uint8_t maxCount = 0;
};

/***************************************************************************
  类型名称：TargetBinding
  功    能：描述效果的目标从哪里获得。
  说    明：与出牌时选择目标的规则不同；例如Actor表示效果作用于施放者。
 ***************************************************************************/
enum class TargetBinding {
  Actor,
  CommandTargets,
  ChoiceTargets,
  IntentTargets,
  AllLivingPlayers,
  AllLivingEnemies,
  OtherLivingEnemies,
  RandomLivingEnemy,
  CommandPlayer
};

/***************************************************************************
  类型名称：DealDamageSpec
  功    能：指定攻击伤害及专注倍率。
  说    明：效果解析时检查专注倍率是否在 1 至 4 之间。
 ***************************************************************************/
struct DealDamageSpec {
  std::int32_t amount = 0;
  int focusMultiplier = 1;
};

/***************************************************************************
  类型名称：PayHpSpec
  功    能：描述一种基础效果。
  说    明：消耗生命值；后续需要死亡取消规则。
 ***************************************************************************/
struct PayHpSpec {
  std::int32_t amount = 0;
};

/***************************************************************************
  类型名称：GainBlockSpec
  功    能：指定本次获得的格挡量。
  说    明：敌方金属化提供的数值已缩放，行动规划时跳过再次缩放。
 ***************************************************************************/
struct GainBlockSpec {
  std::int32_t amount = 0;
  // 敌方计划可直接将已缩放的金属化层数作为格挡量。
  bool fromMetallicize = false;
};

/***************************************************************************
  类型名称：DrawCardsSpec
  功    能：请求抽取指定数量的牌。
  说    明：可在手牌达到上限时提前停止，避免溢出。
 ***************************************************************************/
struct DrawCardsSpec {
  std::uint32_t count = 0;
  bool untilHandFull = false;  // 达到容量上限即停止，跳过溢出处理。
};

/***************************************************************************
  类型名称：ApplyStatusSpec
  功    能：描述一种基础效果。
  说    明：施加状态及层数；后续状态系统执行。
 ***************************************************************************/
struct ApplyStatusSpec {
  StatusTypeId status{};
  std::int32_t stacks = 0;
};

/***************************************************************************
  类型名称：RequestChoiceSpec
  功    能：请求玩家按目标规则进行选择。
  说    明：卡牌候选可按定义编号进一步筛选。
 ***************************************************************************/
struct RequestChoiceSpec {
  TargetRule rule{};
  // nullopt = 不筛选；存在但为空 = 无合法定义。内容库按类型或品质生成。
  std::optional<std::vector<CardDefinitionId>> allowedDefinitions;
};

/***************************************************************************
  类型名称：MoveChosenCardsSpec
  功    能：描述一种基础效果。
  说    明：将已选手牌弃置、消耗或置于抽牌堆顶；必须紧接RequestChoiceSpec。
 ***************************************************************************/
struct MoveChosenCardsSpec {
  CardZone destination = CardZone::Discard;
  bool selectOnly = false;  // true 时不移动，后续规则读取本次选择。
};

/***************************************************************************
  类型名称：CardSelectionMode
  功    能：区分随机选择一张牌和选择全部合法牌。
  说    明：RandomOne 只选一张，All 选择所有符合条件的实例。
 ***************************************************************************/
enum class CardSelectionMode { RandomOne, All };
/***************************************************************************
  类型名称：AutomaticCardSelectionSpec
  功    能：指定自动选牌的来源、方式、去向及可选定义。
  说    明：由房主执行，无需交互请求，去向为空时只记录选择。
 ***************************************************************************/
struct AutomaticCardSelectionSpec {
  TargetDomain domain = TargetDomain::OwnHand;
  CardSelectionMode mode = CardSelectionMode::RandomOne;
  std::optional<CardZone> destination = CardZone::Exhaust;
  std::optional<std::vector<CardDefinitionId>> allowedDefinitions;
};

/***************************************************************************
  类型名称：GainEnergySpec
  功    能：指定施放者获得的能量值。
  说    明：数值为零时没有资源变化，不修改基础能量。
 ***************************************************************************/
struct GainEnergySpec {
  std::int32_t amount = 0;
};
/***************************************************************************
  类型名称：DirectDamageSpec
  功    能：非攻击可格挡伤害，不经过力量、虚弱、易伤倍率。
  说    明：仅允许Actor、单个命令目标；反击和生命流失仍需明确来源。
 ***************************************************************************/
struct DirectDamageSpec {
  std::int32_t amount = 0;
};
/***************************************************************************
  类型名称：HealSpec
  功    能：指定治疗量。
  说    明：结算时按目标的生命值上限限制实际回复量。
 ***************************************************************************/
struct HealSpec {
  std::int32_t amount = 0;
};

/***************************************************************************
  类型名称：RemoveStatusSpec
  功    能：移除指定状态的层数，空count表示清除全部。
  说    明：负属性向零靠拢；与施加减益不同，不消耗人工制品。
 ***************************************************************************/
struct RemoveStatusSpec {
  StatusTypeId status{};
  std::optional<std::uint32_t> count;
};

/***************************************************************************
  类型名称：AdjustNormalDrawSpec
  功    能：在TurnStarting时修正常规补牌数量。
  说    明：有符号增量，累计完成后一次封底；不改变额外抽牌。
 ***************************************************************************/
struct AdjustNormalDrawSpec {
  std::int32_t delta = 0;
};

/***************************************************************************
  类型名称：CardGenerationEntry
  功    能：从可信定义形态列表生成若干本场实例。
  说    明：单候选固定生成；多候选等概率有放回；Hand满时进入Discard。
 ***************************************************************************/
struct CardGenerationEntry {
  CardDefinitionId definition{};
  bool upgraded = false;
};
/***************************************************************************
  类型名称：GenerateCardsSpec
  功    能：从候选池生成新的战斗实例。
  说    明：指定生成数量和去向，可要求随机插入并附加墨迹标记。
 ***************************************************************************/
struct GenerateCardsSpec {
  std::vector<CardGenerationEntry> pool;
  std::uint32_t count = 1;
  CardZone destination = CardZone::Hand;
  bool randomPosition = false;
  bool inky = false;
};

/***************************************************************************
  类型名称：CardCopySource
  功    能：复制正在结算的牌或最近一组实际选择的实例。
  说    明：每个源实例生成count张，保留定义和升级标记，新实例ID独立。
 ***************************************************************************/
enum class CardCopySource { Resolving, LastSelection };
/***************************************************************************
  类型名称：CopyCardsSpec
  功    能：按指定来源复制卡牌。
  说    明：每个源实例按指定数量生成独立副本，送入目标牌区。
 ***************************************************************************/
struct CopyCardsSpec {
  CardCopySource source = CardCopySource::Resolving;
  std::uint32_t count = 1;
  CardZone destination = CardZone::Discard;
};

/***************************************************************************
  类型名称：TransformSelectedCardsSpec
  功    能：将最近一组实际选择的牌原位替换为指定可信形态。
  说    明：不改ID、归属和牌区顺序；不能变化正在结算的牌。
 ***************************************************************************/
struct TransformSelectedCardsSpec {
  CardGenerationEntry replacement;
};

// 战斗内修饰只作用于实例。卡牌类型由内容装配提供，不按名称推断。
/***************************************************************************
  类型名称：CardClass
  功    能：区分卡牌类别的取值。
  说    明：取值包括 Other、Attack、Skill、Power。
 ***************************************************************************/
enum class CardClass { Other, Attack, Skill, Power };
/***************************************************************************
  类型名称：CostReduction
  功    能：区分费用减免的取值。
  说    明：取值包括 None、AttacksThisRound、SkillsThisRound、TeamExhausted。
 ***************************************************************************/
enum class CostReduction {
  None,
  AttacksThisRound,
  SkillsThisRound,
  TeamExhausted
};
/***************************************************************************
  类型名称：CardSet
  功    能：区分牌集合的取值。
  说    明：取值包括 Hand、LastSelection、LastDrawn、RandomPositiveHand、Resolving 等。
 ***************************************************************************/
enum class CardSet {
  Hand,
  LastSelection,
  LastDrawn,
  RandomPositiveHand,
  Resolving,
  RandomDrawNoReplay
};
/***************************************************************************
  类型名称：CardChange
  功    能：区分牌变化的取值。
  说    明：取值包括 Upgrade、RetainTurn、Ethereal、CostCap、CostFree 等。
 ***************************************************************************/
enum class CardChange {
  Upgrade,
  RetainTurn,
  Ethereal,
  CostCap,
  CostFree,
  CostReduce,
  Replay,
  ExhaustOnPlay,
  Sly
};
/***************************************************************************
  类型名称：ChangeDuration
  功    能：区分变化时长的取值。
  说    明：取值包括 Turn、Battle、NextPlay。
 ***************************************************************************/
enum class ChangeDuration { Turn, Battle, NextPlay };
/***************************************************************************
  类型名称：ModifyCardsSpec
  功    能：指定待修改的卡牌集合及变化。
  说    明：持续期限决定清理时机，数值的含义由变化类型决定。
 ***************************************************************************/
struct ModifyCardsSpec {
  CardSet set = CardSet::Hand;
  CardChange change = CardChange::Upgrade;
  ChangeDuration duration = ChangeDuration::Battle;
  int amount = 0;
};
/***************************************************************************
  类型名称：AutoPlaySpec
  功    能：请求自动打出卡牌。
  说    明：可按本次支付的 X 值确定张数，并指定结算后是否消耗。
 ***************************************************************************/
struct AutoPlaySpec {
  std::uint32_t count = 1;
  bool useX = false;
  bool exhaust = false;
};

// 一条可叠加、按席位登记的触发。延迟值按本人的下一轮计算，不修改静态角色定义。
/***************************************************************************
  类型名称：CardTiming
  功    能：区分触发时机的取值。
  说    明：取值包括 Immediate、TurnStart、AfterDraw、TurnEnd、Played 等。
 ***************************************************************************/
enum class CardTiming {
  Immediate,
  TurnStart,
  AfterDraw,
  TurnEnd,
  Played,
  Attacked,
  Drew,
  Discarded,
  Exhausted,
  LostHp,
  GainedFocus,
  EnemyHit,
  Shuffled,
  GainedBlock,
  Killed,
  AppliedDebuff,
  AppliedVulnerable,
  EnemyAttacked,
  AllyHit,
  PaidFixedCard,
  PlayerDrew,
  AllyAttackSegment
};
/***************************************************************************
  类型名称：CardResponse
  功    能：区分牌响应的取值。
  说    明：取值包括 Block、Energy、Draw、Strength、Dexterity 等。
 ***************************************************************************/
enum class CardResponse {
  Block,
  Energy,
  Draw,
  Strength,
  Dexterity,
  Focus,
  Vulnerable,
  ClearFocus,
  AdjustDraw,
  DamageAll,
  DamageRandom,
  PoisonAll,
  PoisonSource,
  RendSource,
  Retaliate,
  Generate,
  ReturnCard,
  KeepBlock,
  KeepHand,
  PreventFocusLoss,
  NoDraw,
  FreeAttack,
  FreeSkill,
  ReplayAttack,
  ReplaySkill,
  Heal,
  LoseHp,
  GrowMaxHp,
  NextBattle,
  RandomDiscardReturn,
  AutoPlay,
  DoubleBlock,
  AttackBoost,
  MultiplyFocus,
  DrawIfFocused,
  HandSizeBlock,
  RememberBlock,
  BlockStored,
  ReduceAttacker,
  LoseStrength,
  NoCardBlock,
  DrawOnShuffle,
  BlockOnDefend,
  SlySkills,
  ReturnFirstCard,
  AutoPlayStrikes,
  PlayRandomAttack,
  PlayExhaustedShivs,
  ReturnAttack,
  DamageSource,
  AttackDexterity,
  Cruelty,
  FirstCardBlock,
  Bodyguard,
  Colossus,
  Flank,
  Corruption,
  ShivBonus,
  FirstShivBonus,
  ExtraPoisonTicks,
  DiscardOne,
  CopyThirdAttack,
  BoundHpLoss,
  WeakenOnAttack,
  PoisonAllyTarget,
  ReplayFirstAttack,
  WeakTargetAttackBonus,
  CardIntangible,
  RoninFeint,
  RoninFlow,
  RoninDelay,
  Magnetism,
  Calamity,
  Entropy,
  ExtraCardReward
};
/***************************************************************************
  类型名称：CardTriggerSpec
  功    能：描述按席位安装的卡牌触发器。
  说    明：事件通过筛选后计数，按触发间隔和延迟执行响应。
 ***************************************************************************/
struct CardTriggerSpec {
  CardTiming timing = CardTiming::Immediate;
  CardResponse response = CardResponse::Block;
  int amount = 0;
  CardClass filter = CardClass::Other;
  std::uint32_t interval = 1;  // 每几次实际事件生效一次。
  std::uint32_t delay = 0;     // 当前轮为 0。
  bool once = false;
  bool thisTurn = false;
  CardGenerationEntry generated{};
  int growth = 0;
  bool generatedInky = false;
};

// 逐段重读存活目标。攻击次数在该动作开始时冻结，避免把多段合并为一次伤害。
/***************************************************************************
  类型名称：RepeatSource
  功    能：区分重复来源的取值。
  说    明：取值包括 Fixed、X、Focus、AttacksBefore、TimesHurt 等。
 ***************************************************************************/
enum class RepeatSource {
  Fixed,
  X,
  Focus,
  AttacksBefore,
  TimesHurt,
  Selected,
  Growing,
  EchoKills,
  Shiv,
  ConsumeAttack
};
/***************************************************************************
  类型名称：RepeatedAttackSpec
  功    能：指定分段执行的攻击。
  说    明：按来源确定攻击次数，可限制目标状态并在命中后施加效果。
 ***************************************************************************/
struct RepeatedAttackSpec {
  RepeatSource source = RepeatSource::Fixed;
  int damage = 0;
  int extra = 0;
  std::optional<ApplyStatusSpec> afterHit;
  std::optional<StatusTypeId> requiredStatus;
};
/***************************************************************************
  类型名称：WeakenXSpec
  功    能：按 X 值降低力量并施加虚弱。
  说    明：两种效果共用 X 值与额外数值之和。
 ***************************************************************************/
struct WeakenXSpec {
  int extra = 0;
};
/***************************************************************************
  类型名称：ClearBlockSpec
  功    能：清除目标现有格挡。
  说    明：目标由外层效果绑定，无需额外数值。
 ***************************************************************************/
struct ClearBlockSpec {};
/***************************************************************************
  类型名称：TriggerPoisonSpec
  功    能：立即触发目标的中毒结算。
  说    明：结算读取目标当前的中毒状态。
 ***************************************************************************/
struct TriggerPoisonSpec {};
/***************************************************************************
  类型名称：ShuffleDiscardSpec
  功    能：将弃牌堆洗回抽牌堆。
  说    明：使用行动者的洗牌随机流。
 ***************************************************************************/
struct ShuffleDiscardSpec {};
/***************************************************************************
  类型名称：GeneratePotionSpec
  功    能：请求生成药水。
  说    明：酒类标记用于选择相应的生成规则。
 ***************************************************************************/
struct GeneratePotionSpec {
  bool wine = false;
};

// 候选由静态卡池定义或服务端实际牌堆提供，客户端只能提交会话中的实例 ID。
/***************************************************************************
  类型名称：PileOperation
  功    能：区分牌堆操作的取值。
  说    明：取值包括 Bottom、FetchAttacks、SampleDraw、FetchRare、CopyTop 等。
 ***************************************************************************/
enum class PileOperation {
  Bottom,
  FetchAttacks,
  SampleDraw,
  FetchRare,
  CopyTop,
  ReturnAttack,
  GenerateAttack,
  Nightmare,
  FetchSkills
};
/***************************************************************************
  类型名称：PileOperationSpec
  功    能：指定牌堆操作及候选范围。
  说    明：操作类型决定数量含义，联机时可使用单独的候选列表。
 ***************************************************************************/
struct PileOperationSpec {
  PileOperation operation;
  int amount = 0;
  std::vector<CardDefinitionId> allowed{};
  std::vector<CardDefinitionId> multiplayer{};
};

/***************************************************************************
  类型名称：EnemyOperation
  功    能：区分敌人操作的取值。
  说    明：取值包括 SummonOres、SwallowOres、StartNap、Nap、Wake 等。
 ***************************************************************************/
enum class EnemyOperation {
  SummonOres,
  SwallowOres,
  StartNap,
  Nap,
  Wake,
  AccumulateRage,
  Crash,
  Recover,
  Coronate,
  GuardParent,
  GiveCards,
  TransformCards,
  ClearWeakVulnerable,
  StealGold,
  Escape
};
/***************************************************************************
  类型名称：EnemyOperationSpec
  功    能：指定敌人执行的特殊操作。
  说    明：涉及卡牌时可指定原牌、替换定义、目标牌区和插入方式。
 ***************************************************************************/
struct EnemyOperationSpec {
  EnemyOperation operation;
  int amount = 0;
  CardDefinitionId card{};
  CardDefinitionId replacement{};
  CardZone zone = CardZone::Discard;
  bool randomPosition = false;
};

/***************************************************************************
  类型名称：ColorlessOperation
  功    能：区分无色牌操作的取值。
  说    明：取值包括 Discover、RandomColorless、DamageBlock、Jackpot。
 ***************************************************************************/
enum class ColorlessOperation {
  Discover,
  RandomColorless,
  DamageBlock,
  Jackpot
};
/***************************************************************************
  类型名称：ColorlessOperationSpec
  功    能：指定无色牌的特殊操作。
  说    明：操作类型决定数值用途，升级标记区分同一操作的两种形态。
 ***************************************************************************/
struct ColorlessOperationSpec {
  ColorlessOperation operation;
  int amount = 0;
  bool upgraded = false;
};

/***************************************************************************
  类型名称：PrimitiveEffect
  功    能：表示一项基础效果的具体参数。
  说    明：variant 每次保存一种规格，目标绑定由 PrimitiveEffectSpec 提供。
 ***************************************************************************/
using PrimitiveEffect = std::variant<
    DealDamageSpec, PayHpSpec, GainBlockSpec, DrawCardsSpec, ApplyStatusSpec,
    RequestChoiceSpec, MoveChosenCardsSpec, GainEnergySpec, HealSpec,
    RemoveStatusSpec, AdjustNormalDrawSpec, DirectDamageSpec,
    AutomaticCardSelectionSpec, GenerateCardsSpec, CopyCardsSpec,
    TransformSelectedCardsSpec, ModifyCardsSpec, AutoPlaySpec, CardTriggerSpec,
    RepeatedAttackSpec, ClearBlockSpec, TriggerPoisonSpec, ShuffleDiscardSpec,
    WeakenXSpec, PileOperationSpec, EnemyOperationSpec, GeneratePotionSpec,
    ColorlessOperationSpec>;

/***************************************************************************
  类型名称：PrimitiveEffectSpec
  功    能：组合目标来源与基础效果的具体参数。
  说    明：EffectResolver先解析targets，再识别effect保存的类型。
 ***************************************************************************/
struct PrimitiveEffectSpec {
  TargetBinding targets = TargetBinding::Actor;
  PrimitiveEffect effect{};
};

/***************************************************************************
  类型名称：CustomEffectSpec
  功    能：保存内容扩展规则的编号和整数参数。
  说    明：通过内容注册表查询规则实现，由规则读取执行时视图并生成基础效果。
 ***************************************************************************/
struct CustomEffectSpec {
  ContentRuleId rule{};
  std::vector<std::int32_t> arguments;
};

/***************************************************************************
  类型名称：EffectSpec
  功    能：区分基础效果和内容扩展规则。
  说    明：通过 variant 保存 PrimitiveEffectSpec 或 CustomEffectSpec。
 ***************************************************************************/
using EffectSpec = std::variant<PrimitiveEffectSpec, CustomEffectSpec>;

/***************************************************************************
  类型名称：DeckEntry
  功    能：描述永久牌组中的一份卡牌条目。
  说    明：相同定义可以重复出现，每份条目在开战时产生独立实例。
 ***************************************************************************/
struct DeckEntry {
  CardDefinitionId definition{};
  bool upgraded = false;
};

/***************************************************************************
  类型名称：PlayCondition
  功    能：定义可信卡牌形态的额外出牌前置条件。
  说    明：由房主在扣费前读取本人实际状态；不属于效果或网络输入。
 ***************************************************************************/
enum class PlayCondition { None, OwnDrawEmpty };

/***************************************************************************
  类型名称：CardForm
  功    能：描述卡牌普通或升级形态的费用、目标与效果。
  说    明：effects按声明顺序解释，retain和exhaustOnPlay只是定义标记。
 ***************************************************************************/
struct CardForm {
  std::int32_t energyCost = 0;
  TargetRule playTargets{};
  bool exhaustOnPlay = false;
  bool retain = false;
  std::vector<EffectSpec> effects;
  PlayCondition playCondition = PlayCondition::None;
  bool innate = false;  // 固有：只影响本场初始抽牌堆的顺序。
  bool xCost = false;
  bool unplayable = false;
  bool ethereal = false;
  CardClass cardClass = CardClass::Other;
  CostReduction reduction = CostReduction::None;
  int energyOnExhaust = 0;
  int energyOnDraw = 0;
  int endTurnDamage = 0;
  bool defendTag = false;  // 仅明确标为防御类的牌，不按能否提供格挡推断。
  bool strikeTag = false, shivTag = false;
  bool sly = false, playFromExhaustAtEnd = false;
  bool afterDrawGeneration = false;    // 允许可信抽后钩子生成单张该基础形态。
  bool battleStartGeneration = false;  // 允许可信开战钩子生成单张该确切形态。
  bool battleOnly = false;             // 不进入永久牌组，不参与变化。
  bool deckBound = false;              // 不得消耗、复制、移除或变化。
  int endTurnVulnerable = 0;           // 留在手中时施加；覆盖紧接着的敌方阶段。
};

/***************************************************************************
  类型名称：CardDefinition
  功    能：描述一种静态卡牌，不代表手牌中的具体对象。
  说    明：核心只读访问内容库的定义，升级形态缺失时不能升级。
 ***************************************************************************/
struct CardDefinition {
  CardDefinitionId id{};
  std::string displayName;
  CardForm base;
  std::optional<CardForm> upgraded;
};

/***************************************************************************
  类型名称：PotionRuntimeEffect
  功    能：区分药水在战斗中触发的特殊规则。
  说    明：核心据此处理额外抽牌、费用调整、保留手牌或其他效果。
 ***************************************************************************/
enum class PotionRuntimeEffect {
  None,
  ReplayNextCard,
  ExtraDrawNextThreeTurns,
  SetHandCardCostZero,
  MultiplyBlock,
  RetainHand,
  Ritual,
  GrowMaxHp,
  FillSlots
};
/***************************************************************************
  类型名称：PotionDefinition
  功    能：描述战斗内使用药水的目标规则、基础效果及特殊效果。
  说    明：局外治疗由内容层单独处理。
 ***************************************************************************/
struct PotionDefinition {
  PotionDefinitionId id{};
  TargetRule targets{};
  std::vector<EffectSpec> effects;
  PotionRuntimeEffect runtimeEffect = PotionRuntimeEffect::None;
  int runtimeAmount = 0;
  bool active = true;
  int revivalPercent = 0;
  bool canAid = false;
};

/***************************************************************************
  类型名称：HookPoint
  功    能：标识核心触发角色与遗物效果的结算时机。
  说    明：由TurnManager在确定的结算点发出，不依赖界面帧循环。
 ***************************************************************************/
enum class HookPoint {
  BattleStarted,
  TurnStarting,
  CardResolved,
  TurnEnding,
  AfterNormalDraw
};

/***************************************************************************
  类型名称：HookSpec
  功    能：描述一个触发时机、执行优先级及其效果序列。
  说    明：priority越小越先执行；effects按声明顺序交由EffectResolver解析。
 ***************************************************************************/
struct HookSpec {
  HookPoint point = HookPoint::BattleStarted;
  std::int32_t priority = 0;
  std::vector<EffectSpec> effects;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_CONTENTTYPES_H_
