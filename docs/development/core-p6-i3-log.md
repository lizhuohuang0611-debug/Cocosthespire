# P6-I3：统一单机冒险与战斗客户端入口

## 1. 开发基线与实际依据

2026-12-19 检查 GitHub，`feature/a-core` 与 `develop` 一致，基线提交 `5761c60d6ec554eaf54cb2d9f57e6505626bf026`。B 的 PR #21 已合并；上轮用户提供的 Windows/MSVC 实际日志显示 25/25 CTest 程序通过、完整 Cocos2d-x Win32 游戏成功生成、推送成功。D 的 TCP 与房间发现均已进入此基线。

本次读取了该提交的 AdventureRun.h/.cpp、AdventureContent.h/.cpp、BattleContent、AdventureRunTests、AdventureContentTests、BattleSystem、LocalBattleClient、BattleProtocol、IBattleCore 以及两份 CMakeLists。以下是观察到的真实所有权：

- `LocalBattleClient` 独立拥有一个 `BattleSystem`。它适合独立战斗，不适合直接与已经持有核心的整局冒险一起使用。
- `AdventureRun` 拥有 `AdventureResources`、`EventRun` 和唯一 `BattleSystem`，每场创建临时 `Session::game` 和 `AdventureContent`，在真实终局后把生命与奖励带出。此时永久局外记录以 Resources 为准。
- D 的旧 `HostAdventure` 另持 `GameState`，`BattleCoreAdapter` 另持 `BattleSystem`。若直接叠加于 B 的 AdventureRun，将形成双份可修改状态。
- `AdventureRun::Cancel` / `AdventureContent::Cancel` 原先返回 bool，却丢弃 `core_.abort` 的实际停止帧及原等待命令中断回执。这对 C 清理待选面板、D 发送真实中断通知存在直接阻塞。

因此本阶段先打通正式单机冒险的唯一执行入口，同时提供真实取消更新交接。D 仍主导统一联机权威、局外消息与检查点。避免为了抢占 D 的工作修改 IBattleCore 或协议。

## 2. 新增与修改文件

| 文件 | 变更 |
|---|---|
| Classes/Content/AdventureBattleClient.h/.cpp | 新增正式单机冒险客户端，实现 IBattleClient，借用 AdventureRun |
| Classes/Content/AdventureRun.h/.cpp | Cancel 增加可选 BattleUpdate* 输出，向下传递 |
| Classes/Content/AdventureContent.h/.cpp | Cancel / CancelEvent 转发真实 Core 停止更新 |
| Classes/Content/CMakeLists.txt | 将新增客户端编入 cts_content，与 P5B 的条件一致 |
| tests/integration/CMakeLists.txt | 新增 cts_adventure_client_tests |
| tests/integration/AdventureBattleClientTests.cpp | 三个独立正式内容回归场景 |
| docs/development/core-p6-i3-*.md | 本日志、跨成员交接、PR 文案 |

共 6 个已有文件精确修改、3 个新 C++ 文件、3 份新文档。既有文件由脚本从经 Git blob 校验的原文件生成完整更新版本，不使用任意锚点在不匹配版本中强制替换。所有 6 个基线源码与预期修改结果哈希均在 GitHub 实际文件内容上计算验证。根 CMake、Core 规则、Protocol、Network、UI 生产代码不改动。

## 3. 模块依赖与职责

```text
C 应用控制器（长期持有一局）
  |-- AdventureRun                    唯一整局所有者
  |     |-- AdventureResources       永久生命/牌组/金币/遗物/药水
  |     |-- EventRun                 地图与事件进度
  |     `-- BattleSystem             唯一实际战斗核心
  `-- AdventureBattleClient ------> 借用同一个 AdventureRun
        `-- IBattleClient            BattleScene 的命令与展示入口
