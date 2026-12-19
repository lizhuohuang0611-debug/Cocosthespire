# P4 开发日志：状态、伤害修正与基础触发系统

## 0. 交付结论与验收范围

本次实现 P4.1—P4.7 的最小同步状态/触发系统，以及相应的 P4.9 测试。P4.8 中角色和遗物可以通过可信 `HookSpec` 登记基础效果，但正式 `ContentRegistry` 装配、`IContentRule` 自定义效果、`IEnemyPolicy`/`EnemyPlan`、意图发布仍未接入。不能将本次交付称为完整 P4，也不能认为 P5 公共接口已经实现。

依据项目 `core-api.md` 的共享 ID、内容规格和钩子顺序约定，`battle-flow.md` 的轮初、统一结束与敌人行动起点规则，`action-system.md` 的依赖计划、终局取消规则，以及 `action-flow.md` 的 `CardResolved` 时机。原文明确中毒绕过格挡、存活后减一；没有规定力量、虚弱、易伤的具体数学公式和持续时机。因此本次给出明确的项目原型规则，需在合并前同 B 核对，不声称这些数值是原设计文档逐字要求。

本次尝试读取原 GitHub 仓库及可见的同名仓库，未取得 `feature/a-core` 的实际源码；历史 P3 修正版与参考 ZIP 虽在文件目录中出现，但无法取得其原始字节。已知原 P3 接入脚本曾因 EffectResolver 换行格式中止，修正版已交付，但未有真实 P3 全量回归通过的记录。因此本次基于此前明确的接口、P3 行为结构和架构契约实现；实际在 Linux 使用重建的 P0—P3 参考夹具运行 30 项 P4 检查，全部通过。夹具中执行器、伤害、抽牌及出牌均为替身，旧 P3 测试为占位；**不是 Windows 工程实际回归结果**。正式包绝不包含覆盖旧系统的替身。应先确认本地 P3 已接入，再运行本包的一键接入和真实测试。

## 1. 为什么 P3 后需要状态和触发？

P0 建立行为队列与状态；P1 解决出牌；P2 解决牌组循环；P3 解决回合循环。之前所有效果几乎都是立即修改一个字段，例如攻击扣血、防御加格挡、抽牌移 ID。但状态不是这样的：施加 5 层毒时，通常不会立刻扣 5 HP。要记住这 5 层，在指定时机读取、生成伤害行为、再次更新层数。这要求状态作为数据长期存在于实体上，并且行为的顺序不能仅由 UI 或一个循环随意决定。

例如玩家先给敌人施加易伤，再打 10 点攻击。EffectResolver 可能在整张牌扣费前创建两个行为，但只有第一个状态行为实际执行后，第二个攻击才能读取新的易伤。如果在解析时就把伤害计算为 10，后面更新易伤也无效。P4 因此需要区分静态规格、实时状态、规则计算、行为执行和触发时机。

## 2. 阶段任务表

| 子阶段 | 本次内容 | 状态 |
|---|---|---|
| P4.1 | StatusEffect、基础 StatusTypeId 常量、每实体 statuses | 已实现原型 |
| P4.2 | StatusSystem 查询、叠加、衰减、校验 | 已实现 |
| P4.3 | ApplyStatusAction、EffectResolver 状态分派 | 已实现 Actor / 单一 CommandTargets |
| P4.4 | StatusDamageAction，力量/虚弱/易伤修正 | 已实现现有卡牌与固定敌人普通攻击入口 |
| P4.5 | PoisonTickAction、毒伤后衰减、毒死跳过 | 已接入玩家轮初与敌人行动起点 |
| P4.6 | RegisteredHook、HookSystem、优先级稳定排序 | 已实现基础 Actor 钩子 |
| P4.7 | BattleStarted / TurnStarting / CardResolved / TurnEnding | 已接入同步入口；CardResolved 暂为第二根链 |
| P4.8 | 正式遗物、角色与敌人策略 | 已提供基础钩子装配；正式内容注册、AI、复杂内容待完成 |
| P4.9 | 状态、时序、死亡及触发回归 | 新增 30 项参考检查；真实仓库验收待做 |

