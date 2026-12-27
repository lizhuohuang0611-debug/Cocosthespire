/***************************************************************************
  文件名称：BattleProtocol.h
  功    能：定义 A-C-D 共用命令、回执、快照、开场与事件值类型。
  调用关系：BattleSystem、IBattleClient、网络适配器与 UI 引用。
  说    明：复用 ContentProvider 和 BattleTypes；不暴露 BattleState。
          P5B 在真实规则生效点记录事件并按公开边界发布。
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
  功    能：请求使用一张具体卡牌
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct PlayCardCommand {
  CardInstanceId card;
  std::vector<EntityId> targets;
};

/***************************************************************************
  类型名称：EndTurnCommand
  功    能：登记本人 Ready
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct EndTurnCommand {};

/***************************************************************************
  类型名称：CancelEndTurnCommand
  功    能：撤销本人 Ready
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct CancelEndTurnCommand {};

/***************************************************************************
  类型名称：ChooseTargetCommand
  功    能：回应实体选择
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct ChooseTargetCommand {
  ChoiceRequestId request;
  std::vector<EntityId> targets;
};

/***************************************************************************
  类型名称：ChooseCardsCommand
  功    能：回应手牌选择
  说    明：公共值类型；不持有内部状态引用。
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
  功    能：统一命令载荷
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
using BattleCommand = std::variant<
  PlayCardCommand, EndTurnCommand, CancelEndTurnCommand,
  ChooseTargetCommand, ChooseCardsCommand, UsePotionCommand
>;

/***************************************************************************
  类型名称：ChoiceView
  功    能：发布当前选择请求及合法候选
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct ChoiceView {
  ChoiceRequestId request;
  PlayerId owner;
  TargetRule rule;
  std::vector<std::variant<EntityId, CardInstanceId>> options;
  std::vector<CardView> cardOptions;  // 仅公开本次合法选牌候选；不公开牌堆顺序。
};

/***************************************************************************
  类型名称：PileCounts
  功    能：公开各隐藏牌堆数量
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct PileCounts {
  std::uint32_t draw, discard, exhaust;
};

/***************************************************************************
  类型名称：PlayerView
  功    能：发布玩家属性和手牌
  说    明：公共值类型；不持有内部状态引用。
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
  功    能：发布敌人属性和意图
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct EnemyView {
  CombatantView combatant;
  std::optional<EnemyIntent> intent;
  std::uint32_t phase = 1;
};

/***************************************************************************
  类型名称：BattleSnapshot
  功    能：发布权威结算点状态
  说    明：公共值类型；不持有内部状态引用。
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
  功    能：描述 CardPlayed 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct CardPlayedEvent {
  PlayerId player;
  CardView card;
};

/***************************************************************************
  类型名称：CardDrawnEvent
  功    能：描述 CardDrawn 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct CardDrawnEvent {
  PlayerId player;
  CardView card;
};

/***************************************************************************
  类型名称：CardMovedEvent
  功    能：描述 CardMoved 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct CardMovedEvent {
  PlayerId player;
  CardView card;
  CardZone from, to;
};

/***************************************************************************
  类型名称：PileReshuffledEvent
  功    能：描述 PileReshuffled 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct PileReshuffledEvent {
  PlayerId player;
  std::uint32_t count;
};

/***************************************************************************
  类型名称：DamageAppliedEvent
  功    能：描述 DamageApplied 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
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
  功    能：描述 StatusChanged 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct StatusChangedEvent {
  EntityId target;
  StatusTypeId status;
  std::int32_t stacks;
};

/***************************************************************************
  类型名称：EnemyIntentChangedEvent
  功    能：描述 EnemyIntentChanged 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct EnemyIntentChangedEvent {
  EntityId enemy;
  std::optional<EnemyIntent> intent;
};

/***************************************************************************
  类型名称：EnemyDiedEvent
  功    能：描述 EnemyDied 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct EnemyDiedEvent {
  EntityId enemy;
};

/***************************************************************************
  类型名称：ReadyChangedEvent
  功    能：描述 ReadyChanged 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct ReadyChangedEvent {
  PlayerId player;
  bool ready;
};

/***************************************************************************
  类型名称：PhaseChangedEvent
  功    能：描述 PhaseChanged 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct PhaseChangedEvent {
  BattlePhase phase;
  std::uint32_t round;
};

/***************************************************************************
  类型名称：ChoiceRequestedEvent
  功    能：描述 ChoiceRequested 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct ChoiceRequestedEvent {
  ChoiceView choice;
};

/***************************************************************************
  类型名称：PlayerDiedEvent
  功    能：描述 PlayerDied 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct PlayerDiedEvent {
  PlayerId player;
};

/***************************************************************************
  类型名称：PlayerRevivedEvent
  功    能：描述 PlayerRevived 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct PlayerRevivedEvent {
  PlayerId player;
  std::int32_t hp, maxHp;
};

/***************************************************************************
  类型名称：BattleEndedEvent
  功    能：描述 BattleEnded 已发生事实
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct BattleEndedEvent {
  BattleOutcome outcome;
};

/***************************************************************************
  类型名称：EnergyGainedEvent / HpHealedEvent
  功    能：通知一次已实际发生的回能或生命恢复。
  说    明：amount 为正的实际增量，不是请求值；零增量无事件。
 ***************************************************************************/
