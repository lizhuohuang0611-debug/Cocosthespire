# P1.6—P1.8 开发日志：从卡牌定义到真实出牌

> 当前状态：P1 后半段参考实现完成，GCC/C++17 回归测试通过；实际 Windows 仓库未在本次运行。请先完成本地集成和验收，再将 P1 视为正式完成。本阶段的代码与设计均为本项目独立实现，依据既有团队契约，不复制其他游戏的实现。

## 1. 为什么还需要这一个阶段？

P0.2 已经有了 `BattleState`，P0.3 已经可以创建行为并有序执行，P0.4 已经能够通过 `DamageAction` 扣血。P1.1—P1.5 又加入了卡牌静态定义、具体实例、五个牌区及 `EffectResolver`。但是上一阶段的测试是把效果解析出来，再用一个测试专用的行为把这些伤害动作交给执行器；另一个测试独立验证移牌。这并不等于真正打出一张牌。

玩家希望做的是：我拥有这张牌、现在轮到我、我还剩 3 点能量，点击一张 1 费打击，选择一个敌人。核心应该先确认操作合法，然后真正扣 1 点能量，把牌移出手牌，执行伤害，最后将这张牌送往弃牌堆。队友的牌和能量不应受到影响。只要其中任何一个前置条件不成立，就不应该扣费，也不应该偷偷伤害敌人。

另外，如果某张牌有两个效果，第一个效果已经杀死最后一个敌人，第二个效果就不应继续执行。之前的执行器只知道“完成”或“内部故障”，不能表达“因为正常游戏规则而取消剩余行为”。P1.6 首先补上这个缺口，P1.7 接入出牌，P1.8 用真实行为链验收。

## 2. 本阶段目标与明确的边界

| 阶段 | 工作 | 验收结果 |
|---|---|---|
| P1.6 | `StepCancelChain`、死亡清理、胜负锁定 | 全灭停止普通链；烧血死亡取消本牌，队友仍可操作 |
| P1.7 | `PlayCardSystem`、`PlayCardAction`、普通收尾 | 校验、扣费、Hand→Resolving、效果、Discard/Exhaust |
| P1.8 | `PlayCardTests.cpp` | 用实际 P0 执行器与 P1 模型运行完整出牌及拒绝测试 |

此次能执行单目标普通攻击、作用于施放者的 HP 消耗，以及两者的有序组合。为了测试烧血导致施放者死亡的规则，我们扩展了上一阶段的解析器，使其能处理 `TargetBinding::Actor + PayHpSpec`。出牌目标规则目前支持无目标（0 个）和单个存活敌人（恰好 1 个）；其他目标规则和效果类型返回 `InvalidContent`，不会假装实现。攻击目标选择仍由出牌入口处理，不由解析器处理。空效果列表可作为不产生效果的牌执行。格挡获得、抽牌、洗牌、状态、触发和选择恢复仍待后续扩展。

## 3. 文件结构与职责

新增 7 个 C++ 文件：

```text
Classes/Battle/
├── Actions/
│   ├── PlayCardAction.h
│   └── PlayCardAction.cpp
└── Systems/
    ├── BattleLifecycle.h
    ├── BattleLifecycle.cpp
    ├── PlayCardSystem.h
    └── PlayCardSystem.cpp
tests/core/PlayCardTests.cpp
```

替换/合并 7 个已有 C++ 文件（ZIP 内含完整参考版本）：

```text
Classes/Battle/Actions/ActionTypes.h
Classes/Battle/Actions/ActionExecutor.h
Classes/Battle/Actions/ActionExecutor.cpp
Classes/Battle/Actions/DamageAction.h
Classes/Battle/Actions/DamageAction.cpp
Classes/Battle/Systems/EffectResolver.h
Classes/Battle/Systems/EffectResolver.cpp
```

另外手动更新两个子目录 CMakeLists 与 TestMain。建议同步修正 `ContentTypes.h` 中 `PayHpSpec` 的旧注释（由“后续需要死亡取消规则”改为“P1 支持 Actor 烧血，死亡时取消当前链”）。该公共头文件没有放入替换包，避免覆盖 B 的新内容。根目录 CMakeLists、Cocos2d-x、main.cpp 和网络模块不需要改动。

### 模块调用图

