/***************************************************************************
  文件名称：WireTypes.h
  功    能：定义房间、冒险和战斗同步使用的网络值类型。
  调用关系：Codec 读写网络值，ProtocolConversions 在协议类型与核心类型之间转换。
  说    明：网络类型独立于核心模型，消息仅携带协议规定的字段。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_PROTOCOL_WIRE_TYPES_H_
#define COCOSTHESPIRE_CLASSES_PROTOCOL_WIRE_TYPES_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace cts::protocol {

/***************************************************************************
  类型名称：BattleId
  功    能：区分战斗场次和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class BattleId : std::uint64_t {};
/***************************************************************************
  类型名称：PlayerId
  功    能：区分玩家身份和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class PlayerId : std::uint64_t {};
/***************************************************************************
  类型名称：EntityId
  功    能：区分实体编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class EntityId : std::uint64_t {};
/***************************************************************************
  类型名称：CardInstanceId
  功    能：区分卡牌实例编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class CardInstanceId : std::uint64_t {};
/***************************************************************************
  类型名称：CommandId
  功    能：区分命令编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class CommandId : std::uint64_t {};
/***************************************************************************
  类型名称：ChoiceRequestId
  功    能：区分选择请求编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class ChoiceRequestId : std::uint64_t {};
/***************************************************************************
  类型名称：RunId
  功    能：区分冒险编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class RunId : std::uint64_t {};
/***************************************************************************
  类型名称：AdventureRoomId
  功    能：区分冒险房间编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class AdventureRoomId : std::uint64_t {};

/***************************************************************************
  类型名称：CardDefinitionId
  功    能：区分卡牌定义编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class CardDefinitionId : std::uint32_t {};
/***************************************************************************
  类型名称：PotionDefinitionId
  功    能：区分药水定义编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class PotionDefinitionId : std::uint32_t {};
/***************************************************************************
  类型名称：CharacterDefinitionId
  功    能：区分角色定义编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class CharacterDefinitionId : std::uint32_t {};
/***************************************************************************
  类型名称：EnemyDefinitionId
  功    能：区分敌人定义编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class EnemyDefinitionId : std::uint32_t {};
/***************************************************************************
  类型名称：RelicDefinitionId
  功    能：区分遗物定义编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class RelicDefinitionId : std::uint32_t {};
/***************************************************************************
  类型名称：StatusTypeId
  功    能：区分状态类型编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class StatusTypeId : std::uint32_t {};
/***************************************************************************
  类型名称：ContentRuleId
  功    能：区分内容规则编号和其他协议编号。
  说    明：使用独立的枚举类型，避免在消息中混用不同用途的编号。
 ***************************************************************************/
enum class ContentRuleId : std::uint32_t {};

/***************************************************************************
  类型名称：BattleVersion
  功    能：标识权威状态的发布版本。
  说    明：客户端依据版本判断所见状态是否已更新。
 ***************************************************************************/
using BattleVersion = std::uint64_t;
/***************************************************************************
  类型名称：ClientSequence
  功    能：标识一个席位的命令顺序。
  说    明：房主检查同一席位的连续序号。
 ***************************************************************************/
using ClientSequence = std::uint64_t;
/***************************************************************************
  类型名称：HostOrder
  功    能：标识房主受理命令的顺序。
  说    明：用于关联不同席位的命令处理次序。
 ***************************************************************************/
using HostOrder = std::uint64_t;
/***************************************************************************
  类型名称：EventSequence
  功    能：标识已发布的战斗事件顺序。
  说    明：用于事件去重和遗漏检测。
 ***************************************************************************/
using EventSequence = std::uint64_t;
/***************************************************************************
  类型名称：RoomId
  功    能：为房间编号定义类型别名。
  说    明：对应 std::uint64_t，用于通信协议中的房间编号。
 ***************************************************************************/
using RoomId = std::uint64_t;

// 房间席位固定编号：房主为 1，访客为 2。
inline constexpr PlayerId kHostPlayer{1};
inline constexpr PlayerId kGuestPlayer{2};

/***************************************************************************
  类型名称：BattlePhase
  功    能：标识初始化、玩家行动、回合结算、敌方行动及终局等阶段。
  说    明：TurnManager 根据阶段限制可受理的操作。
 ***************************************************************************/
enum class BattlePhase {
  Initialization,
  PlayerAction,
  EndTurnSettlement,
  EnemyAction,
  NextRound,
  VictorySettlement,
  Victory,
  Defeat
};

/***************************************************************************
  类型名称：BattleOutcome
  功    能：区分胜利与失败。
  说    明：尚未产生结果时由外层 optional 表示空值。
 ***************************************************************************/
enum class BattleOutcome { Victory, Defeat };

/***************************************************************************
  类型名称：CardZone
  功    能：区分牌区的取值。
  说    明：取值包括 Draw、Hand、Resolving、Discard、Exhaust。
 ***************************************************************************/
enum class CardZone { Draw, Hand, Resolving, Discard, Exhaust };

/***************************************************************************
  类型名称：DamageKind
  功    能：区分攻击、中毒、生命消耗、非攻击伤害、生命流失和反击。
  说    明：DamageResolver 据此决定格挡吸收和攻击修正是否适用。
 ***************************************************************************/
