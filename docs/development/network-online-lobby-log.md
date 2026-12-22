# D 联机大厅接入与房主冒险权威记录

## 完成内容

### 1. 房主唯一权威记录：`AdventureRun`
- `AdventureRun::StartedSetup()` 返回最近一次成功开战时实际装配的 `BattleSetup`（含玩家 HP/牌组/遗物/待选奖励与解析后的 encounter）。
- `AdventureRun::StartBattle` 记录实际入场配置；`Cancel` 与 `CompleteBattle` 清空该记录。
- `IBattleCore::StartedSetup()` 增加带默认实现的虚函数；`HostSession::LaunchBattle` 在核心启动成功后向访客下发核心实际装配的 `BattleSetup`，若核心返回的场次号不一致则中止开战。
- 新增 `AdventureRunBattleCore` / `AdventureRunHost`：
  - `StartRoomBattle(HostSession&, BattleId, seed)` 借用一局 `AdventureRun` 作为房主权威记录，入口检查点使用 `AdventureRun::Checkpoint()`，恢复工厂使用递增的新 `BattleId` 与入口基线。
  - 断线中止经 `AdventureRun::Cancel` 产生真实 `RoomAborted` stop，永久资源不变；重连后以新 `BattleId` 同 seed 从入口恢复，旧场次命令按 `WrongBattle` 失效。
  - `Finish()`、`OpenCards()`、`ChooseCard()` 透传到 `AdventureRun`，支持真实终局写回与双方各选一次奖励牌。

### 2. 协议回归（当前版本 v8）
- `ProtocolCodecTests` 新增：
  - 含 `EnemyView.phase=2`、`ChoiceView.rule=TargetDomain::OwnDiscard`、`cardOptions`、`EnergyGainedEvent`、`HpHealedEvent`、三种 `DamageKind` 的 `DamageAppliedEvent`、`EnemyPhaseChangedEvent` 的整帧编码→解码→重编码字节一致与逐字段断言。
  - 4 个新增 `TargetDomain` 的编码/解码往返。
  - 本次将协议版本升到 v8（合并远端药水槽位 / 卡面感染同步与联机冒险动作 / 只读状态消息），拒绝与旧客户端混用。

### 3. 联机大厅控制器与界面
- 新增 `cts::network::OnlineLobby`（不依赖 Cocos）：
  - 房主：`StartHost`（监听 `0.0.0.0:0`、生成房间号、启动 `RoomDiscoveryHost`、可注入真实 `IBattleCore`）、`ReadyHost`、`PollHost`、`StopHost`、`HostRoomState`、`BothReady` 等；未注入核心时使用仅大厅占位核心，拒绝开战。
  - 客机：`StartDiscovery`、`RefreshRooms`、`Rooms`、`JoinRoom`、`JoinDirect`、`ReadyGuest`、`LeaveGuest`、`GuestJoined`、`GuestRoomState`、`GuestClient` 等。
  - 加入拒绝原因映射中文提示；已加入后检测到房主断开时给出“与房主的连接已断开”。
- 新增 Cocos 场景 `Classes/Scenes/OnlineScene.cpp`：
  - 房主面板：创建房间、准备/取消准备、解散房间，展示房间号、TCP 端口、UDP 发现端口、访客加入状态。
  - 访客面板：搜索/刷新局域网房间、房间列表按钮点击加入、准备/取消准备、离开房间、状态与错误提示。
  - 手动直连兜底：键盘输入 `地址/端口/房间号` 回车连接。
  - 每帧 `OnlineLobby::Poll()` 刷新界面；进入联机战斗时保留连接，返回主菜单/放弃本局时关闭所有连接（由共享单例 `OnlineGame` 管理）。
- 接线：`Scenes.h` 增加 `CreateOnlineScene()`，`SceneRouter::GoToOnline()`，主菜单“联机合作”按钮跳转联机场景，根 `CMakeLists.txt` 加入 `OnlineScene.cpp`。

### 4. 联机开战与第一场联机战斗接入
- `OnlineLobby` 新增 `StartAdventureHost`、`StartAdventureBattle`、`HostClient`、`HostAdventureHost`、`HostRun`、`HostBattleStarted`、`GuestBattleStarted` 等接口：
  - 房主创建房间时默认以双方铁甲角色生成 `AdventureRun`（`GenerateStageMap(1, seed)`），进入第 1 层首个怪物节点，再构造 `AdventureRunHost` 与 `AdventureRunBattleCore` 交给 `HostSession`。
  - 仅当双方都准备且当前没有进行中的战斗时，`StartAdventureBattle` 才调用 `AdventureRunHost::StartRoomBattle` 开战并同步权威 `BattleSetup`。
