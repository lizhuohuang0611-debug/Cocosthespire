# 真实战斗核心网络接入（角色 D）

## 目标与范围

在不改动 A 的 `cts::battle` 规则实现与 `cts::protocol` 线上格式的前提下，把真实的 `cts::battle::BattleSystem` 接到 D 的网络会话（`HostSession` / `ClientSession`）上，并补齐面向 C（界面/冒险层）的在线客户端适配器与冒险状态交接。

- 联机时只有**房主**运行唯一权威的 `BattleSystem`；访客只提交命令并消费房主广播的快照/事件帧。
- 所有永久状态（牌组、生命上限、遗物、奖励、终局结算）由房主的 `cts::battle::GameState` 持有，网络层不重复实现规则。
- 房间使用临时局域网直连：房主监听 IP + 端口，访客直接连接该 IP + 端口；不做匹配/发现/公网服务。
- 断线策略：访客断开即中止旧战斗、恢复进房前状态；访客重连且双方再次准备后以新 `BattleId`（旧 + 1）重开；不恢复断线前指令队列，不做主机迁移。

## 新增与修改文件

| 文件 | 说明 |
|------|------|
| `Classes/Network/ProtocolConversions.h/.cpp` | `cts::protocol` 与 `cts::battle` 两套强类型值/枚举的显式双向转换，以及 `BuildResolution`（由终局快照生成 `BattleResolution`） |
| `Classes/Network/BattleCoreAdapter.h/.cpp` | 实现 `IBattleCore`，包装真实 `cts::battle::BattleSystem`；不重写任何战斗规则 |
| `Classes/Network/OnlineBattleClient.h/.cpp` | 面向 C 的 `IBattleClient` 实现：`HostBattleClient`（包装 `HostSession`，驱动主循环轮询）与 `GuestBattleClient`（包装 `ClientSession`，可直接用 host/port/room 连接） |
| `Classes/Network/HostAdventure.h/.cpp` | 冒险状态交接：持有 `cts::battle::GameState`，进房前生成 `RoomCheckpoint`，断线恢复入口，终局结算与奖励写回 |
| `Classes/Network/ClientSession.cpp` | 修复流水线未回执命令的本地序号回退；补发过时快照后的重同步请求 |
| `Classes/Network/BattleSyncTracker.cpp` | 过时快照被忽略时释放 `snapshotRequested_`，避免重同步请求卡死 |
| `tests/network/RealCoreAdapterTests.cpp` | 适配层单元测试（枚举映射、往返转换、真实核心错误/去重/中止/重开、冒险状态、同步器补帧、流水线序号） |
| `tests/network/RealCoreIntegrationTests.cpp` | 基于真实 `BattleSystem` + 真实回环 TCP 的双端联机集成测试 |

## 分层关系

```
C（场景/UI）
   │  IBattleClient
   ├── HostBattleClient ── HostSession ── IBattleCore ── BattleCoreAdapter ── cts::battle::BattleSystem
   │        │                                                                        ▲
   │        └── HostAdventure ── cts::battle::GameState（永久牌组/HP/遗物/奖励）      │
   │
   └── GuestBattleClient ── ClientSession ── 回环/局域网 TCP ─────────────────────────┘
```

- `HostSession` 负责房间、准备、命令路由、回执发送与断线检测；`HostBattleClient::Poll()` 与 `GuestBattleClient::Poll()` 需在游戏更新循环中反复调用；调用 `pollUpdates()` 取出本轮新增的 `cts::battle::BattleUpdate`（帧/回执/终止原因）。
- `HostAdventure::StartRoomBattle(...)` 在开战前记录 `RoomCheckpoint`（进房前玩家状态、牌组、已完成房间、房间种子与遭遇），再调用真实核心 `beginBattle`。
- 访客断线时 `HostSession` 回调适配器工厂，`HostAdventure::RestoreForDisconnect` 取消旧战斗并在 `GameState` 中以新 `BattleId` 建立恢复战斗；旧 `BattleId` 的命令由核心按 `WrongBattle` 拒绝，旧命令不进入新局。
- 终局：`HostAdventure::ApplyTerminal(hostSnapshot)` 把真实终局写回 `GameState`（HP、胜负、已完成房间），并按 `BattleId` 幂等；奖励通过 `ChooseReward` 按席位一次性写入永久牌组；访客侧使用同一终局快照。
- 枚举转换逐项 `switch` 映射（`BattlePhase`、`BattleOutcome`、`CardZone`、`DamageKind`、`TargetDomain`、`IntentKind`、`CommandState`、`CommandError`、`BattleStopReason`、`SetupError`），未做盲目 `static_cast`。

