/***************************************************************************
  文件名称：BattleProtocol.h
  功    能：定义开场配置、玩家命令、权威快照、事件和回执。
  调用关系：BattleSystem 生成快照和回执，客户端、协议编解码及界面读取这些值。
  说    明：命令表达操作意图，事件记录已发生的变化，快照描述发布时的状态。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_PROTOCOL_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_PROTOCOL_H_

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "Common/Ids.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

/***************************************************************************
  类型名称：PlayCardCommand
  功    能：请求使用一张具体卡牌。
  说    明：提交本场实例编号和所选实体，房主按当前手牌与目标规则校验。
 ***************************************************************************/
struct PlayCardCommand {
  CardInstanceId card;
  std::vector<EntityId> targets;
};

/***************************************************************************
  类型名称：EndTurnCommand
  功    能：请求结束本席位的回合。
  说    明：仅登记就绪状态，实际结算由核心统一推进。
 ***************************************************************************/
struct EndTurnCommand {};

/***************************************************************************
  类型名称：CancelEndTurnCommand
  功    能：撤销本席位的结束回合请求。
  说    明：由房主检查当前阶段是否仍允许撤销。
 ***************************************************************************/
struct CancelEndTurnCommand {};

/***************************************************************************
  类型名称：ChooseTargetCommand
  功    能：回应实体选择。
  说    明：请求编号关联待决选择，目标必须来自该请求的合法候选。
 ***************************************************************************/
struct ChooseTargetCommand {
  ChoiceRequestId request;
  std::vector<EntityId> targets;
};

/***************************************************************************
  类型名称：ChooseCardsCommand
  功    能：回应卡牌选择。
  说    明：按提交顺序传递实例编号，来源牌区由对应请求确定。
 ***************************************************************************/
struct ChooseCardsCommand {
  ChoiceRequestId request;
  std::vector<CardInstanceId> cards;
};

/***************************************************************************
  类型名称：UsePotionCommand
  功    能：请求在战斗中使用一瓶已持有的药水。
  说    明：只携带药水定义身份与目标；库存校验由冒险层负责。
 ***************************************************************************/
struct UsePotionCommand {
  PotionDefinitionId potion{};
  std::vector<EntityId> targets;
  std::optional<std::uint32_t> slot;
};

/***************************************************************************
  类型名称：BattleCommand
  功    能：统一命令载荷。
  说    明：通过 variant 保存一个分支，调用方按实际类型访问。
 ***************************************************************************/
using BattleCommand =
    std::variant<PlayCardCommand, EndTurnCommand, CancelEndTurnCommand,
                 ChooseTargetCommand, ChooseCardsCommand, UsePotionCommand>;

/***************************************************************************
  类型名称：ChoiceView
  功    能：发布当前选择请求及合法候选。
  说    明：指定答复席位和选择规则，实体与卡牌候选使用各自的编号。
 ***************************************************************************/
struct ChoiceView {
  ChoiceRequestId request;
  PlayerId owner;
  TargetRule rule;
  std::vector<std::variant<EntityId, CardInstanceId>> options;
  std::vector<CardView>
      cardOptions;  // 仅公开本次合法选牌候选；不公开牌堆顺序。
};

/***************************************************************************
  类型名称：PileCounts
  功    能：公开抽牌堆、弃牌堆和消耗区的张数。
  说    明：只提供计数，具体牌面按快照可见范围另行发布。
 ***************************************************************************/
struct PileCounts {
  std::uint32_t draw, discard, exhaust;
};

/***************************************************************************
  类型名称：PlayerView
  功    能：发布玩家属性和手牌。
  说    明：以席位身份关联战斗实体，手牌、能量和就绪状态随快照更新。
 ***************************************************************************/
struct PlayerView {
  PlayerId player;
  CombatantView combatant;
  std::int32_t energy;
  bool ready;
  std::vector<CardView> hand;
  PileCounts piles;
  std::vector<PotionDefinitionId> potions;
  std::uint32_t potionCapacity = 0;
};

/***************************************************************************
  类型名称：EnemyView
  功    能：发布敌人属性和意图。
  说    明：当前阶段与实体身份分开记录，尚无可展示意图时留空。
 ***************************************************************************/