- 新增 `Classes/Common/OnlineGame.*` 单例，让 `OnlineScene` 与联机 `BattleScene` 共享同一个 `OnlineLobby`；从大厅进入战斗场景时不再关闭房间连接，只在返回主菜单或放弃本局时 `Reset()`。
- 新增 `Classes/Integration/OnlineBattleView.*`，把 `IBattleClient` 的最新帧与卡牌定义转换为战斗界面使用的 `IBattleViewClient`。
- 扩展 `BattleFacadeAdapter`、`BattleViewState`、`IBattleFacade`：
  - 支持指定本地 `battle::PlayerId`、每帧 `Poll()` 与递增 `Revision()`，按本地玩家选择 `PlayerView`，队友实体映射为 `-1`。
  - 新增 `AllyView`（生命、格挡、是否已结束回合等）与 `PendingChoiceView.read_only`；队友持有待选效果时本地只读显示“等待队友做出选择...”。
- `BattleScene` 新增 `CreateOnline()` / `CreateOnlineBattleScene()` 联机分支：
  - 联机分支不依赖 `GameSession`，通过 `OnlineGame` 共享的 `OnlineLobby` 创建房主或访客的在线视图，每帧轮询大厅与适配器，按 `Revision()` 刷新。
  - 房主显示“你（房主）”，访客显示“你（访客）”，新增“队友”信息条；出牌/结束回合/待选效果通过权威端同步，双方都结束回合后进入下一回合。
  - 联机终局显示胜利/失败横幅，房主调用 `AdventureRunHost::Finish()`，1.8 秒后双方清理连接并返回主菜单；暂停菜单“放弃本局”走同一返回路径。
- `OnlineScene` 房主面板新增“开始冒险”按钮（仅双方准备后启用），访客端检测到开战后自动进入联机战斗场景。
- 接线：`Scenes.h` 增加 `CreateOnlineBattleScene()`，`SceneRouter::GoToOnlineBattle()`，根 `CMakeLists.txt` 加入 `OnlineGame` 与 `OnlineBattleView`。

### 5. 测试
新增/扩展 CTest 目标：
- `cts_adventure_online_tests`：
  - 权威 `BattleSetup` 与访客 `CurrentSetup()` 逐字节一致；断线产生 `RoomAborted`、永久资源不变；重连后新场次（101）状态重置、旧命令 `WrongBattle`、新命令可推进。
  - 真实打完双人怪物战 Victory，`Finish()` 只结算一次并写回金币，双方选牌奖励各生效一次并标记 `battleCleared`。
- `cts_online_lobby_tests`：
  - 真实回环 UDP 发现房间字段、点击加入、双方准备、`BothReady`、房主关闭后客机报错。
  - 手动直连成功、错误房间号得到 `RoomNotFound` 与中文提示、非法直连参数拒绝。
  - 新增联机开战用例：未准备不能开战；真实 UDP 发现+加入+准备后 `StartAdventureBattle()` 成功；双方收到同一 `BattleId` 快照与客机权威入场配置；通过 `OnlineBattleView` + `BattleFacadeAdapter` 验证双方本地手牌、生命与队友视图；房主结束回合后客机看到队友已结束；访客结束回合后双方推进到第 2 回合且访客 `Revision()` 增长。

全量本地回归（Win32 / VS 2026 / Debug，`CTS_BUILD_GAME=ON`）：
- 完整 `CocosTheSpire.exe` 编译通过（0 errors；仅有 Cocos 预编译库 LNK4099 链接警告）。
- 60 个 CTest 用例全部通过（`cts_core_tests`、`cts_protocol_tests`、`cts_network_tests`、`cts_real_network_tests`、`cts_content_network_tests`、`cts_adventure_client_tests`、`cts_adventure_online_tests`、`cts_full_run_tests`、`cts_online_lobby_tests` 等 EXIT=0）。

## 未完成 / 限制
- 联机整局地图、战斗、奖励、事件、商店与阶段推进已接通；但双方固定使用铁甲角色，商店药水满栏时尚未提供替换选择界面，地图/战斗断线重连界面与访客动作被拒的细粒度提示仍不完整。
- 两机 LAN 与双窗口真实 Cocos 游戏进程的点击验收尚未进行（仅本机回环 TCP/UDP 自动测试与编译验证）；联机界面布局、动画和终局/整局场景视觉效果未经人工核对。