enum class DamageKind {
  Attack,
  Poison,
  HpCost,
  NonAttack,
  HpLoss,
  Retaliation
};

/***************************************************************************
  类型名称：TargetDomain
  功    能：区分目标范围的取值。
  说    明：取值包括 None、Self、LivingPlayers、LivingEnemies、OwnHand 等。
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
  类型名称：IntentKind
  功    能：标识网络预览中的敌人招式类别。
  说    明：接收端按类别解释攻击、格挡、状态或特殊操作的数值。
 ***************************************************************************/
enum class IntentKind { Attack, Block, Status, Special };

/***************************************************************************
  类型名称：CommandState
  功    能：区分命令状态的取值。
  说    明：取值包括 Rejected、WaitingForInput、Resolved、Interrupted。
 ***************************************************************************/
enum class CommandState { Rejected, WaitingForInput, Resolved, Interrupted };

/***************************************************************************
  类型名称：CommandError
  功    能：区分命令错误码的取值。
  说    明：取值包括 None、WrongBattle、WrongPlayer、WrongRound、FutureVersion 等。
 ***************************************************************************/
enum class CommandError {
  None,
  WrongBattle,
  WrongPlayer,
  WrongRound,
  FutureVersion,
  SequenceGap,
  StaleSequence,
  CommandIdConflict,
  WrongPhase,
  PlayerDead,
  AlreadyReady,
  NotReady,
  CardNotInHand,
  InsufficientEnergy,
  InvalidTarget,
  WaitingForChoice,
  InvalidChoice,
  BattleClosed
};

/***************************************************************************
  类型名称：BattleStopReason
  功    能：区分战斗停止原因的取值。
  说    明：取值包括 RoomAborted、InternalFault。
 ***************************************************************************/
enum class BattleStopReason { RoomAborted, InternalFault };

/***************************************************************************
  类型名称：BattleViewStamp
  功    能：标识客户端所见的战斗、轮次和发布版本。
  说    明：命令携带该标记，房主用它判断请求所依据的状态。
 ***************************************************************************/
struct BattleViewStamp {
  BattleId battle{};
  std::uint32_t round = 0;
  BattleVersion version = 0;
};

/***************************************************************************
  类型名称：StatusView
  功    能：公开状态效果的类型、层数及持续信息。
  说    明：供客户端展示，权威状态由核心维护。
 ***************************************************************************/
struct StatusView {
  StatusTypeId type{};
  std::int32_t stacks = 0;
  std::optional<std::uint32_t> remainingTurns;
};

/***************************************************************************
  类型名称：CombatantView
  功    能：提供参战实体的生命、格挡及状态视图。
  说    明：用于构建公开快照，隐藏内部规则状态。
 ***************************************************************************/
struct CombatantView {
  EntityId id{};
  std::int32_t hp = 0;
  std::int32_t maxHp = 0;
  std::int32_t block = 0;
  std::vector<StatusView> statuses;
};

/***************************************************************************
  类型名称：CardView
  功    能：传输卡牌实例的公开牌面。
  说    明：编码包含实例与定义编号、费用、升级状态、临时关键词及额外执行次数。
 ***************************************************************************/
struct CardView {
  CardInstanceId id{};
  CardDefinitionId definition{};
  bool upgraded = false;
  std::int32_t energyCost = 0;
  std::int32_t infection = 0;
  bool inky = false;
  std::uint8_t addedKeywords = 0;  // 1 Ethereal, 2 Exhaust, 4 Retain, 8 Sly.
  std::uint8_t replay = 0;         // 0–32 additional plays.
};

/***************************************************************************
  类型名称：TargetRule
  功    能：限定命令或选择请求的合法目标。
  说    明：目标域决定候选类型，数量上下限约束一次提交的选择数。
 ***************************************************************************/
struct TargetRule {
  TargetDomain domain = TargetDomain::None;
  std::uint8_t minCount = 0;
  std::uint8_t maxCount = 0;
};

/***************************************************************************
  类型名称：IntentPreview
  功    能：传输一项敌人招式预览。
  说    明：数值与重复次数分别编码，状态提示附带可选状态编号。
 ***************************************************************************/
struct IntentPreview {
  IntentKind kind = IntentKind::Attack;
  std::int32_t amount = 0;
  std::uint32_t repetitions = 0;
  std::optional<StatusTypeId> status;
};

/***************************************************************************
  类型名称：EnemyIntent
  功    能：传输敌人的公开行动意图。
  说    明：按招式编号关联目标和有序预览，内部策略与随机状态留在房主端。
 ***************************************************************************/
struct EnemyIntent {
  std::uint32_t moveId = 0;
  std::vector<EntityId> targets;
  std::vector<IntentPreview> previews;
};

/***************************************************************************
  类型名称：PileCounts
  功    能：传输各牌堆的公开张数。
  说    明：仅传输抽牌堆、弃牌堆和消耗区的计数，牌面由独立视图提供。
 ***************************************************************************/
struct PileCounts {
  std::uint32_t draw = 0;
  std::uint32_t discard = 0;
  std::uint32_t exhaust = 0;
};

