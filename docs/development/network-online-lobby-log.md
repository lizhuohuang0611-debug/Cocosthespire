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

### 2. 协议 v5 回归
- `ProtocolCodecTests` 新增：
  - 含 `EnemyView.phase=2`、`ChoiceView.rule=TargetDomain::OwnDiscard`、`cardOptions`、`EnergyGainedEvent`、`HpHealedEvent`、三种 `DamageKind` 的 `DamageAppliedEvent`、`EnemyPhaseChangedEvent` 的整帧编码→解码→重编码字节一致与逐字段断言。
  - 4 个新增 `TargetDomain` 的编码/解码往返。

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
- 35 个 CTest 用例全部通过（`cts_core_tests`、`cts_protocol_tests`、`cts_network_tests`、`cts_real_network_tests`、`cts_content_network_tests`、`cts_adventure_client_tests`、`cts_adventure_online_tests`、`cts_full_run_tests`、`cts_online_lobby_tests` 等 EXIT=0）。

## 未完成 / 限制
- 当前只接通联机大厅到第一层第一场怪物战斗；战斗结束后双方直接返回主菜单，尚未接入联机地图移动、奖励选牌、事件、商店、药水同步。
- 双方固定使用铁甲角色；联机战斗中途断线/重连的界面提示与恢复流程尚未接到 `BattleScene`；访客异步命令被权威端拒绝的错误回执尚未单独提示。
- 两机 LAN 与双窗口真实 Cocos 游戏进程的点击验收尚未进行（仅本机回环 TCP/UDP 自动测试与编译验证）；联机界面布局、只读选择面板与终局返回的视觉效果未经人工核对。
