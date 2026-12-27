/***************************************************************************
  文件名称：WireTypes.h
  功    能：定义通信模块在网络上传输的值对象，字段与 core-api.md 的公共契约一一对应。
  调用关系：Protocol 负责编解码；Network 负责传输、房间和同步；测试替身实现同一组值语义。
  说    明：本命名空间与 cts::battle 隔离，避免在 A 的公共类型落地前重复定义或冲突。
            A 的 BattleSystem 落地后，只需在装配层做同名字段的机械转换。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_PROTOCOL_WIRE_TYPES_H_
#define COCOSTHESPIRE_CLASSES_PROTOCOL_WIRE_TYPES_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace cts::protocol
{

enum class BattleId : std::uint64_t {};
enum class PlayerId : std::uint64_t {};
enum class EntityId : std::uint64_t {};
enum class CardInstanceId : std::uint64_t {};
enum class CommandId : std::uint64_t {};
enum class ChoiceRequestId : std::uint64_t {};
enum class RunId : std::uint64_t {};
enum class AdventureRoomId : std::uint64_t {};

enum class CardDefinitionId : std::uint32_t {};
enum class PotionDefinitionId : std::uint32_t {};
enum class CharacterDefinitionId : std::uint32_t {};
enum class EnemyDefinitionId : std::uint32_t {};
enum class RelicDefinitionId : std::uint32_t {};
enum class StatusTypeId : std::uint32_t {};
enum class ContentRuleId : std::uint32_t {};

using BattleVersion = std::uint64_t;
using ClientSequence = std::uint64_t;
using HostOrder = std::uint64_t;
using EventSequence = std::uint64_t;
using RoomId = std::uint64_t;

// 房间席位固定编号：房主为 1，访客为 2。
inline constexpr PlayerId kHostPlayer{1};
inline constexpr PlayerId kGuestPlayer{2};

enum class BattlePhase
{
    Initialization,
    PlayerAction,
    EndTurnSettlement,
    EnemyAction,
    NextRound,
    VictorySettlement,
    Victory,
    Defeat
};

enum class BattleOutcome
{
    Victory,
    Defeat
};

enum class CardZone
{
    Draw,
    Hand,
    Resolving,
    Discard,
    Exhaust
};

enum class DamageKind
{
    Attack,
    Poison,
    HpCost,
    NonAttack,
    HpLoss,
    Retaliation
};

enum class TargetDomain
{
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

enum class IntentKind
{
    Attack,
    Block,
    Status,
    Special
};

enum class CommandState
{
    Rejected,
    WaitingForInput,
    Resolved,
    Interrupted
};

enum class CommandError
{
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

enum class BattleStopReason
{
    RoomAborted,
    InternalFault
};

struct BattleViewStamp
{
    BattleId battle{};
    std::uint32_t round = 0;
    BattleVersion version = 0;
};

struct StatusView
{
    StatusTypeId type{};
    std::int32_t stacks = 0;
    std::optional<std::uint32_t> remainingTurns;
};

struct CombatantView
{
    EntityId id{};
    std::int32_t hp = 0;
    std::int32_t maxHp = 0;
    std::int32_t block = 0;
    std::vector<StatusView> statuses;
};

struct CardView
{
    CardInstanceId id{};
    CardDefinitionId definition{};
    bool upgraded = false;
    std::int32_t energyCost = 0;
    std::int32_t infection = 0;
    bool inky = false;
    std::uint8_t addedKeywords = 0;  // 1 Ethereal, 2 Exhaust, 4 Retain, 8 Sly.
    std::uint8_t replay = 0;         // 0–32 additional plays.
};

struct TargetRule
{
    TargetDomain domain = TargetDomain::None;
    std::uint8_t minCount = 0;
    std::uint8_t maxCount = 0;
};

struct IntentPreview
{
    IntentKind kind = IntentKind::Attack;
    std::int32_t amount = 0;
    std::uint32_t repetitions = 0;
    std::optional<StatusTypeId> status;
};

struct EnemyIntent
{
    std::uint32_t moveId = 0;
    std::vector<EntityId> targets;
    std::vector<IntentPreview> previews;
};

struct PileCounts
{
    std::uint32_t draw = 0;
    std::uint32_t discard = 0;
    std::uint32_t exhaust = 0;
};

struct PlayerView
{
    PlayerId player{};
    CombatantView combatant;
    std::int32_t energy = 0;
    bool ready = false;
    std::vector<CardView> hand;
    PileCounts piles;
    std::vector<PotionDefinitionId> potions;
    std::uint32_t potionCapacity = 0;
};

struct EnemyView
{
    CombatantView combatant;
    std::optional<EnemyIntent> intent;
    std::uint32_t phase = 1;
};

using ChoiceOption = std::variant<EntityId, CardInstanceId>;

struct ChoiceView
{
    ChoiceRequestId request{};
    PlayerId owner{};
    TargetRule rule;
    std::vector<ChoiceOption> options;
    std::vector<CardView> cardOptions;
};

// Only rendered card faces. No instance identity or position is on the wire.
struct PileCardFace
{
    CardDefinitionId definition{};
    bool upgraded = false;
    std::int32_t energyCost = 0;
    std::int32_t infection = 0;
    bool inky = false;
    std::uint8_t addedKeywords = 0;
    std::uint8_t replay = 0;
};

struct PrivatePileView
{
    PlayerId owner{};
    std::vector<PileCardFace> draw;
    std::vector<PileCardFace> discard;
    std::vector<PileCardFace> exhaust;
};

struct BattleSnapshot
{
    BattleViewStamp stamp;
    BattlePhase phase = BattlePhase::Initialization;
    std::vector<PlayerView> players;
    std::vector<EnemyView> enemies;
    std::optional<ChoiceView> pendingChoice;
    std::optional<BattleOutcome> outcome;
    EventSequence lastEvent = 0;
    std::optional<PrivatePileView> privatePiles;
};

struct PlayCardCommand
{
    CardInstanceId card{};
    std::vector<EntityId> targets;
};

struct EndTurnCommand
{
};

struct CancelEndTurnCommand
{
};

struct ChooseTargetCommand
{
    ChoiceRequestId request{};
    std::vector<EntityId> targets;
};

struct ChooseCardsCommand
{
    ChoiceRequestId request{};
    std::vector<CardInstanceId> cards;
};

struct UsePotionCommand
{
    PotionDefinitionId potion{};
    std::vector<EntityId> targets;
    std::optional<std::uint32_t> slot = std::nullopt;  // 仅本地旧调用可省略；v8 帧必须指定零基槽位。
};

using BattleCommand = std::variant<
    PlayCardCommand,
    EndTurnCommand,
    CancelEndTurnCommand,
    ChooseTargetCommand,
    ChooseCardsCommand,
    UsePotionCommand>;

struct CardPlayedEvent
{
    PlayerId player{};
    CardView card;
};

struct CardDrawnEvent
{
    PlayerId player{};
    CardView card;
};

struct CardMovedEvent
{
    PlayerId player{};
    CardView card;
    CardZone from = CardZone::Draw;
    CardZone to = CardZone::Draw;
};

struct PileReshuffledEvent
{
    PlayerId player{};
    std::uint32_t count = 0;
};

struct DamageAppliedEvent
{
    std::optional<EntityId> source;
    EntityId target{};
    DamageKind kind = DamageKind::Attack;
    std::int32_t blockAbsorbed = 0;
    std::int32_t hpLost = 0;
};

struct StatusChangedEvent
{
    EntityId target{};
    StatusTypeId status{};
    std::int32_t stacks = 0;
};

struct EnemyIntentChangedEvent
{
    EntityId enemy{};
    std::optional<EnemyIntent> intent;
};

struct EnemyDiedEvent
{
    EntityId enemy{};
};

struct ReadyChangedEvent
{
    PlayerId player{};
    bool ready = false;
};

struct PhaseChangedEvent
{
    BattlePhase phase = BattlePhase::Initialization;
    std::uint32_t round = 0;
};

struct ChoiceRequestedEvent
{
    ChoiceView choice;
};

struct PlayerDiedEvent
{
    PlayerId player{};
};

struct PlayerRevivedEvent
{
    PlayerId player{};
    std::int32_t hp = 0;
    std::int32_t maxHp = 0;
};

struct BattleEndedEvent
{
    BattleOutcome outcome = BattleOutcome::Victory;
};

// P6：追加资源实际变化事件；保持旧事件的编码标签。
struct EnergyGainedEvent { PlayerId player{}; std::int32_t amount = 0; };
struct HpHealedEvent { PlayerId player{}; std::int32_t amount = 0; };

// 同场转阶段事件，编号固定为 17；不是 EnemyDiedEvent。
struct EnemyPhaseChangedEvent
{
    EntityId enemy{};
    std::uint32_t phase = 2;
    std::int32_t hp = 0, maxHp = 0;
};
struct DeckEntry
{
    CardDefinitionId definition{};
    bool upgraded = false;
};

enum class CardChangeKind : std::uint8_t { Acquired, Transformed };

// v12 event tag 18. Only Hand, Discard, or Exhaust are valid; previous is
// present exactly for Transformed, and no source instance is included for Acquired.
struct CardChangedEvent
{
    PlayerId player{};
    CardChangeKind kind = CardChangeKind::Acquired;
    CardView card;
    CardZone zone = CardZone::Hand;
    std::optional<DeckEntry> previous;
};

// Event tag 19. Each seat gets only its own outcomes at the same sequence.
struct HiddenCardChange
{
    PlayerId player{};
    CardChangeKind kind = CardChangeKind::Acquired;
    DeckEntry result;
};
struct PrivateCardChangeEvent
{
    std::vector<HiddenCardChange> outcomes;
};

// Event tag 20. Status-driven attack aid, before block and card relic modifiers.
struct AllyAttackAssistEvent
{
    PlayerId player{};
    std::int32_t prevented = 0;
    std::int32_t bonus = 0;
};

using BattleEventData = std::variant<
    CardPlayedEvent,
    CardDrawnEvent,
    CardMovedEvent,
    PileReshuffledEvent,
    DamageAppliedEvent,
    StatusChangedEvent,
    EnemyIntentChangedEvent,
    EnemyDiedEvent,
    ReadyChangedEvent,
    PhaseChangedEvent,
    ChoiceRequestedEvent,
    PlayerDiedEvent,
    PlayerRevivedEvent,
    BattleEndedEvent,
    EnergyGainedEvent,
    HpHealedEvent,
    EnemyPhaseChangedEvent,
    CardChangedEvent,
    PrivateCardChangeEvent,
    AllyAttackAssistEvent>;

struct BattleEvent
{
    BattleId battle{};
    BattleVersion version = 0;
    EventSequence sequence = 0;
    BattleEventData data;
};

struct BattleFrame
{
    BattleSnapshot snapshot;
    std::vector<BattleEvent> events;
};

struct CommandEnvelope
{
    BattleViewStamp observed;
    PlayerId claimedPlayer{};
    CommandId id{};
    ClientSequence clientSequence = 0;
    BattleCommand command;
};

struct CommandKey
{
    BattleId battle{};
    PlayerId player{};
    CommandId id{};
};

struct CommandResult
{
    CommandKey key;
    CommandState state = CommandState::Rejected;
    CommandError error = CommandError::None;
    std::optional<HostOrder> order;
    ClientSequence nextExpectedSequence = 0;
    BattleVersion version = 0;
    std::optional<ChoiceRequestId> pendingChoice;
};

struct RunPlayerState
{
    PlayerId player{};
    CharacterDefinitionId character{};
    std::int32_t hp = 0;
    std::int32_t maxHp = 0;
    std::vector<DeckEntry> permanentDeck;
    std::vector<RelicDefinitionId> relics;
};

using PlayerSetup = RunPlayerState;

struct GameState
{
    RunId run{};
    std::vector<RunPlayerState> players;
    std::vector<AdventureRoomId> completedRooms;
    bool defeated = false;
};

struct RoomEntry
{
    AdventureRoomId room{};
    std::uint64_t battleSeed = 0;
    std::vector<EnemyDefinitionId> encounter;
};

struct RoomCheckpoint
{
    GameState beforeRoom;
    RoomEntry entry;
};

struct BattleSetup
{
    BattleId battle{};
    std::uint64_t seed = 0;
    std::vector<PlayerSetup> players;
    std::vector<EnemyDefinitionId> encounter;
};

struct PlayerBattleResolution
{
    PlayerId player{};
    std::int32_t hp = 0;
    std::int32_t maxHp = 0;
    std::optional<std::vector<DeckEntry>> restoredDeck;
};

struct BattleResolution
{
    BattleId battle{};
    BattleOutcome outcome = BattleOutcome::Victory;
    std::vector<PlayerBattleResolution> players;
};

struct BattleUpdate
{
    std::vector<CommandResult> results;
    std::optional<BattleFrame> frame;
    std::optional<BattleStopReason> stopped;
    std::optional<BattleResolution> resolution;
};

enum class SetupError
{
    AlreadyActive,
    InvalidParticipants,
    InvalidEncounter,
    InvalidStats,
    InvalidContent
};

struct BattleStartResult
{
    std::optional<SetupError> error;
    BattleUpdate update;
};

enum class RoomPhase
{
    Lobby,
    Starting,
    InBattle,
    Closed
};

struct RoomPlayer
{
    PlayerId player{};
    std::string displayName;
    bool ready = false;
    bool isHost = false;
    // 保留席位但暂时断线的玩家 connected 为 false，凭证重连后恢复为 true。
    bool connected = true;
};

struct RoomState
{
    RoomId room = 0;
    RoomPhase phase = RoomPhase::Lobby;
    std::vector<RoomPlayer> players;
    std::optional<BattleId> battle;
};

enum class JoinRejectReason : std::uint8_t
{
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

struct JoinRoomRequest
{
    RoomId room = 0;
    bool hasRoom = false;
    std::string displayName;
    // 非空表示携带重连凭证恢复原席位；空串表示新加入。
    std::string credential;
};

struct JoinRoomResponse
{
    bool accepted = false;
    JoinRejectReason reason = JoinRejectReason::None;
    RoomState state;
    PlayerId player{};
    // 以下字段自协议 v26 起使用：同一次冒险的稳定标识、新加入时房主签发的凭证、是否凭证重连。
    RunId runId{};
    std::string issuedCredential;
    bool resumed = false;
};

struct RoomStateUpdate
{
    RoomState state;
};

struct ReadyRequest
{
    bool ready = false;
};

enum class LeaveRoomReason : std::uint8_t
{
    Left = 0,
    SavedAndQuit = 1
};

// 访客主动离开：Left 永久离席，SavedAndQuit 保留席位等待凭证重连。
struct LeaveRoomRequest
{
    LeaveRoomReason reason = LeaveRoomReason::SavedAndQuit;
};

struct LeaveRoomAck
{
    bool accepted = false;
};

enum class RoomPauseReason : std::uint8_t
{
    HostSavedAndQuit = 0
};

// 房主保存并退出前发给访客：房间暂停，等待房主恢复后凭凭证重新加入。
struct RoomPausedNotice
{
    RoomPauseReason reason = RoomPauseReason::HostSavedAndQuit;
    RoomId room = 0;
    RunId runId{};
};

enum class RoomType : std::uint8_t
{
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

// Display-only projection of the current stage: coordinates are one-based,
// while current and next contain zero-based indices into nodes.
struct BattleMapNode
{
    std::uint8_t floor = 0;
    std::uint8_t column = 0;
    RoomType type = RoomType::Monster;
    bool visited = false;
    std::vector<std::uint16_t> next;
};

struct BattleMapView
{
    std::uint8_t stage = 0;
    std::uint16_t current = 0;
    std::vector<BattleMapNode> nodes;
};

struct StartBattleMessage
{
    BattleSetup setup;
    std::optional<BattleMapView> map = std::nullopt;
};

struct CommandEnvelopeMessage
{
    CommandEnvelope envelope;
};

struct CommandResultMessage
{
    PlayerId routedTo{};
    CommandResult result;
};

struct BattleFrameMessage
{
    BattleFrame frame;
};

struct SnapshotRequestMessage
{
    BattleId battle{};
};

struct SnapshotResponseMessage
{
    BattleSnapshot snapshot;
};

struct BattleStoppedMessage
{
    BattleId battle{};
    BattleStopReason reason = BattleStopReason::RoomAborted;
};

struct PingMessage
{
    std::uint64_t nonce = 0;
};

struct PongMessage
{
    std::uint64_t nonce = 0;
};

struct ProtocolErrorMessage
{
    std::uint16_t code = 0;
    std::string detail;
};

struct AdventureActionMessage
{
    std::uint64_t request = 0;
    std::vector<std::uint8_t> payload;
};

struct AdventureStateMessage
{
    std::uint64_t revision = 0;
    std::vector<std::uint8_t> payload;
};

using Message = std::variant<
    JoinRoomRequest,
    JoinRoomResponse,
    RoomStateUpdate,
    ReadyRequest,
    StartBattleMessage,
    CommandEnvelopeMessage,
    CommandResultMessage,
    BattleFrameMessage,
    SnapshotRequestMessage,
    SnapshotResponseMessage,
    BattleStoppedMessage,
    PingMessage,
    PongMessage,
    ProtocolErrorMessage,
    AdventureActionMessage,
    AdventureStateMessage,
    LeaveRoomRequest,
    LeaveRoomAck,
    RoomPausedNotice>;

} // namespace cts::protocol

#endif // COCOSTHESPIRE_CLASSES_PROTOCOL_WIRE_TYPES_H_
