# 局域网 UDP 房间发现（成员 D）

> 目标：在现有 TCP 双人联机基础上增加 UDP 局域网房间搜索与候选房间缓存，使客机无需手动输入 IP、端口和房间号即可在大厅发现并点击加入房间。
>
> 范围：UDP 发现协议 V1、UDP 套接字封装、房主响应/客机查询与缓存服务、接入现有 TCP 加入流程及测试。不包含公网匹配、NAT 穿透、跨网段自动发现、三人及以上联机、主机迁移和 Cocos2d-x 大厅界面（C 负责）。

## 1. 新增文件与职责

| 文件 | 职责 |
| --- | --- |
| `Classes/Protocol/DiscoveryTypes.h` | 发现协议 V1 常量（magic、版本、默认 UDP 端口 37020、512 字节上限等）、消息/阶段/解码状态枚举与值类型 |
| `Classes/Protocol/DiscoveryCodec.h/.cpp` | 查询/响应报文的编码、解码与合法性校验（小端整数、UTF-8、长度、尾部多余字节） |
| `Classes/Network/UdpSocket.h/.cpp` | IPv4 UDP RAII 封装（非阻塞 bind/sendto/recvfrom、would-block 处理、无地址复用）与本机 IPv4/广播地址枚举 |
| `Classes/Network/RoomDiscovery.h/.cpp` | `DiscoveredRoom`、`RoomDiscoveryConfig`、`RoomDiscoveryHost`（房主响应限流）、`RoomDiscoveryClient`（定时/手动查询、缓存去重、TTL、排序） |
| `tests/protocol/DiscoveryCodecTests.cpp` | D1 协议编解码与边界测试，加入既有 `cts_protocol_tests` |
| `tests/network/DiscoveryTests.cpp` | D2 UDP/发现服务/缓存/生命周期测试，加入既有 `cts_network_tests` |
| `tests/network/RealCoreDiscoveryTests.cpp` | D3 发现 → 真实 TCP → 真实 Core 战斗端到端测试，加入既有 `cts_real_network_tests` |

`Classes/Protocol/CMakeLists.txt` 与 `Classes/Network/CMakeLists.txt` 已注册新增源码；Windows 上 `cts_network` 额外链接 `iphlpapi` 以枚举网卡和掩码。所有测试均位于既有测试可执行文件中，沿用已有 `add_test` 注册，未新增外部依赖。

## 2. 发现协议 V1

发现报文完全独立于现有 `CTSP` TCP 帧协议；不修改任何既有战斗消息。所有多字节整数为小端序，字符串为 UTF-8 原始字节，禁止直接发送结构体内存。

| 偏移（Query） | 字段 | 长度 | 约束 |
| --- | --- | --- | --- |
| 0 | magic | 4 | ASCII `CTSD` |
| 4 | version | u16 | 固定 1 |
| 6 | type | u8 | 1=Query，2=Reply |
| 7 | queryId | u64 | 非零；Reply 原样回显 |

Query 总长固定 15 字节。Reply 在公共 15 字节之后依次追加：

| 字段 | 类型 | 约束 |
| --- | --- | --- |
| roomId | u64 | `protocol::RoomId` 数值 |
| tcpPort | u16 | 1–65535，取房主 `HostSession::Port()` 实际值 |
| playerCount | u8 | 1–2，取房主实时 `RoomState` |
| maxPlayers | u8 | 固定 2 |
| roomPhase | u8 | 0=Lobby，1=Starting，2=InBattle；不发布 Closed |
| roomName | u16 字节长度 + 内容 | UTF-8，最多 64 字节 |
| hostName | u16 字节长度 + 内容 | UTF-8，最多 64 字节 |

校验与错误处理：