## 3. 文件职责与修改边界

```text
Classes/
├── Core/Contracts/StatusIds.h           新增：共享状态 ID
├── Model/
│   ├── StatusEffect.h                    新增：状态记录
│   ├── PlayerState.h                     自动修改：追加 statuses
│   └── EnemyState.h                      自动修改：追加 statuses
├── Battle/Actions/
│   ├── StatusActions.h                   新增：四类状态行为
│   └── StatusActions.cpp                 新增：行为实现
├── Battle/Systems/
│   ├── StatusSystem.h/.cpp               新增：状态规则
│   ├── HookSystem.h/.cpp                 新增：基础钩子校验/排序/行为
│   ├── EffectResolver.cpp                自动修改：施加状态和攻击修正
│   └── TurnManager.h/.cpp                自动修改：可信钩子与回合时机
└── Core/CMakeLists.txt                   自动注册

tests/core/
├── StatusTests.cpp                       新增：20 项规则与钩子检查
├── StatusTurnTests.cpp                   新增：10 项时序及出牌检查
├── TestMain.cpp                          自动修改：两组新增检查独立执行
└── CMakeLists.txt                        自动注册
```

本包新增 8 个正式模型/规则/行为文件、2 个测试源文件、日志及 PR 文案。已有共享文件的所有修改逻辑位于 `apply_p4.py` 和 `integration/*.inc`；`.inc` 是接入工具的完整 C++ 片段，不是新增编译单元，不需提交到仓库。真实旧文件在本地生成，保留他人新增内容。没有要求逐个改 CMake 或手工粘贴代码，也没有重写 DamageAction、DamageResolver、ActionExecutor、Cocos 或网络。文件头、类型和函数使用中文结构化注释及 Google C++ Style 的基本结构、C++17 与英文标识符。

## 4. P4.1：状态为什么保存在实体里？

`BattleState` 持有 `PlayerState` 与 `EnemyState`；两个类型分别新增 `std::vector<StatusEffect> statuses`。一名玩家的力量、中毒与另一名玩家无关，敌人的易伤也只属于该敌人。不能用一个全局毒层变量表示全场状态，也不能在每张牌对象内部保存敌人的毒层。

```cpp
struct StatusEffect {
  StatusTypeId type{};
  std::int32_t stacks = 0;
  std::optional<std::uint32_t> remainingTurns;
  std::optional<EntityId> source;
};
```

`type` 表示是什么状态，`stacks` 表示当前强度，`remainingTurns` 用于虚弱、易伤的剩余回合；力量和中毒在本原型中为空。`source` 保存最近一次施加者，叠加的中毒伤害目前不分摊给各个历史来源。死亡者退出状态结算；死亡实体上的记录可留在内部供诊断，P5 生成快照或复活时应明确清理，不能让它们影响新一场战斗。

公共 `Core/Contracts/StatusIds.h` 提供 kPoisonStatus=1、kStrengthStatus=2、kWeakStatus=3、kVulnerableStatus=4。B 可以只依赖公共状态 ID 与现有 `ApplyStatusSpec`，无需引用 PlayerState 或 StatusSystem。这里的编号为本次提出的分配，并非已核对的 B 卡库编号；正式合并前需要 A、B 统一。若 B 已有不同分配，应修改统一常量而不是在不同卡牌中硬编码数字。

## 5. P4.2：StatusSystem 是规则层而非调度器

| 方法 | 职责 |
|---|---|
| IsSupported | 判断状态 ID 是否受支持 |
| IsAlive | 根据 EntityId 查找唯一实体，区分死亡和不存在 |
| Stacks | 查询实时层数；0 代表无此状态或死亡；nullopt 代表未知/损坏 |
| Apply | 创建或叠加一项状态，先检查不变量与溢出 |
| Decay | 减一层，降为零时删除记录 |
| AttackAmount | 读取攻击者与目标的状态，计算普通攻击修正值 |

