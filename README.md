# CocosTheSpire

同济大学软件工程专业 · 2026 年秋季学期《程序设计范式》期末项目

## 项目概述

CocosTheSpire 是本组开发的一款基于 C++17 和 Cocos2d-x 4.0 的卡组构筑冒险游戏，玩法参考《杀戮尖塔》，支持单人冒险与局域网双人合作。包含3名可选角色 · 317 个卡牌图鉴条目 · 24 件先古遗物 · 35 种药水 · 56 个事件。




## 运行示例

### 视频演示

| 角色选择、卡牌图鉴与战斗 | 历史战报与战斗回放 |
|:---:|:---:|
| ![角色选择、卡牌图鉴与战斗](docs/clips/01-content-showcase.gif) | ![历史战报与战斗回放](docs/clips/04-recap-and-replay.gif) |

| 单机存档与继续冒险 | 双人联机存档与恢复战斗 |
|:---:|:---:|
| ![单机存档与继续冒险](docs/clips/02-solo-save-load.gif) | ![双人联机存档与恢复战斗](docs/clips/03-coop-save-load.gif) |

### 游戏截图

游戏参考杀戮尖塔玩法。若您不清楚规则，可先进入本游戏新手教程部分。该部分引导玩家完成出牌、格挡和结束回合。战斗结束后，可以在战报中比较两名玩家的伤害、格挡与出牌次数，也可以逐步回放，查看哪一次出牌改变了战局。具体截图如下：

| 主菜单 | 新手教程 |
|:---:|:---:|
| ![主菜单](docs/screenshots/01-main-menu.png) | ![新手教程](docs/screenshots/08-tutorial.png) |

| 角色选择与初始牌组 | 卡牌图鉴 · 痛击与痛击+ |
|:---:|:---:|
| ![角色选择与初始牌组](docs/screenshots/02-character-selection.png) | ![卡牌图鉴 · 痛击与痛击+](docs/screenshots/07-card-library.png) |

| 冒险地图与路线选择 | 单人战斗 |
|:---:|:---:|
| ![冒险地图与路线选择](docs/screenshots/03-adventure-map.png) | ![单人战斗](docs/screenshots/04-solo-battle.png) |

| 药水与角色状态 | 敌人意图与战斗日志 |
|:---:|:---:|
| ![药水与角色状态](docs/screenshots/09-potions-and-status.png) | ![敌人意图与战斗日志](docs/screenshots/10-enemy-intent.png) |

| 战后选牌 | 商店与删牌服务 |
|:---:|:---:|
| ![战后选牌](docs/screenshots/06-card-reward.png) | ![商店与删牌服务](docs/screenshots/05-shop.png) |

| 联机大厅 · 双方准备 | 双人合作战斗 |
|:---:|:---:|
| ![联机大厅 · 双方准备](docs/screenshots/11-online-lobby.png) | ![双人合作战斗](docs/screenshots/12-coop-battle.png) |

| 战斗复盘 | 战斗回放 |
|:---:|:---:|
| ![战斗复盘](docs/screenshots/13-run-recap.png) | ![战斗回放](docs/screenshots/14-battle-replay.png) |

## 项目架构

```text
场景与交互 · Scenes / UI
  ↓
冒险系统 · AdventureRun 管理路线、牌组与资源
  ├─ 非战斗房间 → 处理事件、交易或休整 → 返回地图
  └─ 战斗房间 → 加载角色、卡牌、敌人与遗物
  ↓
战斗指令
  ├─ 单机玩家或房主 → 本地提交
  └─ 联机访客 → Network / Protocol → 房主接收
  ↓
战斗核心 · BattleSystem 校验指令并调用内容规则
  ↓
行为执行 · ActionExecutor
  ├─ 快照与事件 → 本地界面刷新，联机时同步给访客
  ├─ 战斗记录 → 复盘与回放
  └─ 胜负结果 → AdventureRun 更新进度 → 下一房间或整局结算
```

## 团队分工

