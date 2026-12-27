# CocosTheSpire 核心 API

本文件定义 C++17 头文件级契约。A 持有战斗状态及执行器，B 实现内容提供接口，C 使用客户端接口，D 接入房主入口和同步消息。下列 C++ 片段共用 `cts::battle` 命名空间。私有存储与函数实现留在各自模块。 [核心架构设计](core-design.md)

## 1. 共享类型与状态边界

```cpp
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace cts::battle {

enum class BattleId : std::uint64_t {};
enum class PlayerId : std::uint64_t {};
enum class EntityId : std::uint64_t {};
enum class CardInstanceId : std::uint64_t {};
enum class CommandId : std::uint64_t {};
enum class ChoiceRequestId : std::uint64_t {};
enum class RunId : std::uint64_t {};
enum class AdventureRoomId : std::uint64_t {};

enum class CardDefinitionId : std::uint32_t {};
enum class CharacterDefinitionId : std::uint32_t {};
enum class EnemyDefinitionId : std::uint32_t {};
enum class RelicDefinitionId : std::uint32_t {};
enum class StatusTypeId : std::uint32_t { Poison = 1, RetainBlock = 2 };
enum class ContentRuleId : std::uint32_t {};
enum class EnemyPolicyId : std::uint32_t {};

using BattleVersion = std::uint64_t;
using ClientSequence = std::uint64_t;
using HostOrder = std::uint64_t;
using EventSequence = std::uint64_t;

enum class BattlePhase {
    Initialization, PlayerAction, EndTurnSettlement, EnemyAction,
    NextRound, VictorySettlement, Victory, Defeat
};
enum class BattleOutcome { Victory, Defeat };
enum class CardZone { Draw, Hand, Resolving, Discard, Exhaust };
enum class DamageKind { Attack, Poison, HpCost };

struct BattleViewStamp {
    BattleId battle;
    std::uint32_t round;
    BattleVersion version;
};

struct StatusView {
    StatusTypeId type;
    std::int32_t stacks;
    std::optional<std::uint32_t> remainingTurns;
};

struct CombatantView {
    EntityId id;
    std::int32_t hp;
    std::int32_t maxHp;
    std::int32_t block;
    std::vector<StatusView> statuses;
};

struct CardView {
    CardInstanceId id;
    CardDefinitionId definition;
    bool upgraded;
    std::int32_t energyCost;
};

} // namespace cts::battle
```

| 所有权 | 数据与约束 |
|---|---|
| `GameState` · A 的冒险状态接口 | 记录进度、永久牌组、遗物和各角色当前及最大 HP。C 提交入场或奖励选择，由接口检查并写入。 |
| `BattleState` · 房主核心 | 记录战斗 ID、状态版本、阶段、轮次、Ready、敌人顺序、卡牌实例和随机数状态。`PlayerState` 持有独立牌区、能量、状态和入场基准；`EnemyState` 持有共享敌人的属性、状态与意图。 |
| `CardInstance` · 本场实例表 | 以实例 ID 引用静态定义，记录归属、升级形态和临时属性。牌区持有 ID；转移保持归属和身份。 |
| `StatusEffect` · 所属战斗实体 | 记录状态类型、层数、可选剩余时长及来源。叠加、衰减和触发由 A 的状态规则处理。 |

`PlayerId` 标识冒险玩家，`EntityId` 和 `CardInstanceId` 标识本场实体与卡牌；同场标识保持稳定。`hp == 0` 表示战斗死亡。`BattleStartBaseline` 按玩家保留入场最大 HP 和原始永久牌组。

### 权威模型字段

