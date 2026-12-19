# P5A 开发日志：正式房主入口、开战、命令与快照

## 1. 目标与真实开发基线

P0—P4 已经完成了战斗内部规则，但 C 不应为了使用一张牌而手动创建 ActionExecutor、ContentAssembly 和 TurnManager，D 也不能直接把网络消息转换为修改 PlayerState 的操作。P5A 的目标是让房主有且只有一个正式入口，负责创建战斗、受理命令、发布结算点快照和维护回执；内部规则继续由已经完成的模块执行。

本阶段使用用户上传的 `P48C2-core-context.zip` 加上此前正式的 `CocosTheSpire-P4.8C2-choice-resume.zip` 完整补丁作为基线。GitHub 已公开，可以读取 `feature/a-core` 与 `develop`。实际通过 Git blob SHA 对比了六个待修改旧文件（Ids.h、DrawSystem.h/.cpp、Core CMakeLists、tests CMakeLists、TestMain）和 ActionExecutor.cpp，与基线完全一致；develop 的 TestMain 也已经包含选择恢复测试。没有直接操作远程仓库。未逐个校验仓库的全部其他文件；安装脚本校验每个被替换文件的规范化 SHA-256。

开发依据 `core-api.md` 第 3、4 节和 `battle-flow.md` 第 2、3、5 节。沿用原来已经讨论好的 A–C、A–D 公共类型字段与方法签名，不重新设计命令协议。与 P4.8C2 相同，使用 C++17 和中文结构化注释，已有标识符不改名。

| 里程碑 | 完成情况 |
|---|---|
| P5.1 BattleSystem / IBattleClient 公共声明 | 已完成；IBattleClient 具体本地/远程适配器待集成 |
| P5.2 BattleSetup 建堆、初始洗牌、入场基准、首轮 | 已完成 |
| P5.3 统一 BattleCommand 及选择回应 | 已完成 |
| P5.4 逐行为 BattleEvent 生产与发布 | 只声明协议；P5B 实现真实事件生产者 |
| P5.5 权威 BattleSnapshot | 已完成（lastEvent 暂为 0） |
| P5.6 房主顺序、版本、序号、去重 | 已完成内存中的串行受理机制；不包括 TCP 与重连协议 |
| P5.7 胜利、死亡队友复活 | 战斗内终局和复活已完成，冒险持久状态交接与事件待完成 |
| P5.8 公共入口测试 | 已完成 53 项新检查；Windows 与团队联调待验收 |

## 2. 文件职责及依赖关系

```text
Classes/Common/Ids.h                         修改：命令编号与计数器
Classes/Core/Contracts/BattleProtocol.h      新增：命令、信封、快照、事件、回执、开场类型
Classes/Core/Contracts/BattleSystem.h        新增：BattleSystem、IBattleClient
Classes/Battle/Systems/BattleSystem.cpp      新增：权威 Session 与完整公共入口实现
Classes/Battle/Systems/DrawSystem.h/.cpp      修改：复用原洗牌算法的初始洗牌入口
Classes/Core/CMakeLists.txt                   修改：注册公共入口
 tests/core/BattleSystemTests.cpp             新增：真实公共接口测试
 tests/core/CMakeLists.txt                    修改：注册测试
 tests/core/TestMain.cpp                      修改：汇总新旧退出码
```

以上为 10 个源文件或构建文件的完整版本；其中 4 个为新增文件，6 个为修改文件。另有本日志与 PR 文档。脚本与 manifest 不属于游戏运行时。没有修改根 CMakeLists、引擎、UI、网络或 B 的正式内容实现。

```text
C UI → IBattleClient → D 的适配器 / 本地适配器
                              ↓
                 BattleSystem::submit(auth, envelope)
                              ↓
                 身份 / 去重 / 受理顺序 / 阶段
                              ↓
                 TurnManager / PlayCardSystem
                              ↓
                 ActionExecutor → 各 Action → BattleState
                              ↓
                 BattleSystem 发布 BattleUpdate
                    ├─ CommandResult
                    └─ BattleFrame → BattleSnapshot
```

