# ⚔️ CocosTheSpire · 程序设计范式期末项目

**v1.0.0 · C++17 · Cocos2d-x 4.0 · Windows / Android · 单人冒险与局域网双人合作**

选择战士、猎手或浪人，带上一件先古遗物，从分岔地图的底层出发。你可以绕开精英敌人保留体力，也可以冒险争取遗物。每场战斗后，选择新卡或跳过奖励，逐步构筑能挑战最终巨龙的牌组。

[发行页](https://github.com/lizhuohuang0611-debug/Cocosthespire/releases) · [编译与运行](#build) · [双人联机](#lan) · [操作说明](#controls) · [课程要求](#course) · [源码架构](#architecture) · [常见问题](#faq)

## ⚠️ 免责声明

本项目为同济大学《程序设计范式》课程选题三「联机卡组构筑冒险」，玩法参考《杀戮尖塔》。项目用于课程学习与技术交流。引擎、字体等第三方资源的权利归各自权利人所有。

## 📸 游戏预览

以下为游戏加载的场景美术原图，运行时由 Cocos2d-x 叠加角色、卡牌和交互控件。

| 战斗场景 | 联机场景 |
|:---:|:---:|
| ![战斗场景原图](Resources/Art/arena.png) | ![联机场景原图](Resources/Art/cooperative.png) |

## 🛠️ 项目环境

| 平台 | 工具与配置 |
| --- | --- |
| 共享技术栈 | C++17、Cocos2d-x 4.0、CMake、TCP 与 UDP 套接字 |
| Windows | Windows 11 x64、Visual Studio 2026、MSVC 19.51、Windows SDK、CMake 4.5.1（最低 4.2）、Git for Windows、PowerShell。安装「使用 C++ 的桌面开发」，目标为 Win32 x86 |
| Android | JDK 8、Gradle 5.1.1、Android Gradle Plugin 3.1.0、SDK 28、Build Tools 27.0.3、NDK r22b、CMake 3.22.1、Ninja。最低 API 24，ABI 为 arm64-v8a |

## 项目结构

| 路径 | 职责 |
| --- | --- |
| [Classes/Core](Classes/Core)、[Model](Classes/Model)、[Battle](Classes/Battle) | 公共契约、战斗数据、回合和动作结算 |
| [Classes/Content](Classes/Content) | 角色、卡牌、敌人、遗物、地图与冒险进度 |
| [Classes/Common](Classes/Common)、[Integration](Classes/Integration) | 游戏会话、操作入口和视图转换 |
| [Classes/Scenes](Classes/Scenes)、[UI](Classes/UI)、[Audio](Classes/Audio) | 场景切换、交互、动画与音频 |
| [Classes/Network](Classes/Network)、[Protocol](Classes/Protocol) | 房间发现、连接管理、消息编解码及同步 |
| [Classes/Records](Classes/Records) | 记录战斗帧与回放 |
| [Resources](Resources) | 图像、字体、音乐和音效 |
| [proj.win32](proj.win32)、[proj.android](proj.android) | 启动入口与平台工程 |
| [cmake](cmake)、[scripts](scripts)、[tests](tests)、[docs](docs) | 共享源码清单、依赖与打包脚本、测试和文档 |

<a id="build"></a>
## 🚀 编译与运行

### Windows 发行包

从发行页下载文件名以 `-Win32.zip` 结尾的游戏包。GitHub 自动生成的 Source code 压缩包仅含源码。完整解压游戏包，在解压目录中运行 `CocosTheSpire-v1.0.0.exe`，保留同目录下的 DLL 和 `Resources` 文件夹。

首次游玩可从主菜单进入「新手教程」，了解路线选择、出牌、格挡和战后奖励。教程可以重播，按 Esc 返回。

### Windows 源码构建

子模块固定 Cocos2d-x 4.0，初始化脚本下载并校验对应的预编译依赖。

```powershell
git clone --branch main https://github.com/lizhuohuang0611-debug/Cocosthespire.git
cd Cocosthespire
git submodule update --init -- third_party/cocos2d-x
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/init-cocos-deps.ps1
cmake -S . -B build/win32-vs2026 -G "Visual Studio 18 2026" -A Win32
cmake --build build/win32-vs2026 --config Release --parallel 8
.\build\win32-vs2026\bin\CocosTheSpire\Release\CocosTheSpire-v1.0.0.exe
```

已有包含完整依赖的引擎目录时，可跳过引擎初始化，在配置命令末尾追加 `-DCOCOS2DX_ROOT_PATH="D:/cocos2d-x-4.0"`，并替换为实际路径。

### 自动化测试与打包

在仓库根目录执行。CTest 包括战斗规则、通信协议和本机 TCP/UDP 回环测试。双机联机需另行验证。

```powershell
ctest --test-dir build/win32-vs2026 -C Release --output-on-failure --timeout 180
cmake --build build/win32-vs2026 --config Release --target CocosTheSpireRelease
```

打包目标在 `build/win32-vs2026/` 生成 `CocosTheSpire-v1.0.0-Win32.zip`。版本号取自 [GameSources.cmake](cmake/GameSources.cmake) 的 `CTS_GAME_VERSION`。同名包已存在时脚本会停止，避免覆盖已有产物。

### Android

获取上述仓库及引擎子模块，准备包含 Android 依赖的 Cocos2d-x 4.0。在 `proj.android/local.properties` 配置本机路径，例如：

```properties
sdk.dir=D:/Android/sdk
cts.ndk.dir=D:/Android/sdk/ndk/22.1.7171670
cts.cmake.dir=D:/Android/sdk/cmake/3.22.1
cocos.dir=D:/cocos2d-x-4.0
```

将 `JAVA_HOME` 指向 JDK 8，把 Android SDK 的 platform-tools 加入 PATH。连接开启 USB 调试的 ARM64 设备，在仓库根目录执行：

```powershell
cd proj.android
.\gradlew.bat :app:assembleDebug --no-daemon
adb devices
adb install -r .ppuild\outputspk\debugpp-debug.apk
cd ..
```

正式包名为 `org.cocosthespire.game`。需要隔离联机测试存档时，给 Gradle 命令加上 `-PctsNetTest`，包名会追加 `.nettest`。详见 [Android 工程与设备测试记录](docs/development/android-multiplayer-integration.md)。

<a id="lan"></a>
### 🌐 联机准备

两台设备使用相同版本，连接到允许设备互访的同一局域网。若 Windows 防火墙弹出提示，在可信的专用网络上允许游戏通信。

1. **房主**进入「联机合作」，创建房间，保持大厅开启。
2. **访客**进入「联机合作」，刷新房间列表，选择房主的房间并加入。
3. **双方**确认角色和准备状态。两人都准备好后，房主点击「开始冒险」。
4. 在地图上分别投票。选择相同时直接进入该节点，选择不同时由房主程序在两项中随机选取。战斗中各自使用手牌和能量，共同对付敌人。双方均结束行动后进入敌方回合。

**搜不到房间时**，优先查看大厅显示的地址、端口和房间号。Windows 房主还可运行 `ipconfig`，查看当前网卡的 IPv4 地址。访客选择「手动直连」，按 `房主IP/端口/房间号` 输入并按回车，例如 `192.168.1.23/26888/100001`。三项都要换成实际值。房间发现使用 UDP，连接使用 TCP。若直连也失败，检查是否启用了访客网络隔离，以及防火墙是否允许游戏通信。

<a id="controls"></a>
## 🎮 操作说明

| 操作 | 按键 |
| --- | --- |
| 选择角色、路线、卡牌和目标 | 鼠标 |
| 结束回合 | 空格 |
| 展开或收起战斗日志 | Tab |
| 查看战斗复盘 | F8 |
| 暂停或关闭面板 | Esc |
| 切换全屏 | F11 |

在地图或战斗中按 F8 可查看各自的伤害、格挡、治疗与出牌记录。联机时查看复盘不会暂停队友的操作。主菜单的「历史战报」保留最近 100 局已完成的正常冒险。

Windows 正式版将单机存档和历史战报分别存放在 `%LOCALAPPDATA%\CocosTheSpire` 下的 `cts_save.dat` 和 `cts_run_history.dat`。

Android 使用触控选择地图节点、卡牌与目标，通过场景按钮结束回合或确认选择。上表快捷键适用于 Windows。

## 核心功能模块

| 模块 | 游戏中的作用 |
| --- | --- |
| 角色与卡牌 | 角色决定起始牌组。卡牌实例分别记录升级与临时费用，图鉴用于查看卡牌说明。 |
| 战斗 | 消耗能量出牌，利用敌人意图规划攻击与格挡。结算中遇到选牌时暂停，确认后接续剩余效果。 |
| 状态、遗物与药水 | 状态随回合变化，遗物在指定时机触发，药水由玩家选择使用时机和目标。 |
| 敌人与 AI | 敌人规划行动并展示意图，根据存活目标和状态调整后续行动。 |
| 地图与冒险 | 三张常规地图和一张最终地图串联普通战、精英、商店、事件、宝箱、火堆和首领。 |
| 网络与多人 | 房主维护共同进度，双方独立出牌、领取或跳过奖励，投票决定下一站。 |
| 存档、复盘与回放 | 存档用于恢复冒险，战报汇总表现，记录帧用于查看战斗过程。 |
| 界面与辅助功能 | 新手教程、图鉴、战斗日志、全屏和历史战报。 |

## 团队成员与分工

| 成员 | 主要职责 | 开发分支 |
| --- | --- | --- |
| A | 核心架构、战斗规则、公共接口与集成测试 | [feature/a-core](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/a-core) |
| B | 角色、卡牌、敌人、遗物和冒险内容 | [feature/b-content](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/b-content) |
| C | 场景、界面、游戏交互和表现 | [feature/c-ui](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/c-ui) |
| D | 通信协议、局域网发现、房间与同步、断线恢复及主菜单设计 | [feature/d-network](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/d-network) |

各分支保留开发历史，完整集成结果见 [main 提交记录](https://github.com/lizhuohuang0611-debug/Cocosthespire/commits/main/)。

<a id="course"></a>
## 期末项目文档对应要求

### 基础功能

[课程要求](期末作业说明.pdf)中的选题三可通过两条路径检查。单人模式从选择角色开始，经路线选择、出牌、奖励和下一场战斗观察永久牌组变化，直至首领与胜负结算。双人模式从创建房间开始，检查双方准备、独立手牌与能量、共同敌人、回合推进和战斗结束后的状态一致性。

### 关键结算规则

| 规则 | 本项目约定 |
|:---|:---|
| 抽牌与重洗 | 抽牌堆有牌则抽取；需要继续抽且抽牌堆为空时，将非空弃牌堆重新洗牌；两堆均空则停止。手牌上限与特殊效果另由规则判断。 |
| 伤害与格挡 | 普通攻击先计算伤害修正，再消耗格挡，剩余部分扣除生命；部分非攻击伤害和反伤也可消耗格挡。生命扣除不超过当前生命，特殊防护与敌人规则由核心处理。 |
| 格挡清除 | 玩家通常在自身新回合开始时清除原格挡；敌人在自身行动开始前清除。保留格挡的状态、遗物和特殊规则按各自实现处理。 |
| 中毒 | 状态按规则叠加，目标行动前按有效毒层结算，不使用攻击者修正且绕过格挡；通常随后减少一层，死亡、免疫或额外触发等情况由具体规则处理。 |
| 多遗物结算 | 对同一触发点的适用遗物按优先级升序、席位顺序稳定排序；执行时读取实时状态。斗篷扣先按剩余手牌给盾，奥利哈钢随后检查是否仍为零。 |

### 扩展功能

分支地图与随机遭遇、整局联机投票、局域网发现、房间恢复、药水、商店、图鉴、实战教程、战斗回放及 Android 客户端。可沿[地图生成规则](Classes/Content/地图生成系统设计.md)和[联机接入记录](docs/development/network-online-lobby-log.md)查看实现背景。

## 💻 C++ 特性与代码规范

| 特性 | 使用场景与设计理由 |
| --- | --- |
| STL 容器 | [WireTypes.h](Classes/Protocol/WireTypes.h) 用 `vector` 表示长度可变的目标和状态列表，同时保留传输顺序。 |
| 迭代器与算法 | [OnlineAdventure.cpp](Classes/Network/OnlineAdventure.cpp) 用 `find_if` 按席位查找玩家，将查找条件与容器下标分开。 |
| 类与多态 | [GameAction](Classes/Battle/Actions/GameAction.h) 定义虚函数 `advance()`。执行器通过同一入口推进抽牌、伤害和选择，新增行为时可以复用调度逻辑。 |
| 封装与组合 | [OnlineLobby](Classes/Network/OnlineLobby.h) 对外提供建房、加入与轮询入口，场景无需管理套接字生命周期。 |
| 模板与重载 | [Codec.cpp](Classes/Protocol/Codec.cpp) 的 `WriteVector` 和 `ReadVector` 统一处理列表长度和遍历，用不同的 `Write` 重载编码具体元素。 |
| C++17 | `variant` 区分实体目标与卡牌实例，避免两种目标同时生效。`optional` 区分冒险尚未建立和随机种子恰好为零。 |
| 资源管理 | [TcpSocket](Classes/Network/TcpSocket.h) 用析构函数释放连接，禁止复制并允许移动，使底层句柄只有一个所有者。 |

[二进制读取器](Classes/Protocol/BinaryReader.cpp)在位移前用 `static_cast` 明确整数宽度。只读查询使用 `const` 限制修改，网络错误通过解码结果和连接状态反馈给上层。

## 🏆 项目质量与加分项

| 可复现检查 | 验证重点 |
| --- | --- |
| [整局冒险](Classes/Content/Tests/FullRunTests.cpp) | 固定种子下的路线推进、战斗和结算 |
| [协议编解码](tests/protocol/ProtocolCodecTests.cpp) | 消息往返、边界与异常输入 |
| [联机大厅](tests/integration/OnlineLobbyTests.cpp) | 本机 TCP/UDP 回环、房间与冒险同步 |
| [回放控制](tests/integration/ReplayControllerTests.cpp) | 战斗记录读取和回放进度控制 |

双设备验收时分别测试房间发现和手动直连。双方基于同一局面先后出牌，比较敌人生命、各自能量和手牌，再检查结束回合、领取奖励与进入下一节点后的进度。

## 📡 网络通信协议

### 协议结构与常用消息

[主协议 v26](Classes/Protocol/Codec.h) 使用小端序。TCP 帧头共 12 字节，由标识 `CTSP`（4 字节）、版本（2）、类型（2）和负载长度（4）组成。接收端累积字节，读齐一帧再解码，保留其余字节用于下一帧。战斗帧负载独立使用 v25。

| 消息 ID | 用途 |
| --- | --- |
| 1–5 | 加入请求与回应、房间状态、准备、开战 |
| 6–8 | 玩家命令、处理回执、战斗状态帧 |
| 9–11 | 快照请求、快照回应、战斗停止 |
| 12–14 | Ping、Pong、协议错误 |
| 15–16 | 冒险操作和权威状态 |
| 17–19 | 退出请求、退出确认、房间暂停通知 |

### 局域网发现与恢复

[发现协议 v2](Classes/Protocol/DiscoveryTypes.h) 默认使用 UDP 37020 端口。访客广播查询，房主单播响应。直连时使用大厅显示的 TCP 端口。访客掉线后可用保存的席位凭证尝试恢复连接。恢复房间战斗时从房间入口检查点重新开战，新战斗编号隔离上一场的迟到指令。

## 💾 数据持久化模型

| 数据 | 文件与恢复边界 |
| --- | --- |
| 单机冒险 | `cts_save.dat` 保存冒险检查点，恢复地图进度与永久资源。 |
| 联机房间 | [OnlineSessionSave](Classes/Network/OnlineSessionSave.cpp) 分别写入 `cts_multi_host.dat` 与 `cts_multi_guest.dat`，房主持有房间和检查点，访客持有连接与席位信息。 |
| 战报与回放 | `cts_run_history.dat` 与 `cts_abandoned_history.dat` 区分完成和放弃的冒险，`replays/*.ctsreplay` 记录战斗过程。 |

Windows 单机路径见[操作说明](#controls)。开发测试可将 `CTS_SAVE_DIR` 指向独立的绝对路径，多人测试可单独设置 `CTS_MULTI_SAVE_DIR`。Android 使用应用私有文件目录，联机数据放在 `files/multiplayer`。访客凭证应保留在玩家设备上。

## 🧩 设计模式与面向对象设计

- **命令与状态机**。玩家请求描述意图，核心将合法操作展开为可分步执行的行为。回合阶段限定当前可接受的请求。
- **策略与组合**。敌人策略根据当前局面规划动作。卡牌由目标、效果和触发条件组合，同一类伤害行为可以被不同卡牌复用。
- **适配器**。场景通过统一客户端接口提交操作并读取更新。本地客户端直接调用核心，远程客户端通过协议传递请求，界面沿用相同的交互流程。

## 💡 技术深度解析

### 1. 行为驱动的战斗执行

[ActionExecutor](Classes/Battle/Actions/ActionExecutor.cpp) 保存当前行为、就绪队列和后续计划。例如一张牌先抽牌再要求弃牌，玩家选择期间执行器保留当前步骤。合法回应到达后继续弃牌，避免重复抽牌。

### 2. 数据驱动的卡牌扩展

卡牌定义描述公共效果，实例记录归属、升级和临时费用。战后选牌写入永久牌组，下一场战斗再生成对应实例，战斗内临时费用随本场结束而失效。

### 3. 回合与效果结算

双方结束行动后推进敌方阶段。中毒可能在敌人行动前将其击败，因此实际行动前还要检查存活状态。遗物依次读取前一步更新后的状态，具体顺序见上方关键结算规则。

### 4. 单机与联机共享战斗核心

房主按连接绑定的席位检查指令，以战斗、玩家和命令编号识别重发。回执路由至发起者，状态帧同步给双方。发生展示缺口时，客户端可用完整快照和最后事件编号重建展示基准。

### 5. 随机种子、存档与回放

种子用于复现随机过程，检查点用于继续冒险，回放则读取已记录的战斗帧。回看时无需重新运行敌人决策或再次发放战后奖励。

<a id="architecture"></a>
## 🏗️ 架构设计

```mermaid
flowchart TD
    UI["Scenes / UI"] --> Session["Common / Integration"]
    Session --> Local["本地操作"]
    Session --> Network["Network / Protocol"]
    Network --> Host["房主操作入口"]
    Local --> Core["战斗核心"]
    Host --> Core
    Core --> Actions["行为执行器与战斗状态"]
    Content["Content 冒险与内容"] --> Core
    Core --> Records["Records 战斗记录"]
```

上图按运行时职责组织。构建时，`cts_core` 汇集 Core、Model 和 Battle 的相关实现，应用再链接 `cts_content`、`cts_network`、`cts_protocol`、`cts_replays` 与引擎。可从[模块契约](docs/architecture/module-contracts.md)、[战斗流程](docs/architecture/battle-flow.md)、[牌堆规则](docs/architecture/card-pile-rules.md)和[界面接入](docs/architecture/c-ui-integration.md)查看对象关系。

## 第三方资源与 AI 辅助开发说明

引擎使用 [Cocos2d-x 4.0](https://github.com/cocos2d/cocos2d-x/tree/e3438ed3fd10a304b7ca2cd3dad9b29fead818d2)，预编译依赖来源及校验值见[初始化脚本](scripts/init-cocos-deps.ps1)。字体许可见[霞鹜文楷](Resources/Art/OFL.txt)、[UnifrakturCook](Resources/Art/UnifrakturCook-OFL.txt)和[小薇](Resources/Art/XiaoWei-OFL.txt)。[美术提示词记录](docs/art-prompts.md)说明部分图像的创作过程。图像和音频按项目目录组织，单独使用素材时应核对各自授权。

本版 README 整理、构建配置核对与版本更新使用了 AI 辅助。成员个人的 AI 使用记录按课程要求随提交材料单独整理。

<a id="faq"></a>
## ❓ 常见问题

**下载后找不到 EXE 怎么办？** GitHub 自动生成的 Source code 包只包含源码。可从发行页选择 Win32 ZIP，或按[源码构建](#build)生成程序。

**为什么启动后缺少 DLL 或画面资源？** 将 ZIP 完整解压到新目录，保留 EXE 同级的 DLL 和 Resources。源码构建时使用 CMake 的游戏目标，确保资源复制步骤完成。

**房间列表为空怎么办？** 先检查两台设备能否互访，再用大厅显示的地址、TCP 端口和房间号[手动直连](#lan)。若出现版本错误，两端换用同一构建。

**如何安全测试读档？** 启动前设置独立的存档目录，连续两次在同一环境中启动。测试结束后移除环境变量，保留原玩家存档。