| 类型 | 核心字段 | 关系与生命周期 |
|---|---|---|
| `BattleState` | `BattleViewStamp stamp`、`BattlePhase phase`、`optional<BattleOutcome> outcome`、`vector<PlayerState> players`、`vector<EnemyState> enemies`、`size_t enemyCursor`、按 `CardInstanceId` 索引的实例表、按席位分配的洗牌随机流与敌人随机流 | 开战创建，结束后释放。玩家按席位排列，敌人按遭遇站位排列。 |
| `PlayerState` | `PlayerId player`、`EntityId entity`、`int32_t hp, maxHp, block, energy`、`bool ready`、`vector<StatusEffect> statuses`、`CardPiles piles`、`BattleStartBaseline baseline` | 每个参战席位独立持有一份。死亡后仍保留席位和入场基准，临时牌区在退场时清理。 |
| `EnemyState` | `EntityId entity`、`EnemyDefinitionId definition`、`int32_t hp, maxHp, block`、`vector<StatusEffect> statuses`、`optional<EnemyPlan> plan`、`optional<EnemyIntent> intent` | 由共享的战斗状态持有。保留本轮已保存的计划与意图；死亡后仍保留身份记录。 |
| `CardPiles`、`CardInstance` | 牌区各有有序 `vector<CardInstanceId>`。实例保存 `CardInstanceId id`、`CardDefinitionId definition`、`PlayerId owner`、`bool upgraded`、可选的 `int32_t energyCostOverride` 和本轮保留标记。 | 牌区只引用实例，战斗临时费用与保留标记随实例生效。移牌保持实例 ID 和归属。 |
| `StatusEffect`、`BattleStartBaseline` | 状态保存 `StatusTypeId type`、`int32_t stacks`、`optional<uint32_t> remainingTurns`、`optional<EntityId> source`。入场基准保存 `int32_t maxHpAtBattleStart` 和 `vector<DeckEntry> deckAtBattleStart`。 | 状态由所属实体持有并随规则变化；入场基准由初始化写入，本场只读。 |

## 2. A–B 内容提供接口

```cpp
namespace cts::battle {

enum class TargetDomain { None, Self, LivingPlayers, LivingEnemies, OwnHand };
struct TargetRule {
    TargetDomain domain;
    std::uint8_t minCount;
    std::uint8_t maxCount;
};

enum class TargetBinding {
    Actor, CommandTargets, ChoiceTargets, IntentTargets,
    AllLivingPlayers, AllLivingEnemies
};

struct DealDamageSpec { std::int32_t amount; };
struct GainBlockSpec { std::int32_t amount; };
struct DrawCardsSpec { std::uint32_t count; };
struct ApplyStatusSpec { StatusTypeId status; std::int32_t stacks; };
enum class ChoiceShortagePolicy { SkipDependentEffects, UseAvailable };
struct RequestChoiceSpec {
    TargetRule rule;
    ChoiceShortagePolicy onShortage = ChoiceShortagePolicy::SkipDependentEffects;
};
struct MoveChosenCardsSpec { CardZone destination; };

using PrimitiveEffect = std::variant<
    DealDamageSpec, GainBlockSpec, DrawCardsSpec,
    ApplyStatusSpec, RequestChoiceSpec, MoveChosenCardsSpec
>;
struct PrimitiveEffectSpec { TargetBinding targets; PrimitiveEffect effect; };
struct CustomEffectSpec { ContentRuleId rule; std::vector<std::int32_t> arguments; };
using EffectSpec = std::variant<PrimitiveEffectSpec, CustomEffectSpec>;

struct DeckEntry { CardDefinitionId definition; bool upgraded; };
struct CardForm {
    std::int32_t energyCost;
    std::int32_t hpCost = 0;
    TargetRule playTargets;
    bool exhaustOnPlay;
    bool retain;
    std::vector<EffectSpec> effects;
};
struct CardDefinition {
    CardDefinitionId id;
    std::string displayName;
    CardForm base;
    std::optional<CardForm> upgraded;
};

enum class HookPoint { BattleStarted, TurnStarting, CardResolved, TurnEnding };
struct HookSpec {
    HookPoint point;
    std::int32_t priority;
    std::vector<EffectSpec> effects;
};
struct CharacterDefinition {
    CharacterDefinitionId id;
    std::int32_t baseMaxHp;
    std::int32_t baseEnergy;
    std::uint32_t drawPerTurn;
    std::vector<DeckEntry> starterDeck;
    std::vector<HookSpec> hooks;
};
struct RelicDefinition { RelicDefinitionId id; std::vector<HookSpec> hooks; };
struct EnemyDefinition { EnemyDefinitionId id; std::int32_t maxHp; EnemyPolicyId policy; };

enum class EnemyTargetPolicy { None, Fixed, RandomLiving, LowestHp, Specified };
struct EnemyPlan {
    std::uint32_t moveId;
    EnemyTargetPolicy targetPolicy;
    std::vector<EntityId> preferredTargets;
    std::vector<EffectSpec> effects;
};

enum class IntentKind { Attack, Block, Status, Special };
struct IntentPreview {
    IntentKind kind;
    std::int32_t amount;
    std::uint32_t repetitions;
    std::optional<StatusTypeId> status;
};
struct EnemyIntent {
    std::uint32_t moveId;
    std::vector<EntityId> targets;
    std::vector<IntentPreview> previews;
};

enum class DecisionReason { RoundPlanning, BoardChanged, BeforeAction };
struct EnemyDecisionView {
    std::uint32_t round;
    EntityId actor;
    DecisionReason reason;
    std::optional<EnemyIntent> previous;
    std::vector<CombatantView> players;
    std::vector<CombatantView> enemies;
};
struct EffectReadView {
    BattleViewStamp stamp;
    BattlePhase phase;
    EntityId actor;
    std::optional<HookPoint> hook;
    std::vector<EntityId> targets;
    std::vector<CombatantView> combatants;
    std::vector<CardView> ownHand;
};

class DecisionRandom {
public:
    virtual ~DecisionRandom() = default;
    virtual std::uint32_t uniformIndex(std::uint32_t count) = 0;
};

class IEnemyPolicy {
public:
    virtual ~IEnemyPolicy() = default;
    virtual bool shouldReplan(const EnemyDecisionView&) const = 0;
    virtual EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const = 0;
};

class IContentRule {
public:
    virtual ~IContentRule() = default;
    virtual std::vector<PrimitiveEffectSpec> evaluate(
        const EffectReadView&, const std::vector<std::int32_t>& arguments) const = 0;
};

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

} // namespace cts::battle
```