/***************************************************************************
  类型名称：PlayerView
  功    能：传输一个席位的公开战况。
  说    明：席位身份关联参战实体，能量、就绪标记和手牌随快照更新。
 ***************************************************************************/
struct PlayerView {
  PlayerId player{};
  CombatantView combatant;
  std::int32_t energy = 0;
  bool ready = false;
  std::vector<CardView> hand;
  PileCounts piles;
  std::vector<PotionDefinitionId> potions;
  std::uint32_t potionCapacity = 0;
};

/***************************************************************************
  类型名称：EnemyView
  功    能：传输敌人的战况及当前阶段。
  说    明：意图可为空，阶段变化时仍以实体编号关联同一敌人。
 ***************************************************************************/
struct EnemyView {
  CombatantView combatant;
  std::optional<EnemyIntent> intent;
  std::uint32_t phase = 1;
};

/***************************************************************************
  类型名称：ChoiceOption
  功    能：为选择项定义类型别名。
  说    明：通过 variant 保存一个分支，调用方按实际类型访问。
 ***************************************************************************/
using ChoiceOption = std::variant<EntityId, CardInstanceId>;

/***************************************************************************
  类型名称：ChoiceView
  功    能：传输等待答复的选择请求。
  说    明：请求编号和所属席位用于核对答复，选牌时附带候选牌面。
 ***************************************************************************/
struct ChoiceView {
  ChoiceRequestId request{};
  PlayerId owner{};
  TargetRule rule;
  std::vector<ChoiceOption> options;
  std::vector<CardView> cardOptions;
};

// 只传输渲染所需牌面，隐藏实例身份和位置。
/***************************************************************************
  类型名称：PileCardFace
  功    能：描述私有牌堆中的一张牌。
  说    明：保留形态和当前费用等展示信息，省略战斗实例编号。
 ***************************************************************************/
struct PileCardFace {
  CardDefinitionId definition{};
  bool upgraded = false;
  std::int32_t energyCost = 0;
  std::int32_t infection = 0;
  bool inky = false;
  std::uint8_t addedKeywords = 0;
  std::uint8_t replay = 0;
};

/***************************************************************************
  类型名称：PrivatePileView
  功    能：向所属席位提供私有牌堆信息。
  说    明：按所有者区分可见范围，分别传输抽牌堆、弃牌堆和消耗区的牌面。
 ***************************************************************************/
struct PrivatePileView {
  PlayerId owner{};
  std::vector<PileCardFace> draw;
  std::vector<PileCardFace> discard;
  std::vector<PileCardFace> exhaust;
};

/***************************************************************************
  类型名称：BattleSnapshot
  功    能：传输一个权威结算点的战斗状态。
  说    明：场次、轮次和版本标识观察点，待选请求和胜负结果按实际进度提供。
 ***************************************************************************/
struct BattleSnapshot {
  BattleViewStamp stamp;
  BattlePhase phase = BattlePhase::Initialization;
  std::vector<PlayerView> players;
  std::vector<EnemyView> enemies;
  std::optional<ChoiceView> pendingChoice;
  std::optional<BattleOutcome> outcome;
  EventSequence lastEvent = 0;
  std::optional<PrivatePileView> privatePiles;
};

/***************************************************************************
  类型名称：PlayCardCommand
  功    能：请求打出指定卡牌实例。
  说    明：目标列表按玩家选择顺序传递，房主校验实例归属和目标合法性。
 ***************************************************************************/
struct PlayCardCommand {
  CardInstanceId card{};
  std::vector<EntityId> targets;
};

/***************************************************************************
  类型名称：EndTurnCommand
  功    能：请求将当前席位设为就绪。
  说    明：席位由命令信封确定，命令本身无需附加参数。
 ***************************************************************************/
struct EndTurnCommand {};

/***************************************************************************
  类型名称：CancelEndTurnCommand
  功    能：撤销当前席位的就绪请求。
  说    明：由房主按当前阶段判断是否仍可撤销。
 ***************************************************************************/
struct CancelEndTurnCommand {};

/***************************************************************************
  类型名称：ChooseTargetCommand
  功    能：回应实体选择请求。
  说    明：请求编号关联原候选，目标以实体编号提交。
 ***************************************************************************/
struct ChooseTargetCommand {
  ChoiceRequestId request{};
  std::vector<EntityId> targets;
};

/***************************************************************************
  类型名称：ChooseCardsCommand
  功    能：回应选牌请求。
  说    明：按选择顺序提交实例编号，房主按原请求核对候选。
 ***************************************************************************/
struct ChooseCardsCommand {
  ChoiceRequestId request{};
  std::vector<CardInstanceId> cards;
};

/***************************************************************************
  类型名称：UsePotionCommand
  功    能：请求使用药水。
  说    明：药水定义标识效果，槽位用于定位库存中的具体药水。
 ***************************************************************************/
struct UsePotionCommand {
  PotionDefinitionId potion{};
  std::vector<EntityId> targets;
  std::optional<std::uint32_t> slot =
      std::nullopt;  // 仅本地旧调用可省略；v8 帧必须指定零基槽位。
};