状态列表不保留零层记录，且同一类型在同一实体至多出现一次。零层应用合法空操作，负层及未知状态属于当前不支持的效果；增量超过 int32 上限时不改变原有值并上报故障。持续型状态的 remainingTurns 与 stacks 同步，不允许两个相互矛盾的计数器。

`Find(State& state, EntityId target)` 是一个泛型函数，使用 `decltype((state.players.front().statuses))` 与 `std::remove_reference_t` 自动推导 const/non-const vector 类型。这里 front 位于 decltype 的未求值表达式中，不会实际读取空 vector。正常查找遍历 players/enemies，重复 ID 返回空。指针只在当前函数内有效，行为成员仍保存稳定 ID。对于课程项目少量实体和四种状态，线性查询足够，不需要先引入哈希表与复杂索引。

## 6. P4.3：卡牌状态效果如何由 B 声明

B 已有公共 `ApplyStatusSpec{StatusTypeId, stacks}`，本次只是实现此前未完成的分派。

```cpp
card.base.playTargets = {TargetDomain::LivingEnemies, 1, 1};
card.base.effects = {
    PrimitiveEffectSpec{TargetBinding::CommandTargets,
                        ApplyStatusSpec{kPoisonStatus, 5}}};
```

解析器在扣费前验证状态类型、层数和绑定；Actor 表示给施放者自己，CommandTargets 当前要求恰好一个目标。未实现 AllLivingPlayers、AllLivingEnemies、IntentTargets、ChoiceTargets 等其他状态绑定，不应在正式卡牌中使用直到接入。成功解析只产生 `ApplyStatusAction(source,target,type,stacks)`，不会提前改变状态。

`ApplyStatusAction::advance` 通过 `StatusSystem::Apply` 改变原实体；如果目标此时死亡正常跳过；如果内部 ID 损坏、状态重复或溢出，则返回 `ActionFault`。这是规则拒绝与行为执行故障的区分：合法卡牌使用前可预检静态参数，实时溢出只能在实际结算时发现。

## 7. P4.4：普通攻击为什么需要额外的 StatusDamageAction？

本次不改旧 `DamageResolver` 与 `DamageAction`，新增一个包装行为，负责在真正执行之前计算状态修正，然后登记既有 `DamageAction`。

```text
EffectResolver（扣费前）
    ├─ ApplyStatusAction(E, Vulnerable, 1)
    └─ StatusDamageAction(A, E, 10)
          ├─ StatusSystem::AttackAmount（读取实际状态）
          └─ DamageAction(A, E, 15)
                 └─ DamageResolver → 格挡、HP、死亡、终局
```

状态修正的原型规则：

| 状态 | 规则 | 衰减时机 |
|---|---|---|
| Poison | 行动起点按当前层数扣 HP，绕过格挡 | 伤害后若存活减 1 |
| Strength | 每次普通攻击加当前层数 | 不自然衰减 |
| Weak | 普通攻击乘 3/4；多个持续层不是重复乘系数 | 自身回合结束减 1 |
| Vulnerable | 受到普通攻击乘 3/2；多个持续层不是重复乘系数 | 自身回合结束减 1 |

伤害先加力量，再乘虚弱与易伤，最后统一向下取整。使用 int64 中间整数，避免浮点差异及有符号溢出，最终必须能表示为 int32。例：基础 10、力量 2、同时虚弱与目标易伤，(10+2)×3/4×3/2=13.5，得到 13；敌人 4 格挡吸收 4，HP 减 9。两种持续型状态的具体规则为本次实现选择，需要与 B 确认；未引入原版的额外持续时长修正或负力量。

仅把已有 EffectResolver 的 DealDamageSpec 和 P3 敌人固定攻击改为 StatusDamageAction；PayHpSpec 与 PoisonTickAction 仍直接构造原 DamageAction，不吃力量/虚弱/易伤，也不改变原伤害类别处理。未来 B 的敌人计划和任何普通攻击都必须经此入口或统一下沉至 DamageResolver，否则直接构造旧 DamageAction(Attack) 会绕过状态修正。这是为保持旧核心兼容所作的过渡选择，并非最终理想的全局强制入口。