- 内容查询返回的指针在本场有效，空指针表示未知 ID。开场校验所引用的定义、效果参数和升级形态；运行时新增内容引用也由 A 校验。`DecisionRandom::uniformIndex` 的输入须大于零，结果为 `[0, count)`。
- A 按声明次序解释基础规格。扩展规则读取值数据并返回基础规格，`EffectResolver` 据此创建行为。B 通过组合现有规格新增普通卡牌与敌人，涉及新状态变更时由 A、B 共同定义新规格。
- `hpCost` 是非负的卡牌烧血代价。合法出牌扣能量、移入结算区后，先以 `DamageKind::HpCost` 扣 HP，再执行普通效果。烧血导致施放者死亡时，按终局规则检查胜负并取消该牌剩余效果。
- `Poison` 的应用增加层数，具体扣血和衰减见战斗流程。`RetainBlock` 是 A 定义的一次性状态，正数应用设置或刷新同一标记。实体下次轮初清盾时由 A 读取并消费该标记，保留当时的护盾。B 可在角色或遗物的既有钩子中应用它。
- 候选不足时，`SkipDependentEffects` 产生空选择并跳过依赖该选择的后续效果。`UseAvailable` 把可选数量上下限裁到当前候选数。候选为空时直接形成空选择，省去等待。每次选择先清除同一计划中的旧选择值。`ChoiceTargets` 读取本计划最近求值的选择，`MoveChosenCardsSpec` 使用该绑定；空选择只跳过依赖该选择的效果，已生效步骤及独立效果继续有效。
- 同一时机优先级数值越小越先，同值按席位、来源登记顺序、定义内顺序处理。`CardResolved` 在牌的效果链和移牌均正常完成后触发。
- A 在轮初规划并保存 `EnemyPlan`、已选目标和 `EnemyIntent`。战场变化及行动前使用纯读取的 `shouldReplan` 判断是否重算招式，无需改变招式的策略可返回 `false`。若招式仍有效而目标失效，仅按原策略重选目标。自施效果可使用 `EnemyTargetPolicy::None` 和 `TargetBinding::Actor`，意图不携带玩家目标。读取快照复用已保存的意图，意图变更事件排在对应行动事件之前。

## 3. A–C 命令、快照与事件