`BattleSystem` 头文件位于 `Core/Contracts/BattleSystem.h`，因此其他模块只需要 include 这一个公共头文件，并链接 `cts_core`。`BattleProtocol.h` 可单独被 D 的编码/解码模块引用。事件类型已经根据公共文档定义，P5A 的 `frame.events` 始终为空，不是完整事件系统。

## 3. P5.1：为什么用 Session 隐藏内部实现？

```cpp
class BattleSystem {
 public:
  explicit BattleSystem(const ContentRegistry& content);
  ~BattleSystem();
  BattleStartResult start(const BattleSetup& setup);
  BattleUpdate submit(PlayerId authenticatedPlayer,
                      const CommandEnvelope& envelope);
  BattleSnapshot snapshot() const;
  BattleUpdate abort(BattleId battle, BattleStopReason reason);
 private:
  struct Session;
  const ContentRegistry& content_;
  std::unique_ptr<Session> session_;
  std::vector<BattleId> used_battles_;
};
```

C、D 不应该能获取 `BattleState&` 或 `ActionExecutor&`，否则公共入口的校验会被绕过。`Session` 是只在 cpp 中定义的私有嵌套类型，包含 BattleState、ActionExecutor、已装配卡牌定义、TurnManager、入场 PlayerSetup 副本、席位回执缓存、HostOrder、原等待命令键、最近发布快照和停止原因。这是 Pimpl 风格的不透明实现。

成员声明顺序有实际意义：state 先构造，executor 引用它，turns 再引用 executor。析构按声明的逆序进行，因此不会在 TurnManager 或 ActionExecutor 仍存活时先销毁 BattleState。Session 由 unique_ptr 放在固定地址，不能在运行中复制整套状态。注册表通过 const 引用借用，B 必须保证该对象、策略与规则地址整场有效。本阶段不支持多线程并发调用，D 在自己的房主执行线程串行调用 submit。

## 4. P5.2：从可信入场记录真正建立战斗

`BattleSetup` 包含 BattleId、seed、按固定席位排列的 PlayerSetup 和按敌人站位排列的 encounter。PlayerSetup 保存 PlayerId、角色定义 ID、当前 HP、当前最大 HP、永久牌组以及遗物。房主的冒险模块负责提供这些可信数据；不能让客户端在网络出牌时提交自定义费用或 HP。

```text
BattleSystem::start(setup)
  ├─ 检查人数、重复玩家、入场 HP、遭遇规模
  ├─ 每位玩家创建独立 PlayerState
  │  ├─ 从永久牌组逐条分配 CardInstanceId
  │  ├─ 独立播种 SeedShuffleRandom
  │  └─ ShuffleInitialDeck：复用 P2 Fisher–Yates
  ├─ 按站位创建共享敌人
  ├─ ContentAssembly::Build：验证引用与形态、装配角色/遗物/敌人策略
  ├─ 创建 Session：保留入场记录
  ├─ TurnManager::StartFirstRound：真实开战 Hook、轮初、抽牌、敌人意图
  └─ 发布第 1 版 BattleSnapshot
```

注意 EntityId 和 CardInstanceId 分别从 1 分配，在同一场内唯一，跨场由 BattleId 区分；PlayerId 仍是冒险身份，不等于本场实体 ID。永久牌组中的两份相同攻击牌也会生成两份独立实例，其中一份可使用 upgraded 形态。初始牌组不放进弃牌堆冒充重洗，也不消耗普通抽牌请求；新增 `DrawSystem::ShuffleInitialDeck` 仅复用此前内部 Shuffle。每席位独立播种，敌人随机流仍由原 TurnManager 处理。

只有内容装配成功后才替换 Session，错误配置不会把已存在的合法状态覆盖掉。首轮运行若可信策略返回非法计划，则是 InternalFault，而不是 SetupError 或战斗失败；不发布不完整首帧。成功开场版本从 1 开始，轮次从 1 开始。空永久牌组是有效的实际空牌组，不隐式使用角色 starterDeck；角色选择及初次冒险初始化应由调用方把 starterDeck 填入 PlayerSetup。P5A 自行采用 1—2 个存活入场玩家、1—64 个敌人、每席位至多 4096 张永久牌的原型限制，未要求 HP 上限必须等于角色基础 HP（冒险可能提高最大 HP）。上限和空牌组语义应与 B/C/D 核对。重复 BattleId 和尝试覆盖活跃战斗映射到既有 InvalidParticipants，避免擅自添加公共错误枚举。失败配置没有消耗 BattleId；成功进入 Session 后，即使运行时停止也不能复用该 ID。同一对象的历史 BattleId 存在内存中，跨进程新 ID 的全局唯一性由房主应用保证。

