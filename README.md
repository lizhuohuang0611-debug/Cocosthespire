# CocosTheSpire

一款用 C++17 和 Cocos2d-x 4.0 开发的卡组构筑冒险游戏，支持单人闯关和局域网双人合作。选择角色和初始遗物，在分岔地图上规划路线，通过战斗、商店和事件调整牌组，挑战最终巨龙。

[下载发行版](https://github.com/lizhuohuang0611-debug/Cocosthespire/releases) · [双人联机](#双人联机) · [从源码构建](#从源码构建) · [设计与实现](docs/README.md)

## 在 Windows 上运行

从发行页下载文件名以 `-Win32.zip` 结尾的游戏包。GitHub 自动生成的 Source code 压缩包仅含源码。完整解压游戏包，在解压目录中运行 `CocosTheSpire-v版本号.exe`，保留同目录下的 DLL 和 `Resources` 文件夹。

首次游玩可从主菜单进入「新手教程」，了解路线选择、出牌、格挡和战后奖励。教程可以重播，按 Esc 返回。

## 双人联机

两台电脑使用相同版本，连接到允许设备互访的同一局域网。若 Windows 防火墙弹出提示，在可信的专用网络上允许游戏通信。

1. **房主**进入「联机合作」，创建房间，保持大厅开启。
2. **访客**进入「联机合作」，刷新房间列表，选择房主的房间并加入。
3. **双方**确认角色和准备状态。两人都准备好后，房主点击「开始冒险」。
4. 在地图上分别投票。选择相同时直接进入该节点，选择不同时由房主程序在两项中随机选取。战斗中各自使用手牌和能量，共同对付敌人。双方均结束行动后进入敌方回合。

**搜不到房间时**，在房主电脑运行 `ipconfig`，查看当前网卡的 IPv4 地址。访客选择「手动直连」，按 `房主IP/端口/房间号` 输入并按回车，例如 `192.168.1.23/26888/100001`。三项都要换成实际值。房间发现使用 UDP，连接使用 TCP。若直连也失败，检查是否启用了访客网络隔离，以及防火墙是否允许游戏通信。

## 操作与存档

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

## 从源码构建

Windows 11 x64，目标平台为 Win32（x86）。安装 Visual Studio 2026 的「使用 C++ 的桌面开发」工作负载、MSVC 19.51、Windows SDK、Git for Windows 和 CMake（最低 4.2，项目环境为 4.5.1）。

在 PowerShell 中运行以下命令。子模块固定 Cocos2d-x 4.0，初始化脚本下载并校验对应的预编译依赖。

```powershell
git clone --branch develop https://github.com/lizhuohuang0611-debug/Cocosthespire.git
cd Cocosthespire
git submodule update --init -- third_party/cocos2d-x
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/init-cocos-deps.ps1
cmake -S . -B build/win32-vs2026 -G "Visual Studio 18 2026" -A Win32
cmake --build build/win32-vs2026 --config Release --parallel 8
.\build\win32-vs2026\bin\CocosTheSpire\Release\CocosTheSpire-v0.3.9.exe
```

已有包含完整依赖的引擎目录时，可跳过引擎初始化，在配置命令末尾追加 `-DCOCOS2DX_ROOT_PATH="D:/cocos2d-x-4.0"`，并替换为实际路径。

## 测试与打包

在仓库根目录执行。CTest 包括战斗规则、通信协议和本机 TCP/UDP 回环测试。双机联机需另行验证。

```powershell
ctest --test-dir build/win32-vs2026 -C Release --output-on-failure --timeout 180
cmake --build build/win32-vs2026 --config Release --target CocosTheSpireRelease
```

打包目标在 `build/win32-vs2026/` 生成 `CocosTheSpire-v0.3.9-Win32.zip`。版本号取自 [GameSources.cmake](cmake/GameSources.cmake) 的 `CTS_GAME_VERSION`。同名包已存在时脚本会停止，避免覆盖已有产物。

更多资料见[设计与源码导航](docs/README.md)、[开发环境与常见问题](docs/development-environment.md)和 [Android 联机接入记录](docs/development/android-multiplayer-integration.md)。
