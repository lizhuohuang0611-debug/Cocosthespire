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
  - 每帧 `OnlineLobby::Poll()` 刷新界面；离开场景时关闭所有连接。
- 接线：`Scenes.h` 增加 `CreateOnlineScene()`，`SceneRouter::GoToOnline()`，主菜单“联机合作”按钮跳转联机场景，根 `CMakeLists.txt` 加入 `OnlineScene.cpp`。

### 4. 测试
新增 CTest 目标：
- `cts_adventure_online_tests`：
  - 权威 `BattleSetup` 与访客 `CurrentSetup()` 逐字节一致；断线产生 `RoomAborted`、永久资源不变；重连后新场次（101）状态重置、旧命令 `WrongBattle`、新命令可推进。
  - 真实打完双人怪物战 Victory，`Finish()` 只结算一次并写回金币，双方选牌奖励各生效一次并标记 `battleCleared`。
- `cts_online_lobby_tests`：
  - 真实回环 UDP 发现房间字段、点击加入、双方准备、`BothReady`、房主关闭后客机报错。
  - 手动直连成功、错误房间号得到 `RoomNotFound` 与中文提示、非法直连参数拒绝。

全量本地回归（Debug Win32，`CTS_BUILD_GAME=OFF`）：
`cts_core_tests`、`cts_protocol_tests`、`cts_network_tests`、`cts_real_network_tests`、`cts_content_network_tests`、`cts_adventure_client_tests`、`cts_adventure_online_tests`、`cts_online_lobby_tests` 全部 EXIT=0。

## 未完成 / 限制
- 当前环境没有 `third_party/cocos2d-x` 源码，Cocos 游戏目标未配置/编译；`OnlineScene.cpp` 及主菜单接线未经过编译器验证，仅按现有场景 API 与约定编写。
- 药水命令/库存、访客奖励/地图/商店/事件选择的协议与同步尚未实现；当前协议仍只有 14 种 CTSP 消息，联机场景只完成大厅、发现、加入、准备与错误反馈，不发起真实联机战斗。
- 两机 LAN 与真实 Cocos 游戏进程验收未进行（仅本机回环 TCP/UDP 自动测试）。