## 5. P5.3 和 P5.6：命令信封不是直接修改数据

以玩家 A 使用具体手牌为例：

```cpp
const auto view = core.snapshot();
CommandEnvelope envelope{
    view.stamp, playerA, CommandId{1}, 1,
    PlayCardCommand{cardInstanceId, {enemyEntityId}}};
BattleUpdate update = core.submit(playerA, envelope);
```

`authenticatedPlayer` 必须由房主已经认证的连接或本地席位获得，不能直接使用网络包的 claimedPlayer。信封携带观察到的 BattleViewStamp、claimedPlayer、CommandId、ClientSequence、BattleCommand。公共命令包含 PlayCard、EndTurn、CancelEndTurn、ChooseCards、ChooseTarget 五种。当前底层只接入选手牌，ChooseTarget 仍不能凭空创建实体选择请求。

受理分两层：

| 校验 | 是否占本席位序号/HostOrder | 是否新版本 |
|---|---|---|
| WrongBattle / WrongPlayer | 否 | 否 |
| 完全相同重传 | 否，返回已缓存回执 | 否 |
| CommandIdConflict（同 ID 改变载荷、观察标记或序号） | 否 | 否 |
| SequenceGap / StaleSequence | 否 | 否 |
| 通过上述检查后，WrongRound / FutureVersion / 游戏规则拒绝 | 是 | 否 |
| 已受理且成功生效 / 合法等待 / 合法恢复 | 是 | 是 |
| 已受理后内部故障 | 是 | 不发布可能损坏的帧 |

`Session::Seat` 每席位的 next 从 1 开始，`std::map<CommandId, Receipt>` 保存原始信封与最新回执。全场 HostOrder 从 1 开始单调增加。不能只比较 CommandId 就重放回执，必须逐字段比较原信封，包括 targets/cards 顺序和 observed 标记。不同玩家可以使用同一个 CommandId，因为缓存以席位分开。历史回执直到本场结束都保留，没有淘汰导致的重放漏洞；长时高吞吐房间仍需日后设计受限历史及重传确认机制。

同轮旧版本命令按最新权威状态验证。例如 A 已经出牌，B 仍依据上一版本的同轮快照打自己的牌，合法时应该被接受，而不是简单用版本不等拒绝。旧轮次命令必须拒绝，否则上一轮迟到撤销可能错误地撤销新轮的 Ready。将旧轮/future 等校验放在去重和序号受理之后，是 `core-api.md` 中先受理身份、去重及连续序号、再游戏规则校验的约定。

公共错误沿用原文档：未知卡、错误卡归属映射为 CardNotInHand；ChoiceSession 的细分拒绝原因映射为 InvalidChoice；可信内容错误、运行时故障通过 stopped=InternalFault 上报。重复请求返回的是这条命令最近一次缓存回执（含当时的 version/nextExpectedSequence），客户端不能因较老回执而倒退自己的本地序号或已应用快照版本。

## 6. 合法选择如何同时更新两条命令？

一条原出牌命令可能处于 WaitingForInput。`Session::waiting` 保存原命令的 CommandKey，而实际挂起对象仍由 ActionExecutor 管理。它不复制 current_，也不重新扣费。

举例：A 命令 1 出牌，抽牌后等待选择；B 命令 1 试图结束行动，被 WaitingForChoice 拒绝并占用 B 的序号；A 命令 2 提交非法选择，被 InvalidChoice 拒绝，原出牌仍在等待；A 命令 3 合法回应。

| 命令 | HostOrder | 回执状态 | 版本 |
|---|---:|---|---:|
| 初始快照 | — | — | 1 |
| A1 出牌 | 1 | WaitingForInput | 2 |
| B1 结束 | 2 | Rejected | 2 |
| A2 非法选择 | 3 | Rejected | 2 |
| A3 合法回应 | 4 | Resolved | 3 |
| 同一更新内 A1 原命令 | 1（保持） | Resolved | 3 |

