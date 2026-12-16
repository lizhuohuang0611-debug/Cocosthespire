# P3 开发日志：从单次出牌到完整战斗回合

> 状态：P3 最小同步回合原型已实现。参考环境实际通过 29 项新增回合检查以及 22 项旧 P2 检查；真实出牌集成新增 4 项检查仅完成 C++17 语法检查，需在正式仓库运行。当前无法读取 feature/a-core / develop，参考验证不是你本地的全量回归。所有正式代码为独立实现，不复制其他游戏源码。

## 1. 本阶段为什么存在

P0 让我们拥有战斗状态、Action 框架和伤害规则；P1 让我们能真正打出一张牌；P2 让卡牌能够循环。现在如果玩家打完能量，游戏仍无法进入敌人阶段，也不会自动恢复能量、抽取下一轮的手牌。P3 需要将这些已经实现的动作组织成完整的回合状态机。

有一个关键问题：你们的双人模式不是 A 出完牌、B 再出牌的两段独立回合，而是两个人共享 PlayerAction 阶段。A 可以先结束，B 还可以出牌；只要尚未提交统一回合结束，A 就能撤销。如果 B 的最后一个效果造成自己死亡且 A 已 Ready，则这一条出牌链结束后立即满足推进条件。不能把单人的“按结束按钮就执行敌人”直接复制到双人模式。

本阶段以既有 battle-flow.md 第 2—4 节、action-system.md 第 3 节、action-flow.md 第 4 节及 card-pile-rules.md 第 4 节为依据。按照其中的固定席位顺序、阶段提交边界、死亡席位自动满足 Ready 及保留牌规则实现。

## 2. 阶段任务与范围

| 子阶段 | 交付 | 已实现范围 |
|---|---|---|
| P3.1 | GainBlockAction 与 EffectResolver 扩展 | Actor 格挡；合法正数/零，拒绝负数与溢出，死亡目标跳过 |
| P3.2 | TurnManager | 同步内部入口及阶段门槛，已有执行器负责所有变更 |
| P3.3、P3.4 | ReadyAction | 统一实现 EndTurn / CancelEndTurn 的布尔变化 |
| P3.5 | EndPlayerTurnAction | 统一结束后按原顺序弃置非保留牌，读取普通/升级定义 |
| P3.6 | EnemyAction、EnemySequenceAction | 固定站位、每个敌人行动时重新选存活目标，复用 DamageAction |
| P3.7 | PrepareRoundAction、StartPlayerTurnAction | 首轮/下一轮、Ready 重置、格挡清除、基础能量恢复、P2 抽牌 |
| P3.8 | TurnTests、TurnPlayTests | 正常、拒绝、双人死亡、失败锁定、多轮、保留、真实出牌衔接 |

P3 不是完整敌人 AI 或正式 BattleSystem。可信配置暂时使用 TurnConfig，包含固定敌人攻击量、玩家基础能量/抽牌量和卡牌定义副本。敌人按站位行动、攻击当前第一个存活玩家。以后由 B 的 ContentRegistry/IEnemyPolicy 提供真实定义、意图、目标策略；不提前实现一个与 B 冲突的 AI 模块。中毒、状态触发、遗物、格挡保留效果、临时保留标记、事件发布、选择等待、最终复活、冒险状态、命令身份认证/轮次/序列校验都不在本次完成范围。首轮入口接受已经建堆、初始洗牌并初始化独立随机流的战斗；不自动生成永久牌组。未改写 Cocos、网络、ActionExecutor。

## 3. 文件列表、职责及接入方式改变

本次正式新增 6 个 C++ 文件：

```text
Classes/Battle/Actions/GainBlockAction.h/.cpp
Classes/Battle/Systems/TurnManager.h/.cpp
tests/core/TurnTests.cpp
tests/core/TurnPlayTests.cpp
```

另外包含完整的基于 P2 的 `Classes/Battle/Systems/EffectResolver.cpp` 参考替换版本；自动接入脚本在实际文件中插入新格挡分支，保留其他实现。脚本自动修改现有 `Classes/Core/CMakeLists.txt`、`tests/core/CMakeLists.txt`、`tests/core/TestMain.cpp`，还自动适配 P1 `PlayCardTests.cpp` 的旧未支持格挡测试，按已知旧措辞更新 EffectResolver.h/ContentTypes.h 的注释（若存在且需要）。因此不用逐个手动编辑这些文件。用户真实的旧源码未取得，不能安全制作这些共享文件的盲覆盖版本；所有必要修改逻辑放入 `apply_p3.py`，在本地读取原文件生成完整版本。该脚本是交付工具，不是游戏运行时依赖。