- 完整报文最长 512 字节；截断、超长、未知 magic/版本、未知类型、非法字段（queryId=0、端口 0、人数越界、maxPlayers≠2、阶段越界）、名称超长、非法 UTF-8 和尾部多余字节均被拒绝并直接丢弃，不创建缓存条目、不崩溃。
- `DiscoveryDecodeStatus` 区分 `TooShort`、`TooLong`、`InvalidMagic`、`UnsupportedVersion`、`InvalidType`、`InvalidLength`、`InvalidField`、`InvalidUtf8`。失败时不修改输出对象。
- UTF-8 校验拒绝过长编码、代理区、截断序列和超过 U+10FFFF 的码点。
- 发现层不提供 Closed 阶段：房间关闭（`HostSession` 无有效监听端口或 `RoomPhase::Closed`）时房主直接停止回应，客机依靠 TTL 自动移除旧条目。

## 3. 默认参数与行为

定义在 `RoomDiscoveryConfig` 中，均可注入覆盖（测试使用临时端口、短周期和注入时钟）：

| 配置 | 默认值 | 说明 |
| --- | --- | --- |
| `bindAddress` | `0.0.0.0` | 绑定地址；测试使用 `127.0.0.1` |
| `discoveryPort` | 37020（`kDiscoveryDefaultUdpPort`） | 房主绑定的固定 UDP 发现端口；0 表示临时端口，测试可读取 `RoomDiscoveryHost::Port()`；须与 C 同步 |
| `queryTargets` | 空 | 为空时向 `255.255.255.255` 和各启用 IPv4 网卡按掩码计算的子网定向广播发送；测试注入 `127.0.0.1` |
| `queryInterval` | 1000 ms | 自动查询周期；`Start()` 后立即查询 |
| `refreshMinInterval` | 250 ms | 手动刷新最短间隔；重复 `Refresh()` 在 `Poll()` 中合并节流，不清除仍有效房间 |
| `roomTtl` | 4000 ms | 自最后一次合法回复的 `steady_clock` 时间起过期；`Rooms()` 也会过滤过期条目 |
| `queryLifetime` | 4000 ms | 近期 queryId 保留时长；过期查询的迟到回复被丢弃 |
| `rateLimitWindow` | 1000 ms | 房主限流窗口 |
| `maxPacketsPerPoll` | 64 | 每轮 `Poll()` 最多处理的 UDP 报文数，其余留待下一轮 |
| `maxRooms` | 128 | 客机缓存上限；满时先清除过期项，再淘汰最久未刷新项 |
| `maxRepliesPerSource` | 10 | 房主每源 IPv4 每窗口回复上限 |
| `maxRepliesGlobal` | 100 | 房主全局限流上限 |

更多规则：

- 客机绑定临时 UDP 端口并开启 `SO_BROADCAST`；同一台机器可同时运行多个客机进程。客机只收发 UDP 发现报文，不调用 TCP Connect 探测房间；发现刷新本身不阻塞、不新建线程。
- 房主只做单播回应：以 `recvfrom` 得到的来源 IPv4 和来源端口作为目标；客机以收到回复的 `recvfrom` 源 IPv4 写入 `DiscoveredRoom::hostAddress`，不信任报文自称地址。连接时使用该地址和报文中的实际 TCP 端口，仍走现有 `GuestBattleClient` + `StartJoin()` + `JoinRoomResponse` 完整校验。
- 客机去重键为 `(源 IPv4, TCP 端口, RoomId)`；重复回复更新已有条目并刷新 TTL；同一 RoomId 出现在不同 TCP 端口或不同源地址时按不同真实连接端点分别展示。房主 IP 相同但不同端口的模拟回复不会合并。
- 旧于已采纳查询的回复（例如先采用第 2 次查询的回复后第 1 次查询的迟到回复才到）不会覆盖较新信息；相同查询的重复回复可更新条目。
- `joinable` 为 `roomPhase == Lobby && playerCount < maxPlayers`。已满或正在战斗的条目可以保留显示，但 `joinable=false`；最终加入是否成功始终以 TCP `JoinRoomResponse` 为准。房间关闭或 `HostSession::Close()` 后不再回应，缓存条目在 4 秒 TTL 后自动消失。
- 列表 `Rooms()` 返回 `std::vector<DiscoveredRoom>` 值拷贝，按 `joinable` 优先、`roomName`、`hostName`、`room`、`hostAddress`、`tcpPort` 稳定排序。UI 选择项使用 `DiscoveredRoom::StableKey()`（`hostAddress:tcpPort/roomId`）避免刷新后选错行。
- 房主响应基于 `HostSession::CurrentRoom()` 和 `HostSession::Port()` 实时生成：人数、准备/战斗阶段变化在下次回复中体现；房间名超过 64 字节或非法 UTF-8 时 `Start()` 失败；房主昵称从实时 `RoomState` 中房主席位获取，非法或过长时安全截断/回退为 `Host`。
- 房主限流状态按来源 IPv4 记录并带过期清理，来源表容量上限 256；单个来源 10 次/秒、全局 100 次/秒，使用注入时钟驱动窗口重置。
- 房主 UDP 端口绑定不设置 `SO_REUSEADDR`：本机第二个房主绑定同一发现端口会失败，`LastError()` 给出绑定错误，原 TCP 会话不受影响，手动直连仍可用。首版每台房主电脑仅支持一个发现服务。
- `Stop()` 可重复调用。房主 `Stop()` 只关闭 UDP 发现套接字，不关闭、不修改 `HostSession` 的 TCP 连接；发现失败或停止不得中止已建立的 TCP 战斗。

