# Android 局域网联机移植与真机验收

## 基线与范围

PR 分支对齐 develop 5868da7，版本 0.3.9。以下真机记录和验收矩阵对应 0.3.8，协议均为 v26。

2026-12-27 执行 `git fetch origin` 后，远端 develop 为 `fc0475df0acd4a6ee6be2f15e8322f4d4bb6e4fe`（PR #72）。原分支 feature/android-snapshot 停在 04d3615，含 11 个已修改文件及未跟踪工程。独立克隆 feature/android-multiplayer 从 fc0475d 起步，移入原有 Android 工程、平台启动代码和两项测试。对照新版 CMake 重新生成共享清单，保留新版主菜单、战斗、WenKai 字体和既有 C++17 捕获修复。原目录保留供比对。

游戏版本 0.3.8，联机协议 v26，战斗帧 v25，发现协议 v2。大厅人数按当前协议容量显示。房主执行冒险和战斗结算，访客发送操作并接收权威视图。两端共用角色、敌人、卡牌、遗物及存档格式。

## 调用链与平台差异

- AppActivity 启动 Cocos2d-x，JNI 创建 AppDelegate。主菜单经 SceneRouter 进入 OnlineScene。OnlineGame 持有跨场景 OnlineLobby，场景轮询会话。
- 建房通过 StartAdventureHost 创建 TCP 监听、HostSession、HostBattleClient 和 UDP RoomDiscoveryHost。TCP 监听 0.0.0.0，界面显示实时网卡地址、实际端口和房间号。UDP 绑定失败时 Android 保留 TCP。
- 搜索使用 RoomDiscoveryClient 和 UdpSocket，向受限广播和网卡定向广播地址发送查询。房主单播回复，客户端以响应来源地址、房间号和端口识别房间，按现有 TTL 清理。发现加入与手动直连共用 JoinDirect、GuestBattleClient、ClientSession 和 FramedConnection。
- Codec 使用固定宽度字段逐项编码，检查帧头、版本和长度。RoomStateMachine 验证席位及准备状态。OnlineAdventureFlow、AdventureRunHost 与 AdventureRun 执行投票、房间和奖励。OnlineBattleView 转发操作和战斗更新，由房主校验玩家和 BattleId。战斗断线恢复使用房间入口检查点和新 BattleId。
- Android 使用 POSIX 非阻塞套接字、getifaddrs 和 NDK libc++。TCP 等待 EINPROGRESS 后读取 SO_ERROR。连接等待上限 2 秒，握手等待上限 5 秒。Android 启用 TCP 保活，空闲 5 秒后探测，间隔 2 秒，最多 3 次。实际断线时间取决于系统网络状态。
- Android 从 Cocos FileUtils 取得 Context.getFilesDir() 路径。多人文件在 files/multiplayer 下，房主为 cts_multi_host.dat，访客为 cts_multi_guest.dat。保留原子替换、有效旧档备份和校验。备份规则排除多人凭证。日志只记连接端点、协议、事件和结果。
- 后台停止动画，前台恢复时在渲染线程执行一次现有 Poll，随后由场景轮询。进程终止后仅能恢复已写入的存档。房主手动保存时，战斗从房间入口恢复。访客凭证在加入时写入，主动退出会再次确认写入。
- 目标 SDK 28，真机 Android 13 API 33。声明 INTERNET，网卡枚举使用 getifaddrs，最低 API 24。Android 17 且目标 SDK 37 及以上需要适配本地网络运行时授权。[Android 官方说明](https://developer.android.com/privacy-and-security/local-network-permission)

## 构建

Windows 使用 VS 2026、MSVC Win32、CMake 4.5.1。Android 使用 JDK 8u514、Gradle 5.1.1、AGP 3.1.0、SDK 28、Build Tools 27.0.3、NDK r22b、CMake 3.22.1、Ninja、arm64-v8a、C++17 和 c++_static。资源根目录 Resources 直接作为 assets。Android 和 Windows 使用同一游戏清单和 cts_replays。

在工程根目录执行以下命令，路径按本机工具链设置。local.properties 仅保存在本机。

```powershell
$env:JAVA_HOME='E:/CTS-Android-L1-01a2b145/jdk8u514-b01'
$env:GRADLE_USER_HOME='E:/CTS-Android-L1-01a2b145/gradle-cache'
$env:ANDROID_HOME='E:/CTS-Android-L1-01a2b145/sdk'
$env:ANDROID_SDK_ROOT=$env:ANDROID_HOME
$env:Path="$env:JAVA_HOME/bin;$env:Path"
Set-Location proj.android
.\gradlew.bat :app:assembleDebug --offline --no-daemon --console=plain --stacktrace -PctsNetTest
.\gradlew.bat :app:assembleRelease --no-daemon --console=plain --stacktrace
```

本机 local.properties 配置

```properties
sdk.dir=E:/CTS-Android-L1-01a2b145/sdk
cts.ndk.dir=E:/CTS-Android-L1-01a2b145/sdk/ndk/22.1.7171670
cts.cmake.dir=C:/Program Files/Unity/Hub/Editor/6000.3.24f1/Editor/Data/PlaybackEngines/AndroidPlayer/SDK/cmake/3.22.1
cocos.dir=E:/CTS-Android-L1-01a2b145/engine
```

测试包为 org.cocosthespire.game.nettest，正式包为 org.cocosthespire.game。去掉 -PctsNetTest 可构建正式包名的 Debug APK。第一次离线 Release 构建缺少 lint-gradle 26.1.0，联网补齐依赖。

```powershell
adb devices -l
adb -s <SERIAL> install -r app/build/outputs/apk/debug/app-debug.apk
adb -s <SERIAL> shell am start -W -n org.cocosthespire.game.nettest/org.cocosthespire.game.AppActivity
adb -s <SERIAL> logcat -v time -s CTS_NET
```

Windows 在独立克隆根目录执行，测试目录位于该克隆的 build 下。

```powershell
cmake -S . -B build/win32-vs2026-local -G "Visual Studio 18 2026" -A Win32 -DCOCOS2DX_ROOT_PATH=E:/work/cocos2d-x-4.0
$env:CTS_SAVE_DIR="$pwd/build/test-save"
$env:CTS_MULTI_SAVE_DIR="$pwd/build/test-save/multi"
cmake --build build/win32-vs2026-local --config Debug --parallel 8
ctest --test-dir build/win32-vs2026-local -C Debug --output-on-failure --timeout 180
cmake --build build/win32-vs2026-local --config Release --parallel 8
ctest --test-dir build/win32-vs2026-local -C Release --output-on-failure --timeout 180
```

## 双机与跨平台操作

1. 让两台设备连接允许互访的同一 Wi-Fi，分别安装相同版本。两台手机各选「联机合作」。房主 A 创建房间，记录屏幕上的 IPv4、TCP 端口与房间号。
2. 访客 B 点击「手动直连」，输入或长按粘贴 `IPv4/端口/房间号`，点「连接」。失败时检查地址和网络，点击「离开房间」后重试。搜索验证单独进行，点「搜索 / 刷新」并选择房间。解散后等待约 4 秒检查房间列表。
3. 双方分别准备、取消准备、再次准备。房主开始冒险。两端分别确认角色和先古，按提示选初始牌或分组奖励。地图同路线投票后再验证分歧抽签。首战分别拖牌、选敌或队友、用药和结束回合。核对双方血量、金币和独立牌组，领取或跳过奖励后继续投票。交换房主和访客重复操作。
4. 用 Windows 替换任一端，仍使用同一套协议。Windows 访客在大厅键入同样的组合地址并回车。Windows 房主优先取实际 Wi-Fi 网卡地址。若连接失败，检查监听地址、Windows 防火墙的应用入站规则、VPN 路由和无线客户端隔离。UDP 使用 37020，TCP 端口动态分配。
5. 战斗中让访客暂时断网，等待房主显示断线，恢复网络后点击「重新连接」。核对原席位、入场手牌和房间入口状态。胜利后检查奖励只领取一次。再次分别测试退到后台、锁屏和前台恢复。
6. 在地图或可保存的战斗中点击「菜单 → 保存并退出」。房主重启后点「继续房主存档」，访客点「继续访客存档」。双方都退出时先恢复房主。房主地址或端口变更时通过搜索找到原房间，由发现结果携带的运行 ID 匹配原凭证。手动直连只复用原地址与端口匹配的凭证。
7. 依次覆盖普通战、精英、Boss、事件、商店、火堆、宝箱、遗物、药水、死亡与复活、失败和跨阶段推进。对照两端记录每项实际结果。强制结束进程时只比较最后一次落盘的存档。

## 实测记录

真机为 Redmi Note 12T Pro（23054RA19C），Android 13，API 33，arm64-v8a。设备横屏 2460×1080，游戏设计分辨率 1280×720。证据目录为 build/evidence。调试包与单机测试包、既有正式包分开。

- M0 单机选择铁甲战士、悬赏令，进入第 1 层战斗，拖牌后能量从 3 变为 2，保存退出。M1 覆盖安装后读取同一战斗入口，敌方 15/15、手牌 5 张、能量 3/3。对应 m0-battle、m0-play、m0-save、m1-resume。
- M1 手机建房，TCP 34191，房间 225874663。切换 Wi-Fi 后界面地址更新，Windows 访客向手机发送 UDP 查询，手机两次回复 59 字节。双方进入选角、先古、地图与战斗。第一层敌人 64 生命，双方分别操作，战后金币为 268 和 116。手机保存退出后原进程 23519 结束，新进程 24962 恢复同一房间。访客重新进入后第二层继续战斗。对应 m1-host、a-newip、w-newip、a-progress、w-progress、a-reward、w-reward、a-host-restore、w-guest-restore、android-cts-net.log。
- 对局继续到第 10 层火堆和第 11 层 Boss。a-last 和 w-last 记录火堆与路线，a-boss 和 w-boss 记录两端进入 Boss 战。截图分别采集，动画帧和手牌变化可能有时间差。
- 第一次安装因设备休眠被系统拒绝，唤醒后覆盖安装成功。首次联机编译因 EditBox 坐标参数类型失败，改为 Vec2 后通过。首次离线 Release 缺少 lint 依赖，联网后构建成功。Release 产物为未签名 APK。可直接安装的 Debug 测试包已验证 v2 签名，见 signature.log 与 apk-info.log。
- Windows Debug 基线、M1 及 Release 完整测试各 73/73 通过。包含错误房间号、旧协议、伪造出牌席位、凭证校验及断线重连。新增覆盖直连格式、UDP 端口占用、释放监听、重试和存档写入失败。构建日志含已有 LNK4098、枚举 switch 和 override 警告。

- 16:00:21 第二次手机保存，16:00:27 同进程恢复，16:00:30 Windows 重新搜索并加入。a-boss4、w-boss4、a-after、w-after 显示首领遗物选择及第 2 阶段地图，双方牌组为 19 和 22 张，金币为 240 和 156。手机存在主存档和上一份备份。
- 真机对局使用 M1 构建，后续 M2 加入前台轮询、发现错误提示、握手超时处理优化和写入失败保护。M2 构建验证与 M1 设备证据分开记录。

## 修改文件及职责

| 路径 | 职责 |
|---|---|
| .gitignore、CMakeLists.txt、cmake/GameSources.cmake | 本机产物忽略、共用游戏源码清单 |
| proj.android/CMakeLists.txt、app/jni/main.cpp | NDK 入口与 C++17 游戏库、回放库链接 |
| proj.android/build.gradle、settings.gradle、gradle.properties、gradlew、gradlew.bat、gradle/wrapper/* | 保留既有构建环境和引擎依赖 |
| proj.android/app/build.gradle、proguard-rules.pro、res/mipmap-*、res/values/strings.xml | 包名、隔离测试变体、资源及 JNI 配置 |
| proj.android/app/AndroidManifest.xml、res/xml/backup_rules.xml、src/org/cocosthespire/game/AppActivity.java | 网络权限、多人目录备份排除、设备日志 |
| Classes/App/AppDelegate.cpp、Common/Display.cpp、Common/OnlineGame.cpp | 安卓窗口、前后台轮询、私有存档目录 |
| Classes/Network/TcpSocket.cpp、UdpSocket.cpp | 非阻塞连接、错误处理、保活、网卡和广播设置 |
| Classes/Network/RoomDiscovery.h、RoomDiscovery.cpp | 单独使用 TCP 的配置、发现诊断 |
| Classes/Network/OnlineLobby.h、OnlineLobby.cpp、OnlineSessionSave.cpp | 共享直连解析、加入状态、握手超时、凭证落盘和错误处理 |
| Classes/Scenes/OnlineScene.cpp、OnlineMapScene.cpp、MapScene.cpp | 手机输入、地址与准备状态、断线信息、触摸提示 |
| tests/integration/OnlineLobbyTests.cpp、tests/network/SessionIntegrationTests.cpp | 拒绝连接、直连边界、UDP 失败、存档写入、断线回档 |
| tests/android/snapshot-smoke.ps1、solo-run-smoke.ps1 | 原工程单机测试脚本，保留各自包名 |
| docs/development/android-multiplayer-integration.md | 构建、操作、测试证据、验收与 PR 草稿 |

## 反向联机及验收矩阵

Windows 房主 10.127.89.142:7319，Android 访客手动加入房间 184484120。中文输入法将句点转换为「。」时校验失败，切换英文后成功。手机离开后通过 UDP 搜索重新加入。双方分歧投票进入战斗，手机使用药水、拖牌，退到后台后继续战斗。关闭 Wi-Fi 后，旧连接短时占用席位，重试提示房间已满，随后恢复原席位和房间入口。访客保存退出并覆盖安装后，新进程 30888 读取原凭证，日志显示 resumed=1，双方继续战斗。证据为 a2-input、a2-joined、a2-search、w2-vote、a2-disconnect、a2-restore、a3-resume、w3-fight 与 CTS_NET 日志。

最后一轮增加中文句点兼容和 Windows TCP 保活，Debug 73/73 通过。上述两项修复待真机复测。下表按实际设备范围填写，跨平台结果单列。

| ID | 状态 | 证据或限制 |
|---|---|---|
| AND-NET-01 | PASS | 0.3.8 M3 Debug 构建并覆盖安装 |
| AND-NET-02 | PASS | 单机选角、出牌、存档恢复抽测 |
| AND-NET-03 | PASS | 手机建房及 Windows 连接 |
| AND-NET-04 | PASS | 手机英文输入、清空、触摸连接，粘贴待测 |
| AND-NET-05 | BLOCKED | 仅一台 Android |
| AND-NET-06 | BLOCKED | 双手机开局待测 |
| AND-NET-07 | BLOCKED | 双手机投票待测 |
| AND-NET-08 | BLOCKED | 双手机战斗待测 |
| AND-NET-09 | BLOCKED | 双手机奖励待测 |
| AND-NET-10 | PASS | 手机发现 Windows 房间并加入 |
| AND-NET-11 | PASS | 手机访客断网后恢复房间入口，曾短时提示房满 |
| AND-NET-12 | PASS | 手机房主跨进程恢复 |
| AND-NET-13 | PASS | 手机访客保存并重新加入 |
| AND-NET-14 | PENDING | 双方同时关闭后恢复待测 |
| AND-NET-15 | PASS | 手机访客后台返回继续战斗，锁屏待测 |
| AND-NET-16 | PASS | Windows 房主，Android 直连及搜索 |
| AND-NET-17 | PASS | Android 房主，Windows 搜索加入，直连待复核 |
| AND-NET-18 | PASS | Windows 自动化测试，真机错误身份与旧协议待测 |
| AND-NET-19 | PASS | Windows Debug 73/73，上一轮 Release 73/73 |
| AND-NET-20 | PENDING | 长时间稳定性待测 |
