# CocosTheSpire

同济大学软件工程专业 · 2026 年秋季学期《程序设计范式》期末项目

## 项目概述

CocosTheSpire 是一款基于 C++17 和 Cocos2d-x 4.0 开发的卡组构筑冒险游戏，玩法参考《杀戮尖塔》，支持单人冒险与局域网双人合作。

玩家从战士、猎手和浪人中选择一名角色，在分岔地图上规划路线，通过战斗奖励、商店和事件调整牌组，挑战最终巨龙。双人模式下，两名玩家投票选择路线，各自管理手牌和能量，共同对抗敌人。

## 版本与运行

当前源码版本为 **v1.0.0**，包含 Windows 和 Android 工程。[GitHub Releases](https://github.com/lizhuohuang0611-debug/Cocosthespire/releases) 暂无预编译安装包，可按下方[编译说明](#build)从源码运行。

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

1. 两台设备使用相同版本，接入允许设备互访的同一局域网。
2. 房主在「联机合作」中创建房间，访客刷新列表并加入。
3. 双方准备后，由房主点击「开始冒险」。战斗中，双方都结束行动后才进入敌方回合。

若搜索不到房间，访客可选择「手动直连」，按 `房主IPv4地址/端口/房间号` 输入房主大厅显示的信息，例如 `192.168.1.23/26888/100001`。若连接失败，检查网络隔离设置和防火墙对游戏的访问权限。

## 项目组成

| 目录 | 内容 |
| --- | --- |
| [Classes](Classes) | 战斗规则、角色与卡牌、冒险流程、界面、联机和回放 |
| [Resources](Resources) | 游戏美术、字体、音乐和音效 |
| [proj.win32](proj.win32) · [proj.android](proj.android) | Windows 与 Android 平台工程 |
| [cmake](cmake) · [scripts](scripts) | 共享源码清单、依赖初始化与打包脚本 |
| [tests](tests) | 战斗、协议和联机集成测试 |

## 项目文档

[课程要求](期末作业说明.pdf) · [核心架构](docs/architecture/core-design.md) · [战斗流程](docs/architecture/battle-flow.md) · [地图生成](Classes/Content/地图生成系统设计.md) · [界面设计](docs/成员C-界面与交互设计.md) · [联机机制](docs/development/network-online-lobby-log.md)

<a id="build"></a>
## 编译与运行

### Windows

开发环境为 Windows 11 x64、Visual Studio 2026（C++ 桌面开发、MSVC 19.51、Windows SDK）、CMake 4.5.1（最低 4.2）和 Git for Windows。构建目标为 Win32 x86。

在 PowerShell 中执行以下命令，初始化 Cocos2d-x 4.0 和预编译依赖，编译后启动游戏。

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
adb install -r ./app/build/outputs/apk/debug/app-debug.apk
cd ..
```

更多配置见 [Android 构建与设备测试记录](docs/development/android-multiplayer-integration.md)。

## 团队分工

| 成员 | 主要职责 | 开发分支 |
| --- | --- | --- |
| A | 核心架构、战斗规则、公共接口与集成测试 | [feature/a-core](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/a-core) |
| B | 角色、卡牌、敌人、遗物和冒险内容 | [feature/b-content](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/b-content) |
| C | 场景、界面、游戏交互和表现 | [feature/c-ui](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/c-ui) |
| D | 通信协议、局域网发现、房间与同步、断线恢复及主菜单设计 | [feature/d-network](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/feature/d-network) |

## 资源与许可

项目使用 [Cocos2d-x 4.0](https://github.com/cocos2d/cocos2d-x/tree/e3438ed3fd10a304b7ca2cd3dad9b29fead818d2)。字体许可见[霞鹜文楷](Resources/Art/OFL.txt)、[UnifrakturCook](Resources/Art/UnifrakturCook-OFL.txt) 和[小薇](Resources/Art/XiaoWei-OFL.txt)。部分美术素材的生成过程见[美术提示词记录](docs/art-prompts.md)。