```text
测试 / 未来 BattleSystem（可信内容来源）
    │ player + card 实例 ID + 已查出的 CardDefinition + targets
    ▼
PlayCardSystem::TryPlay
    ├─ 检查阶段、归属、存活、Ready、费用、目标
    ├─ EffectResolver::Resolve（生成行为，但不执行）
    └─ ActionExecutor::begin / runUntilBlocked
         │
         ▼
       PlayCardAction::advance
         ├─ CardPileSystem::Move(Hand, Resolving)
         ├─ player.energy -= cost
         └─ ActionContext::scheduleFollowUp
              ├─ DamageAction / HpCost（按定义顺序）
              │    ├─ DamageResolver（数值修改）
              │    └─ BattleLifecycle（死亡与胜负）
              └─ FinishPlayCardAction（普通收尾）
```

`PlayCardSystem` 是本阶段的内部同步入口，不是 C、D 将来调用的网络公共接口。B 只填写定义。C 将来提交 `PlayCardCommand`，D 只传输身份、实例 ID、目标等值数据，最终 `BattleSystem` 先认证、去重、查可信定义，再调用这条出牌链。**不能让客户端直接提交自定义 CardDefinition 来修改费用或伤害。**

## 4. P1.6：为什么正常取消不能当成异常？

打开 `ActionTypes.h`，原来的 `StepResult` 有 `StepCompleted` 和 `ActionFault`。我们新增一个空结构体 `StepCancelChain`，将其加入 variant（保留旧的两个类型顺序）。三种返回值分别告诉执行器：

| 行为结果 | 含义 | 执行器反应 |
|---|---|---|
| StepCompleted | 当前动作完成，可能还有后续效果 | 继续计划栈 |
| StepCancelChain | 规则要求停止当前链 | 丢弃未执行步骤，正常返回 Idle |
| ActionFault | 内部状态或程序不变量损坏 | 保存故障、清队列，返回 Stopped |

例如 A 烧血致死而 B 仍存活。这不是程序错误。若沿用 `ActionFault`，整个执行器会永久停止，B 也无法再行动；若直接返回 `StepCompleted`，A 已经死亡却仍然会触发攻击。新增正常取消结果正好解决二者的矛盾。这是 P1 的内部扩展，原 `action-system.md` 还应在后续补上该返回值及正常取消说明。

`ActionExecutor::runUntilBlocked()` 在调用 `advance()` 之后先检查故障，再检查 `StepCancelChain`。如果取消，释放 current_、ready queue 与 plans_，还未移入计划栈的局部 follow_ups 会在作用域结束时自动析构；不执行其中任何动作。已经发生的扣费、扣血不会回滚。这就是 `unique_ptr` 的实际价值：执行器不用手动逐个 delete，也没有必要根据不同派生类写不同的释放逻辑。

新增 `canBegin()`：检查是否空闲、未重入、未故障。`state()` 返回构造执行器时绑定的真实状态，`PlayCardSystem` 因此不会出现“我传了战斗 A，但执行器实际操作战斗 B”的错误。`stopForFault()` 是入口在运行外发现内部数据损坏时的停止接口。正常拒绝不是这种情况。这里仍然只有同步执行；未来等待选择需要扩展 StepResult 和保留当前对象的机制。

## 5. BattleLifecycle：谁负责死亡？谁负责胜负？

`DamageResolver` 已经负责计算格挡、实际扣血、新死亡。不要把所有终局逻辑都塞进它。我们保留原来的数值计算接口，由 `DamageAction::advance()` 在结算成功后调用 `BattleLifecycle::AfterDamage`。这样直接测试伤害数值时不会意外触发整个游戏流程，而通过行为执行时会执行完整的生命周期规则。

`AfterDamage` 的步骤：

1. 如果本次没有产生新死亡，返回完成，不重复清理已死亡对象。
2. 如果新死亡目标属于玩家，清空其五个战斗牌区，删除实例表中 owner 对应的所有实例。将该席位 Ready 设为 true（当前实现选择，等价于死亡席位满足推进条件）。不删除 PlayerState 本身，队友和未来复活仍需知道其身份。当前还没有永久牌组或入场基准实现，不涉及它们的删除。
3. 如果全部参战玩家死亡，phase 设为 Defeat，outcome 为 Defeat，取消当前链。
4. 否则，如果敌人全部死亡且至少有一个玩家存活，phase 设为 VictorySettlement，取消普通链。注意 outcome 此时仍为空，因为正式胜利复活与发布尚未完成，不应该声称进入最终 Victory。
5. 如果是 `HpCost` 且来源与目标是同一个新死亡玩家，取消当前链；只要队友存活且敌人仍存活，战斗仍处于 PlayerAction。
6. 其他死亡不取消所有效果。例如一个普通敌人死亡、还有另一名敌人存活，后续合法效果仍应执行。