```cpp
namespace cts::battle {

struct PlayCardCommand { CardInstanceId card; std::vector<EntityId> targets; };
struct EndTurnCommand {};
struct CancelEndTurnCommand {};
struct ChooseTargetCommand { ChoiceRequestId request; std::vector<EntityId> targets; };
struct ChooseCardsCommand { ChoiceRequestId request; std::vector<CardInstanceId> cards; };
using BattleCommand = std::variant<
    PlayCardCommand, EndTurnCommand, CancelEndTurnCommand,
    ChooseTargetCommand, ChooseCardsCommand
>;

struct ChoiceView {
    ChoiceRequestId request;
    PlayerId owner;
    TargetRule rule;
    std::vector<std::variant<EntityId, CardInstanceId>> options;
};

struct PileCounts { std::uint32_t draw, discard, exhaust; };
struct PlayerView {
    PlayerId player;
    CombatantView combatant;
    std::int32_t energy;
    bool ready;
    std::vector<CardView> hand;
    PileCounts piles;
};
struct EnemyView { CombatantView combatant; std::optional<EnemyIntent> intent; };

struct BattleSnapshot {
    BattleViewStamp stamp;
    BattlePhase phase;
    std::vector<PlayerView> players;
    std::vector<EnemyView> enemies;
    std::optional<ChoiceView> pendingChoice;
    std::optional<BattleOutcome> outcome;
    EventSequence lastEvent;
};

struct CardPlayedEvent { PlayerId player; CardView card; };
struct CardDrawnEvent { PlayerId player; CardView card; };
struct CardMovedEvent { PlayerId player; CardView card; CardZone from, to; };
struct PileReshuffledEvent { PlayerId player; std::uint32_t count; };
struct DamageAppliedEvent {
    std::optional<EntityId> source;
    EntityId target;
    DamageKind kind;
    std::int32_t blockAbsorbed;
    std::int32_t hpLost;
};
struct StatusChangedEvent { EntityId target; StatusTypeId status; std::int32_t stacks; };
struct EnemyIntentChangedEvent { EntityId enemy; std::optional<EnemyIntent> intent; };
struct EnemyDiedEvent { EntityId enemy; };
struct ReadyChangedEvent { PlayerId player; bool ready; };
struct PhaseChangedEvent { BattlePhase phase; std::uint32_t round; };
struct ChoiceRequestedEvent { ChoiceView choice; };
struct PlayerDiedEvent { PlayerId player; };
struct PlayerRevivedEvent { PlayerId player; std::int32_t hp, maxHp; };
struct BattleEndedEvent { BattleOutcome outcome; };

using BattleEventData = std::variant<
    CardPlayedEvent, CardDrawnEvent, CardMovedEvent, PileReshuffledEvent,
    DamageAppliedEvent, StatusChangedEvent, EnemyIntentChangedEvent, EnemyDiedEvent,
    ReadyChangedEvent, PhaseChangedEvent, ChoiceRequestedEvent,
    PlayerDiedEvent, PlayerRevivedEvent, BattleEndedEvent
>;
struct BattleEvent {
    BattleId battle;
    BattleVersion version;
    EventSequence sequence;
    BattleEventData data;
};
struct BattleFrame { BattleSnapshot snapshot; std::vector<BattleEvent> events; };

} // namespace cts::battle
```

`PlayCardCommand` 携带出牌前确定的目标。中途产生的选择通过待选项发布，只有指定玩家可用匹配的请求 ID 回应。`CardPlayedEvent` 发生在出牌已生效、扣费且卡离开手牌时；`CardResolved` 是整条效果链完成后的内部触发点。`CardDrawnEvent` 每实际抽到一张发布一次，`PileReshuffledEvent` 在牌堆重新洗混后发布。`BattleEndedEvent` 在终局结算完成后发布。

C 用快照查看双方手牌、HP、护盾、能量、Ready、敌人意图和待完成选择。抽牌顺序和随机数状态保存在房主核心。`PresentationQueue` 用事件记录的当时数据播放动画、显示日志。快照为切换场景、跳过动画和恢复当前展示提供基准。

## 4. A–D 房主入口与回执