struct EnemyView {
  CombatantView combatant;
  std::optional<EnemyIntent> intent;
  std::uint32_t phase = 1;
};

/***************************************************************************
  类型名称：BattleSnapshot
  功    能：发布权威结算点状态。
  说    明：场次、版本和轮次标识观察点，选择请求和胜负结果按当前状态提供。
 ***************************************************************************/
struct BattleSnapshot {
  BattleViewStamp stamp;
  BattlePhase phase;
  std::vector<PlayerView> players;
  std::vector<EnemyView> enemies;
  std::optional<ChoiceView> pendingChoice;
  std::optional<BattleOutcome> outcome;
  EventSequence lastEvent;
};

/***************************************************************************
  类型名称：CardPlayedEvent
  功    能：记录卡牌被打出的事实。
  说    明：用实例编号关联出牌者和本次操作。
 ***************************************************************************/
struct CardPlayedEvent {
  PlayerId player;
  CardView card;
};

/***************************************************************************
  类型名称：CardDrawnEvent
  功    能：记录卡牌进入手牌时的抽取信息。
  说    明：供客户端按发生顺序展示抽牌。
 ***************************************************************************/
struct CardDrawnEvent {
  PlayerId player;
  CardView card;
};

/***************************************************************************
  类型名称：CardMovedEvent
  功    能：记录牌区之间的实例移动。
  说    明：客户端依据移动前后的牌区播放动画。
 ***************************************************************************/
struct CardMovedEvent {
  PlayerId player;
  CardView card;
  CardZone from, to;
};

/***************************************************************************
  类型名称：PileReshuffledEvent
  功    能：记录弃牌堆重新洗入抽牌堆。
  说    明：公开洗牌事件，隐藏牌堆的实际顺序。
 ***************************************************************************/
struct PileReshuffledEvent {
  PlayerId player;
  std::uint32_t count;
};

/***************************************************************************
  类型名称：DamageAppliedEvent
  功    能：记录一次伤害结算对目标的影响。
  说    明：展示层用已结算的结果播放受击反馈。
 ***************************************************************************/
struct DamageAppliedEvent {
  std::optional<EntityId> source;
  EntityId target;
  DamageKind kind;
  std::int32_t blockAbsorbed;
  std::int32_t hpLost;
};

/***************************************************************************
  类型名称：StatusChangedEvent
  功    能：记录实体状态效果的变化。
  说    明：供界面更新状态栏和战斗日志。
 ***************************************************************************/
struct StatusChangedEvent {
  EntityId target;
  StatusTypeId status;
  std::int32_t stacks;
};

/***************************************************************************
  类型名称：EnemyIntentChangedEvent
  功    能：记录敌人公开意图的更新。
  说    明：供客户端刷新敌人下一步行动提示。
 ***************************************************************************/
struct EnemyIntentChangedEvent {
  EntityId enemy;
  std::optional<EnemyIntent> intent;
};

/***************************************************************************
  类型名称：EnemyDiedEvent
  功    能：记录敌人死亡事件。
  说    明：随权威状态更新发布，供表现层处理退场。
 ***************************************************************************/
struct EnemyDiedEvent {
  EntityId enemy;
};

/***************************************************************************
  类型名称：ReadyChangedEvent
  功    能：记录席位结束行动标记的变化。
  说    明：用于同步玩家是否已请求结束回合。
 ***************************************************************************/
struct ReadyChangedEvent {
  PlayerId player;
  bool ready;
};

/***************************************************************************
  类型名称：PhaseChangedEvent
  功    能：记录战斗阶段切换。
  说    明：客户端据此更新阶段提示。
 ***************************************************************************/
struct PhaseChangedEvent {
  BattlePhase phase;
  std::uint32_t round;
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
  PlayerId player;
};

/***************************************************************************
  类型名称：PlayerRevivedEvent
  功    能：记录玩家复活。
  说    明：供客户端恢复该实体的状态展示。
 ***************************************************************************/
struct PlayerRevivedEvent {
  PlayerId player;
  std::int32_t hp, maxHp;
};