实现中 `std::none_of` 表示容器中没有任何满足存活条件的元素；`std::any_of` 表示至少一个存活。由于空容器的 none_of 也会返回 true，显式检查参战集合非空，避免未初始化战斗被误判。完整入场合法性校验仍待 `BattleSystem::start`。

删除玩家实例使用 erase-remove：`remove_if` 将需要保留的实例挪到容器前部，并返回新的逻辑末端，`erase` 真正删除末端的无效区间。谓词捕获 player 的引用，只比较 owner，而不依赖牌区中有几个 ID。注意这里只清理战斗实例，不动未来冒险数据。

设计依据为 `battle-flow.md` 的死亡及终局章节、`action-flow.md` 的烧血与胜利锁定时序、`card-pile-rules.md` 的退场清理。这里没有实现复活或事件，因此只是终局锁定，不是最终胜利结算。

## 6. PlayCardSystem：为什么要先校验，再构造行为？

假设玩家能量只有 0，却要求打出 1 费打击。此时应该返回 `InsufficientEnergy`，而不是让 Action 执行到一半再发现错误。`TryPlay` 做的是前置检查和控制流程，`PlayCardAction` 做的是已经受理的实际状态变化。错误请求不会被提交到执行器。

`TryPlay(executor, player_id, card, definition, targets)` 的参数：

- `executor`：持有这一场战斗的执行环境，取得 `executor.state()` 就能拿到同一个 BattleState。
- `player_id`：操作者的 PlayerId，未来由房主认证后的席位提供。
- `card`：具体 CardInstanceId，而不是定义编号。
- `definition`：可信内容提供者找到的静态定义，本阶段由测试提供。定义 ID 必须与实例中记录的一致；当前没有 registry，因此不实现查库过程。
- `targets`：玩家给出的实体 ID 列表。

校验顺序如下：检查执行器是否已经故障或忙碌，战斗是否锁定胜负，是否玩家行动阶段；查找玩家并检查属性基本约束、存活和 Ready；查实例、归属与手牌位置；核对定义和升级形态；检查费用与目标；完整解析所有效果。只有这些步骤通过才构造根行为。用户正常输入错误返回明确结果，执行器仍可接受下一次合法出牌。负数费用、未知或未实现规格等内容错误返回 InvalidContent；它们不会被当成正常卡牌执行。重复实例或损坏的核心状态属于 InternalFault；普通移牌不变量破坏也会由根行为返回故障，使执行器停止。无效内容在预检查阶段拒绝是当前原型选择，正式内容注册/开场校验应进一步区分配置错误与运行时内部故障。

`CheckTargets` 是匿名命名空间的助手，仅在该 cpp 中可用。现在只支持 `None, 0, 0` 与 `LivingEnemies, 1, 1`。不要把 `LivingEnemies` 的枚举名字存在当作“多目标攻击已经可用”。

普通出牌前解析整张牌很重要：假设第一项是 6 伤，第二项是尚未实现的抽牌。如果边解析边执行，第一项已经扣血后才发现不能抽牌。当前的 `EffectResolver` 先构造完整的动作列表；失败时局部 vector 自动释放，未修改任何状态。这是一种前置校验，不是运行时事务回滚；若已经执行的行为后来出现内部故障，已生效状态不会被强行恢复，正式发布机制应保留最后公开快照用于诊断。

## 7. PlayCardAction：扣费、移牌、登记效果究竟何时发生？

`PlayCardAction` 继承 `GameAction`，成员保存玩家 ID、卡牌实例 ID、费用、最终牌区以及已经解析的 `vector<unique_ptr<GameAction>>`。构造时通过 `std::move` 接管行为列表，只准备执行参数，不碰战斗状态。`advance()` 由执行器通过基类指针调用。

根行为先检查必要的内部前置条件，然后创建 `FinishPlayCardAction` 并将效果和收尾依次登记到当前上下文的局部计划。注意“登记”不等于“执行”：只有根行为成功返回后，执行器才将局部计划压入栈。这样如果准备行为时失败，牌仍在手里。接着调用 `CardPileSystem::Move` 将该牌从 Hand 移到 Resolving；Move 成功才扣能量。根行为返回完成后，执行器才逐个处理效果。

