# CocosTheSpire

CocosTheSpire 是一个基于 Cocos2d-x 4.0 的 Win32 单人卡牌爬塔课程项目。当前版本已经接入正式冒险与战斗内容：三名可选角色、先古遗物开局、分支地图、真实怪物与卡牌战斗、战后选牌、精英/首领遗物、火堆、宝箱、事件、商店和最终巨龙。

## 开发环境

- Windows 11 x64，构建目标为 Win32（x86）。
- Visual Studio 2026，安装「使用 C++ 的桌面开发」、MSVC 19.51 和 Windows SDK。
- CMake 4.5.1、Git for Windows、Windows PowerShell。
- Cocos2d-x 4.0，子模块固定在 `cocos2d-x-4.0` 对应提交 `e3438ed3fd10a304b7ca2cd3dad9b29fead818d2`。

## 初始化依赖

在本项目根目录执行以下命令。PowerShell 脚本获取官方 `metal-support-22` 预编译依赖并验证归档校验值。

```powershell
git submodule update --init -- third_party/cocos2d-x
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\init-cocos-deps.ps1
```

## 配置、编译和运行

```powershell
cmake -S . -B build/win32-vs2026 `
    -G "Visual Studio 18 2026" `
    -A Win32

cmake --build build/win32-vs2026 `
    --config Debug `
    --parallel 8

.\build\win32-vs2026\bin\CocosTheSpire\Debug\CocosTheSpire.exe
```

本机已有 Cocos2d-x 源码时，可以覆盖引擎路径：

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A Win32 `
      -DCOCOS2DX_ROOT_PATH="D:/Programming Paradigms/cocos2d-x-4.0"
```

## 操作

- 鼠标：选择角色、地图节点、卡牌、目标、按钮和遗物。
- `空格`：结束回合。
- `Tab`：打开/关闭战斗日志。
- `Esc`：暂停。
- `F11`：切换全屏。
- 地图顶栏「存档」可手动保存；回到地图时也会自动保存。主菜单出现「继续游戏」后可读档。
- 战斗中点抽牌堆/弃牌堆图标可查看牌堆（按定义排序，不显示抽牌顺序）。

## 存档

单机存档位于 Cocos 可写目录的 `cts_save.dat`。存档只在地图等非战斗稳定状态写入，
包含角色、种子、地图进度、生命、金币、牌组、遗物、商店/事件/遗物池状态与界面随机源。
战斗中途退出后，「继续游戏」会回到进入该房间前的地图存档点。

## 联机大厅当前范围与未完成项

主菜单“联机合作”已接入联机大厅场景（`Classes/Scenes/OnlineScene.cpp`），底层由 `Classes/Network/OnlineLobby.*` 驱动：

- 已完成：房主创建/解散房间、局域网 UDP 房间发现与列表刷新、点击加入、双方准备/取消准备、加入拒绝与断线中文提示、键盘输入 `地址/端口/房间号` 手动直连；房主侧已提供以 `AdventureRun` 为唯一权威记录的 `AdventureRunHost`（权威入场配置同步、断线后从入口检查点换新 `BattleId` 恢复、旧命令失效、终局结算与双方选牌奖励写回），代码位于 `Classes/Network/AdventureRunHost.*`。
- 尚未接入：**联机场景只完成大厅、发现、加入和准备，尚不发起真实联机战斗**；`AdventureRunHost` 目前仅由集成测试驱动，尚未与联机场景串联。
- 尚未实现：药水命令与库存同步、访客奖励/地图/商店/事件选择同步；协议仍只有 14 种 CTSP 消息，没有局外冒险、大厅、药水或奖励消息。
- 尚未验证：当前开发环境缺少 `third_party/cocos2d-x` 与 Cocos2d-x 4.0 源码，`OnlineScene.cpp`、主菜单接线及相关场景改动**未经编译器验证**；两机局域网实测与真实 Cocos 游戏进程验收也未进行。已完成的自动测试仅覆盖本机回环 TCP/UDP 与真实内容层，包括 `cts_adventure_online_tests`、`cts_online_lobby_tests`、`cts_content_network_tests` 等。
- 详细记录见 [联机大厅接入与房主冒险权威记录](docs/development/network-online-lobby-log.md)。

## 目录结构

- `Classes/Core/`：战斗系统、状态、抽牌、敌人规划与公共契约。
- `Classes/Content/`：正式角色、卡牌、怪物、首领、遗物、事件、商店与地图生成。
- `Classes/Battle/`：动作执行与战斗内部系统。
- `Classes/Network/`、`Classes/Protocol/`：联机与协议层。
- `Classes/Common/`：界面与规则层之间的端口、会话和视图投影。
- `Classes/Integration/`：正式单机战斗视图。
- `Classes/Scenes/`、`Classes/UI/`：场景与表现控件。
- `Classes/Mock/`：旧原型后端，仅保留作对照，不再作为正式流程入口。

## 测试

正式内容自带 CTest 回归，其中 `cts_full_run_tests` 会验证固定种子的 35 层完整通关。
构建测试目标后可运行：

```powershell
.\build\Classes\Content\Debug\cts_full_run_tests.exe
.\build\Classes\Content\Debug\cts_adventure_save_tests.exe
```

## 文档

- [界面层接入说明](docs/architecture/c-ui-integration.md)
- [成员C 界面与交互设计](docs/成员C-界面与交互设计.md)
- [开发环境与常见问题](docs/development-environment.md)
- [模块职责与双人战斗边界](docs/architecture/module-ownership.md)
- [联机大厅接入与房主冒险权威记录](docs/development/network-online-lobby-log.md)