压缩包还含本日志、PR 文案、参考验证记录。不要把整个解压目录或参考测试替身当作游戏源码复制覆盖。按第 12 节运行脚本，即完成所有代码接入。

各文件使用 C++17、Google C++ Style 的缩进和结构，以及项目约定的中文块注释。既有 public 接口及字段保持原命名。内部仅本 cpp 使用的 Action 统一放在 TurnManager.cpp 匿名命名空间中，减少许多只有一个 advance 的零碎头文件；后续需要跨模块复用时再拆出。

## 4. 整体调用关系及状态机

```text
未来 BattleSystem（房主认证、顺序、内容查询）
    ↓
TurnManager（P3 内部同步入口）
    ├─ StartFirstRound()
    ├─ TryPlay(player, card, targets)
    │    └─ PlayCardSystem::TryPlay(可信定义)
    │         └─ P1 出牌、P2 抽牌、P3 格挡
    ├─ EndTurn(player) → ReadyAction(true)
    └─ CancelEndTurn(player) → ReadyAction(false)
          ↓
    行为链完成后的 AdvanceIfReady()
          ↓ 如果全部存活席位 Ready 且战斗未关闭
    ActionExecutor::begin(BeginEndTurnAction)
          ↓
    EndTurnSettlement → 各席位 EndPlayerTurnAction
          ↓
    EnemyAction → EnemySequenceAction(0)
          ↓ 每次执行一个敌人的完整子链，再推进站位
    NextRound → PrepareRoundAction / StartPlayerTurnAction
          ↓ 每人的抽牌、洗牌完整完成
    PlayerAction（下一轮）
```

`TurnManager` 不是执行器的替代品。它的入口主要做验证、选择根行为和在结算点判门槛。`ReadyAction`、`BeginEndTurnAction` 等真正修改 BattleState 的代码都由 ActionExecutor 调度，不让 UI、网络或回合管理器在任意时刻直接写阶段。`state.stamp.round` 是轮次，不是动作次数；每次进入轮初时只增加 1。`stamp.version` 不在这里增加，公开版本和事件编号是后续发布机制的职责。

`TurnManager` 构造接收已绑定该战斗的 `ActionExecutor&`，并保存 `shared_ptr<const TurnConfig>`。多个内部 Action 分享只读配置，避免为每个行为复制完整卡库，也不依赖管理器临时变量的地址。执行器必须比 TurnManager 活得更久。玩家与敌人仍按 ID 查找实际状态，绝不缓存 vector 元素跨多个行为。

## 5. P3.1：防御牌的格挡如何生效

P1 早就定义 `GainBlockSpec{5}`，但解析器尚未接入。现在 EffectResolver 对 Actor 绑定及非负数值生成 GainBlockAction。卡牌无需派生类：

```cpp
CardDefinition defend;
defend.id = CardDefinitionId{2};
defend.displayName = "Defend";
defend.base.energyCost = 1;
defend.base.playTargets = {TargetDomain::None, 0, 0};
defend.base.effects = {
    PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{5}}};
```

`GainBlockAction` 只保存目标实体 ID 和格挡量。advance 在 players/enemies 中查找唯一实体，检查 block 非负、目标存活及整数上界。为什么可以用 `int* block`？它指向真正的 `PlayerState::block` 或 `EnemyState::block`，只在当次函数有效，因此 `*block += amount_` 修改的是原状态，而不是副本。普通负数规格在解析时直接拒绝；异常的运行时溢出返回 StateInvariant；死亡目标跳过。关闭战斗后普通行为返回 StepCancelChain。

例如 A 有 3 格挡，打防御得到 5，现有格挡变为 8，不是 5。敌人攻击 10 时 DamageResolver 吸收 8，只扣 2 HP。当前防御系统不设独立格挡最大值，只做整数溢出防护。玩家自身下轮开始时普通格挡归零；不是 Ready 时清除。敌人的普通格挡在其自身行动起点清除，而不是所有敌人同时清除。状态保留机制在 P4 扩充。

## 6. P3.2—P3.4：Ready 和阶段门槛

### 6.1 为什么只有 Ready 而不是立刻结束回合？