/***************************************************************************
  类型名称：BattleCommand
  功    能：为战斗命令定义类型别名。
  说    明：通过 variant 保存一个分支，调用方按实际类型访问。
 ***************************************************************************/
using BattleCommand =
    std::variant<PlayCardCommand, EndTurnCommand, CancelEndTurnCommand,
                 ChooseTargetCommand, ChooseCardsCommand, UsePotionCommand>;

/***************************************************************************
  类型名称：CardPlayedEvent
  功    能：记录卡牌被打出的事实。
  说    明：用实例编号关联出牌者和本次操作。
 ***************************************************************************/
struct CardPlayedEvent {
  PlayerId player{};
  CardView card;
};

/***************************************************************************
  类型名称：CardDrawnEvent
  功    能：记录卡牌进入手牌时的抽取信息。
  说    明：供客户端按发生顺序展示抽牌。
 ***************************************************************************/
struct CardDrawnEvent {
  PlayerId player{};
  CardView card;
};

/***************************************************************************
  类型名称：CardMovedEvent
  功    能：记录牌区之间的实例移动。
  说    明：客户端依据移动前后的牌区播放动画。
 ***************************************************************************/
struct CardMovedEvent {
  PlayerId player{};
  CardView card;
  CardZone from = CardZone::Draw;
  CardZone to = CardZone::Draw;
};

/***************************************************************************
  类型名称：PileReshuffledEvent
  功    能：记录弃牌堆重新洗入抽牌堆。
  说    明：公开洗牌事件，隐藏牌堆的实际顺序。
 ***************************************************************************/
struct PileReshuffledEvent {
  PlayerId player{};
  std::uint32_t count = 0;
};

/***************************************************************************
  类型名称：DamageAppliedEvent
  功    能：记录一次伤害结算对目标的影响。
  说    明：展示层用已结算的结果播放受击反馈。
 ***************************************************************************/
struct DamageAppliedEvent {
  std::optional<EntityId> source;
  EntityId target{};
  DamageKind kind = DamageKind::Attack;
  std::int32_t blockAbsorbed = 0;
  std::int32_t hpLost = 0;
};

/***************************************************************************
  类型名称：StatusChangedEvent
  功    能：记录实体状态效果的变化。
  说    明：供界面更新状态栏和战斗日志。
 ***************************************************************************/
struct StatusChangedEvent {
  EntityId target{};
  StatusTypeId status{};
  std::int32_t stacks = 0;
};

/***************************************************************************
  类型名称：EnemyIntentChangedEvent
  功    能：记录敌人公开意图的更新。
  说    明：供客户端刷新敌人下一步行动提示。
 ***************************************************************************/
struct EnemyIntentChangedEvent {
  EntityId enemy{};
  std::optional<EnemyIntent> intent;
};

/***************************************************************************
  类型名称：EnemyDiedEvent
  功    能：记录敌人死亡事件。
  说    明：随权威状态更新发布，供表现层处理退场。
 ***************************************************************************/
struct EnemyDiedEvent {
  EntityId enemy{};
};

/***************************************************************************
  类型名称：ReadyChangedEvent
  功    能：记录席位结束行动标记的变化。
  说    明：用于同步玩家是否已请求结束回合。
 ***************************************************************************/
struct ReadyChangedEvent {
  PlayerId player{};
  bool ready = false;
};

/***************************************************************************
  类型名称：PhaseChangedEvent
  功    能：记录战斗阶段切换。
  说    明：客户端据此更新阶段提示。
 ***************************************************************************/
struct PhaseChangedEvent {
  BattlePhase phase = BattlePhase::Initialization;
  std::uint32_t round = 0;
};

/***************************************************************************
  类型名称：ChoiceRequestedEvent
  功    能：记录需要玩家回应的选择请求。
  说    明：由选择会话分配请求编号，供界面关联答复。
 ***************************************************************************/
struct ChoiceRequestedEvent {
  ChoiceView choice;
};

/***************************************************************************
  类型名称：PlayerDiedEvent
  功    能：记录玩家死亡。
  说    明：供客户端更新对应席位的表现。
 ***************************************************************************/
struct PlayerDiedEvent {
  PlayerId player{};
};

/***************************************************************************
  类型名称：PlayerRevivedEvent
  功    能：记录玩家复活。
  说    明：供客户端恢复该实体的状态展示。
 ***************************************************************************/
struct PlayerRevivedEvent {
  PlayerId player{};
  std::int32_t hp = 0;
  std::int32_t maxHp = 0;
};

/***************************************************************************
  类型名称：BattleEndedEvent
  功    能：记录本场战斗的终局。
  说    明：由核心判定胜负后发布，供界面及冒险层处理。
 ***************************************************************************/
struct BattleEndedEvent {
  BattleOutcome outcome = BattleOutcome::Victory;
};

// P6：追加资源实际变化事件；保持旧事件的编码标签。
/***************************************************************************
  类型名称：EnergyGainedEvent
  功    能：通知席位获得能量。
  说    明：记录本次实际增量，当前余额以快照为准。
 ***************************************************************************/
struct EnergyGainedEvent {
  PlayerId player{};
  std::int32_t amount = 0;
};
/***************************************************************************
  类型名称：HpHealedEvent
  功    能：通知席位恢复生命值。
  说    明：记录本次实际治疗量，当前生命值以快照为准。
 ***************************************************************************/
