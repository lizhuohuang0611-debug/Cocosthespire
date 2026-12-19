# 通信模块（角色 D）阶段说明

分支：`feature/d-network`（基于 `develop` `70d6799`）  
归属：`Classes/Protocol/`、`Classes/Network/`、`tests/protocol/`、`tests/network/`，以及根 `CMakeLists.txt` 中对应的 `add_subdirectory`。

## 本次完成内容

- 协议层（`cts::protocol`）：强类型消息与值定义（`WireTypes.h`）、小端二进制读写（`BinaryWriter`/`BinaryReader`）、14 种消息的编解码（`Codec.h/.cpp`）、流式分帧解码（`FrameDecoder`）。
- 传输层（`cts::network`）：非阻塞跨平台 TCP 套接字（`TcpSocket`，Windows Winsock2 / POSIX）、带发送缓冲与半包粘包处理的 `FramedConnection`。
- 房间层：`RoomStateMachine` 实现 Lobby / Starting / InBattle / Closed、加入校验（RoomNotFound / RoomFull / RoomInProgress / InvalidName）、双席位准备与开局条件、中止与结束回大厅、修订号递增。
- 会话层：
  - `HostSession`：接受单个访客、处理加入/准备/命令/快照请求/Ping、向对应席位分发回执、广播权威帧、终局回大厅、访客断线时中止旧战斗并按 `RoomCheckpoint` 生成新 `BattleId` 的恢复战斗，等双方重新准备后自动开场。
  - `ClientSession`：加入房间、发送准备、分配并维护从 1 开始的 `ClientSequence` 与 `CommandId`、原样重发未回执命令（`Resend`）、采纳回执中的 `nextExpectedSequence`（身份/战斗校验失败时回退）、按 `BattleVersion`/`EventSequence` 同步并去重、发现事件缺口自动请求完整快照并以 `snapshot.lastEvent` 重建基准。
- 战斗核心接口：`Classes/Network/BattleCore.h` 定义 `IBattleCore`（Start / Submit / Snapshot / Abort）及 `BattleStartResult`、`RestoreBattleFactory`，与 `docs/architecture/module-contracts.md` §4/§5 的语义一致，未改动 A 的接口与实现。
- 测试：协议编解码测试（`tests/protocol`）与网络测试（`tests/network`）。网络测试含房间状态机单元测试、同步跟踪器单元测试，以及基于内存测试替身 `FakeBattleCore` 和本机回环 TCP 的会话集成测试（双客户端、原始字节对端、脚本化服务端模拟丢事件等场景）。

## 目录与文件

| 路径 | 说明 |
|------|------|
| `Classes/Protocol/WireTypes.h` | 协议消息、命令、快照、事件、结果等值类型与枚举 |
| `Classes/Protocol/BinaryWriter.*` / `BinaryReader.*` | 小端字节序读写、边界校验、限额常量 |
| `Classes/Protocol/Codec.*` | 帧头（`CTSP` + 版本 u16 + 类型 u16 + 载荷长度 u32）、消息编码/解码、`FrameDecoder` |
| `Classes/Network/TcpSocket.*` | 非阻塞 TCP；`Listen` 端口 0 分配临时端口，`Connect` 有限超时 |
| `Classes/Network/FramedConnection.*` | 发送队列 + 收包解码；对端关闭、协议错误、I/O 错误状态 |
| `Classes/Network/RoomStateMachine.*` | 房间与准备状态机 |
| `Classes/Network/BattleSyncTracker.*` | 客户端快照版本/事件序号跟踪、缺口检测与快照重建 |
| `Classes/Network/BattleCore.h` | `IBattleCore` 及配套结构（供 A 适配器实现） |
| `Classes/Network/HostSession.*` | 房主端会话 |
| `Classes/Network/ClientSession.*` | 访客端会话 |
| `tests/protocol/*` | 编解码与分帧测试（35 项检查） |
| `tests/network/RoomStateMachineTests.cpp` | 房间状态机测试 |
| `tests/network/BattleSyncTrackerTests.cpp` | 同步跟踪器测试 |
| `tests/network/SessionIntegrationTests.cpp` | 回环 TCP 会话集成测试（13 个场景） |
| `tests/network/FakeBattleCore.*` | 测试用战斗核心替身（不进入正式游戏构建） |

## 契约要点在本模块中的落点