A 按结束时，如果 B 还没有结束，A 的手牌、格挡、能量、HP、随机流全部保持原样。仅 `player.ready=true`。原 P1 出牌入口已经检查 Ready，所以 A 暂时不能出牌；B 不受影响。A 取消结束时仅改回 false，不需要恢复任何资源，因为从未清理它们。

`ReadyAction` 共用一个 bool 参数表达登记和撤销；外部 API 仍区分 EndTurn 与 CancelEndTurn。相比两个几乎完全相同的类，这一私有实现更简洁，不改变公开动作语义。内部 advance 对当前阶段、目标存活和原 Ready 值进行防御性校验；外部正常拒绝在入队前完成。

`IsReady` 只遍历存活席位：至少一人存活且每个存活者 ready=true 才能推进。死亡席位即使没有普通 Ready 请求，也自动满足条件。若所有玩家死亡，应该早已由 P1 终局锁定，不能将空存活集合误判为一个正常下一轮。

### 6.2 两种顺序不是一回事

| 命令顺序 | 行为结果 |
|---|---|
| A Ready → A Cancel → B Ready | 仍是当前轮 PlayerAction，A 可继续出牌 |
| A Ready → B Ready | B 的请求一完成，提交 EndTurnSettlement；不可撤销本轮 |
| A Ready → B 烧血死亡 | 当前出牌链正常取消后，存活 A 已 Ready，立即统一结束 |

当前内部入口同步完成敌人阶段与下一轮，因此上一轮的迟到撤销可能在新一轮返回 NotReady，而不是 WrongPhase。真正网络入口必须额外按 observed.round 拒绝旧轮次命令；本阶段没有加入 CommandEnvelope，不声称已实现旧命令防重放。

### 6.3 入口和故障区别

CheckEntry 判断执行器已停止、忙碌、战斗终局及阶段。EndTurn 和 CancelEndTurn 再检查本人存在、存活、Ready 状态。合法请求创建根行为；不合法请求不入队、不消耗资源。可信配置或牌区损坏是内部故障，通过 stopForFault 让执行器停止。ValidConfig 在稳定结算点校验参战人数、ID、基础配置、实体 HP/格挡、卡牌定义和升级形态、实例唯一归属；不允许稳定状态残留 Resolving。其查找/排序成本对课程项目的小型牌组可接受，正式实现可将大部分校验移动到入场和内容注册阶段，避免每次出牌全量扫描。CancelEndTurn 仅验证 Ready 与阶段，不重新扫描全部内容数据。

## 7. P3.5：统一结束后如何弃牌和保留？

在 `BeginEndTurnAction` 中只有满足 Ready 条件才登记每个席位的 `EndPlayerTurnAction`，最后登记 BeginEnemyPhaseAction，然后把 phase 改为 EndTurnSettlement。A、B 的清理按照 state.players 向量的固定席位顺序推进。

`EndPlayerTurnAction` 遍历当前手牌：每张卡先按实例 ID 查到 CardInstance，确认 owner；再用 definition ID 查询可信定义；如果 upgraded 为真，读取 upgraded 形态。若 `form.retain` 为 true，留在手牌，否则加入待弃置列表。随后依原手牌顺序调用 `CardPileSystem::Move(Hand, Discard)`。

为什么先构建待弃置列表而不是边循环边删除？vector::erase 会使该位置之后的迭代器失效，range-for 的内部迭代器也会失效，直接边遍历边删容易跳过牌或导致未定义行为。当前使用一个临时 vector<CardInstanceId> 保存 ID，最后逐张移牌。CardPileSystem 仍负责唯一归属、身份和目的区检查。原手牌中的相对顺序与原弃牌堆已有内容保留。死亡玩家跳过；内部运行时故障停止，不假装事务回滚。临时保留标记、TurnEnding 触发尚未实现，未来先安排触发子行为再做当前清理即可。

例如 A 手牌 `[普通1, 保留2, 普通3, 保留4]`，弃牌堆 `[旧牌]`：

```text
统一清理后 Hand = [保留2, 保留4]
Discard = [旧牌, 普通1, 普通3]
```

下一轮抽牌时，这两张保留牌会占用 P2 的 10 张容量，不需要重新创建实例，也不需要改动抽牌规则。

## 8. P3.6：敌人为什么必须逐个推进？

错误做法是回合开始时一次性创建所有敌人的 DamageAction，并将目标提前绑定为 A。假设第一个敌人就把 A 打死，第二个敌人却仍然指向死亡 A。正确做法是保留一个敌人站位游标。