StatusDamageAction 会检查唯一来源和目标、存活及非负伤害，正常死亡时跳过而不是把整个链故障。原 `DamageAction` 仍是唯一实际扣血者。P4 不新增直接 `hp -= damage` 的路径。

## 8. P4.5：中毒必须在行动起点完整结算

状态施加和状态触发不是一回事。ApplyStatusAction 只是把 5 层毒写入对象。PoisonTickAction 在轮初或敌人实际行动时读取层数，然后登记两个子行为：

```cpp
context.scheduleFollowUp(std::make_unique<DamageAction>(
    std::nullopt, target_, *stacks, DamageKind::Poison));
context.scheduleFollowUp(std::make_unique<DecayPoisonAction>(target_));
```

用 nullopt 来源表示聚合中毒伤害，不会把多个来源的毒错误归给最近施加者。DamageKind::Poison 由旧伤害规则实现绕过格挡。毒伤完成后再衰减，目标若死亡则不衰减、不执行后续行动；如果最后一个敌人死亡则进入 VictorySettlement，所有普通后续行为由旧执行器取消。非终局的玩家毒死或敌人毒死必须只跳过该实体，而不是取消全场根链。此点依赖 P1 对 StepCancelChain 的既有约定，实际仓库测试必须验证。

例：敌人 12 HP、20 格挡、5 层毒（直接毒伤测试，不含行动起点格挡清除）：第一次毒伤后 HP=7、格挡20、毒4；第二次 HP=3、毒3；第三次 HP=0，不再行动。真实回合起点还会先按规则清除普通格挡。中毒与格挡清除的责任不同，单独毒伤测试可以证明伤害类别真的绕过格挡，而不是因为格挡本来就归零。

P3 的 StartPlayerTurnAction 和 EnemyAction 都原先在一个 advance 中准备和登记后续动作。如果简单在原函数前半段插入 `scheduleFollowUp(PoisonTickAction)`，接下来的代码会在毒伤实际执行前就恢复能量或绑定攻击。因此必须拆开原行为：

```text
StartPlayerTurnAction(A)
├─ 清普通格挡（本步）
├─ PoisonTickAction(A)
│  ├─ DamageAction(Poison)
│  └─ DecayPoisonAction(A)
└─ FinishStartPlayerTurnAction(A)  ← 重新检查存活
   ├─ 恢复基础能量（本步）
   ├─ HookDispatchAction(TurnStarting)
   └─ DrawCardsAction(A)
```

敌人同理：EnemyAction 清格挡 → PoisonTickAction → PerformEnemyAttackAction 检查存活、选择目标、登记 StatusDamageAction → DecayTimedStatusesAction。整个敌人的子树结束后才继续原 P3 的敌人游标。没有改变固定敌人攻击策略，仅增加真实状态与时机。

## 9. P4.6：HookPoint 不是每帧监听，而是核心明确发出的时机

原公共契约已有 HookPoint 和 HookSpec。一个遗物声明「回合开始抽一张」不是在 Update 中判断当前 round 是否变化，而是由核心在轮初准备的准确位置调用 HookDispatchAction。触发是确定性的内部行为计划，不依赖 Cocos 更新频率。

`RegisteredHook` 绑定 `EntityId owner` 和 `HookSpec hook`；TurnConfig 保存一份可信注册列表。在将来 BattleSystem 开战时，应从 B 的角色定义、遗物列表按稳定顺序构建该列表，不能由客户端传入。当前 P3 内部原型由可信装配者直接填充。

```cpp
config.hooks.push_back({
    actor,
    HookSpec{HookPoint::TurnStarting, 0,
             {PrimitiveEffectSpec{TargetBinding::Actor,
                                  DrawCardsSpec{1}}}}});
```