- **序号与去重**：访客与房主席位各自 `ClientSequence` 从 1 开始；房主通过 `IBattleCore::Submit` 传入连接绑定的认证席位（访客恒为 `kGuestPlayer`，不信任信封里的 `claimedPlayer`）。去重、序号、房主总顺序、规则拒绝的语义由核心契约负责，测试替身覆盖了 `WrongPlayer`、`SequenceGap`、`StaleSequence`、`CommandIdConflict`、`FutureVersion`、`WrongRound`、`InvalidTarget`、`InsufficientEnergy`、`CardNotInHand`、`InvalidChoice`、`WaitingForChoice`、`NotReady`、`BattleClosed` 等路径；会话层依据回执的 `nextExpectedSequence` 推进或回退本地序号，重发旧回执不会使本地序号回退。
- **状态同步**：帧按 `BattleVersion` 单调应用并忽略旧版本；事件按 `EventSequence` 排序、去重，发现缺口时不播放缺口后事件，自动发送 `SnapshotRequestMessage` 并在收到 `SnapshotResponseMessage` 后用 `lastEvent` 重建基准。重同步请求未返回前不会重复请求。
- **访客断线恢复**：战斗中访客断开时房主调用 `core->Abort(oldBattle, RoomAborted)`，在本地产生 `stopped` 更新，并用 `RestoreBattleFactory(checkpoint, oldBattle + 1)` 预生成恢复配置；房间回到 Lobby 且保留房主准备状态。访客重新加入并双方准备后 `HostSession` 重新调用 `BeginStart` / `MarkBattleStarted` 并启动新战斗。旧战斗的 `BattleId` 指令与旧 `ChoiceRequestId` 在新战斗中由核心按 `WrongBattle` / `InvalidChoice` 拒绝。
- **终局**：快照出现 `outcome` 后房主停止活跃战斗、房间回到 Lobby 保留访客并清空准备状态，本局 `BattleResolution` 只交给房主侧应用层；B/A 的冒险状态写回需按 `BattleId` 幂等处理，本模块不重复结算。

## 测试替身与真实核心的差异（待集成时替换）

`FakeBattleCore` 只实现通信测试所需的最小子集：固定牌组映射（手牌按牌库顺序前 5 张，费用 = 牌库下标 + 1）、定义 77 的牌进入待选择、普通牌造成 5 点伤害、敌人每回合对首个存活玩家造成 2 点伤害、能量每回合 3、玩家实体 100+序号、敌人实体 900。它用于验证序列化、房间/准备、命令传输、回执路由、去重/顺序、事件同步、断线恢复等网络语义，**不代表** A 的真实战斗规则。

当前 `Classes/Core` 中尚无 `IBattleCore` 所对应的完整 `BattleSystem`（公开的快照、事件、命令、快照版本发布与读档恢复接口）。接入真实核心时需要新增一个适配器类实现 `IBattleCore`：

1. `Start(BattleSetup)`：把协议 `BattleSetup` 转为 `cts::battle` 的开战配置并生成开局快照/事件帧；已开局等错误映射到 `SetupError`。
2. `Submit(authenticated, CommandEnvelope)`：按契约 §5 顺序执行认证（`claimedPlayer == authenticated`）、战斗 ID、命令去重台账、连续序号、轮次/版本校验，再转换为真实核心的出牌/结束回合/取消准备/回应选择命令；把核心事件/快照转换为 `BattleEvent`/`BattleFrame`，回执映射为 `CommandResult`（`state`、`error`、`order`、`nextExpectedSequence`、`version`、`pendingChoice`）。
3. `Snapshot()`：由真实核心只读视图构造 `BattleSnapshot`（`lastEvent` 为已发布的最大事件序号）。
4. `Abort(battle, reason)`：中止并将核心标记为非活跃，供旧战斗失效与访客重连开新局。

## 实际编译与测试结果

环境：Windows 11，Visual Studio 2026（MSVC 19.51），CMake 生成器 `Visual Studio 18 2026`，`-A Win32`，`-DCTS_BUILD_GAME=OFF`，`/W4` 零警告。

```bash
cmake -S . -B build/win32-vs2026 -G "Visual Studio 18 2026" -A Win32 -DCTS_BUILD_GAME=OFF
cmake --build build/win32-vs2026 --config Debug --target cts_protocol_tests cts_network_tests cts_core_tests
```

Debug 与 Release 均已构建并运行：