`EnemySequenceAction(config, 0)` 登记 `EnemyAction(enemy0)` 和 `EnemySequenceAction(config, 1)`。执行器的计划栈保证 enemy0 的全部派生行为先执行，再进入游标 1。`EnemyAction` 此时读取真实状态，跳过死亡敌人，为固定攻击寻找当前第一个存活玩家，清除自身旧格挡，并登记 `DamageAction(enemy, target, amount)`。DamageAction 调用已有 DamageResolver 与 BattleLifecycle，如果所有玩家死亡，StepCancelChain 直接丢弃未完成的敌人游标和下一轮准备。

```text
EnemySequence(0)
├─ EnemyAction(E1)
│  └─ DamageAction(E1, A, 5)  ← 此处可能导致 A 死亡
└─ EnemySequence(1)
   ├─ EnemyAction(E2)
   │  └─ DamageAction(E2, B, 7)  ← 根据最新存活状态选 B
   └─ EnemySequence(2)
      └─ PrepareRoundAction
```

注意这里没有递归直接调用 advance，而是创建对象并登记依赖。P2 抽牌续接已经使用相同模式。固定攻击和首个存活目标是本阶段自行选择的测试策略，不是 B 最终 AI 规则。正式 AI 将在各敌人行动起点读取意图、状态及目标规则，需要敌人决策随机流时与洗牌流独立。当前阶段假设敌人站位容器不插入/删除元素，死亡只改变 HP；若未来生成或召唤敌人，应再明确本轮站位列表和新增敌人的行动规则。

## 9. P3.7：轮初准备及配置

基础能量不是上一轮剩余能量。故 config 中每个 SeatRoundConfig 保存 baseEnergy、drawPerTurn，`PlayerState::energy` 只保存当前余额。不同角色可以分别设为 3 能量抽 5、4 能量抽 4，而不是全局硬编码 3 和 5。P3 用外部只读配置避免修改用户真实 PlayerState 及公共 CharacterDefinition。后续装配可从角色定义直接构造这些配置。

`PrepareRoundAction` 首轮要求 Initialization、round=0；下一轮要求 EnemyAction 已结束且 round>=1。它登记每个席位的 StartPlayerTurnAction 和最后的 OpenPlayerPhaseAction，再增加 round，重置存活者 Ready 为 false（死者 true），进入 NextRound 或保持 Initialization。StartPlayerTurnAction 跳过死亡玩家，清除本人普通格挡、设置能量基础值，登记已有 DrawCardsAction(entity, drawPerTurn)。抽牌行为可以洗牌并续接，但整个派生计划结束前，下一席位的 StartPlayerTurnAction 不会执行。最后 OpenPlayerPhaseAction 才开放 PlayerAction。

首轮由可信开战装配者调用 StartFirstRound，输入已经建堆并初始洗牌的状态（开战触发尚未实现）；轮初不重置 RNG。回合结束的普通手牌可以立即成为下轮洗牌的来源，保留牌不会被洗进去。手牌满时 P2 原样停止抽牌。

## 10. 完整执行推演：两人、两个敌人

初始：轮次 1，A 50HP/3格挡/1能量，B 50HP/2格挡/1能量。A 有普通牌 11 与升级保留牌 12，B 有普通牌 21。敌人 E1、E2 HP40，固定攻击 5、7。为观察清理，常规抽牌设置为 0，A/B 基础能量 3/4。

| 结算点 | 阶段 | Round | A Ready / B Ready | A HP / 格挡 | A 手牌 / 弃牌 |
|---|---|---:|---|---|---|
| 初始 | PlayerAction | 1 | false / false | 50 / 3 | [11,12] / [] |
| A EndTurn | PlayerAction | 1 | true / false | 50 / 3 | 不变 |
| A Cancel | PlayerAction | 1 | false / false | 50 / 3 | 不变 |
| B EndTurn | PlayerAction | 1 | false / true | 50 / 3 | 不变 |
| A EndTurn，门槛成立 | EndTurnSettlement | 1 | true / true | 50 / 3 | 等待清理 |
| 双方手牌清理 | EndTurnSettlement | 1 | true / true | 50 / 3 | [12] / [11] |
| E1 行动完成 | EnemyAction | 1 | true / true | 48 / 0 | [12] / [11] |
| E2 行动完成 | EnemyAction | 1 | true / true | 41 / 0 | [12] / [11] |
| 轮初准备 | NextRound | 2 | false / false | 41 / 0 | [12] / [11] |
| 完整准备完成 | PlayerAction | 2 | false / false | 41 / 0 | [12] / [11] |

