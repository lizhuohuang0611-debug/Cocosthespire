# CocosTheSpire 行为系统

本文定义 `GameAction`、`ActionQueue` 和 `ActionExecutor` 的内部契约。战斗核心采用 C++17，所有权威状态修改在房主的同一执行线程上完成。单机把本地请求交给同一入口。 [核心架构设计](core-design.md) · [核心 API](core-api.md) · [战斗流程](battle-flow.md)

## 1. 公开资料与设计取舍

STS2 的早期设计提出由房主统一确定入队顺序，并讨论了共享和本地队列、等待列表及用令牌续接中途选择等候选方案。方案还指出，提前结束一条等待选择的出牌行为，会使出牌后触发早于卡牌实际结算完成。作者把这些资料作为开发过程公开，其中的候选方案仍属于当时的设计。 [STS2 联机架构草案：队列顺序](https://straypixels.net/assets/sts2-multiplayer-timeline/design-doc.pdf#page=2) · [STS2 联机架构草案：中途输入](https://straypixels.net/assets/sts2-multiplayer-timeline/design-doc.pdf#page=4) · [开发回顾](https://straypixels.net/sts2-multiplayer-timeline/)

发布后的作者文章说明了 `ActionQueueSynchronizer` 对战斗行为排序的职责，并描述了各端按相同顺序执行的确定性同步。本文的执行器生命周期、FIFO 调度细节和恢复协议属于 CocosTheSpire 的独立设计。房主执行内部行为，客户端接收状态帧和事件。 [联机基础架构](https://straypixels.net/sts2-multiplayer-architecture/) · [确定性同步](https://straypixels.net/sts2-multiplayer-determinism/)

## 2. 命令、行为和事件的交接

| 层 | 类型 | 产生者与责任 |
|---|---|---|
| 外部请求 | `BattleCommand` | C 表达玩家意图，D 传输。房主验证身份、顺序、阶段和规则，合法请求才进入核心。 |
| 内部执行 | `GameAction` | A 根据命令、效果规格或回合推进创建并持有，例如 `PlayCardAction`、`DamageAction`、`DrawCardsAction`、`ReshuffleAction`、`ApplyStatusAction`、`EndTurnAction`、`CancelEndTurnAction`、`EndPlayerTurnAction`、`EnemyAction` 和 `RevivePlayerAction`。 |
| 已发生的事实 | `BattleEvent` | A 记录已经生效的变化，例如 `CardPlayedEvent`、`DamageAppliedEvent`、`PlayerDiedEvent`、`PlayerRevivedEvent` 和 `BattleEndedEvent`。C 播放，D 同步。 |

`BattleSystem` 管理命令去重、房主受理顺序、权威状态及版本发布。`EffectResolver` 把 B 的 `EffectSpec` 转成内部行为。`TurnManager` 负责回合阶段和 Ready 的规则，`ActionExecutor` 负责行为及续执行步骤的生命周期。一条玩家命令可以产生多个行为和事件；轮初、敌方行动及胜利结算也可以由房主直接安排内部行为。

## 3. FIFO、后续行为与阶段推进

1. **普通命令按房主入口顺序处理。** 正常情况下，房主完成当前命令行为链，才按当时状态检查下一条普通命令。房主本地和远程请求使用同一个受理入口。
2. **FIFO 只保存可执行行为。** `ActionQueue` 在队尾加入已具备前置条件的行为，从队头取出。执行器至多持有一个当前行为。
3. **有依赖的后续步骤按声明顺序展开。** 当前行为可以登记一组后续步骤。执行器暂存尚未满足条件的步骤，等当前子行为及其派生结算结束后，再把下一步放入队尾。这样既保留 FIFO，也保留「当前效果及其派生先完成，再处理下一效果」的语义。
4. **行为完成与整条链完成分别判定。** 例如 `PlayCardAction` 完成扣能量与移牌后，烧血代价、卡牌普通效果、最终移牌和 `CardResolved` 仍属于同一条命令链，`hpCost` 先于普通效果。抽牌遇到空堆时，以 `ReshuffleAction` 洗牌，再推进剩余请求。队友的普通命令在整条链完成后才受理。
5. **终局与回合门槛。** 可能导致终局的状态变化完成后立即判断结果。烧血导致施放者死亡时终止该牌剩余效果；参战玩家全灭立即判负。战斗仍继续时，在当前链结束后检查存活玩家是否均已 Ready，再由 `TurnManager` 提交阶段切换。

`EndTurnAction` 和 `CancelEndTurnAction` 只改变本人 Ready。死亡玩家自动满足 Ready 条件。阶段切换后执行统一的结束结算，每次安排席位的结束行为前重新检查存活，然后按固定站位逐个安排 `EnemyAction`。终局锁定后取消普通后续链。尚在 `Resolving` 的有效牌按原规则完成一次纯移牌，并跳过普通出牌后触发。若有胜利复活，处理完毕后再发布终局快照和冒险结算结果。

## 4. C++17 内部声明

下列声明使用 `core-api.md` 中的公共值类型，并放在相同命名空间。挂起行为保存步骤、标识与值数据；跨暂停的牌和实体按 ID 重新查找。

```cpp
#include <deque>
#include <memory>

namespace cts::battle {

enum class ActionId : std::uint64_t {};
enum class HostSignalKind : std::uint32_t {};

using ChoiceValue = std::variant<EntityId, CardInstanceId>;

struct ValidatedChoice {
    ChoiceRequestId request;
    std::vector<ChoiceValue> values;
};

struct HostSignalToken {
    BattleId battle;
    ActionId action;
    HostSignalKind kind;
    std::uint64_t correlation;
};

struct ValidatedHostSignal { HostSignalToken token; };

using ResumeInput = std::variant<
    std::monostate, ValidatedChoice, ValidatedHostSignal
>;

struct StepCompleted {};
struct WaitForChoice {
    PlayerId owner;
    TargetRule rule;
    std::vector<ChoiceValue> options;
};
struct WaitForSignal { HostSignalToken token; };
enum class ActionFaultCode { StateInvariant, InvalidEffect, InvalidContinuation, StepLimit };
struct ActionFault { ActionFaultCode code; };
using StepResult = std::variant<
    StepCompleted, WaitForChoice, WaitForSignal, ActionFault
>;

class ActionContext;

class GameAction {
public:
    virtual ~GameAction() = default;
    virtual StepResult advance(ActionContext& context,
                               const ResumeInput& input) = 0;
};

struct BattleState;
class BattleEventDispatcher;

class ActionContext {
public:
    BattleState& state();
    BattleEventDispatcher& events();
    HostSignalToken makeSignalToken(HostSignalKind kind, std::uint64_t correlation) const;
    void scheduleFollowUp(std::unique_ptr<GameAction> action);
};

class ActionQueue {
public:
    void pushBack(std::unique_ptr<GameAction> action);
    std::unique_ptr<GameAction> popFront();
    bool empty() const;

private:
    std::deque<std::unique_ptr<GameAction>> ready_;
};

enum class ExecutorState { Idle, WaitingForChoice, WaitingForSignal, Stopped };

class ActionExecutor {
public:
    void begin(std::unique_ptr<GameAction> root);
    ExecutorState runUntilBlocked();
    ExecutorState resume(const ValidatedChoice& choice);
    ExecutorState resume(const ValidatedHostSignal& signal);
    void stop(BattleStopReason reason);
};

} // namespace cts::battle
```

`begin` 在执行器空闲且接到已受理的行为链时调用。`runUntilBlocked` 推进至空闲、等待或停止。`ActionContext::scheduleFollowUp` 转移后续行为所有权至执行器的当前顺序计划，满足依赖时才进入 FIFO。`popFront` 在空队列时返回空指针。首次 `advance` 使用空恢复输入，合法的恢复输入只交给相符的挂起步骤一次。`ExecutorState` 表示一次推进返回时的执行器状态，图中的 `Running` 表示该次推进内部的行为状态。

## 5. 生命周期、异步输入和展示

```mermaid
stateDiagram-v2
    [*] --> Queued
    Queued --> Running : 从 FIFO 取出
    Running --> Completed : 步骤完成
    Running --> WaitingForChoice : 发布选择请求
    WaitingForChoice --> Running : 匹配的合法选择
    Running --> WaitingForSignal : 登记宿主信号
    WaitingForSignal --> Running : 匹配的可信信号
    Running --> Failed : 内部故障
    Queued --> Cancelled : 行为链取消
    WaitingForChoice --> Cancelled : 房间中止
    WaitingForSignal --> Cancelled : 房间中止
    Completed --> [*]
    Failed --> [*]
    Cancelled --> [*]
```

| 推进类型 | 房主执行方式 |
|---|---|
| 普通行为 | 一次推进执行确定的步骤。执行器继续处理当前链，直到完成、等待或停止。宿主可通过 Cocos2d-x 的应用更新循环派发消息，纯核心测试可直接推进。 |
| 等待玩家选择 | 为每次等待分配新的 `ChoiceRequestId`，绑定本场、当前行为、玩家、选择类型与合法选项。提交等待快照和 `ChoiceRequestedEvent`。双方新的普通命令收到等待反馈；回应通过房主命令入口验证，随后直接交给挂起步骤。 |
| 等待外部信号 | 执行器保留宿主信号扩展，首版常规战斗只启用玩家选择等待。启用具体信号前须定义信号缺失时的失败或取消路径。信号绑定战斗、当前行为、类型与关联 ID。宿主回调将值消息交回房主执行线程校验；普通请求留在入口，停止控制仍可取消等待。 |
| 动画展示 | `PresentationQueue` 属于 C，按已发布事件播放。客户端跳过动画或播放较慢时，房主仍按内部行为推进。 |

玩家回应先通过通常的身份、序号和命令去重检查，再检查当前选择和候选项。相同回应重发只返回已有回执。新命令携带过期请求、归属错误或无效选项时拒绝，当前等待保持。进入等待前按 `ChoiceShortagePolicy` 处理候选不足。默认形成空选择并跳过依赖它的效果，`UseAvailable` 可按可用数调整选项约束。候选为空时直接执行空选择路径，先前效果和独立效果保持有效。

恢复使用显式的 C++17 步骤与值型续执行数据。回调只向入口投递消息，由房主在线程上依次处理，避免在行为执行期间再次进入核心。暂停期间保留行为对象、步骤状态及所需标识，恢复时从相应步骤继续。访客掉线时房主中止旧战斗，释放挂起行为、后续步骤和等待令牌，从房间开始前的存档重开。

## 6. 事件提交与失败处理

- **发布点。** 当前链完成、有效等待建立或终局结算完成时，核心将已生效的事件按执行顺序与展示快照一起发布。公开状态变化递增 `BattleVersion`，事件使用独立递增的 `EventSequence`。拒绝和重复回执沿用已发布版本。
- **规则拒绝与预期失效。** 非法命令在执行前以 `CommandResult` 拒绝。行为执行中遇到目标退场等情况，由对应规则决定跳过、重选或结束该行为链。已经正常结算的效果按其顺序保留。
- **内部故障。** 状态不变量失效、内容生成不可执行的行为或链内触发循环时，停止本场，以 `InternalFault` 上报。执行器应有可测试的每链推进步数上限，覆盖挂起再恢复前后的累计步数。停止后丢弃尚未发布的事件，保留最近一次已发布快照用于诊断；本场以中止收尾。
- **检查用例。** 验证同一效果的子行为完成后才展开下一效果，抽牌洗牌后只继续剩余数量，选择回应最多恢复一次且候选为空时继续推进。扩展信号开启后还要测试错配和缺失路径。终局清空普通后续行为，待移牌只收尾一次。用不同动画播放节奏重放同一组公开事件，比对房主的终局状态和事件顺序。