## 用法（临时局域网直连）

房主侧：创建监听套接字后构造 `HostSession`（绑定房间号与显示名），把 `HostSession::Port()` 和本机局域网 IP 告诉访客；用 `HostBattleClient` 轮询会话并读取 `pollUpdates()`，用 `HostAdventure` 管理冒险状态。

访客侧：`GuestBattleClient(host, port, roomId, displayName)` 直接连接；调用 `StartJoin()` → 收到加入成功后 `SendReady(true)`；在循环中 `Poll()` 并读取 `pollUpdates()`。房主在双方准备后由 `HostAdventure::StartRoomBattle` 开局。

## 实际编译与测试结果

环境：Windows 11，Visual Studio 2026（MSVC），`-A Win32`，`-DCTS_BUILD_GAME=OFF`，`/W4 /utf-8`，无新增警告。Debug 与 Release 均构建并运行：

| 测试目标 | Debug | Release |
|----------|-------|---------|
| `cts_protocol_tests` | 35 PASS / 0 FAIL | 35 PASS / 0 FAIL |
| `cts_network_tests`（含既有 FakeBattleCore 测试） | 623 PASS / 0 FAIL | 623 PASS / 0 FAIL |
| `cts_core_tests`（A 的既有测试回归） | 364 PASS / 0 FAIL | 364 PASS / 0 FAIL |
| `cts_real_network_tests` | 15 PASS / 0 FAIL | 15 PASS / 0 FAIL |

`cts_real_network_tests` 的 15 项包含 6 项适配器单元检查和 9 项真实核心联机场景：

1. 双人开局：双方手牌/能量相互独立、初始抽牌与敌人意图事件正确。
2. 房主/访客交替出牌：共享同一权威状态，回执只路由给对应席位。
3. 重复命令：房主缓存重发与访客未确认前重发均不重复扣费、扣血或抽牌，且不产生新帧。
4. 双方结束回合与取消结束回合，回合推进并执行敌人行动。
5. 战斗中选择：待选择输入、空选择非法回应拒绝且不推进版本、非选择命令返回 `WaitingForChoice`、合法回应恢复并结算状态。
6. 双端快照、版本、事件与帧编码逐字节一致。
7. 队友死亡后击杀敌人触发复活与胜利；房主 `GameState` 记录终局、奖励选择幂等、已完成房间更新。
8. 访客断线：中止旧战斗、恢复进房前状态，重连并双方准备后以新 `BattleId` 满状态重开。
9. 旧 `BattleId` 命令被拒绝（房主与访客两侧），且本地命令序号回退后新命令从 1 正常接受。
10. 多条未确认命令连续流水线序号正确；规则拒绝也占用序号；后续合法命令保持连续。

## 已知限制与未验证事项

- `third_party/cocos2d-x` 子模块在当前检出的工作区为空，`CTS_BUILD_GAME=ON` 的完整游戏构建**未验证**；已在顶层 `CMakeLists.txt` 的 `CocosTheSpire` 目标上链接 `cts_network`、`cts_protocol`，供 C 集成时使用。
- 游戏主循环/场景接入（在更新循环中驱动 `Poll`、UI 绑定）需要与 C 联调，本分支只提供 C 侧适配接口与测试。
- 真实跨机器局域网、丢包、高延迟、NAT 穿透**未验证**；本机回环测试覆盖逻辑正确性。
- 仅提供 IP + 端口直连，不含房间发现/匹配服务器、断线重连超时与心跳超时策略、主机迁移。
- POSIX 分支未在 Linux/macOS 编译验证。