| 成员与学号 | 主要工作 | 开发分支与流程图 |
| --- | --- | --- |
| 唐习之 2551214 | 设计战斗接口与回合规则，处理出牌校验、效果结算、状态更新和集成测试，参与 Android 战斗界面适配。 | [feature/a-core](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/a-core#模块流程) |
| 李卓桓 2551213 | 设计角色、卡牌、遗物和药水，配置敌人行动与首领机制，串联地图生成、事件、商店和战后奖励。 | [feature/b-content](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/b-content#模块流程) |
| 高明轩 2553466 | 实现菜单与场景切换、地图导航、出牌选目标、战斗动画和日志，组织奖励界面与背景音乐。 | [feature/c-ui](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/c-ui#模块流程) |
| 李欣桐 2552744 | 实现通信协议、局域网发现、房间与准备流程、战斗同步和断线恢复，参与主菜单及战斗界面设计。 | [feature/d-network](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/d-network#模块流程) |

## 版本与运行

当前源码版本为 **v1.0.0**。在 [GitHub Releases](https://github.com/lizhuohuang0611-debug/Cocosthespire/releases) 中选择对应版本，下载适合设备的安装包。

- **Windows**：下载 `CocosTheSpire-v1.0.0-Win32.zip`，完整解压后运行 `CocosTheSpire-v1.0.0.exe`。
- **Android**：使用 Android 7.0（API 24）及以上的 ARM64 设备，下载 `CocosTheSpire-v1.0.0-Android-arm64-v8a.apk`。在手机上打开 APK，按系统提示允许当前来源安装应用。安装后点击「尖塔回响」进入游戏。

安卓调试包与正式包使用不同的签名。若手机上已安装同包名的调试版，系统可能拒绝覆盖安装。卸载前请先备份存档。

## 操作说明

首次游玩可从主菜单进入「新手教程」，练习出牌、格挡和战后选牌。

| 操作 | 按键 |
| --- | --- |
| 选择角色、路线、卡牌和目标 | 鼠标 |
| 结束回合 | 空格 |
| 展开或收起战斗日志 | Tab |
| 查看战斗复盘 | F8 |
| 暂停或关闭面板 | Esc |
| 切换全屏 | F11 |

Android 通过触控选择卡牌与目标，点击场景按钮确认操作。主菜单的「历史战报」可查看最近 100 局已完成的冒险。

## 双人联机

1. Windows 和 Android 可以跨平台联机。两台设备使用相同版本，接入允许设备互访的同一局域网。
2. 房主在「联机合作」中创建房间，访客刷新列表并加入。
3. 双方准备后，由房主点击「开始冒险」。战斗中，双方都结束行动后才进入敌方回合。

若搜索不到房间，访客可选择「手动直连」，按 `房主IPv4地址/端口/房间号` 输入房主大厅显示的信息，例如 `192.168.1.23/26888/100001`。
## 项目组成

| 目录 | 内容 |
| --- | --- |
| [Classes](Classes) | 战斗规则、角色与卡牌、冒险流程、界面、联机和回放 |
| [Resources](Resources) | 游戏美术、字体、音乐和音效 |
| [proj.win32](proj.win32) · [proj.android](proj.android) | Windows 与 Android 平台工程 |
| [cmake](cmake) · [scripts](scripts) | 源码清单、依赖初始化与打包脚本 |
| [tests](tests) | 战斗、协议和联机测试 |

## 项目文档

[核心架构](docs/architecture/core-design.md) · [战斗流程](docs/architecture/battle-flow.md) · [地图生成](Classes/Content/地图生成系统设计.md) · [界面设计](docs/成员C-界面与交互设计.md) · [联机机制](docs/development/network-online-lobby-log.md)

<a id="build"></a>
## 编译与运行

### Windows

在 PowerShell 中执行以下命令，初始化 Cocos2d-x 引擎和预编译依赖，编译后启动游戏。

```powershell
git clone --branch main https://github.com/lizhuohuang0611-debug/Cocosthespire.git
cd Cocosthespire
git submodule update --init -- third_party/cocos2d-x
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/init-cocos-deps.ps1
cmake -S . -B build/win32-vs2026 -G "Visual Studio 18 2026" -A Win32
cmake --build build/win32-vs2026 --config Release --parallel 8
./build/win32-vs2026/bin/CocosTheSpire/Release/CocosTheSpire-v1.0.0.exe
```

如需测试和打包，在仓库根目录执行：

```powershell
ctest --test-dir build/win32-vs2026 -C Release --output-on-failure --timeout 180
cmake --build build/win32-vs2026 --config Release --target CocosTheSpireRelease
```

生成的 `build/win32-vs2026/CocosTheSpire-v1.0.0-Win32.zip` 包含程序、DLL 和资源。完整解压后运行 `CocosTheSpire-v1.0.0.exe`。

### Android

使用 JDK 8、Gradle 5.1.1、Android Gradle Plugin 3.1.0、SDK 28、Build Tools 27.0.3、NDK r22b、CMake 3.22.1 和 Ninja。目标设备为 Android 7.0（API 24）及以上的 ARM64 设备。

在仓库根目录初始化 Cocos2d-x 4.0 子模块并下载预编译依赖。脚本会校验依赖压缩包，解压后检查 `third_party/cocos2d-x/external/curl/prebuilt/android/arm64-v8a/libcurl.a` 是否存在。

```powershell
git submodule update --init -- third_party/cocos2d-x
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/init-cocos-deps.ps1
```

在 `proj.android/local.properties` 配置本机路径，例如：

```properties
sdk.dir=D:/Android/sdk
cts.ndk.dir=D:/Android/sdk/ndk/22.1.7171670
cts.cmake.dir=D:/Android/sdk/cmake/3.22.1
```

默认使用仓库内的引擎子模块。如果使用独立的引擎副本，请将 `cocos.dir` 指向该副本的根目录，确保其中包含 Android 依赖。

将 `JAVA_HOME` 指向 JDK 8，把 Android SDK 的 platform-tools 加入 PATH。连接开启 USB 调试的 ARM64 设备，在仓库根目录执行：

```powershell
cd proj.android
.\gradlew.bat :app:assembleDebug --no-daemon
adb devices
adb install -r ./app/build/outputs/apk/debug/app-debug.apk
cd ..
```

**正式包构建与签名**

在仓库根目录执行以下命令。Gradle 生成未签名的 APK，先对齐再签名。将示例中的密钥库路径和别名换成项目的实际配置，按提示输入口令。

```powershell
cd proj.android
.\gradlew.bat :app:assembleRelease --no-daemon
$tools = 'D:/Android/sdk/build-tools/28.0.3'
$apk = 'CocosTheSpire-v1.0.0-Android-arm64-v8a.apk'
& "$tools/zipalign.exe" -p 4 ./app/build/outputs/apk/release/app-release-unsigned.apk ./app-aligned.apk
& "$tools/apksigner.bat" sign --ks D:/keys/cocosthespire.p12 --ks-key-alias cocosthespire-release --out $apk ./app-aligned.apk
& "$tools/apksigner.bat" verify --verbose --print-certs $apk
cd ..
```

签名工具示例使用 Build Tools 28.0.3，可与 Gradle 使用的 27.0.3 并存。将密钥库和口令保存在仓库外，后续更新沿用同一签名密钥。

更多配置见 [Android 构建与设备测试记录](docs/development/android-multiplayer-integration.md)。


## 资源与许可

除特殊说明外，本项目遵循MIT开源许可协议。