| 测试目标 | 结果（Debug / Release） |
|----------|------------------------|
| `cts_protocol_tests` | 35 项 PASS，0 FAIL / 同左 |
| `cts_network_tests` | 623 项 PASS，0 FAIL（RoomStateMachine 0 失败、BattleSyncTracker 0 失败、SessionIntegration 0 失败）/ 同左 |
| `cts_core_tests`（既有 A 测试回归） | 150 项 PASS / 同左 |

修复过程中发现并修复的问题：

- `TcpSocket::Connect` 原先在未赋值的 `connected` 上等待可写，导致本机回环连接总是失败；改为直接在候选原生套接字上等待可写。
- `HostSession` 对超出席位的新连接发送 `RoomFull` 后立即关闭会因未读加入请求触发 RST 使回执丢失；关闭前先读取丢弃已到达数据。
- 访客断线恢复路径原先未调用 `room_.BeginStart()`，`MarkBattleStarted` 返回 `WrongPhase` 导致恢复战斗无法自动开场；已补齐。
- `HostSession::LaunchBattle` 先由核心 `Start` 再通知访客并标记房间，核心拒绝开场时回退 Lobby 且不向访客发送开战消息。
- 访客重复加入（已加入后再次发送加入请求）按断线统一处理，避免战斗悬挂。

## 尚未验证 / 待集成事项

- 未接入真实 `BattleSystem`（A 的公开快照/命令/事件接口尚未落地），因此真实卡牌规则、状态效果、意图、随机种子、读档恢复的具体数据转换未验证；当前全部网络语义由 `FakeBattleCore` + 本机回环 TCP 验证。
- 未接入 Cocos2d-x 游戏进程、UI/场景（C）和真实联机启动流程；`CTS_BUILD_GAME=ON` 的完整构建未验证。
- 未验证跨机真实局域网/公网、NAT、丢包与高延迟下的表现；未实现断线重连超时、心跳超时检测和主机迁移策略（契约未要求，需团队确认）。
- 未实现房间号发现/匹配服务器；房主与访客通过外部方式交换地址与端口，目前由宿主应用传入监听套接字（测试使用 `127.0.0.1:0`）。
- 跨平台 POSIX 分支代码未在 Linux/macOS 上实际编译测试。

## 需要李欣桐确认的集成问题

1. 真实核心适配器的负责人与接口归属：A 已在 `develop` `70d6799`（PR #13）提供 `Classes/Core/Contracts/BattleSystem.h` 与 `BattleProtocol.h`，本分支尚未接入；适配代码放在 `Classes/Network/`（D 维护）还是 `Classes/Core/`（A 维护）待确认。
2. 访客断线后的恢复策略：当前实现为房主自动中止旧战斗、等待访客重连（同一房间号、同一房主进程）、新 `BattleId = 旧 + 1` 后自动开场；是否需要宽限期、重连令牌或放弃房间的界面流程。
3. 终局 `BattleResolution` 的消费方：目前只交给房主侧应用层；访客侧是否只依赖终局快照与事件，还是也需要收到结算数据（若需要，可在协议中增加专用消息）。
4. 房间号、主机地址与端口的传递方式（大厅/直连/发现服务）以及是否需要密码或房间列表。


## 后续更新：真实战斗核心接入

`docs/development/network-real-core-integration.md` 记录了接入真实 `cts::battle::BattleSystem` 后的实现：`ProtocolConversions`、`BattleCoreAdapter`、`OnlineBattleClient`（`HostBattleClient` / `GuestBattleClient`）、`HostAdventure`（`GameState` + `RoomCheckpoint` 断线恢复与终局结算），以及 `cts_real_network_tests` 的 15 项检查。上文“尚未接入真实 `BattleSystem`”的描述仅代表该次提交时的状态；网络层现有 FakeBattleCore 与真实核心两套测试并行保留。

## 后续更新：局域网 UDP 房间发现

`docs/development/network-lan-discovery.md` 记录了新增的 UDP 局域网房间发现：`DiscoveryTypes` / `DiscoveryCodec`（独立于 CTSP 的 CTSD 协议 V1）、`UdpSocket`、`RoomDiscoveryHost` / `RoomDiscoveryClient`，以及 D1/D2/D3 测试结果和对 C 的接口、调用顺序与未完成的两机实测限制。上文“未实现房间号发现/匹配服务器”的描述仅代表早期状态，手动直连仍保留为兜底。