```cpp
namespace cts::battle {

struct CommandEnvelope {
    BattleViewStamp observed;
    PlayerId claimedPlayer;
    CommandId id;
    ClientSequence clientSequence;
    BattleCommand command;
};
struct CommandKey { BattleId battle; PlayerId player; CommandId id; };

enum class CommandState { Rejected, WaitingForInput, Resolved, Interrupted };
enum class CommandError {
    None, WrongBattle, WrongPlayer, WrongRound, FutureVersion,
    SequenceGap, StaleSequence, CommandIdConflict, WrongPhase,
    PlayerDead, AlreadyReady, NotReady, CardNotInHand, InsufficientEnergy,
    InvalidTarget, WaitingForChoice, InvalidChoice, BattleClosed
};
struct CommandResult {
    CommandKey key;
    CommandState state;
    CommandError error;
    std::optional<HostOrder> order;
    ClientSequence nextExpectedSequence;
    BattleVersion version;
    std::optional<ChoiceRequestId> pendingChoice;
};

enum class BattleStopReason { RoomAborted, InternalFault };
struct PlayerBattleResolution {
    PlayerId player;
    std::int32_t hp;
    std::int32_t maxHp;
    std::optional<std::vector<DeckEntry>> restoredDeck;
};
struct BattleResolution {
    BattleId battle;
    BattleOutcome outcome;
    std::vector<PlayerBattleResolution> players;
};
struct BattleUpdate {
    std::vector<CommandResult> results;
    std::optional<BattleFrame> frame;
    std::optional<BattleStopReason> stopped;
    std::optional<BattleResolution> resolution;
};

struct RunPlayerState {
    PlayerId player;
    CharacterDefinitionId character;
    std::int32_t hp;
    std::int32_t maxHp;
    std::vector<DeckEntry> permanentDeck;
    std::vector<RelicDefinitionId> relics;
};
using PlayerSetup = RunPlayerState;
struct BattleSetup {
    BattleId battle;
    std::uint64_t seed;
    std::vector<PlayerSetup> players;
    std::vector<EnemyDefinitionId> encounter;
};
enum class SetupError {
    AlreadyActive, InvalidParticipants, InvalidEncounter, InvalidStats, InvalidContent
};
struct BattleStartResult {
    std::optional<SetupError> error;
    BattleUpdate update;
};

class BattleSystem {
public:
    explicit BattleSystem(const ContentRegistry& content);
    BattleStartResult start(const BattleSetup& setup);
    BattleUpdate submit(PlayerId authenticatedPlayer, const CommandEnvelope& envelope);
    BattleSnapshot snapshot() const;
    BattleUpdate abort(BattleId battle, BattleStopReason reason);
};

class IBattleClient {
public:
    virtual ~IBattleClient() = default;
    virtual CommandId submit(BattleViewStamp observed, BattleCommand command) = 0;
    virtual std::optional<BattleSnapshot> latestSnapshot() const = 0;
    virtual std::vector<BattleUpdate> pollUpdates() = 0;
};

} // namespace cts::battle
```

| 入口或字段 | 调用与返回约定 |
|---|---|
| `BattleSystem::start` | 房主应用传入入场数据。`players` 按席位排列，参战人数为 1 或 2。`encounter` 是按站位排列的非空敌人列表。成功返回初始更新，配置错误或已有活跃战斗时返回 `SetupError`。 |
| `BattleSystem::submit` | D 或本地适配器在房主执行线程调用。`authenticatedPlayer` 来自已绑定的连接或本地席位。调用推进到行为链完成或需要等待；一次更新可同时携带选择回应和原始命令的回执。 |
| `BattleSystem::snapshot`、`abort` | `snapshot` 在成功开场后按值读取最近发布的展示状态。`abort` 只中止匹配的活跃战斗，技术故障和房间中止使用 `stopped` 上报。 |
| `IBattleClient` | C 提交命令时附上所见快照的标记。本地或远程适配器分配命令 ID，`pollUpdates` 取出新回执和状态帧。初始帧到达前 `latestSnapshot` 返回空值。 |
| `CommandResult` | `order` 记录房主受理次序。`nextExpectedSequence` 告知本席位下一条序号，身份未核实时为 0。游戏规则拒绝通过错误枚举返回。 |
| `BattleFrame` | 房主在可发布结算点按版本发布快照和事件。D 将回执路由给发起席位，向双方同步状态帧。 |
| `BattleUpdate::resolution` | 只有正常胜负结算产生，交给房主的冒险状态接口。D 同步回执、状态帧和停止状态，C 从终局快照读取展示结果。 |

每席位的 `ClientSequence` 从 1 开始。房主按 `BattleId + PlayerId + CommandId` 去重，完全相同的重发返回最近一次回执。新请求先通过身份、战斗、去重和连续序号检查，再分配 `HostOrder`；随后发生的游戏规则拒绝也占用本次序号。重复和拒绝不会产生新事件或状态版本。同一轮内的旧版本命令仍按当前权威状态检查。

客户端按 `BattleId + BattleVersion` 应用快照，按 `BattleId + EventSequence` 处理事件。在线客户端展示发生缺口时可取当前完整快照，用其 `lastEvent` 重新建立展示基准。访客断线后恢复房间开始前的存档，再加入具有新 `BattleId` 的战斗。D 维护协议字段编码和兼容规则。

## 5. 冒险状态、房间入口与战斗结果