如果 A3 推进后又出现第二次等待，A3 本身已 Resolved，A1 仍为 WaitingForInput，但缓存中的 pendingChoice 更新为新的请求 ID。后续对 A1 的重传返回新的状态和新请求，不重新执行。所有普通请求在等待期间拒绝，只有匹配的玩家、请求和候选才能恢复。`ChooseTargetCommand` 和 `ChooseCardsCommand` 的类型必须与待选域一致，即使选择列表为空也不能混用。

如果合法回应之后发生内部故障，则两个命令均 Interrupted，停止执行器并清理等待；不能把已执行部分回滚，也不能发布可能不一致的状态。保留最后一次合法发布快照，调用方必须处理 stopped 并退出战斗，而不是从旧快照的 pendingChoice 恢复。RoomAborted 会基于最近合法帧清除 pendingChoice、增加一个版本并发布停止信息；不伪造胜负。

## 7. P5.5：权威快照与公开信息边界

`MakeSnapshot` 将内部实体转为 CombatantView，复制实际状态、生命、格挡。每位玩家公开本人手牌与其真实升级形态费用（根据本场已装配定义查询），公开 draw/discard/exhaust 数量；双方手牌可见是既有公共设计，不公开抽牌顺序、完整弃牌/消耗内容、随机引擎、私有行动计划及其他内部引用。敌人提供 EnemyIntent，死亡敌人不再展示意图。等待时发布 ChoiceView，phase 保持 PlayerAction，而不是新增一个全局战斗阶段。

`Session::Publish` 只在首轮或受理命令推进到合法结算/等待边界后执行，版本按每次发布递增，而不是每个 Action 一次。`snapshot()` 返回最近已发布快照的值副本；调用方修改副本不会影响房主真实状态。首帧之前调用 snapshot 会抛 logic_error，C 的 IBattleClient::latestSnapshot 应用 optional 处理未收到初始帧。

P5A 特意未通过前后快照差值推断 CardDrawn、DamageApplied 等事件。差值无法重建同一命令里多次伤害、抽牌后弃牌、洗牌以及状态变化时序。所有事件载荷已经按文档声明在 BattleProtocol.h，当前 `frame.events` 为空，lastEvent 为 0；P5B 将在真实生效点登记事件，再在 Publish 编号和批量发布。C 现在可以使用快照刷新实际界面，但不能把这批空事件当作动画已经接通。

## 8. P5.7：胜利锁定与终局复活

P1 的 BattleLifecycle 在敌人全灭时锁定 `VictorySettlement`，取消剩余普通行为。P4.8C2 的出牌收尾会在胜利时整理仍在 Resolving 的胜利牌。P5A 在这些步骤完整结束后，通过独立 `FinishVictoryAction` 检查敌人全灭、至少一名玩家存活，以及入场基准身份一致，随后只对死亡队友恢复 HP=1、maxHp=入场 maxHp，清除其残留战斗状态、能量和格挡，并写入 phase=Victory、outcome=Victory。

死亡席位的战斗牌区无需重建。Session 保留完整的 PlayerSetup 入场副本（包括永久牌组重复项与 upgraded），原始冒险输入也从未被战斗删除或改写。注意本阶段尚没有 GameState 写回接口，没有执行外部冒险存档的牌组或 HP 更新，也未发布 PlayerRevivedEvent/BattleEndedEvent；正式交接、奖励和事件属于 P5B/最终联调。单人死亡或双人全灭直接 Defeat，不执行复活。胜利后的 Ready 标志不再具有普通行动意义，终局关闭入口。

## 9. C++ 和软件工程知识点

| 概念 | 对应源码 | 学习重点 |
|---|---|---|
| Pimpl / 私有嵌套类型 | BattleSystem::Session | 隐藏状态，实现与公共接口分离 |
| unique_ptr、析构顺序 | Session | 管理引用持有对象的生命周期 |
| std::map | Seat::receipts | 以强类型 ID 保存原信封和最新回执 |
| std::variant、get_if | BattleCommand | 统一协议，多种具体命令 |
| optional | pendingChoice、order、frame、stopped | 区分没有结果、等待与技术中止 |
| 值语义 | BattleSnapshot | 不暴露房主可修改数据 |
| 幂等性与单调序号 | submit | 抗重传、乱序、旧轮次请求 |
| 有界状态机 | start / submit / abort | 技术中止与游戏结果分离 |