HookSystem 首先校验拥有者和效果，目前仅允许 Actor 的格挡、抽牌及施加状态。拒绝自伤、任意攻击、选择和自定义效果，因为此前执行器的整根取消会在回合钩子自伤死亡时错误取消其他席位准备；等待输入也未实现。这样不是限制未来内容设计，而是清晰划定已验证的同步子集。P4.8/P5 需扩展局部链取消和等待恢复后，再增加这些效果。

HookDispatchAction 收集本次时机、符合所有者的钩子索引，再 stable_sort：priority 数值越小越先；同值按 state.players 席位顺序；同席位同值保留原注册顺序。每条钩子登记一个 RunHookAction。它在实际轮到时重新确认主人存活，然后用 EffectResolver 生成效果行为。由执行器保证一条钩子的所有子链完成后才执行下一条。排序的输入是可信列表，不是 unordered 容器的遍历顺序。

`Hooks(config)` 使用 shared_ptr 别名构造：`std::shared_ptr<const std::vector<RegisteredHook>>(config, &config->hooks)`。共享的所有权仍然是整个 TurnConfig，对外指向其中的 hooks 成员；因此行为不需要复制整份配置，也不会指向早已销毁的局部 vector。这和 P3 共享不可变配置的思想一致。

## 10. P4.7：四个触发时机与回合链

| HookPoint | 本次实际接入位置 | 注意 |
|---|---|---|
| BattleStarted | 首轮 PrepareRoundAction 前 | 已建堆、已初始洗牌；全局按优先级和席位排序 |
| TurnStarting | 各存活玩家毒伤后、能量恢复后、常规抽牌前 | 先把本席位所有触发结算完 |
| CardResolved | P1 返回 Resolved（已移牌）后、Ready 门槛前 | 当前为同一同步请求的第二条根链；未实现共同等待与步数预算 |
| TurnEnding | 提交 EndTurnSettlement 后、该席位弃牌前 | Ready/Cancel 不触发；触发抽到的牌也参与清理 |

CardResolved 的第二根链是本次原型的明确边界。P1 的 `TryPlay` 自己 begin/run 到稳定点；没有实际源码，无法安全修改其 FinishPlayCardAction 在同一根计划末尾登记钩子。因此 P4 在 TurnManager::TryPlay 的已结算路径触发，仍保持同步请求内顺序，不接收其他玩家命令，并先完成钩子再 AdvanceIfReady。失败、ActorDied、VictoryLocked 或 Defeat 不触发普通 CardResolved。未来需移入 P1 根链并统一步数预算、选择挂起、事件发布。绕开 TurnManager 直接调用 PlayCardSystem 当前不会触发 CardResolved。

示例：A 打出防御，耗能1、加格挡1、卡牌从 Resolving 进入 Discard；CardResolved 钩子抽1，此时如果抽牌堆为空，可以合法洗回刚使用的牌。这与 P2 的卡牌自身效果内抽牌不同：卡牌自身效果执行时仍位于 Resolving，不能抽回自己；CardResolved 时卡已经结算完，属于合法来源。新增集成测试专门检查这两种时机的区别。

## 11. 完整执行推演：先毒死敌人，队友仍继续

两人 A、B，A 有 40 HP，两个敌人 E1、E2 攻击 5、7；E1 HP2、中毒3。A 按结束、B 按结束：

| 稳定步骤 | A HP | E1 HP | E2 HP | 行为结果 |
|---|---:|---:|---:|---|
| A Ready | 40 | 2 | 40 | 不运行任何 TurnEnding |
| B Ready | 40 | 2 | 40 | 提交 EndTurnSettlement |
| A/B 结束触发与清理 | 40 | 2 | 40 | 再进入 EnemyAction |
| E1 行动起点毒伤3 | 40 | 0 | 40 | E1 不再攻击，仍有 E2 |
| E2 行动起点、选择 A、攻击7 | 33 | 0 | 40 | E2 正常攻击 |
| 下一轮准备 | 33 | 0 | 40 | A/B 恢复能量、触发、抽牌 |