/***************************************************************************
  类型名称：BattleEndedEvent
  功    能：记录本场战斗的终局。
  说    明：由核心判定胜负后发布，供界面及冒险层处理。
 ***************************************************************************/
struct BattleEndedEvent {
  BattleOutcome outcome;
};

/***************************************************************************
  类型名称：EnergyGainedEvent
  功    能：通知一次已实际发生的回能或生命恢复。
  说    明：amount为正的实际增量，不是请求值；零增量无事件。
 ***************************************************************************/
struct EnergyGainedEvent {
  PlayerId player;
  std::int32_t amount;
};
/***************************************************************************
  类型名称：HpHealedEvent
  功    能：记录玩家获得的治疗。
  说    明：金额表示本次回复的生命值。
 ***************************************************************************/
struct HpHealedEvent {
  PlayerId player;
  std::int32_t amount;
};

/***************************************************************************
  类型名称：EnemyPhaseChangedEvent
  功    能：记录同一敌人恢复第二条生命的实际变化。
  说    明：不是敌人死亡事件；客户端按快照恢复阶段。
 ***************************************************************************/
struct EnemyPhaseChangedEvent {
  EntityId enemy;
  std::uint32_t phase;
  std::int32_t hp, maxHp;
};
/***************************************************************************
  类型名称：CardChangeKind
  功    能：区分牌变化类别的取值。
  说    明：取值包括 Acquired、Transformed。
 ***************************************************************************/
enum class CardChangeKind { Acquired, Transformed };

/***************************************************************************
  类型名称：CardChangedEvent
  功    能：记录公开牌面的变化。
  说    明：获取包含新建副本。变形沿用实例编号，旧牌面只记录定义和形态。
            仅发布手牌、弃牌和消耗区中仍公开的实例。
 ***************************************************************************/
struct CardChangedEvent {
  PlayerId player;
  CardChangeKind kind;
  CardView card;
  CardZone zone;
  std::optional<DeckEntry> previous;
};

/***************************************************************************
  类型名称：HiddenCardChange
  功    能：描述一张隐藏牌变化后的结果。
  说    明：只保留所属玩家、变化类别和新牌面，省略实例编号、旧牌面及牌区位置。
 ***************************************************************************/
struct HiddenCardChange {
  PlayerId player;
  CardChangeKind kind;
  DeckEntry result;
};
/***************************************************************************
  类型名称：PrivateCardChangeEvent
  功    能：向拥有者通知隐藏牌的变化。
  说    明：按牌面排序以隐藏牌堆顺序，网络分发保留事件序号并按接收者过滤。
 ***************************************************************************/
struct PrivateCardChangeEvent {
  std::vector<HiddenCardChange> outcomes;
};

/***************************************************************************
  类型名称：AllyAttackAssistEvent
  功    能：记录队友状态对攻击的贡献。
  说    明：在格挡及卡牌遗物修正前统计减免和增益，两项非负且至少一项为正。
 ***************************************************************************/
struct AllyAttackAssistEvent {
  PlayerId player;
  std::int32_t prevented, bonus;
};

/***************************************************************************
  类型名称：BattleEventData
  功    能：汇总战斗事件的载荷类型。
  说    明：用 variant 保存一次已发生的变化，事件序号等公共信息由外层记录。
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
  功    能：带版本和顺序的事件。
  说    明：场次和版本关联快照，事件序号用于去重和检查遗漏。
 ***************************************************************************/
struct BattleEvent {
  BattleId battle;
  BattleVersion version;
  EventSequence sequence;
  BattleEventData data;
};

/***************************************************************************
  类型名称：BattleFrame
  功    能：将权威快照与本批事件一起发布。
  说    明：客户端按事件序号处理变化，并以快照作为当前状态。
 ***************************************************************************/
struct BattleFrame {
  BattleSnapshot snapshot;
  std::vector<BattleEvent> events;
};

/***************************************************************************
  类型名称：CommandEnvelope
  功    能：携带客户端所见状态及身份声明。
  说    明：观察版本供房主检查状态是否过期，席位内连续序号用于校验命令顺序。
 ***************************************************************************/