struct HpHealedEvent {
  PlayerId player{};
  std::int32_t amount = 0;
};

/***************************************************************************
  类型名称：EnemyPhaseChangedEvent
  功    能：传输同一场战斗中的敌人阶段变化。
  说    明：事件编号为 17，客户端按新阶段和生命值更新展示。
 ***************************************************************************/
struct EnemyPhaseChangedEvent {
  EntityId enemy{};
  std::uint32_t phase = 2;
  std::int32_t hp = 0, maxHp = 0;
};
/***************************************************************************
  类型名称：DeckEntry
  功    能：表示永久牌组的一张牌。
  说    明：定义编号和升级标记共同确定形态，同种牌可出现多次。
 ***************************************************************************/
struct DeckEntry {
  CardDefinitionId definition{};
  bool upgraded = false;
};

/***************************************************************************
  类型名称：CardChangeKind
  功    能：区分牌变化类别的取值。
  说    明：取值包括 Acquired、Transformed。
 ***************************************************************************/
enum class CardChangeKind : std::uint8_t { Acquired, Transformed };

// v12 事件 18 只允许手牌、弃牌或消耗区。仅变形携带旧形态，获取事件省略来源实例。
/***************************************************************************
  类型名称：CardChangedEvent
  功    能：通知公开牌面的变化。
  说    明：仅传输手牌、弃牌或消耗区的变化，变形时携带旧形态。
 ***************************************************************************/
struct CardChangedEvent {
  PlayerId player{};
  CardChangeKind kind = CardChangeKind::Acquired;
  CardView card;
  CardZone zone = CardZone::Hand;
  std::optional<DeckEntry> previous;
};

// 事件 19 按相同序号向各席位发送各自的结果。
/***************************************************************************
  类型名称：HiddenCardChange
  功    能：描述隐藏牌的变化结果。
  说    明：只提供所属席位、变化类别和新牌面，省略原位置和实例编号。
 ***************************************************************************/
struct HiddenCardChange {
  PlayerId player{};
  CardChangeKind kind = CardChangeKind::Acquired;
  DeckEntry result;
};
/***************************************************************************
  类型名称：PrivateCardChangeEvent
  功    能：传输接收者可见的隐藏牌变化。
  说    明：各席位按相同事件序号收到各自的结果。
 ***************************************************************************/
struct PrivateCardChangeEvent {
  std::vector<HiddenCardChange> outcomes;
};

// 事件 20 记录格挡与卡牌遗物修正前的状态攻击协助。
/***************************************************************************
  类型名称：AllyAttackAssistEvent
  功    能：记录队友状态对攻击的贡献。
  说    明：按攻击方向记录额外伤害或减免，统计时尚未应用格挡及卡牌遗物修正。
 ***************************************************************************/
struct AllyAttackAssistEvent {
  PlayerId player{};
  std::int32_t prevented = 0;
  std::int32_t bonus = 0;
};

/***************************************************************************
  类型名称：BattleEventData
  功    能：汇总可发布的战斗事件载荷。
  说    明：variant 每次只保存一种事件，接收端按具体类型读取。
 ***************************************************************************/
using BattleEventData =
    std::variant<CardPlayedEvent, CardDrawnEvent, CardMovedEvent,
                 PileReshuffledEvent, DamageAppliedEvent, StatusChangedEvent,
                 EnemyIntentChangedEvent, EnemyDiedEvent, ReadyChangedEvent,
                 PhaseChangedEvent, ChoiceRequestedEvent, PlayerDiedEvent,
                 PlayerRevivedEvent, BattleEndedEvent, EnergyGainedEvent,
                 HpHealedEvent, EnemyPhaseChangedEvent, CardChangedEvent,
                 PrivateCardChangeEvent, AllyAttackAssistEvent>;

/***************************************************************************
  类型名称：BattleEvent
  功    能：传输一次已生效的战斗变化。
  说    明：场次和版本关联快照，事件序号用于去重及检查遗漏。
 ***************************************************************************/
struct BattleEvent {
  BattleId battle{};
  BattleVersion version = 0;
  EventSequence sequence = 0;
  BattleEventData data;
};

/***************************************************************************
  类型名称：BattleFrame
  功    能：将快照和对应事件批次一起传输。
  说    明：客户端按序处理事件，以快照核对最终状态。
 ***************************************************************************/
struct BattleFrame {
  BattleSnapshot snapshot;
  std::vector<BattleEvent> events;
};

/***************************************************************************
  类型名称：CommandEnvelope
  功    能：为命令附加席位和观察版本。
  说    明：命令编号用于去重，席位内序号用于检查提交顺序。
 ***************************************************************************/
struct CommandEnvelope {
  BattleViewStamp observed;
  PlayerId claimedPlayer{};
  CommandId id{};
  ClientSequence clientSequence = 0;
  BattleCommand command;
};

/***************************************************************************
  类型名称：CommandKey
  功    能：标识一条命令的去重范围。
  说    明：同一命令编号可在不同战斗或不同席位复用。
 ***************************************************************************/