建议阅读顺序：BattleProtocol.h → BattleSystem.h → BattleSystem.cpp 的 Session 与 start → submit 受理前半段 → 等待恢复及 Publish → BattleSystemTests.cpp。阅读 submit 时对照上述时序表，不必先钻入所有 Action 实现。

## 10. 实际测试与限制

使用真实 P4.8C2 Core 源码，Linux GCC 14.2.0 / CMake 3.31.6 / C++17。由于正式项目根构建要求 CMake 4.2 与 Windows 生成器，验证目录使用仅包含 Classes/Core 与 tests/core 的最小 Linux CMake 根文件，不修改或打包正式根 CMakeLists。第一次完整构建因用户 ZIP 中未来时间戳出现 clock skew 警告；随后统一临时验证目录文件时间并重新构建，最终完整测试通过。额外尝试 UBSan 全新编译时工具超时，未完成该次 sanitizer 测试，不能宣称 UBSan 通过。Windows/MSVC、完整 Cocos2d-x 构建及 B 的真实内容库仍需本地验收。

实际 CTest 1/1 通过，`[PASS]` 330 条（原 P0—P4.8C2 的 277 条，P5A 新增 53 条），无 FAIL。测试用小型 ContentRegistry 与 IEnemyPolicy 是输入夹具，底层 BattleState、ActionExecutor、TurnManager、PlayCardSystem、ChoiceSystem 均是实际项目代码，不使用重建替身。详细日志见 `verification/core-test.txt`。

53 项新增检查涵盖：错误入场、重复席位、非法 HP、空遭遇、未知内容与升级缺失、首轮真实建堆、升级费用、快照独立、固定种子、活跃场次保护、错场次/身份、序号缺口/旧序号、准确重传、ID 冲突、拒绝缓存、未来版本、同轮旧版本、独立席位命令 ID、Ready/撤销、轮次过期、选择等待、错误归属/非法回应、原出牌回执更新、再次等待请求 ID、重复回应、房间中止、新战斗、死亡后胜利复活、全灭失败、技术故障、空牌组、能量/目标拒绝、恢复中故障及最后合法帧保留。

## 11. 一键接入、测试与 Git

前提：P4.8C2 已成功接入。继续使用长期分支 feature/a-core。保存本地修改后同步 develop，注意不要合并掉队友尚未审查的冲突。解压 P5A ZIP 到独立目录，从解压目录运行：

```powershell
python apply_p5a.py --repo "E:\work\Cocosthespire" --test
```

脚本与 P4.8C2 使用相同的完整文件 + 规范化 SHA-256 策略，先检查全部文件，再备份并写入。已有 BOM/CRLF 保留，重复运行不会产生重复源码注册。发现任一冲突则整体停止，不猜测覆盖。`--dry-run` 仅预检，`--test` 自动执行现有 Core 构建及 CTest。此脚本不自动 git commit 或 push。若 Windows 使用 py launcher，可改用 `py -3`。

```powershell
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
git status -sb
git diff --stat
git add Classes/Common/Ids.h Classes/Core/Contracts/BattleProtocol.h Classes/Core/Contracts/BattleSystem.h Classes/Core/CMakeLists.txt Classes/Battle/Systems/BattleSystem.cpp Classes/Battle/Systems/DrawSystem.h Classes/Battle/Systems/DrawSystem.cpp tests/core/BattleSystemTests.cpp tests/core/CMakeLists.txt tests/core/TestMain.cpp docs/development/core-p5a-battle-api-log.md docs/development/core-p5a-pr.md
git diff --cached
git commit -m "feat(core): expose authoritative battle API and command receipts"
git push
```

本阶段建议 PR，因为 C/D 已经能够通过公开协议和房主入口联调，不必再依赖内部 TurnManager。P5B 会继续补齐真实事件生产、LocalBattleClient、冒险结算交接和最终多人联调；当前未建立 TCP、认证或客户端线程调度。PR 文案请填写真实 Windows 测试与团队联调情况，不把尚未运行的验证写成 PASS。