struct EnergyGainedEvent { PlayerId player; std::int32_t amount; };
struct HpHealedEvent { PlayerId player; std::int32_t amount; };

/***************************************************************************
  类型名称：BattleEventData
  功    能：统一事件载荷（P5B 已接入）
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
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
enum class CardChangeKind { Acquired, Transformed };

// The card and zone are captured just after mutation, in Hand, Discard, or Exhaust.
// The event is not published if that instance is hidden or gone at the commit boundary.
// Acquired means a new battle instance, including copies; it never includes the source.
// Transformed keeps the instance ID and includes only its previous definition and form.
struct CardChangedEvent {
  PlayerId player;
  CardChangeKind kind;
  CardView card;
  CardZone zone;
  std::optional<DeckEntry> previous;
};

// Owner-only notices for committed hidden results. No previous face, instance,
// zone, or position. Outcomes are sorted by face, not in mutation or pile order.
// Network delivery keeps the same sequence, with only the recipient's outcomes.
struct HiddenCardChange {
  PlayerId player;
  CardChangeKind kind;
  DeckEntry result;
};
struct PrivateCardChangeEvent {
  std::vector<HiddenCardChange> outcomes;
};

// The contributing seat's status-driven attack delta, before block and card
// relic modifiers. Both amounts are nonnegative and at least one is positive.
struct AllyAttackAssistEvent {
  PlayerId player;
  std::int32_t prevented, bonus;
};

using BattleEventData = std::variant<
  CardPlayedEvent, CardDrawnEvent, CardMovedEvent, PileReshuffledEvent,
  DamageAppliedEvent, StatusChangedEvent, EnemyIntentChangedEvent, EnemyDiedEvent,
  ReadyChangedEvent, PhaseChangedEvent, ChoiceRequestedEvent,
  PlayerDiedEvent, PlayerRevivedEvent, BattleEndedEvent,
  EnergyGainedEvent, HpHealedEvent, EnemyPhaseChangedEvent, CardChangedEvent, PrivateCardChangeEvent,
  AllyAttackAssistEvent
>;

/***************************************************************************
  类型名称：BattleEvent
  功    能：带版本和顺序的事件
  说    明：按 core-api.md 公共契约定义；P5B 已接入真实事件生产者。
 ***************************************************************************/
struct BattleEvent {
  BattleId battle;
  BattleVersion version;
  EventSequence sequence;
  BattleEventData data;
};

/***************************************************************************
  类型名称：BattleFrame
  功    能：快照与本批事件
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct BattleFrame {
  BattleSnapshot snapshot;
  std::vector<BattleEvent> events;
};




/***************************************************************************
  类型名称：CommandEnvelope
  功    能：携带客户端所见状态及身份声明
  说    明：公共值类型；不持有内部状态引用。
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
  功    能：命令去重键
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct CommandKey {
  BattleId battle;
  PlayerId player;
  CommandId id;
};

/***************************************************************************
  类型名称：CommandState
  功    能：命令生命周期状态
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
enum class CommandState { Rejected, WaitingForInput, Resolved, Interrupted };

/***************************************************************************
  类型名称：CommandError
  功    能：命令拒绝原因
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
enum class CommandError {
  None, WrongBattle, WrongPlayer, WrongRound, FutureVersion,
  SequenceGap, StaleSequence, CommandIdConflict, WrongPhase,
  PlayerDead, AlreadyReady, NotReady, CardNotInHand, InsufficientEnergy,
  InvalidTarget, WaitingForChoice, InvalidChoice, BattleClosed
};

/***************************************************************************
  类型名称：CommandResult
  功    能：房主回执
  说    明：公共值类型；不持有内部状态引用。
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
  功    能：技术停止原因
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
enum class BattleStopReason { RoomAborted, InternalFault };

/***************************************************************************
  类型名称：BattleUpdate
  功    能：返回回执、帧或技术停止
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct BattleUpdate {
  std::vector<CommandResult> results;
  std::optional<BattleFrame> frame;
  std::optional<BattleStopReason> stopped;
};

/***************************************************************************
  类型名称：PlayerSetup
  功    能：可信冒险入场记录
  说    明：公共值类型；不持有内部状态引用。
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
  功    能：可信开场配置
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct BattleSetup {
  BattleId battle;
  std::uint64_t seed;
  std::vector<PlayerSetup> players;
  std::vector<EnemyDefinitionId> encounter;
  // 旧调用方的入场元数据；实际敌方攻击规则由权威核心按开战席位数确定。
  bool enemyHitsAllPlayers = false;
  // Trusted adventure classification; never sent on the wire. Unset retains legacy tuning.
  std::optional<EnemyScalingProfile> enemyScaling;
};

/***************************************************************************
  类型名称：SetupError
  功    能：开场校验失败原因
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
enum class SetupError { InvalidParticipants, InvalidEncounter, InvalidStats, InvalidContent };

/***************************************************************************
  类型名称：BattleStartResult
  功    能：开场结果
  说    明：公共值类型；不持有内部状态引用。
 ***************************************************************************/
struct BattleStartResult {
  std::optional<SetupError> error;
  BattleUpdate update;
};


}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_PROTOCOL_H_