struct CommandKey {
  BattleId battle{};
  PlayerId player{};
  CommandId id{};
};

/***************************************************************************
  类型名称：CommandResult
  功    能：传输房主的命令回执。
  说    明：返回处理状态和错误原因，附带下一期望序号及必要的选择请求编号。
 ***************************************************************************/
struct CommandResult {
  CommandKey key;
  CommandState state = CommandState::Rejected;
  CommandError error = CommandError::None;
  std::optional<HostOrder> order;
  ClientSequence nextExpectedSequence = 0;
  BattleVersion version = 0;
  std::optional<ChoiceRequestId> pendingChoice;
};

/***************************************************************************
  类型名称：RunPlayerState
  功    能：保存一个席位的冒险进度。
  说    明：记录角色、生命值和永久牌组，供进入房间时恢复席位数据。
 ***************************************************************************/
struct RunPlayerState {
  PlayerId player{};
  CharacterDefinitionId character{};
  std::int32_t hp = 0;
  std::int32_t maxHp = 0;
  std::vector<DeckEntry> permanentDeck;
  std::vector<RelicDefinitionId> relics;
};

/***************************************************************************
  类型名称：PlayerSetup
  功    能：为玩家入场配置定义类型别名。
  说    明：对应 RunPlayerState，用于通信协议中的玩家入场配置。
 ***************************************************************************/
using PlayerSetup = RunPlayerState;

/***************************************************************************
  类型名称：GameState
  功    能：保存联机冒险的整体进度。
  说    明：按冒险编号关联玩家记录、已完成房间及后续进度。
 ***************************************************************************/
struct GameState {
  RunId run{};
  std::vector<RunPlayerState> players;
  std::vector<AdventureRoomId> completedRooms;
  bool defeated = false;
};

/***************************************************************************
  类型名称：RoomEntry
  功    能：记录房间入口的遭遇配置。
  说    明：战斗种子与敌人阵容供房间重试时复用。
 ***************************************************************************/
struct RoomEntry {
  AdventureRoomId room{};
  std::uint64_t battleSeed = 0;
  std::vector<EnemyDefinitionId> encounter;
};

/***************************************************************************
  类型名称：RoomCheckpoint
  功    能：保存可恢复的房间入口状态。
  说    明：将入场前的冒险数据和本次房间配置配对保存。
 ***************************************************************************/
struct RoomCheckpoint {
  GameState beforeRoom;
  RoomEntry entry;
};

/***************************************************************************
  类型名称：BattleSetup
  功    能：传输开战配置。
  说    明：玩家顺序确定席位，遭遇顺序确定敌人站位，种子用于初始化随机流。
 ***************************************************************************/
struct BattleSetup {
  BattleId battle{};
  std::uint64_t seed = 0;
  std::vector<PlayerSetup> players;
  std::vector<EnemyDefinitionId> encounter;
};

/***************************************************************************
  类型名称：PlayerBattleResolution
  功    能：记录单个席位的战后状态。
  说    明：按玩家身份关联结算生命值和恢复后的牌组。
 ***************************************************************************/
struct PlayerBattleResolution {
  PlayerId player{};
  std::int32_t hp = 0;
  std::int32_t maxHp = 0;
  std::optional<std::vector<DeckEntry>> restoredDeck;
};

/***************************************************************************
  类型名称：BattleResolution
  功    能：传输一场战斗的最终结算。
  说    明：按场次关联胜负结果及各席位的战后记录。
 ***************************************************************************/
struct BattleResolution {
  BattleId battle{};
  BattleOutcome outcome = BattleOutcome::Victory;
  std::vector<PlayerBattleResolution> players;
};

/***************************************************************************
  类型名称：BattleUpdate
  功    能：汇总一次处理产生的战斗更新。
  说    明：按需携带命令回执、发布帧、技术停止原因或终局结算。
 ***************************************************************************/
struct BattleUpdate {
  std::vector<CommandResult> results;
  std::optional<BattleFrame> frame;
  std::optional<BattleStopReason> stopped;
  std::optional<BattleResolution> resolution;
};

/***************************************************************************
  类型名称：SetupError
  功    能：区分入场配置错误的取值。
  说    明：取值包括 AlreadyActive、InvalidParticipants、InvalidEncounter、InvalidStats、InvalidContent。
 ***************************************************************************/
enum class SetupError {
  AlreadyActive,
  InvalidParticipants,
  InvalidEncounter,
  InvalidStats,
  InvalidContent
};

/***************************************************************************
  类型名称：BattleStartResult
  功    能：返回开场处理结果。
  说    明：开场错误用于解释失败原因，成功时通过更新发布初始状态。
 ***************************************************************************/
struct BattleStartResult {
  std::optional<SetupError> error;
  BattleUpdate update;
};

/***************************************************************************
  类型名称：RoomPhase
  功    能：区分房间阶段的取值。
  说    明：取值包括 Lobby、Starting、InBattle、Closed。
 ***************************************************************************/
enum class RoomPhase { Lobby, Starting, InBattle, Closed };

/***************************************************************************
  类型名称：RoomPlayer
  功    能：记录房间内的席位状态。
  说    明：区分房主与访客，断线保留席位时连接标记为假。
 ***************************************************************************/
