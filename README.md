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

## 联机大厅与首场联机战斗当前范围

主菜单“联机合作”已接入联机大厅场景（`Classes/Scenes/OnlineScene.cpp`），底层由 `Classes/Network/OnlineLobby.*` 驱动：

- 已完成：房主创建/解散房间、局域网 UDP 房间发现与列表刷新、点击加入、双方准备/取消准备、加入拒绝与断线中文提示、键盘输入 `地址/端口/房间号` 手动直连；房主侧已提供以 `AdventureRun` 为唯一权威记录的 `AdventureRunHost`（权威入场配置同步、断线后从入口检查点换新 `BattleId` 恢复、旧命令失效、终局结算与双方选牌奖励写回），代码位于 `Classes/Network/AdventureRunHost.*`。
- 已完成（本次新增）：双方都准备后，房主出现可用的“开始冒险”按钮；房主默认以双方铁甲角色创建真实 `AdventureRun`，从第 1 层第一场怪物节点开战，访客自动进入同一场战斗。联机战斗已接通出牌、选目标、待选效果、结束回合、敌方回合与双方回合推进；本地玩家显示自身手牌/能量/生命/格挡/状态，队友以“队友”信息条显示生命、格挡与是否已结束回合；队友持有待选效果时本地只读显示“等待队友做出选择...”。胜利/失败后显示横幅并由房主调用 `AdventureRunHost::Finish()`，双方约 1.8 秒后返回主菜单；暂停菜单“放弃本局”也会关闭联机连接并返回主菜单。
- 尚未实现：联机地图移动、战斗奖励选牌、事件、商店、药水同步；首场战斗结束后不会进入奖励/下一节点，而是直接返回主菜单；双方固定使用铁甲角色；联机战斗中途断线/重连的界面提示与恢复流程尚未接到 `BattleScene`；访客异步命令被权威端拒绝时的错误回执尚未单独提示。
- 尚未验证：完整 `CocosTheSpire` 目标已在 Win32 / VS 2026 / Debug 下真实编译通过，全部 35 个 CTest 用例通过（含本机回环 UDP/TCP 的联机开战、在线视图适配与双人回合同步测试）；但尚未进行两机局域网实测与双窗口真实 GUI 点击验收，联机界面布局与动画效果也未经人工截图核对。
- 详细记录见 [联机大厅接入与房主冒险权威记录](docs/development/network-online-lobby-log.md)。

## 界面与交互修复

- 卡面统一使用 `Content/CardDescriptions`，战斗、奖励、牌组、商店与事件共用同一份文本。
- 战斗中可查看抽牌堆与弃牌堆（按定义排序，不暴露抽牌顺序）；战斗历史支持滚轮翻看更早记录。
- 选牌面板同一请求保留已选项并支持分页；隐藏暂停层不再拦截点击；单敌人时自动索敌。
- 敌人意图按力量、虚弱、易伤等修正后显示，状态意图显示具体状态名；胜利结算不再误报敌方回合。
- 火堆按正式可升级/可删除规则筛选并分页；商店接入卡牌、药水、遗物与删牌服务；事件与首领遗物目标由玩家选择。
- 地图自动存档并提供手动存档；主菜单显示「继续游戏」。
- 种子系统：角色选择界面显示本局种子，可「随机种子」重掷或「输入种子」手动指定（回车确认、Esc 取消）；地图底栏显示当前种子，存档/读档保留种子。主菜单移除全屏按钮，F11 快捷键仍可切换全屏。
- 卡牌稀有度边框与升级内描边；战斗日志与状态变化记录更完整。
- 药水：战士与猎手的 6 瓶角色药水接入战斗内使用（鲜血药水、灰水、士兵炖汤、毒药水、狡诈药水、罐装幽灵）；战斗界面「药水」按钮可查看并选用，地图界面可局外使用回血药水；商店与掉落池同步放开角色药水。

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
.\build\Classes\Content\Debug\cts_card_description_tests.exe
.\build\Classes\Content\Debug\cts_adventure_save_tests.exe
```

## 文档

- [界面层接入说明](docs/architecture/c-ui-integration.md)
- [成员C 界面与交互设计](docs/成员C-界面与交互设计.md)
- [开发环境与常见问题](docs/development-environment.md)
- [模块职责与双人战斗边界](docs/architecture/module-ownership.md)
- [联机大厅接入与房主冒险权威记录](docs/development/network-online-lobby-log.md)
