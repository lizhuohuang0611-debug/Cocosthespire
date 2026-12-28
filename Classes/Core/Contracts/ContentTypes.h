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
  说    明：由B填写，A在出牌入口检查；本阶段只定义数据。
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
  功    能：判断是否牌选择目标域。
  输入参数：domain：允许选择的目标范围。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于核心契约中的描述卡牌、药水及触发器的效果参数和目标约束。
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
  返 回 值：牌区，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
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
  功    能：描述一种基础效果。
  说    明：包含 amount、focusMultiplier 字段。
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
  功    能：描述一种基础效果。
  说    明：包含 amount、fromMetallicize 字段。
 ***************************************************************************/
struct GainBlockSpec {
  std::int32_t amount = 0;
  // 敌方计划可直接将已缩放的金属化层数作为格挡量。
  bool fromMetallicize = false;
};

/***************************************************************************
  类型名称：DrawCardsSpec
  功    能：描述一种基础效果。
  说    明：包含 count、untilHandFull 字段。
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
  功    能：描述一种基础效果。
  说    明：包含 rule、allowedDefinitions 字段。
 ***************************************************************************/
struct RequestChoiceSpec {
  TargetRule rule{};
  // nullopt = 不筛选；存在但为空 = 无合法定义。由 B 按类型/品质生成。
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
  类型名称：AutomaticCardSelectionSpec
  功    能：由房主从本人牌区随机选一张或选择全部合法实例。
  说    明：允许仅选择；不建立交互请求；不允许 All 批量入手。
 ***************************************************************************/
/***************************************************************************
  类型名称：CardSelectionMode
  功    能：由房主从本人牌区随机选一张或选择全部合法实例。
  说    明：允许仅选择；不建立交互请求；不允许All批量入手。
 ***************************************************************************/
enum class CardSelectionMode { RandomOne, All };
/***************************************************************************
  类型名称：AutomaticCardSelectionSpec
  功    能：描述自动牌选择结果效果的参数。
  说    明：包含 domain、mode、destination、allowedDefinitions 字段。
 ***************************************************************************/
struct AutomaticCardSelectionSpec {
  TargetDomain domain = TargetDomain::OwnHand;
  CardSelectionMode mode = CardSelectionMode::RandomOne;
  std::optional<CardZone> destination = CardZone::Exhaust;
  std::optional<std::vector<CardDefinitionId>> allowedDefinitions;
};

/***************************************************************************
  类型名称：PrimitiveEffect
  功    能：统一表达基础效果及其目标来源。
  说    明：variant 每次只保存一种基础效果；不是行为对象，也不会修改状态。
 ***************************************************************************/
/***************************************************************************
  类型名称：GainEnergySpec
  功    能：提供非负回能与治疗规格；绑定Actor（存活玩家）。
  说    明：不修改基础能量、最大生命或永久状态；零是合法空操作。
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
  功    能：描述治疗效果的参数。
  说    明：包含 amount 字段。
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
  功    能：描述生成卡牌效果的参数。
  说    明：包含 pool、count、destination、randomPosition、inky 字段。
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
  功    能：描述复制卡牌效果的参数。
  说    明：包含 source、count、destination 字段。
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
  功    能：描述修改卡牌效果的参数。
  说    明：包含 set、change、duration、amount 字段。
 ***************************************************************************/
struct ModifyCardsSpec {
  CardSet set = CardSet::Hand;
  CardChange change = CardChange::Upgrade;
  ChangeDuration duration = ChangeDuration::Battle;
  int amount = 0;
};
/***************************************************************************
  类型名称：AutoPlaySpec
  功    能：描述自动出牌效果的参数。
  说    明：包含 count、useX、exhaust 字段。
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
  功    能：描述牌触发器效果的参数。
  说    明：包含 timing、response、amount、filter、interval 等字段。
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
  功    能：描述重复攻击效果的参数。
  说    明：包含 source、damage、extra、afterHit、requiredStatus 字段。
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
  功    能：描述削弱X值效果的参数。
  说    明：包含 extra 字段。
 ***************************************************************************/
struct WeakenXSpec {
  int extra = 0;
};
/***************************************************************************
  类型名称：ClearBlockSpec
  功    能：描述清空格挡效果的参数。
  说    明：通过类型区分不同的处理路径。
 ***************************************************************************/
struct ClearBlockSpec {};
/***************************************************************************
  类型名称：TriggerPoisonSpec
  功    能：描述触发器中毒效果的参数。
  说    明：通过类型区分不同的处理路径。
 ***************************************************************************/
struct TriggerPoisonSpec {};
/***************************************************************************
  类型名称：ShuffleDiscardSpec
  功    能：描述洗牌弃牌效果的参数。
  说    明：通过类型区分不同的处理路径。
 ***************************************************************************/
struct ShuffleDiscardSpec {};
/***************************************************************************
  类型名称：GeneratePotionSpec
  功    能：描述生成药水效果的参数。
  说    明：包含 wine 字段。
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
  功    能：描述牌堆操作效果的参数。
  说    明：包含 operation、amount、allowed、multiplayer 字段。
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
  功    能：描述敌人操作效果的参数。
  说    明：包含 operation、amount、card、replacement、zone 等字段。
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
  功    能：描述无色牌操作效果的参数。
  说    明：包含 operation、amount、upgraded 字段。
 ***************************************************************************/
struct ColorlessOperationSpec {
  ColorlessOperation operation;
  int amount = 0;
  bool upgraded = false;
};

/***************************************************************************
  类型名称：PrimitiveEffect
  功    能：为基础效果定义类型别名。
  说    明：通过 variant 保存一个分支，调用方按实际类型访问。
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
  功    能：允许定义基础效果或内容扩展效果。
  说    明：自定义规则在后续由内容接口求值；目前解析器会明确拒绝。
 ***************************************************************************/
struct CustomEffectSpec {
  ContentRuleId rule{};
  std::vector<std::int32_t> arguments;
};

/***************************************************************************
  类型名称：EffectSpec
  功    能：统一存储基础效果或自定义效果。
  说    明：CardForm::effects的每个元素都可以独立选择一种规格。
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
  说    明：B提供定义；A只读使用。升级形态可不存在，不能凭空生成。
 ***************************************************************************/
struct CardDefinition {
  CardDefinitionId id{};
  std::string displayName;
  CardForm base;
  std::optional<CardForm> upgraded;
};

/***************************************************************************
  类型名称：PotionDefinition
  功    能：静态药水定义：战斗内使用时的目标规则与基础效果。
  说    明：仅已接入战斗内使用的药水登记；局外治疗由内容层单独处理。
 ***************************************************************************/
/***************************************************************************
  类型名称：PotionRuntimeEffect
  功    能：静态药水定义：战斗内使用时的目标规则与基础效果。
  说    明：仅已接入战斗内使用的药水登记；局外治疗由内容层单独处理。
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
  功    能：保存药水定义相关的编号、目标集合、效果。
  说    明：包含 id、targets、effects、runtimeEffect、runtimeAmount 等字段。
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