## 4. 对 C 的接口与调用示例

接口位于 `Network/RoomDiscovery.h`，沿用 `cts::network` / `cts::protocol` 分层与强类型 ID，未修改 A/B 的公共契约。核心类型：

```cpp
struct DiscoveredRoom {
    protocol::RoomId room{};
    std::string roomName;
    std::string hostName;
    std::string hostAddress;  // UDP 响应 recvfrom 源 IPv4
    std::uint16_t tcpPort = 0; // 房主实际 TCP 监听端口
    std::uint8_t playerCount = 0;
    std::uint8_t maxPlayers = 2;
    protocol::DiscoveryRoomPhase roomPhase = protocol::DiscoveryRoomPhase::Lobby;
    bool joinable = false;

    std::string StableKey() const;
};
```

房主与客机调用顺序：

```cpp
using namespace cts::network;

// 房主：创建 TCP listener → HostSession + BattleCoreAdapter → 启动 UDP 发现
std::string error;
TcpSocket listener = TcpSocket::Listen("0.0.0.0", 0, 8, &error);
auto host = std::make_unique<HostSession>(
    std::move(listener), protocol::RoomId{42}, "HostPlayer",
    std::make_unique<BattleCoreAdapter>(registry));
auto hostClient = std::make_unique<HostBattleClient>(*host);

RoomDiscoveryHost discovery; // 默认 0.0.0.0:37020，测试可用 RoomDiscoveryConfig 注入
if (!discovery.Start(*host, "Sky Room"))
{
    // 向玩家展示 discovery.LastError()，仍保留手动 TCP 直连入口
}
// 游戏更新循环中：
hostClient->Poll();
discovery.Poll();
// 关闭房间时先停止发现，再关闭会话：
discovery.Stop();
host->Close();
```

```cpp
// 客机：进入房间列表时启动（Start 内立即查询）
RoomDiscoveryClient discovery;
discovery.Start();
// 游戏更新循环中：
discovery.Poll();
const std::vector<DiscoveredRoom> rooms = discovery.Rooms(); // 值拷贝，稳定排序
// 列表展示 roomName / hostName / playerCount / roomPhase / hostAddress / tcpPort / joinable；
// 选中项以 rooms[i].StableKey() 保存；手动刷新调用 discovery.Refresh()（250ms 节流，不清空列表）。
// 点击可加入房间：复用现有 TCP 流程
const DiscoveredRoom chosen = rooms[i];
if (chosen.joinable)
{
    std::string connectError;
    auto guest = std::make_unique<GuestBattleClient>(
        chosen.hostAddress, chosen.tcpPort, chosen.room, "GuestPlayer", 2000, &connectError);
    if (guest->Valid())
    {
        guest->StartJoin();
        // 之后每帧 guest->Poll()，等待 guest->JoinAccepted()；失败时返回列表或手动直连入口
    }
    else
    {
        // 展示 connectError；缓存可能已过期/房主已关闭，可 discovery.Refresh()
    }
}
discovery.Stop();
```