```cpp
namespace cts::battle {

struct GameState {
    RunId run;
    std::vector<RunPlayerState> players;
    std::vector<AdventureRoomId> completedRooms;
    bool defeated;
};
struct RoomEntry {
    AdventureRoomId room;
    std::uint64_t battleSeed;
    std::vector<EnemyDefinitionId> encounter;
};
struct RoomCheckpoint {
    GameState beforeRoom;
    RoomEntry entry;
};
struct RewardOffer {
    BattleId battle;
    PlayerId player;
    std::vector<DeckEntry> choices;
};
struct RewardChoice {
    BattleId battle;
    PlayerId player;
    std::optional<std::uint32_t> optionIndex;
};

enum class AdventureError {
    None, InvalidRoom, InvalidCheckpoint, BattleAlreadyActive,
    WrongBattle, InvalidResolution, InvalidReward
};
enum class AdventureCommit { Applied, AlreadyApplied, Rejected };
struct AdventureResult {
    AdventureCommit commit;
    AdventureError error;
};
using CheckpointResult = std::variant<RoomCheckpoint, AdventureError>;
using RoomSetupResult = std::variant<BattleSetup, AdventureError>;

class AdventureSystem {
public:
    explicit AdventureSystem(GameState initial);
    GameState snapshot() const;
    CheckpointResult captureRoomEntry(const RoomEntry& entry) const;
    RoomSetupResult beginRoom(const RoomCheckpoint& checkpoint, BattleId battle);
    RoomSetupResult restoreRoom(const RoomCheckpoint& checkpoint, BattleId freshBattle);
    AdventureResult applyBattleResolution(const BattleResolution& result);
    AdventureResult registerRewardOffer(const RewardOffer& offer);
    AdventureResult submitRewardChoice(const RewardChoice& choice);
};

} // namespace cts::battle
```

- **房间入口。** 应用先用 `captureRoomEntry` 获取房间前的冒险状态、选定节点、遭遇和战斗种子，再持久化存档。首次进入用 `beginRoom`，保存退出或断线重开用 `restoreRoom`。恢复时先终止仍活跃的旧战斗，校验同一冒险的入口存档，用新 `BattleId` 生成 `BattleSetup`，再交给 `BattleSystem::start`。
- **写回。** `BattleResolution` 由 A 在终局收尾和复活结束后生成。每个玩家结果保存冒险 HP 和最大 HP，战斗内临时修正到此结束；只有需要恢复牌组时带 `restoredDeck`，牌组按条目顺序保留重复牌和升级形态。经过房主验证的同一结果按 `BattleId` 只应用一次。完全相同的重放返回 `AlreadyApplied`，跨战斗结果或同一 ID 的冲突结果被拒绝。正常失败记录冒险失败，房间中止不产生胜负写回。
- **奖励。** C 组织奖励展示，由房主冒险流程登记候选。A 校验战斗已胜利、玩家归属及候选定义，再按索引处理选择；空索引表示放弃。每个席位只结算一次，同一选择重发返回 `AlreadyApplied`。选中的牌进入永久牌组，由下一次房间设置读取。

## 6. A 内部执行接口

| 组件 | 输入与输出 | 调用与失效处理 |
|---|---|---|
| `GameAction::advance` | `ActionContext` 加可选恢复输入，返回完成、等待选择、等待信号或内部错误 | 所有核心行为继承此基类。行为可登记后续步骤，由执行器依次调度。 |
| `ActionQueue`、`ActionExecutor` | 队列接收行为所有权；执行器运行到完成或阻塞，并接收已验证的选择或外部信号 | FIFO 取行为。执行器保存当前行为及后续步骤，拒绝失效恢复输入；规则故障使本场停止。 |
| `TurnManager` | 当前阶段、参战席位、Ready 和敌人游标，输出允许的状态转移和下一行动者 | 房主在行为链达到结算点后调用。死亡席位视为 Ready；阶段切换时关闭撤销。 |
| `EffectResolver` | `EffectSpec` 与来源、目标上下文，输出待执行的行为 | 按规格分派。内容引用或参数无效时交给核心的内容错误处理。 |
| `DamageResolver` | 伤害来源、目标、类别和数值，输出护盾吸收、实际扣血和死亡结果 | 由伤害行为调用；HP 变为 0 时进入死亡处理，再检查终局。 |
| `DrawSystem` | 玩家、剩余请求、抽牌类别及战斗状态，输出实抽、溢出、洗牌后继续或结束 | 由抽牌与洗牌行为调用。满手时只有玩家行动阶段的定量额外抽牌可直接移牌到弃牌堆，且不洗牌；仅实际抽入手牌时生成抽牌事件。 |
| `StatusSystem` | 实体、状态应用或触发时机，输出更新和派生效果 | 在约定时点结算与衰减；死亡玩家退出此链路。 |
| `BattleEventDispatcher` | 已生效的值事件，输出带顺序的发布批次 | 由核心在稳定结算点收集、编号并发布；内容规则通过内部触发接口参与结算。 |