struct RoomPlayer {
  PlayerId player{};
  std::string displayName;
  bool ready = false;
  bool isHost = false;
  // 保留席位但暂时断线的玩家 connected 为 false，凭证重连后恢复为 true。
  bool connected = true;
};

/***************************************************************************
  类型名称：RoomState
  功    能：同步房间当前阶段及参与者。
  说    明：通过房间标识关联席位列表和当前战斗。
 ***************************************************************************/
struct RoomState {
  RoomId room = 0;
  RoomPhase phase = RoomPhase::Lobby;
  std::vector<RoomPlayer> players;
  std::optional<BattleId> battle;
};

/***************************************************************************
  类型名称：JoinRejectReason
  功    能：区分加入拒绝原因的取值。
  说    明：取值包括 None、RoomNotFound、RoomFull、RoomInProgress、InvalidName 等。
 ***************************************************************************/
enum class JoinRejectReason : std::uint8_t {
  None = 0,
  RoomNotFound,
  RoomFull,
  RoomInProgress,
  InvalidName,
  InvalidCredential,
  SeatOccupied,
  RoomExpired,
  RoomCompleted
};

/***************************************************************************
  类型名称：JoinRoomRequest
  功    能：请求加入或恢复房间席位。
  说    明：携带凭证时尝试恢复原席位，空凭证表示新加入。
 ***************************************************************************/
struct JoinRoomRequest {
  RoomId room = 0;
  bool hasRoom = false;
  std::string displayName;
  // 非空表示携带重连凭证恢复原席位；空串表示新加入。
  std::string credential;
};

/***************************************************************************
  类型名称：JoinRoomResponse
  功    能：返回房主的入房处理结果。
  说    明：成功时提供席位和房间状态，新加入时签发重连凭证。
 ***************************************************************************/
struct JoinRoomResponse {
  bool accepted = false;
  JoinRejectReason reason = JoinRejectReason::None;
  RoomState state;
  PlayerId player{};
  // 以下字段自协议 v26 起使用：同一次冒险的稳定标识、新加入时房主签发的凭证、是否凭证重连。
  RunId runId{};
  std::string issuedCredential;
  bool resumed = false;
};

/***************************************************************************
  类型名称：RoomStateUpdate
  功    能：通知客户端房间状态发生变化。
  说    明：传输房主确认的当前房间状态，供各席位更新大厅界面。
 ***************************************************************************/
struct RoomStateUpdate {
  RoomState state;
};

/***************************************************************************
  类型名称：ReadyRequest
  功    能：请求更新本席位的准备状态。
  说    明：请求值表示期望状态，实际结果以房主发布的房间状态为准。
 ***************************************************************************/
struct ReadyRequest {
  bool ready = false;
};

/***************************************************************************
  类型名称：LeaveRoomReason
  功    能：区分离开房间原因的取值。
  说    明：取值包括 Left、SavedAndQuit。
 ***************************************************************************/
enum class LeaveRoomReason : std::uint8_t { Left = 0, SavedAndQuit = 1 };

// 访客主动离开：Left 永久离席，SavedAndQuit 保留席位等待凭证重连。
/***************************************************************************
  类型名称：LeaveRoomRequest
  功    能：通知房主访客主动离开。
  说    明：离开原因区分永久离席和保存退出后保留席位。
 ***************************************************************************/
struct LeaveRoomRequest {
  LeaveRoomReason reason = LeaveRoomReason::SavedAndQuit;
};

/***************************************************************************
  类型名称：LeaveRoomAck
  功    能：确认离房请求的处理结果。
  说    明：接受标记表示房主是否已受理本次离开。
 ***************************************************************************/
struct LeaveRoomAck {
  bool accepted = false;
};

/***************************************************************************
  类型名称：RoomPauseReason
  功    能：区分房间暂停原因的取值。
  说    明：取值包括 HostSavedAndQuit。
 ***************************************************************************/
enum class RoomPauseReason : std::uint8_t { HostSavedAndQuit = 0 };

// 房主保存并退出前发给访客：房间暂停，等待房主恢复后凭凭证重新加入。
/***************************************************************************
  类型名称：RoomPausedNotice
  功    能：通知访客房主已暂停房间。
  说    明：通过房间和冒险编号关联待恢复会话，恢复后使用凭证重新加入。
 ***************************************************************************/
struct RoomPausedNotice {
  RoomPauseReason reason = RoomPauseReason::HostSavedAndQuit;
  RoomId room = 0;
  RunId runId{};
};

/***************************************************************************
  类型名称：RoomType
  功    能：区分怪物、事件、商店、火堆、精英、宝箱、首领和巨龙房间。
  说    明：冒险流程按类型决定进入房间后的处理方式。
 ***************************************************************************/
enum class RoomType : std::uint8_t {
  Monster = 0,
  Event,
  Shop,
  Campfire,
  Elite,
  Chest,
  Boss,
  Dragon
};

inline constexpr std::size_t kMaxBattleMapNodes = 64;

