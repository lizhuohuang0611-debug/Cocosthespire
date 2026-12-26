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

.\build\win32-vs2026\bin\CocosTheSpire\Debug\CocosTheSpire-v0.2.4.exe
```

Win32 可执行文件名的版本后缀与主菜单页脚均由根目录 `CMakeLists.txt` 的项目版本生成；构建目标仍为 `CocosTheSpire`。

发新版时只改 `project(CocosTheSpire VERSION x.y.z ...)`，再打带同一版本号的发布包（生成在构建目录下，同名包已存在时不覆盖）：

```powershell
cmake --build build/win32-vs2026 --config Release --target CocosTheSpireRelease
```

本机已有 Cocos2d-x 源码时，可以覆盖引擎路径：

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A Win32 `
      -DCOCOS2DX_ROOT_PATH="D:/Programming Paradigms/cocos2d-x-4.0"
```

## 单机存档

官方 Win32 可执行文件（包括旧版 `CocosTheSpire.exe` 和 `CocosTheSpire-v<主版本>.<次版本>.<修订号>.exe`）共用 `%LOCALAPPDATA%\CocosTheSpire\cts_save.dat`。更换版本不需要迁移存档；开发者使用其他可执行文件名时仍使用各自独立的存档目录，不会被合并。

运行本机冒烟测试时，请设置一个全新的绝对目录，避免读写玩家存档：

```powershell
$env:CTS_SAVE_DIR = Join-Path $env:TEMP ("CocosTheSpire-smoke-" + [guid]::NewGuid())
Start-Process .\build\win32-vs2026\bin\CocosTheSpire\Debug\CocosTheSpire-v0.2.4.exe -Wait
Remove-Item Env:CTS_SAVE_DIR
```

测试存档位于该目录的 `cts_save.dat`；如需测试读档，可先把测试存档复制到该目录。相对路径不会回退到玩家存档。

## 操作

- 鼠标：选择角色、地图节点、卡牌、目标、按钮和遗物。
- `空格`：结束回合。
- `Tab`：打开/关闭战斗日志。
- `F8`：在正式冒险的战斗或地图打开「战斗复盘」，联机不暂停队友。
- `Esc`：暂停或关闭当前面板。
- `F11`：切换全屏。
- 主菜单右上角「新手教程」：自动演示走地图、出牌、格挡与结束回合、领取奖励。可翻页或重播，按 `Esc` 返回，不影响存档。

## 战斗复盘和历史战报

正式单机、双人冒险支持实时复盘和整局结算。面板按席显示实际对敌扣血、攻击等伤害消耗的敌方格挡、自身吸收伤害、实际失血、战斗内实收治疗、实际出牌（包括重放和自动打出）和倒地。无法归给某席的对敌伤害单独列出。每场战斗可查看楼层、轮数和胜负；牌组页显示各席常用牌与当前／最终永久牌组，不作按卡伤害归因。

主菜单「历史战报」保留本机最近 100 局完成的正常冒险，可按模式和胜负筛选。单机读旧档时仅从恢复后开始记录新统计；房间回退或战斗重开不会重复计入已丢弃的尝试。历史独立保存在存档目录的 `cts_run_history.dat`，不会上传至服务器。调试试炼不进入历史。

## 联机大厅与整局双人冒险当前范围

主菜单“联机合作”已接入联机大厅场景（`Classes/Scenes/OnlineScene.cpp`），底层由 `Classes/Network/OnlineLobby.*` 与 `Classes/Network/OnlineAdventure.*` 驱动：

- 已完成：房主创建/解散房间、局域网 UDP 房间发现与列表刷新、点击加入、双方准备/取消准备、加入拒绝与断线中文提示、键盘输入 `地址/端口/房间号` 手动直连；房主侧以 `AdventureRun` 为唯一权威记录。
- 已完成（本次新增）：双方准备后房主点击“开始冒险”进入联机地图（`Classes/Scenes/OnlineMapScene.cpp`）。双方在地图上投票选择同一层路线：投同一节点即进入该节点；若选择不同，由房主随机二选一并同步给双方。整局流程支持普通/精英/首领/最终巨龙战斗、战后双方各自领取或跳过奖励牌（含狩猎额外奖励组）、精英/宝箱/首领遗物、火堆（休息/升级/删除）、事件与事件选牌、商店（买牌/药水/遗物/删牌/离开）、阶段推进与最终胜负结算；战斗结束后返回联机地图继续下一层，通关或失败后返回主菜单。
- 已完成（本次新增）：双人普通怪物 HP 使用文档约定倍率 `(hp * 9 + 4) / 5`（`duo.maxHp`）；单体/交替类意图按敌人站位与回合奇偶交替选择一名玩家，不再用单人全体意图的数值同时命中两人；群体意图仍按双人规则作用于两名存活玩家；Boss 与巨龙沿用各自阶段规则。战斗界面队友信息条展示生命、格挡、状态与是否已结束回合，双方均可在联机战斗中使用本地手牌和待选效果。
- 已完成（本次新增）：协议 v24 统一整局联机冒险、战斗地图和双人遗物置换：在原有战斗同步、卡牌感染与药水槽位字段之外增加 `AdventureAction` / `AdventureState` 原始字节负载消息；房主在 `OnlineLobby` 中排空访客动作、推进权威状态机并广播只读视图，访客只提交动作并渲染房主视图。
- 开局双方独立选择角色、查看初始牌组和遗物，再确认先古遗物。需要选牌的先古使用房主同步的真实候选或初始牌组下标；不默认替玩家选牌。房主可重置当前战斗，访客断线后可尝试重连。
- 商店的多利之镜使用本人合法牌组目标，确认后才结算。火堆升级与删牌可分页查看目标并先选后确认。
- 真实双窗口的联机布局和动画仍需人工验收。
- 自动化验证：Win32 / VS 2026 / Debug 下完整编译通过，60 个 CTest 全部通过。`cts_online_lobby_tests` 使用本机回环真实 TCP/UDP 驱动两套 `OnlineLobby`，覆盖发现/直连/准备、同路线投票、路线冲突随机但两端一致、真实双人战斗自动打到胜利、奖励选牌返回地图、双人怪物 HP 倍率与单体意图交替；另驱动真实 `AdventureRun` 与战斗核心完成四阶段整局流程（地图、事件、商店、火堆、宝箱、遗物、Boss 遗物、阶段推进、巨龙胜利）。真实游戏窗口为 GLFW/OpenGL 自绘界面，无可访问性树，双窗口像素点击实机自动化未纳入 CTest，仍需人工双窗口或两机局域网验收。
- 详细记录见 [联机大厅接入与房主冒险权威记录](docs/development/network-online-lobby-log.md)。

## 界面与交互修复

- 卡面统一使用 `Content/CardDescriptions`，战斗、奖励、牌组、商店与事件共用同一份文本。随机获得或转换的卡牌在结算成功后展示实际卡面；局外转换展示原牌与结果，隐藏牌区的提示不包含抽牌顺序或实例位置。
- 战斗中可查看抽牌堆与弃牌堆（按定义排序，不暴露抽牌顺序）；战斗历史支持滚轮翻看更早记录。
- 选牌面板同一请求保留已选项并支持分页；隐藏暂停层不再拦截点击；单敌人时自动索敌。
- 敌人意图按力量、虚弱、易伤等修正后显示，状态意图显示具体状态名；胜利结算不再误报敌方回合。
- 火堆按正式可升级/可删除规则筛选并分页；商店接入卡牌、药水、遗物与删牌服务；事件与首领遗物目标由玩家选择。
- 单机自动存档，主菜单显示「继续游戏」；商店、事件可以不保存本房间返回主菜单。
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

正式内容自带 CTest 回归，其中 `cts_full_run_tests` 会验证固定种子的 35 层完整通关，`cts_online_lobby_tests` 会使用本机回环 TCP/UDP 验证联机整局流程。构建测试目标后可运行：

```powershell
ctest --test-dir build/win32-vs2026 -C Debug --output-on-failure --timeout 180
```

## 文档

- [界面层接入说明](docs/architecture/c-ui-integration.md)
- [成员C 界面与交互设计](docs/成员C-界面与交互设计.md)
- [开发环境与常见问题](docs/development-environment.md)
- [模块职责与双人战斗边界](docs/architecture/module-ownership.md)
- [联机大厅接入与房主冒险权威记录](docs/development/network-online-lobby-log.md)