### 6. 整局联机冒险状态机与界面（本次新增）
- 新增 `Classes/Network/OnlineAdventure.h/.cpp`：
  - `OnlineAdventureFlow` 以房主 `AdventureRun` 为唯一权威，管理地图投票、战斗待开、战后选牌、精英/宝箱/首领遗物、火堆、事件投票与事件卡、商店买卖/删牌/离开、阶段推进与最终胜负。
  - 地图投票：双方选择同一可用节点时进入该节点；不同时由房主独立随机流二选一并广播同一结果；所有永久资源、金币、卡组、HP 与地图状态只在房主侧修改。
  - 新增 `AdventureAction` / `AdventureState` 原始字节负载的编解码，所有视图字段带长度上限校验，并通过 `OnlineLobby` 以协议 v8 广播。
- `OnlineLobby` 接入 `OnlineAdventureFlow`：
  - 新增 `StartAdventure()`、`HostAdventureStarted()`、`GuestAdventureStarted()`、`AdventureView()`、`SubmitAdventureAction()`、`FinishAdventureBattle()`；房主启动后进入地图而不是直接开第一层战斗。
  - 房主轮询时排空访客动作、推进 flow、按 `Revision()` 变化广播只读视图，并在 flow 产生待开战斗时调用 `AdventureRunHost::StartRoomBattle`。
  - `HostSession::StartAdventureBattleLocal` 在双方已在房间时自动准备双方后开战，避免地图战斗因准备状态卡住。
- 新增 `Classes/Scenes/OnlineMapScene.cpp` 与 `SceneRouter::GoToOnlineMap()`：
  - 每 0.1 秒轮询大厅；按 `Revision()` 变化重建界面；收到开战状态后跳转联机战斗场景。
  - 覆盖地图节点投票、奖励选牌/跳过、遗物选择、首领遗物、火堆（休息/升级/删除牌）、事件投票与事件卡、商店买牌/买药水/买遗物/删牌/离开、最终胜负返回主菜单。
- `OnlineScene` 开始冒险后进入联机地图；访客收到 `GuestAdventureStarted()` 状态后自动进入；`BattleScene` 联机战后由房主调用 `FinishAdventureBattle()` 并返回联机地图（放弃本局仍重置连接返回主菜单）。
- 双人怪物规则与队友显示此前已完成接入：普通怪物使用 duo HP 倍率，单体/交替意图按站位与回合交替目标；战斗界面显示队友生命、格挡、状态与准备情况。

### 7. 自动化测试与实机测试可行性
- `cts_online_lobby_tests` 扩展：
  - 在真实回环 TCP/UDP 的两套 `OnlineLobby` 上验证开始冒险进入地图、同路线投票进入同一节点；校验 `StartedSetup()` 与实际敌人快照的 duo HP 倍率、首轮单体意图目标数量与站位交替。
  - 自动机器人通过 `BattleFacadeAdapter` 在真实联机战斗中出牌、选目标、结束回合直至胜利；由房主结算并完成双方奖励选牌回到地图，再验证下一层冲突路线随机二选一且两端一致。
  - 直接把 `OnlineAdventureFlow` 与双人 200 HP 测试构筑的真实 `AdventureRun`/战斗核心联动，连续通过地图、战斗、奖励、事件、事件卡、商店、火堆、宝箱、精英/首领遗物、三个首领阶段推进直到击败最终巨龙，覆盖整局四阶段流程与视图编解码往返。
- 全量回归（Win32 / VS 2026 / Debug，`CTS_BUILD_GAME=ON`）：完整 `CocosTheSpire.exe` 编译通过，60 个 CTest 全部通过（约 31 秒）。
- 真实 GUI 进程实机自动化评估：`CocosTheSpire.exe` 可正常启动，但窗口类为 GLFW30、界面为 OpenGL 自绘，UIA 无子控件且最小化窗口无法截图；要自动化双窗口只能依赖桌面像素截图与前台点击，易受焦点/分辨率/动画时序影响，未纳入 CTest。当前“本地自动化实机联机测试”以真实回环协议栈 + 真实战斗核心的 C++ 集成测试形式落地，双机局域网与双窗口人工点击验收仍需单独进行。