`FinishPlayCardAction` 在 `PlayCardAction.cpp` 的匿名命名空间内部定义。它保存同一个实例 ID 和最终牌区，仅负责从 Resolving 移入 Discard 或 Exhaust。为何不能在根行为中直接弃牌？因为根行为返回的时候伤害、抽牌等后续效果尚未执行，牌还没有完成结算。尤其是未来的洗牌，提前弃置会导致抽牌卡自己被洗回去。普通收尾是最后一个兄弟行为，执行器的计划栈会保证它等待前面每个效果及其派生结算完成。

当前只存在一条活动命令链，所以 `StepCancelChain` 可以安全取消整条链。未来若一个根链包含多张牌的自动施放，需要更细粒度的取消范围，不能假定取消整个外层链总是正确。当前胜利锁定后的普通收尾也会被取消；`TryPlay` 明确安排一个独立的 `FinalizeVictoryCardAction` 终局整理行为，将胜利牌放入正确的最终牌区。它只在 VictorySettlement 运行，不执行剩余效果或 CardResolved 触发，也不写最终 outcome。这是团队架构未明确指定的原型整理策略，后续应并入正式胜利结算。若施放者死亡，其牌早已随实例清理，不应再尝试移动。执行器允许接收未来终局行为；普通入口关闭且 DamageAction 有终局保护，但尚未为所有未来行为建立通用终局准入机制。

## 8. 实际程序推演：A 使用打击

测试初始：A 3 能量、手牌 [11]；B 3 能量、手牌 [21]；敌人 40 HP、3 格挡。卡 11 对应普通打击，1 费、6 伤。

```cpp
// 由核心可信入口找到 card_definition，而不是客户端传来的自定义定义。
const auto result = PlayCardSystem::TryPlay(
    executor, PlayerId{1}, CardInstanceId{11}, card_definition,
    {EntityId{201}});
```

| 执行时刻 | A 能量 | A 手牌 | Resolving | Discard | 敌人 HP/Block |
|---|---:|---|---|---|---|
| 入口刚开始 | 3 | [11] | [] | [] | 40/3 |
| 规格解析完成（只创建 DamageAction） | 3 | [11] | [] | [] | 40/3 |
| PlayCardAction 根行为完成 | 2 | [] | [11] | [] | 40/3 |
| DamageAction 完成 | 2 | [] | [11] | [] | 37/0 |
| FinishPlayCardAction 完成 | 2 | [] | [] | [11] | 37/0 |

顺序是：`TryPlay` → `EffectResolver` → `begin` → `runUntilBlocked` → `PlayCardAction::advance` → `CardPileSystem::Move` 与扣费 → `DamageAction::advance` → `DamageResolver` → `BattleLifecycle` → `FinishPlayCardAction` → 返回 `Resolved`。B 的能量和手牌始终没有变化。

调用过程中，`EffectResolver` 的局部 vector 先拥有 DamageAction，移动到根行为的 effects_，根行为再将每个 unique_ptr 移到 ActionContext 的局部 follow_ups 列表，执行器将列表移到 plans_，按需移动到 FIFO，再到 current_。没有复制动作对象。动作完成时 current_.reset() 释放它；卡牌实例仍在 BattleState 表中，因为动作生命周期与牌实例生命周期完全不同。

再看三个分支：

- 如果能量不足，TryPlay 在构造根行为前返回。不会修改能量、牌区或 HP，下一次合法操作仍可进行。
- 如果 A HP=2，先烧血 2 再攻击 6，根步骤先扣费和移牌，烧血绕过格挡扣到 0，BattleLifecycle 清理 A 的实例和牌区，然后返回 StepCancelChain。攻击和普通收尾被销毁。B 若存活可以继续出牌；若所有玩家死亡，phase=Defeat。
- 如果最后一个敌人只有 2 HP，第一项攻击就能杀死它，则锁定 VictorySettlement。普通剩余效果（例如原本还要烧血）和普通收尾被取消。随后只运行临时胜利牌整理动作，不提前复活队友或宣告最终 Victory。

## 9. 本阶段涉及的 C++ 知识

| 语法/机制 | 对应的真实问题 |
|---|---|
| `std::variant` / `holds_alternative` / `get_if` | 区分执行完成、正常取消和故障；读取具体效果类型 |
| `std::optional` | 表示不存在的升级形态、伤害来源或最终结果 |
| `std::move` 与 `unique_ptr` | 逐级交接行为所有权，取消时自动释放未执行对象 |
| 匿名命名空间 | 将 FinishPlayCardAction、CheckTargets 等实现细节限定在对应 cpp 内 |
| `const auto& form` | 绑定普通/升级定义，避免复制整份效果列表；定义必须活到调用返回 |
| `std::find` | 查找手牌是否有这个实际实例，而不是同名的其他牌 |
| `erase` + `remove_if` | 清理死亡玩家的本场卡牌实例 |
| lambda、`none_of` / `any_of` | 用存活谓词检查全灭、胜负条件 |
| 组合与多态 | 卡牌仍是值数据；行为通过统一虚函数执行，不创建每张牌的派生类 |