说明：

- `RoomDiscoveryHost` 借用 `HostSession&`，必须在本对象 `Stop()` 或析构之前保证 `HostSession` 存活；推荐关闭顺序如上。
- `GuestBattleClient(host, port, room, displayName, timeoutMs, error)` 内建 2000ms 连接超时，仍是同步 TCP Connect；C 端如需完全无阻塞的点击体验，应与 D 约定连接中的提示/按钮禁用或采用应用层异步策略。发现刷新本身从不调用 TCP Connect。
- `LastError()` 用于错误反馈：房主绑定端口失败、发现套接字错误、客机发送失败等。`Refresh()`、`Rooms()`、`Stop()` 不阻塞 UI。
- 默认 UDP 发现端口 37020 定义在 `protocol::kDiscoveryDefaultUdpPort`；若 C 调整端口须同步配置 `RoomDiscoveryConfig::discoveryPort`，TCP 端口仍由 `HostSession` 独立分配，不能与 UDP 混用。

## 5. 测试与结果

### 运行命令

```powershell
cmake -S . -B build/win32-vs2026 -G "Visual Studio 18 2026" -A Win32 -DCTS_BUILD_GAME=OFF
cmake --build build/win32-vs2026 --config Debug --target cts_protocol_tests cts_network_tests cts_core_tests cts_real_network_tests cts_content_network_tests
cmake --build build/win32-vs2026 --config Release --target cts_protocol_tests cts_network_tests cts_core_tests cts_real_network_tests cts_content_network_tests
```

直接运行测试可执行文件（已在 CTest 中按既有目标名注册）：

```powershell
build/win32-vs2026/tests/protocol/Debug/cts_protocol_tests.exe
build/win32-vs2026/tests/network/Debug/cts_network_tests.exe
build/win32-vs2026/tests/core/Debug/cts_core_tests.exe
build/win32-vs2026/tests/network/Debug/cts_real_network_tests.exe
build/win32-vs2026/tests/integration/Debug/cts_content_network_tests.exe
```

### 覆盖内容

- **D1 `DiscoveryCodecTests.cpp`（74 项新增检查）**：Query 精确 15 字节小端布局与往返；Reply 字段偏移与完整往返；中文字符串、4 字节 emoji、64 字节名称边界；错误 magic/version/type；截断与缺字段；尾部多余字节；513 字节超长；端口 0、人数 0/3、maxPlayers 1/3、阶段 3、queryId 0；超长名称长度声明；非法/过长/代理区/截断 UTF-8；编码字段范围校验。
- **D2 `DiscoveryTests.cpp`（126 项检查）**：UDP 绑定/冲突/收发/来源端口/would-block；房主启动校验、端口占用报错且保留 TCP、连续启停；真实房主 + 真实客机回环单播发现、访客加入后人数与 `joinable` 实时更新、停止发现不影响 TCP、TTL 过期、重启再发现；脚本回应端测试中文/缓存字段、`recvfrom` 源地址、重复回复更新、同一 RoomId 不同端口分别缓存、排序与稳定键、非法包/未知 queryId 忽略；两个客机使用不同临时端口分别收到单播回复；1 秒自动查询、250ms 手动刷新节流与合并、刷新不清缓存；TTL 边界与重复回复续期；迟到回复与已过期查询回复；`maxRooms` 淘汰；`maxPacketsPerPoll` 留至下一轮；房主每源 10 次/秒与全局限流及窗口重置；畸形包与停止后不回应。
- **D3 `RealCoreDiscoveryTests.cpp`（新增 33 项检查）**：真实 UDP 发现真实 TCP 监听端口 → 用 `DiscoveredRoom` 的 `hostAddress`/`tcpPort`/`room` 构造 `GuestBattleClient` → `StartJoin` 加入校验 → 双方准备 → `HostAdventure` 启动真实 `BattleSystem` → 发现服务实时显示 Lobby→InBattle 与不可加入 → 停止发现服务后仍完成一次真实出牌和双方结束回合推进到第 2 轮，双端快照逐字段一致；房间已满时第二个客机被 TCP `RoomFull` 拒绝；错误房间号被 `RoomNotFound` 拒绝；房主关闭监听后旧发现条目的 TCP 连接明确失败、发现服务不再回应且客机缓存按 TTL 自动清空（不产生 Closed 条目）。
- 既有回归：`cts_protocol_tests` 原有协议 35 项、`cts_network_tests` 原有 623 项、`cts_core_tests` 364 项、`cts_real_network_tests` 原有 15 项、`cts_content_network_tests` 5 项全部保持通过。