struct CommandEnvelope {
  BattleViewStamp observed;
  PlayerId claimedPlayer;
  CommandId id;
  ClientSequence clientSequence;
  BattleCommand command;
};

/***************************************************************************
  类型名称：CommandKey
  功    能：标识可去重的客户端命令。
  说    明：同一命令编号可在不同场次或席位使用。
 ***************************************************************************/
struct CommandKey {
  BattleId battle;
  PlayerId player;
  CommandId id;
};

/***************************************************************************
  类型名称：CommandState
  功    能：命令生命周期状态。
  说    明：取值包括 Rejected、WaitingForInput、Resolved、Interrupted。
 ***************************************************************************/
enum class CommandState { Rejected, WaitingForInput, Resolved, Interrupted };

/***************************************************************************
  类型名称：CommandError
  功    能：命令拒绝原因。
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
  类型名称：CommandResult
  功    能：反馈房主对一条命令的处理结果。
  说    明：提供下一期望序号和当前版本，必要时附带受理顺序及待答复请求。
 ***************************************************************************/
struct CommandResult {
  CommandKey key;
  CommandState state;
  CommandError error;
  std::optional<HostOrder> order;
  ClientSequence nextExpectedSequence;
  BattleVersion version;
  std::optional<ChoiceRequestId> pendingChoice;
};

/***************************************************************************
  类型名称：BattleStopReason
  功    能：技术停止原因。
  说    明：取值包括 RoomAborted、InternalFault。
 ***************************************************************************/
enum class BattleStopReason { RoomAborted, InternalFault };

/***************************************************************************
  类型名称：BattleUpdate
  功    能：汇总本次处理的回执和状态变化。
  说    明：有新状态时携带发布帧，技术停止时提供原因。
 ***************************************************************************/
struct BattleUpdate {
  std::vector<CommandResult> results;
  std::optional<BattleFrame> frame;
  std::optional<BattleStopReason> stopped;
};

/***************************************************************************
  类型名称：PlayerSetup
  功    能：描述单个席位的可信入场数据。
  说    明：永久牌组用于创建战斗实例，生命值、遗物和药水来自冒险记录。
 ***************************************************************************/
struct PlayerSetup {
  PlayerId player;
  CharacterDefinitionId character;
  std::int32_t hp;
  std::int32_t maxHp;
  std::vector<DeckEntry> permanentDeck;
  std::vector<RelicDefinitionId> relics;
  std::int32_t gold = 0;  // 房主的开战余额，仅用于权威托管；不下发。
  std::vector<PotionDefinitionId> potions;
  std::uint32_t potionCapacity = 0;
  bool canGainPotion = true;
  bool sacredBark = false;
  bool lizardTail = false;
};

/***************************************************************************
  类型名称：BattleSetup
  功    能：描述本场战斗的可信初始配置。
  说    明：玩家列表决定席位顺序，遭遇列表决定敌人站位，种子用于派生随机流。
 ***************************************************************************/
struct BattleSetup {
  BattleId battle;
  std::uint64_t seed;
  std::vector<PlayerSetup> players;
  std::vector<EnemyDefinitionId> encounter;
  // 旧调用方的入场元数据；实际敌方攻击规则由权威核心按开战席位数确定。
  bool enemyHitsAllPlayers = false;
  // 冒险分类由可信端提供，不经网络传输。缺省时沿用旧参数。
  std::optional<EnemyScalingProfile> enemyScaling;
};

/***************************************************************************
  类型名称：SetupError
  功    能：开场校验失败原因。
  说    明：取值包括 InvalidParticipants、InvalidEncounter、InvalidStats、InvalidContent。
 ***************************************************************************/
enum class SetupError {
  InvalidParticipants,
  InvalidEncounter,
  InvalidStats,
  InvalidContent
};

/***************************************************************************
  类型名称：BattleStartResult
  功    能：返回开场校验和初次状态更新。
  说    明：校验失败时提供开场错误，成功时通过更新发布初始状态。
 ***************************************************************************/
struct BattleStartResult {
  std::optional<SetupError> error;
  BattleUpdate update;
};

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_PROTOCOL_H_