若 E2 也因中毒死亡，则在 E2 毒伤后胜利锁定，不会开放新的 PlayerAction。若轮初 A 毒死但 B 存活，则 A 不能恢复能量或触发轮初抽牌，B 的轮初步骤继续；若 B 也死，则直接 Defeat。旧 P3 `Run` 曾只检查 Stopped；本次接入额外要求同步根链返回 Idle，且 Advanced 必须真正开放 PlayerAction 或进入终局，防止毒伤错误地取消了根链时被误报为成功。

## 12. 测试、结果和限制

`verification/p4-reference-test.txt` 是本次实际输出。GCC/CMake 版本见日志，C++17、`-Wall -Wextra -Wpedantic -Werror`、UndefinedBehaviorSanitizer，CTest 1/1 通过。运行了 20 项规则/钩子检查与 10 项回合/出牌检查，合计 30 项。

| 检查组 | 核心场景 |
|---|---|
| 状态记录 | 新增、叠加、队友隔离、零层、负数、未知状态、死亡目标、溢出 |
| 中毒 | 绕过格挡、存活衰减、归零删除、无毒空操作 |
| 普通攻击 | 力量/虚弱/易伤共同修正、格挡仍由旧伤害规则计算、持续衰减 |
| 解析 | 先易伤后攻击读取新状态、未知类型及缺失目标拒绝 |
| 钩子 | 低 priority 先、同值登记顺序、同值全局席位顺序、不支持自伤拒绝 |
| 首轮 | 开战钩子、轮初钩子、独立能量及抽牌 |
| 回合末 | Ready 不触发，结束钩子抽牌先于普通弃牌，虚弱衰减 |
| 敌人与死亡 | 敌人毒死跳过、最后敌人毒死锁胜、玩家毒死后队友继续、双人全灭 |
| 出牌 | CardResolved 能抽回已移牌、能量不足不触发 |

参考测试使用本包真实新文件和实际运行的自动接入脚本；旧 P0—P3 依赖和 P3 基线根据此前接口重建，原始 P3 测试函数为占位。不能把此结果称为原 P0—P3 的回归、MSVC 通过或正式 UI/网络联调。参考工程单独提供供复现，不得覆盖实际仓库。真实旧测试若把 `ApplyStatusSpec` 或 `DamageAction` 具体动态类型作为「未支持效果」或实现细节断言，可能需要依据原测试目的调整；本次没有读取真实测试正文，不自动删除或猜测改写旧检查。如果 P3 本地 150 项全部通过并全部保留，本次新增 30 项后预期 180 项，数量以本地日志为准。

## 13. 本地接入：一条命令

先保存之前的代码、确认 P3 已经实际接入和完成回归，依团队规范同步 develop。解压 `CocosTheSpire-P4-status-hooks.zip` 到仓库之外，在解压目录执行：

```powershell
python apply_p4.py --repo "E:\work\Cocosthespire" --test
```

若 Python 命令是 `py -3` 则用 `py -3 apply_p4.py ...`。`--test` 会自动调用现有 Core 构建目录的编译和 CTest；不加 --test 仅接入；--dry-run 仅检查；--build-dir 可以指定不同路径。运行前无需手动改任何文件。脚本先计算所有完整新文本和检查锚点，发现冲突即不写入；成功则备份受影响旧文件，并保留 UTF-8 BOM/CRLF。重复执行不重复写入，写文件异常会恢复已写入文件，构建/测试失败保留改动供诊断。不自动提交或推送，不替换 Cocos 或网络。它要求实际代码仍具有前阶段约定的接口与结构；实际结构不匹配仍可能中止，而不是覆盖用户成果。

若 P3 尚未完成，先用已有 P3 修正版验收；不要强行在 P2 直接应用 P4。若脚本提示结构不匹配，可在真实仓库保存当前成果后执行 `git archive --format=zip --output="$env:TEMP\CocosTheSpire-core-baseline.zip" HEAD Classes/Common Classes/Core Classes/Model Classes/Battle tests/core`，上传该 ZIP 以便针对实际版本生成完整覆盖文件。无需传引擎、build 或凭证。

