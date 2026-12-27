# 设计与源码导航

## 一次联机出牌如何完成

访客在界面选择卡牌和目标，客户端把操作编码后发给房主。房主根据连接确定玩家席位，将指令交给战斗核心。核心检查当前阶段、资源与目标，执行动作并产生回执和状态更新。发起者用回执判断操作是否被接受，双方用房主发布的快照更新界面，按事件顺序播放表现。

```mermaid
sequenceDiagram
    participant G as 访客
    participant H as 房主联机模块
    participant B as 战斗核心
    G->>H: 出牌请求
    H->>B: 绑定的玩家身份与命令
    alt 出牌合法
        B-->>H: 回执、快照与事件
        H-->>G: 回执与战斗更新
        H->>H: 更新房主画面
    else 能量不足或目标无效
        B-->>H: 拒绝原因
        H-->>G: 拒绝回执
    end
```

房间准备决定能否开始冒险。进入战斗后，每人独立持有手牌、能量和结束行动状态，敌人状态由双方共享。一人结束行动后，另一人仍可出牌。双方都结束行动后，核心推进到敌人回合。

## 模块与资料

| 模块 | 代码入口 | 设计资料 |
| --- | --- | --- |
| 战斗状态、回合和动作结算 | [Core](../Classes/Core)、[Battle](../Classes/Battle) | [核心设计](architecture/core-design.md) · [战斗流程](architecture/battle-flow.md) · [牌堆规则](architecture/card-pile-rules.md) |
| 角色、卡牌、敌人和地图 | [Content](../Classes/Content) | [内容接入](development/content-design-implementation-handoff.md) |
| 场景、控件和状态展示 | [Scenes](../Classes/Scenes)、[UI](../Classes/UI) | [界面设计](成员C-界面与交互设计.md) |
| 房间、联机冒险和消息编码 | [Network](../Classes/Network)、[Protocol](../Classes/Protocol) | [局域网发现](development/network-lan-discovery.md) · [联机大厅](development/network-online-lobby-log.md) |
| 战斗复盘和历史战报 | [Records](../Classes/Records) | [操作与存档](../README.md#操作与存档) |

[模块契约](architecture/module-contracts.md)记录跨模块的数据归属和交互约定。[开发记录](development/)按阶段保留了设计、交接和联调过程，其中的功能范围对应各自编写时的版本。当前操作步骤见[项目首页](../README.md)。

## C++ 特性的选择

| 特性 | 使用场景 | 解决的设计问题 |
| --- | --- | --- |
| STL 容器 | [WireTypes.h](../Classes/Protocol/WireTypes.h) 用 `std::vector` 保存状态列表和技能目标 | 每次行动的目标数量会变化，容器按需增长，并保留编码与读取时的元素顺序。 |
| 函数模板 | [Codec.cpp](../Classes/Protocol/Codec.cpp) 中的 `WriteVector` 和 `ReadVector` | 不同列表都要处理长度和逐项读写。模板复用列表格式，由调用方提供单个元素的读写函数，减少两端格式不一致的风险。 |
| C++17 联合类型 | [WireTypes.h](../Classes/Protocol/WireTypes.h) 的 `ChoiceOption` 用 `std::variant` 保存实体 ID 或卡牌实例 ID | 一次选择只对应一种目标。类型本身记录当前选项，避免两个独立字段同时生效或互相矛盾。 |
| C++17 可选值 | [OnlineLobby.h](../Classes/Network/OnlineLobby.h) 的 `HostAdventureSeed()` 返回 `std::optional` | 大厅中可能尚未创建冒险。调用方可以区分缺少种子和种子恰好为零的情况。 |

## 验证

[集成测试](../tests/integration)覆盖模块协作。[联机大厅测试](../tests/integration/OnlineLobbyTests.cpp)在本机通过回环连接运行。双机验收时应分别检查房间发现、手动直连、双方准备、交叉出牌、回合推进和战后结算，确认双方看到的敌人生命值、玩家能量与地图进度一致。

手动测试前可在 PowerShell 设置临时存档目录，避免改动常用存档。测试读档时在同一窗口再次启动游戏，结束测试后清除该环境变量。

```powershell
$env:CTS_SAVE_DIR = Join-Path $env:TEMP ("CocosTheSpire-smoke-" + [guid]::NewGuid())
Start-Process .\build\win32-vs2026\bin\CocosTheSpire\Release\CocosTheSpire-v0.3.9.exe -Wait
Remove-Item Env:CTS_SAVE_DIR
```