```

新增适配器位于 Content 而非 Core：其依赖方向是 `cts_content -> cts_core`，不让独立 Core 依赖 B 或 D。适配器仅保存引用、席位、命令分配器、最近发布快照以及待消费更新。快照是只读展示副本，不是第二份权威游戏记录。不得通过复制适配器、多建适配器、直接调用 run.Submit 或另建 LocalBattleClient 来混用命令流。每局一个适配器，创建于首次开战之前；先析构适配器，再析构 AdventureRun。所有调用沿用同线程串行执行约束。

## 4. 开战与命令生命周期

- `start(id, seed)`：应用先进入合法房间，再调用客户端。客户端向 run.StartBattle 转发；若旧场未 finish/cancel，直接拒绝，已完成但奖励未领则由 B 的原门禁拒绝。原有配置拒绝保留最后合法场次快照和未消费队列。真实新场或开场停止更新切换场次、重置 ID/序号、丢弃旧场队列，再入队首帧/停止。
- `submit(observed, command)`：封装真实观察标记、本地身份、递增 CommandId 及当前 ClientSequence。Core 负责身份、目标、回合、选择、费用、幂等。只对匹配场次/席位的回执采纳 `max(next_sequence, nextExpectedSequence)`，不会因旧回执或旧场次的错误序号导致跳号。拒绝的回执仍入队。选择恢复可能返回原命令和回应两条回执，完整保留。未开战、已交接、已取消或已停止后调用抛 logic_error；客户端不猜测命令成功。
- `latestSnapshot`：返回最近的实际发布帧副本。旧场/旧版本不覆盖。`pollUpdates`：交换并清空队列，只消费表现，不推进 Core。应用不得同时播放 start 返回值和队列中的首帧。
- `finish(id)`：匹配当前活动场次、存在真实终局、没有技术停止时才向 run.Finish 提交；成功后关闭命令入口。结果仍保留为战斗终局快照，不以局外回血覆盖。B 的 Resources 才是下场和地图界面的 HP/牌组来源。奖励由 run.OpenCards / ChooseCard 处理，客户端不制造候选。
- `cancel(id)`：匹配活动场次，调用 run.Cancel(id, &update)。成功后停止命令入口，真实中断帧、回执、停止原因进入队列。即使收到过 InternalFault 也允许取消活动会话；Core 已停止时 abort 可返回空更新，此时不重复发 stop 或伪造帧。开场技术停止时 AdventureRun 已清理 Session，客户端没有活跃会话，允许下一次开场。取消不写回本场损血、不发奖；重开需要全新 BattleId，不能复用。

`AdventureContent::CancelEvent` 保留既有事件 RetryBattle 语义，并只在成功时返回实际更新。未改取消失败的原有回滚逻辑，仍依赖 B 已有内部不变量；完整跨房间随机、领取和待兑现效果检查点由 B/D 后续补齐。

## 5. 正式内容回归设计

新增 `cts_adventure_client_tests` 链接真实 cts_content / cts_core，不使用 EventTestRegistry、IntegrationRegistry 或 FakeBattleCore。固定路线用于消除地图布局变化，战斗仍执行正式注册表、敌人 AI、卡牌和遗物。种子及路线沿用已通过的 B 现有阶段测试条件。

### 场景一：铁甲战士，真实阶段首领，奖励与下一阶段

- 未进房开战失败、开场前提交拒绝、一次性消费首帧、活跃场不得覆盖。
- 通过 IBattleClient 执行正式基础牌和结束行动，检查每条回执、连续事件号、帧版本及与 run.Snapshot 的一致性。
- 真实击败饕餮；终局只能提交一次，局外回满 80 HP、金币 149；终局快照仍保持原战斗 HP。
- 未领取奖励禁止换图、实际奖励从 B 的候选产生、只能入组一次、下一战牌组 11 张并继承生命。
- 重用旧 BattleId 失败，新场版本与事件序号重新开始。旧场命令正常收到 WrongBattle，下一条真实操作仍可受理（序号无间隙）。

### 场景二：静默猎手，真实蛇戒及生存者的选择和取消

- 检查首轮 7 张牌，最多 32 个固定种子寻找正式生存者，不伪造手牌。
- 出牌挂起产生待选择，错误卡实例被拒绝但原请求保留；合法回应返回原出牌与回应的两个真实 Resolved，手牌减少 2、弃牌堆 2。
- 错场次取消拒绝、普通取消返回真实停止帧、旧 ID 不复用；同房间同种子以新 ID 重开。
- 重开后在待选时取消，要求 `RoomAborted`、原命令 `Interrupted`、快照清除 pendingChoice、无伪造胜负及事件。
- 取消不改变 70 HP、99 金币或永久牌组条目，不得被当作正常终局提交。

### 场景三：单席位边界与真实失败

- 单人冒险不能绑定非本地席位，双人冒险不能用此适配器。
- 正式战士不断结束回合，得到真实 Defeat；失败终局只提交一次，HP 为 0，无奖励，不允许进入下一阶段。

注意：以上是新增正式场景的设计和验收预期，实际新目标还需在用户本地执行。它补充 B 的内部 AdventureRun 测试，专门验证 C 的客户端路径，而不重复所有 B 内容定义检查。

## 6. 与其他模块的交接

C 现在可创建真实 AdventureRun，配合 AdventureBattleClient 直接跑通单机地图、战斗、奖励、下一节点；无需再使用独立 LocalBattleClient。所有 UI 动画消费真实更新；局外 Resources 是永久展示值，BattleSnapshot 是战斗展示值。C 的独立战斗演示仍可使用旧 LocalBattleClient，不能混入正式整局。

D 的现有在线客户端接口不需要改变。D 应在房主侧把战斗转发路径改为同一 AdventureRun 的 StartBattle / Submit / Snapshot / Cancel(id,&update)，将旧 HostAdventure 的第二份 GameState 退为适配/检查点层。旧 IBattleCore::Start 接受完整 BattleSetup，AdventureRun 按当前房间装配，因此必须由 D/B 共同确认开战请求来源及契约，不得仅丢弃 setup 字段后信任客户端指定的房间/遭遇。Finish 由房主统一调用一次，奖励由同一 run 写回。详细见 handoff。

## 7. 实际验证与限制

- 真实远端：当前分支相同；六个待改文件的原始内容 Git blob 与返回 SHA 一致，补丁每一锚点唯一，已计算修改后 SHA。
- 本环境不能通过 DNS 克隆 GitHub（git ls-remote 失败）。无法完整链接最新 B/Network/Win32 生产工程。
- 实际编译了新增适配器和正式集成测试的 C++17 声明级检查（GCC14.2，-Wall -Wextra -Wpedantic -Werror）。使用历史真实 ContentProvider 等头文件及按本次远端声明重建的最小 API 夹具；不是完整 B 库编译。
- 实际运行了新适配器的隔离转发测试，AdventureRun 是可控返回值夹具，仅验证适配器逻辑：队列、编号、过期场次、终局门禁、技术停止后清理和取消回执传递。未把它算成真实游戏测试。
- 安装器测试：精确的构建文件基线及对其余源文件的锚点夹具；完整远端内容的前后哈希已经独立通过 GitHub 内容计算。验证预检、冲突不写入、重复安装及换行兼容。运行记录在 verification/。
- 25/25 与完整游戏生成属于上轮 P6-I2 用户实际日志；本阶段预期新增第 26 个 CTest 程序，不声称已经 26/26。

## 8. 安装与提交

在已同步基线的 feature/a-core 上解压到仓库外：

```powershell
python apply_p6_i3.py --repo "E:\work\Cocosthespire" --test
```

脚本一次性预检、备份、生成完整文件，构建全部 Core 测试目标，确认新目标已注册，再运行全量 CTest。出现文件冲突即停止，编译/测试失败保留现场；不自动提交。支持 --dry-run。

单独运行新目标：

```powershell
cmake --build build/core-vs2026 --config Debug --target cts_adventure_client_tests --parallel 8
ctest --test-dir build/core-vs2026 -C Debug -R '^cts_adventure_client_tests$' -V
```

最后重新构建完整 Win32 游戏，并在测试通过后提交 PR（base develop，compare feature/a-core）。不要把未跟踪的无关 project-overview.md 或临时日志混入此 PR。

## 9. 下一步

A：验收新目标及全部回归；与 C 走一次正式战斗场景；审核 D 的统一冒险适配，并依据 B 已锁定的关键遗物/巨龙需求决定 G5 最小触发与伤害拦截。B：接入剩余实际内容、最终巨龙、首领奖励与局外检查点；C：立即开发正式单机闭环并接入 D 已有房间发现；D：统一网络权威冒险、房间恢复和访客奖励协议。当前阶段不修改药水命令、动态触发、最终巨龙策略或网络协议 v5，不以统一单机客户端冒充完整双人冒险。
