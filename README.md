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
- `1`：调试胜利（单机战斗、联机战斗仅房主有效）。
- `F11`：切换全屏。

## 联机大厅与整局双人冒险当前范围

主菜单“联机合作”已接入联机大厅场景（`Classes/Scenes/OnlineScene.cpp`），底层由 `Classes/Network/OnlineLobby.*` 与 `Classes/Network/OnlineAdventure.*` 驱动：

- 已完成：房主创建/解散房间、局域网 UDP 房间发现与列表刷新、点击加入、双方准备/取消准备、加入拒绝与断线中文提示、键盘输入 `地址/端口/房间号` 手动直连；房主侧以 `AdventureRun` 为唯一权威记录。
- 已完成：双方开始冒险后依次选择角色、确认角色、选择先古遗物并确认，随后进入联机地图。地图支持双方投票选路；投票不同时由房主随机抽取并播放抽取动画，结果同步给双方。整局支持普通/精英/首领/最终巨龙战斗、战后双方选牌奖励、遗物、火堆、事件、商店与阶段推进。
- 已完成：联机地图可查看双方牌组、遗物、药水、生命和金币；选牌与选遗物界面使用单机卡面和说明，队友操作不会收起本地选择面板。
- 已完成：双人怪物 HP 倍率、单体/交替意图与群体意图规则；联机战斗标题显示实际阶段与层数，先结束回合的一方显示等待队友；房主可按 `1` 秒杀怪物用于测试。
- 已完成：房主暂停菜单提供“重置当前战斗（SL）”，按原种子和开战快照重开并同步双方；访客断线后可在地图界面重新连接并恢复到恢复后的战斗。
- 协议当前版本为 v9，拒绝与旧客户端混用；联机双方需使用同一版本。
- 尚未人工验收：真实游戏窗口为 GLFW/OpenGL 自绘界面，双窗口像素点击与两机局域网实测仍需人工核对。
- 自动化验证：Win32 / VS 2026 / Debug 下完整编译通过，60 个 CTest 全部通过，覆盖角色/先古遗物选择、路线冲突抽取、事件分歧、真实双人战斗、SL 重置快照恢复与断线重连。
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