### 实测结果（2026-12-19，本机 Windows 11，Win32 构建）

| 测试目标 | 项数 | Debug | Release |
| --- | --- | --- | --- |
| `cts_protocol_tests`（含 D1） | 109 | 0 FAIL | 0 FAIL |
| `cts_network_tests`（含 D2） | 749 | 0 FAIL | 0 FAIL |
| `cts_core_tests`（A 回归） | 364 | 0 FAIL | 0 FAIL |
| `cts_real_network_tests`（含 D3） | 48 | 0 FAIL | 0 FAIL |
| `cts_content_network_tests`（A 回归） | 5 | 0 FAIL | 0 FAIL |

构建过程无新增编译警告（仅保留 A 负责的 `tests/core/ContentPlanningTests.cpp` 中既有 C4834 警告）。

## 6. 未验证事项与已知限制

- **未完成 D4 两台真实 Windows 电脑同 Wi-Fi/热点实测**：本次在当前环境只有单机回环 `127.0.0.1` 测试，无法验证真实二层广播/受限广播 `255.255.255.255` 的收发、跨虚拟网卡/多网卡路由、Windows 防火墙对 UDP 37020 与 TCP 端口的放行、校园网 AP 隔离场景及“3 秒内出现房间”的体感延迟。默认广播目标枚举与受限广播发送代码已实现并有单元级覆盖，但真实跨机广播需在实测环境验收。
- **未与 C 的大厅 UI/Cocos 游戏进程联调**：本次仅交付接口、调用示例与文档；`CTS_BUILD_GAME=OFF`，未构建或运行完整 CocosTheSpire 游戏，C 需按第 4 节接入并处理连接中提示与失败返回。
- **POSIX UDP 分支未在 Linux/macOS 上实际编译测试**（Windows Winsock2 分支已实测）。
- 仅支持 IPv4 与同一可互访局域网/热点；不跨子网、不支持 NAT 穿透、无公网匹配服务器。
- 发现协议无认证、无加密、无密码校验；房间名与房主昵称仅用于展示，房间号不是凭据；只应用于可信局域网，不广播敏感信息。
- 同一房间从多张网卡出现时，客机可能按不同源 IP/端点显示为多条候选，这是首版预期行为，不按 RoomId 强行合并。
- 每台房主电脑同时只支持一个 UDP 发现端口服务（不做端口复用）；如端口被占用会报错并保留 TCP 手动直连。
- `GuestBattleClient` 的 TCP 连接仍使用现有有限同步超时（默认 2000ms），可能暂时阻塞调用线程；发现刷新本身不阻塞。
- 真实 `HostSession` 断开重连读档重开等行为仍由既有真实核心测试覆盖；发现服务每次响应读取实时 `CurrentRoom()`，重连后保持原房间号并更新大厅人数/阶段。