最后 A 能量恢复 3，B 恢复 4；B 未受到攻击，HP 保持 50。下一轮玩家再次出牌或结束就能循环。测试还验证 A 只剩 2HP 且无格挡时，E1 击杀 A 后 E2 选择 B；若两人均只剩 1HP 且无格挡，第二次伤害导致全灭，下一轮不执行。A Ready、B 通过 P1 出牌烧血致死的用例由 TurnPlayTests 验证，当前真实 P1 尚未运行。

## 11. 本阶段实际验证与测试设计

参考工程基于上次的 P2-reference-harness-NOT-game-source.zip：P2 新代码和测试是真实文件；ActionExecutor、ActionContext、BattleState、CardPileSystem 等是先前重建的替身；本次为测试敌人阶段扩充了参考 DamageAction 的普通伤害/死亡/失败行为，并补充 P1 的执行器查询接口。这些旧依赖均不是实际仓库源码。PlayCardSystem 仅用于链接（返回 InternalFault），所以不会用替身冒充真实出牌。新 TurnManager/GainBlock/EffectResolver 与本包一致。

编译器 GCC 14.2.0、CMake 3.31.6、C++17、严格警告 `-Wall -Wextra -Wpedantic -Werror` 及 UBSan。CTest 1/1 通过，实际 51 项 PASS，其中旧 P2 22 项，P3 29 项。TurnPlayTests.cpp 另外使用 -fsyntax-only 通过，4 项真实出牌检查尚未执行。集成脚本在模拟的仓库目录及实际 P2 Resolver 原文件上验证；真实 Windows/MSVC、原 P0/P1 全量测试仍待你本地跑。

| 29 项 P3 参考检查 | 用意 |
|---|---|
| 1 玩家格挡独立 | 不影响队友 |
| 2 敌人格挡 | 复用同一种规则 |
| 3 解析与执行分离 | 创建对象不增加格挡 |
| 4 负数规格拒绝 | 不生成错误行为 |
| 5 非 Actor 绑定拒绝 | 目前只支持给施放者加格挡 |
| 6 溢出故障 | 不产生有符号溢出 |
| 7 死亡目标跳过 | 不给死亡者加格挡 |
| 8 首个 Ready | 只改 Ready，其他数据不变 |
| 9 重复结束/非法撤销 | 正常拒绝 |
| 10 撤销 | 不恢复未改变的资源 |
| 11 A 撤销后 B Ready | 不提前切换阶段 |
| 12 最后 Ready | 完成统一回合和下一轮 |
| 13 两个敌人攻击 | 顺序扣血、格挡时机正确 |
| 14 各自能量及升级保留 | 读取实际形态与配置 |
| 15 新轮撤销 | 不恢复上轮 Ready |
| 16 第二次完整循环 | 轮次递增，能量不累计 |
| 17 首轮配置 | 各席位抽牌及能量独立 |
| 18 重复首轮 | 不重复初始化 |
| 19 保留牌容量 | 上轮保留牌计入 10 张 |
| 20 敌人重选目标 | E1 击杀后 E2 攻击存活者 |
| 21 死亡席位 | 不阻塞下一轮 |
| 22 全灭失败 | 不再执行轮初 |
| 23 终局拒绝 | 不再接受普通请求 |
| 24 死亡敌人 | 不执行该站位攻击 |
| 25 单机 Ready | 唯一存活玩家立即推进 |
| 26 配置非法 | 扣资源前故障 |
| 27 错误阶段 | EndTurn/Cancel 不执行 |
| 28 新一轮跨洗牌 | 回合末弃牌可被 P2 正常抽回 |
| 29 执行器忙碌 | 不覆盖已排队根行为 |

TurnPlayTests 新增 4 项：防御真实扣费、Ready 后不能出牌、队友烧血死亡触发自动推进、错误归属拒绝。P1 的旧测试曾以 `Actor + GainBlockSpec{5}` 作为“后一个不支持效果”，现在已经合法，自动脚本将其改成仍不支持的 `CommandTargets + GainBlockSpec{5}`，保留整张牌在扣费前预检查的原测试意图，不删除测试。若本地 P0—P2 已全部 117 项 PASS，本次再增加 33 项，预期 150 项（实际以日志为准）。