Core 测试通过后按协作规范验证完整游戏：

```powershell
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
```

检查本次修改、仅暂存相关路径：

```powershell
git status -sb
git diff --stat
git add Classes/Core/Contracts/StatusIds.h Classes/Core/CMakeLists.txt
git add Classes/Model/StatusEffect.h Classes/Model/PlayerState.h Classes/Model/EnemyState.h
git add Classes/Battle/Actions/StatusActions.h Classes/Battle/Actions/StatusActions.cpp
git add Classes/Battle/Systems/StatusSystem.h Classes/Battle/Systems/StatusSystem.cpp Classes/Battle/Systems/HookSystem.h Classes/Battle/Systems/HookSystem.cpp
git add Classes/Battle/Systems/EffectResolver.cpp Classes/Battle/Systems/TurnManager.h Classes/Battle/Systems/TurnManager.cpp
git add tests/core/StatusTests.cpp tests/core/StatusTurnTests.cpp tests/core/TestMain.cpp tests/core/CMakeLists.txt
git add docs/development/core-p4-status-log.md docs/development/core-p4-pr.md
git diff --cached
git commit -m "feat(core): implement status effects and basic battle hooks"
git push
```

P4 状态与基础触发形成可独立审查的里程碑，实际测试通过且 A/B 核对状态 ID 及规则后，建议 PR 到 develop，保留 feature/a-core。PR 完整文案附后。没有自动提交，也没有实际创建 PR。

## 14. 下一步：剩余 P4.8 与 P5

先补全真正内容装配：由 ContentRegistry 读取角色 hooks 与遗物 hooks，转换可信注册列表；正式 `IContentRule` 用只读 EffectReadView 生成规格；`IEnemyPolicy` 根据 EnemyDecisionView 与独立 DecisionRandom 返回 EnemyPlan，房主验证、生成 EnemyIntent、在轮初及有效目标失效时更新，并在毒伤后执行最终计划。现有 EnemyAction/PerformEnemyAttackAction 分层可直接作为接入点，但现在仍是固定攻击，不能声称完整 AI 已就绪。然后补齐局部行为取消、复杂目标、CardResolved 同根链以及公共等待恢复。P5 仍要负责 BattleSystem 初始化、初始建堆、公共事件/快照、命令去重与身份校验、胜利复活、冒险与联机联调。

本阶段没有复制其他游戏实现；状态规则、行为组织和排序为独立 C++17 实现。核心理解：**状态是持续存在的数据，StatusSystem 是规则，Action 表达一次变化，HookPoint 表达变化发生的时机，Executor 保证依赖顺序。** 不要把中毒、力量、遗物全部放进各张卡牌类的 update 循环。

## 接入修正补记

原版把架构文档中已经约定的 HookPoint/HookSpec 误当作 P3 已经实现的代码。实际 P3 接入器只更新 ContentTypes.h 的已有格挡说明，并未补齐这两个类型。用户提供的真实头文件已经包含 ApplyStatusSpec、EffectSpec 和 P3 格挡规格，但在 CardDefinition 后即关闭命名空间。因此 P4 修正版将这两个类型作为 P4 本身的公共契约增量，插入原命名空间末尾。字段及枚举顺序遵循 core-api.md，默认值仅用于安全默认初始化，不改变现有卡牌结构。本修正不补写正式 CharacterDefinition、RelicDefinition 或 ContentRegistry，也不改状态/钩子的运行规则。

本次使用真实上传头文件、P3 修正版包内的实际回合/解析器及测试文件验证安装器，其他基线文件用最小夹具补足；独立 C++17 头文件探针通过，真实 Windows 全量构建仍需本地确认。若再次出现其他结构锚点不匹配，应按上文导出完整 Core 源码基线，而不是继续猜测修改。