// 章节展示坐标从 1 开始，current 和 next 使用从 0 开始的节点下标。
/***************************************************************************
  类型名称：BattleMapNode
  功    能：描述地图中的一个房间节点。
  说    明：楼层和列号用于展示，后继节点按列表下标引用。
 ***************************************************************************/
struct BattleMapNode {
  std::uint8_t floor = 0;
  std::uint8_t column = 0;
  RoomType type = RoomType::Monster;
  bool visited = false;
  std::vector<std::uint16_t> next;
};

/***************************************************************************
  类型名称：BattleMapView
  功    能：同步当前章节的战斗地图。
  说    明：当前位置及节点连线使用从零开始的下标，展示坐标从一开始。
 ***************************************************************************/
struct BattleMapView {
  std::uint8_t stage = 0;
  std::uint16_t current = 0;
  std::vector<BattleMapNode> nodes;
};

/***************************************************************************
  类型名称：StartBattleMessage
  功    能：通知客户端开始一场战斗。
  说    明：开场配置与当前地图一起发送，便于关联本场遭遇与房间。
 ***************************************************************************/
struct StartBattleMessage {
  BattleSetup setup;
  std::optional<BattleMapView> map = std::nullopt;
};

/***************************************************************************
  类型名称：CommandEnvelopeMessage
  功    能：将玩家命令提交给房主。
  说    明：保留原观察版本和序号，供房主检查顺序及重复提交。
 ***************************************************************************/
struct CommandEnvelopeMessage {
  CommandEnvelope envelope;
};

/***************************************************************************
  类型名称：CommandResultMessage
  功    能：向指定席位转发命令回执。
  说    明：路由席位指定接收方，回执中的命令键关联原请求。
 ***************************************************************************/
struct CommandResultMessage {
  PlayerId routedTo{};
  CommandResult result;
};

/***************************************************************************
  类型名称：BattleFrameMessage
  功    能：发布权威战斗帧。
  说    明：同一帧携带状态快照和本批事件，客户端据此同步表现。
 ***************************************************************************/
struct BattleFrameMessage {
  BattleFrame frame;
};

/***************************************************************************
  类型名称：SnapshotRequestMessage
  功    能：请求指定战斗的当前快照。
  说    明：场次编号用于区分重开前后的战斗。
 ***************************************************************************/
struct SnapshotRequestMessage {
  BattleId battle{};
};

/***************************************************************************
  类型名称：SnapshotResponseMessage
  功    能：响应战斗快照请求。
  说    明：接收方按快照中的场次和版本核对当前状态。
 ***************************************************************************/
struct SnapshotResponseMessage {
  BattleSnapshot snapshot;
};

/***************************************************************************
  类型名称：BattleStoppedMessage
  功    能：通知指定战斗已停止。
  说    明：携带停止原因，供客户端结束当前场次的交互。
 ***************************************************************************/
struct BattleStoppedMessage {
  BattleId battle{};
  BattleStopReason reason = BattleStopReason::RoomAborted;
};

/***************************************************************************
  类型名称：PingMessage
  功    能：发起连接探测。
  说    明：携带本次探测标识，供响应方原样返回。
 ***************************************************************************/
struct PingMessage {
  std::uint64_t nonce = 0;
};

/***************************************************************************
  类型名称：PongMessage
  功    能：回应连接探测。
  说    明：回传探测标识，便于发送方匹配原请求。
 ***************************************************************************/
struct PongMessage {
  std::uint64_t nonce = 0;
};

/***************************************************************************
  类型名称：ProtocolErrorMessage
  功    能：报告协议处理错误。
  说    明：错误码标识失败类别，详情补充本次错误的上下文。
 ***************************************************************************/
struct ProtocolErrorMessage {
  std::uint16_t code = 0;
  std::string detail;
};

/***************************************************************************
  类型名称：AdventureActionMessage
  功    能：提交联机冒险操作。
  说    明：请求编号关联本次操作，载荷由冒险流程按操作类别解析。
 ***************************************************************************/
struct AdventureActionMessage {
  std::uint64_t request = 0;
  std::vector<std::uint8_t> payload;
};

/***************************************************************************
  类型名称：AdventureStateMessage
  功    能：同步联机冒险状态。
  说    明：修订号标识状态版本，接收端据此判断更新顺序。
 ***************************************************************************/
struct AdventureStateMessage {
  std::uint64_t revision = 0;
  std::vector<std::uint8_t> payload;
};

/***************************************************************************
  类型名称：Message
  功    能：为协议消息定义类型别名。
  说    明：通过 variant 保存一个分支，调用方按实际类型访问。
 ***************************************************************************/
using Message = std::variant<
    JoinRoomRequest, JoinRoomResponse, RoomStateUpdate, ReadyRequest,
    StartBattleMessage, CommandEnvelopeMessage, CommandResultMessage,
    BattleFrameMessage, SnapshotRequestMessage, SnapshotResponseMessage,
    BattleStoppedMessage, PingMessage, PongMessage, ProtocolErrorMessage,
    AdventureActionMessage, AdventureStateMessage, LeaveRoomRequest,
    LeaveRoomAck, RoomPausedNotice>;

}  // namespace cts::protocol

#endif  // COCOSTHESPIRE_CLASSES_PROTOCOL_WIRE_TYPES_H_