## 12. 本地一键接入、测试及提交

前提：P2 已接入本地并完成基本测试。继续在 `feature/a-core`，先妥善保存上一阶段修改，再同步 develop（不要盲目合并未保存工作）：

```powershell
git switch feature/a-core
git status -sb
git fetch origin
git merge --no-edit origin/develop
```

将 P3 ZIP 解压到一个独立目录，不要将参考工程覆盖游戏仓库。打开该解压目录的 PowerShell 或 CMD，运行一条命令：

```powershell
python apply_p3.py --repo "E:\work\Cocosthespire" --test
```

如果 Windows 上 Python 命令是 `py -3`，可用 `py -3 apply_p3.py --repo "E:\work\Cocosthespire" --test`。`--test` 使用已配置的 `build/core-vs2026`，自动编译 cts_core_tests 并运行 CTest。只想先预览则将 --test 换成 --dry-run，不写文件；不加任何选项则只应用改动。可用 `--build-dir` 指定不同构建目录。Python 3 仅用于自动接入，游戏本身没有新依赖。

脚本首先检查上一阶段接口、所有目标文件及变更锚点，发现冲突即在任何写入前停止；只有检查全通过才备份受影响的已有文件到系统临时目录，并写入新增/修改文件。脚本对重复接入幂等，不重复注册源文件。它保留已有测试汇总退出码，新增测试单独执行；不改根 CMakeLists、不覆盖其他成员文件、不自动 git commit/push。若检测到你改过结构（如 TestMain 多个 return 或 EffectResolver 的末尾分派完全不同），会报出对应文件，而不是静默覆盖。构建/测试失败时保留改动供诊断，备份路径已输出；不要为了消除失败而直接覆盖工程。实际版本不同是本次自动接入仍可能遇到的限制。

成功后检查完整游戏兼容性（非 UI 功能演示）：

```powershell
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
```

若之前的 WinSock 头文件冲突仍存在，需要单独处理网络/游戏入口。P3 未修改这些文件。确认本地验收后查看并暂存相关修改：

```powershell
git status -sb
git diff --stat
git add Classes/Battle Classes/Core/CMakeLists.txt tests/core docs/development/core-p3-turn-log.md docs/development/core-p3-pr.md
git diff --cached
# 若自动脚本更新了 ContentTypes.h，确认仅相关注释后再暂存该文件。
git commit -m "feat(core): implement round flow and ready gate"
git push
```

本阶段形成一个完整回合里程碑，适合 PR。若 P2 尚未合入 develop，可在 P2 独立 commit 基础上与 P3 一次 PR，或先按历史拆开；不要为了划分阶段额外创建永久分支。PR 标题、正文已附 `core-p3-pr.md`；务必按本地测试输出填实际结果。Git 提交号、PR 号未获知，不虚构。

## 13. 后续与待完善决策

P3 的核心是阶段与依赖顺序，不是具体内容库。现在 B 可使用 Actor 格挡、抽牌、烧血及攻击规格来写普通卡牌，C 可继续按原公共契约做 mock UI，D 可继续使用模拟数据联调。P4 重点在状态、触发及内容接入：增加状态数据、ApplyStatusAction、StatusSystem、中毒绕过格挡与衰减、Trigger dispatcher、TurnStarting/TurnEnding/CardResolved/BattleStarted 触发、正式 IEnemyPolicy/EnemyPlan 以及真实目标选择。应在相应触发完成后才安排格挡清除/手牌清理或下一个敌人，遵循文档时序。P5 再完成正式 BattleSystem/ContentRegistry/命令与快照事件、冒险基准和胜利复活等公共集成。

本次自行选择的原型实现：将结束/撤销合用 ReadyAction；将固定攻击、角色轮初配置和只读卡牌定义放入 TurnConfig；采用 TurnManager::TryPlay 包装 P1 内部入口；将私有回合动作集中到 cpp；执行完整同步回合，旧轮次的防重放由未来公共入口解决。正式项目若已加入同职责类或已有内容注册表，应保留团队契约并协调合并，不把这些内部原型接口当成对 C/D 的最终协议。此前 P1 的取消机制是整条根链取消，P3 暂不在轮初或敌人阶段引入需要局部取消后继续外层链的复杂效果；P4 设计中须显式处理这一边界。