## 10. 测试设计与实际结果

参考工程使用上一阶段实际 ZIP 中的 P0.3/P0.4/P1.1—P1.5 源代码和测试；按已知接口重建 P0.2 状态以及测试辅助和入口，不包含用户真实 P0.1/P0.2 测试文件。编译器 GCC 14.2，C++17，`-Wall -Wextra -Wpedantic -Werror`，启用 UBSan（未定义行为检测），通过独立 CMake + CTest 编译和运行。没有运行 MSVC 或 Cocos2d-x 游戏。

| 测试组 | PASS 数 |
|---|---:|
| P0.3 ActionQueue + ActionExecutor | 17 |
| P0.4 Damage | 19 |
| P1.1—P1.5 CardFoundation | 17 |
| P1.6—P1.8 PlayCard | 29 |
| 合计（参考环境实际） | 82 |

CTest 1/1 通过，一个可执行文件中共有 82 次 PASS。若本地保留原 P0.1/P0.2 的十项检查，则预期 92 次 PASS，以实际本地日志为准。

新增 29 项具体检查：

| 测试 | 为什么需要 |
|---|---|
| 打击完整链、格挡、弃牌、队友独立 | 核心里程碑，不再依赖两个分离的探针测试 |
| 重复使用已弃置的牌 | 确保不能仅凭实例存在就再次使用 |
| 队友攻击同一敌人 | 验证共享敌人和独立能量 |
| 升级消耗牌 | 验证读取实际升级形态和 Exhaust 去向 |
| 能量不足 | 不扣费、不移牌、不伤敌 |
| Ready 玩家 | 结束行动后不能出牌 |
| 错误阶段 | 敌方行动期不能使用玩家命令 |
| 队友牌 | 不允许越权使用 |
| 不存在卡牌 | 无效实例不被执行 |
| 不存在玩家 | 无效席位不被执行 |
| 缺少目标 | 单目标攻击必须有一个目标 |
| 友方目标 | 不能把敌方规则当成任意实体 |
| 死亡敌人 | 不应选中死亡目标 |
| 死亡玩家 | 不能出牌 |
| 后续效果未实现 | 整张牌预检查失败，前面伤害也不会生效 |
| 错误定义 ID | 防止实例被错误静态数据解释 |
| 缺少升级形态 | 不能把不存在的升级当作普通牌 |
| 执行器忙碌 | 不覆盖或插入正在等待执行的根链 |
| 重复牌区归属 | 内部状态故障，扣费前停止 |
| 非致死烧血 | 绕过格挡，后续攻击继续 |
| 施放者烧血死亡 | 清理其牌区，取消后续攻击和收尾 |
| 死亡后的队友 | 正常取消不是故障，存活队友可继续 |
| 单人全灭 | 锁定失败，后续攻击取消 |
| 胜利取消后续效果 | 最后一个敌人死后不再执行普通效果，只整理胜利牌 |
| 胜利后禁止出牌 | 即使执行器 Idle 也不能开始普通命令 |
| 非最后敌人死亡 | 不错误取消整条链 |
| 0 费、无目标的自作用效果 | 验证零费用与无目标规则 |
| 双人最后存活者死亡 | 双人全灭也锁定失败 |
| 实例表重复 ID | 入口直接停止，避免继续使用损坏数据 |

## 11. 本地接入步骤（Windows）

继续使用长期分支 `feature/a-core`。确认 P1.1—P1.5 已接入并通过测试；本阶段依赖 `ContentTypes.h`、CardInstance、CardPiles、BattleState::cardInstances、CardPileSystem 等。如果前一阶段还没接入，先按其日志完成。工作区存在个人修改时，先保存、检查 diff，再同步 develop。不要覆盖其他成员修改的公共代码。

```powershell
git switch feature/a-core
git status -sb
git fetch origin
git merge --no-edit origin/develop
```

ZIP 中 7 个新增文件直接按相同目录放置；7 个修改文件基于上批交付版本，请逐个比较本地内容再合并，尤其是 ActionExecutor 与 DamageAction。如果你没有自行改过，直接替换对应文件即可。保留原有所有 P0、P1 文件。

### 11.1 Classes/Core/CMakeLists.txt

只追加新文件，之前已注册的 ActionExecutor、DamageAction、EffectResolver 不必重复添加：

```cmake
# P1.6—P1.8：死亡与终局规则、完整出牌行为及内部出牌入口。
# 这些文件编入 cts_core，由独立测试与正式游戏共同链接。
target_sources(cts_core PRIVATE
    ../Battle/Systems/BattleLifecycle.h
    ../Battle/Systems/BattleLifecycle.cpp
    ../Battle/Systems/PlayCardSystem.h
    ../Battle/Systems/PlayCardSystem.cpp
    ../Battle/Actions/PlayCardAction.h
    ../Battle/Actions/PlayCardAction.cpp
)
```

### 11.2 tests/core/CMakeLists.txt

```cmake
# 将完整出牌及终局测试编入原有测试可执行程序。
target_sources(cts_core_tests PRIVATE
    PlayCardTests.cpp
)
```

### 11.3 tests/core/TestMain.cpp

在原 `namespace cts::test` 的测试声明处增加（不要再创建 main）：

```cpp
/***************************************************************************
  函数名称：runPlayCardTests
  功    能：运行 P1 后半阶段的完整出牌与终局检查。
  输入参数：无。
  返 回 值：所有检查通过时为 true。
  说    明：由测试入口调用，实际定义在 PlayCardTests.cpp。
 ***************************************************************************/
bool runPlayCardTests();
```

在 main 内执行：

```cpp
// 单独调用，防止前面的测试失败后因 && 短路而跳过这组测试。
const bool play_card_passed = cts::test::runPlayCardTests();
```

将 `play_card_passed` 加入原来的所有 bool 汇总返回表达式，保留 smoke、model、queue、executor、damage、card_foundation。不要覆盖团队已有其他测试。保留 `/utf-8` 配置。

### 11.4 构建与测试

```powershell
cmake --build build/core-vs2026 --config Debug --target cts_core_tests
ctest --test-dir build/core-vs2026 -C Debug -V
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
```

完整游戏构建与运行是兼容性验证；这一阶段没有改变 UI，因此看到 HelloWorld 或原有 UI 不代表出牌测试没有实现。出牌目前只通过 Core 测试调用。

### 11.5 Git 提交与共享

```powershell
git status -sb
git diff --stat
git add Classes/Battle Classes/Core/CMakeLists.txt tests/core docs/development/core-p1-play-log.md
git diff --cached --stat
git diff --cached
git commit -m "feat(core): implement validated card play and battle outcome locking"
git push
```

若你修改了 ContentTypes 的注释也检查并暂存；如果前一批卡牌基础修改尚未提交，建议先单独提交 P1.1—P1.5。全部验收后使用 PR（base develop、compare feature/a-core）合并，仍保留长期个人分支。若 B 依赖公共卡牌定义，应尽快告知其接口已合入 develop。当前实际提交号、PR 号、本地测试记录待开发者填写，不虚构。

## 12. P1 实现边界与下一阶段

P1 的最小纵向链在参考环境跑通，不等于整场战斗已经可玩。仍需正式 ContentRegistry、BattleSystem::start/submit、快照与事件、完整回合和死亡后状态清理扩展、胜利复活、永久牌组恢复、选择与信号恢复。当前 `VictorySettlement` 只锁定胜利并完成临时牌区整理，没有最终 Victory、BattleEndedEvent、版本递增或奖励。完整内部停止回执和发布机制未实现；执行器故障不会回滚已生效状态。入口与终局整理分配异常在执行器外尚无统一捕获策略；未来由 BattleSystem 包装处理。`StepCancelChain`、终局临时整理行为以及内部门槛查询为本阶段新增设计，不属于既有完整公共契约，下一次架构文档更新时需记录。

P2 将优先实现普通抽牌和洗牌（严格遵循 card-pile-rules.md）、手牌容量与可重复验证的随机流。具体会用到 `DrawCardsAction`、`ReshuffleAction`、`DrawSystem`，并扩充 `EffectResolver` 对 `DrawCardsSpec` 的支持。需要保证手牌满时不触发洗牌，抽牌恰好满足请求时不提前洗牌，以及一次抽牌行为跨洗牌边界后继续剩余数量而不是重抽全部。由于 P0 的执行器当前只支持完成后的后续动作，P2 可通过显式续接动作保存剩余请求数量，暂时不引入异步等待。随后再接入格挡效果和回合系统，扩展测试。
