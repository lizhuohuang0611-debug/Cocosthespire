# 界面层接入说明

本文档说明当前界面层如何接入正式冒险与战斗内容，以及主要代码位置和已知限制。
设计细节见 [成员C-界面与交互设计](../成员C-界面与交互设计.md)。

## 1. 当前数据流

```
CharacterSelectScene
  └─ AncientOffer::DrawPlayable / Confirm
       └─ GameSession::StartNewRun(角色, 种子, 先古结果)
            ├─ AdventureRun            （唯一永久状态）
            └─ AdventureBattleClient   （唯一单机战斗入口）

MapScene
  └─ AdventureRun::Enter(节点)
       ├─ Monster / Elite / Boss / Dragon → BattleScene
       ├─ Campfire → Camp
       ├─ Chest / Shop → OpenRelics / ChooseRelic
       └─ Event → Vote / SettleEvent / ChooseEventCard

BattleScene
  ├─ AdventureBattleClient::start
  ├─ AdventureBattleView + BattleFacadeAdapter
  └─ 结束 → AdventureBattleClient::finish

RewardScene
  ├─ OpenCards / ChooseCard
  ├─ OpenRelics / ChooseRelic（精英、宝箱）
  └─ OpenBossRelics / ChooseBossRelic → AdvanceStage（阶段首领）

MapScene / MainMenuScene
  ├─ GameSession::SaveGame（地图自动存档、顶栏“存档”）
  └─ GameSession::LoadGame（主菜单“继续游戏”）→ MapScene
```

界面不复制战斗规则，也不另建第二份永久状态。牌组、生命、金币、遗物和地图进度都以
`AdventureRun` 为准，战斗只通过 `IBattleClient` 提交命令、读取快照和事件。

## 2. 主要文件

| 路径 | 说明 |
| --- | --- |
| `Classes/Common/GameSession.{h,cpp}` | 持有 `AdventureRun` 与 `AdventureBattleClient`，提供地图、战斗、奖励、休息、商店、事件与存档等界面端口 |
| `Classes/Common/AdventureSave.{h,cpp}` | 存档文件路径、单机读写与 GameSession 状态封装 |
| `Classes/Content/AdventureSave.{h,cpp}` | 正式冒险检查点的二进制编码/解码（资源、地图、事件、随机流） |
| `Classes/Common/CardText.{h,cpp}` | 战斗、奖励、牌组、商店与事件共用的卡面文本生成 |
| `Classes/Common/BattleFacadeAdapter.{h,cpp}` | 把正式 `IBattleClient` 的快照与事件投影为界面使用的 `BattleViewState` |
| `Classes/Integration/AdventureBattleView.{h,cpp}` | 从正式卡牌目录读取卡面文本，按快照建立敌人名称表 |
| `Classes/Common/UiRandom.h` | 界面层奖励品质、先古抽取的随机源 |
| `Classes/Common/RelicInfo.h` | 从正式遗物目录读取名称与说明 |
| `Classes/Scenes/CharacterSelectScene.cpp` | 正式角色、先古遗物三选一与开局 |
| `Classes/Scenes/MapScene.cpp` | 正式 `StageMap` 展示、滚动、房间入口、火堆、宝箱、商店、事件 |
| `Classes/Scenes/BattleScene.cpp` | 正式战斗、事件驱动动画、选择面板、结算交接 |
| `Classes/Scenes/RewardScene.cpp` | 正式卡牌奖励、精英遗物、首领遗物与换图 |
| `Classes/UI/` | 主题、卡牌、手牌、血条、能量、意图、状态、日志、遗物栏等纯表现控件 |

## 3. 角色与开局

角色选择读取正式角色表，支持铁甲战士、静默猎手和浪人。开局使用
`AncientOffer::DrawPlayable` 抽取三件先古遗物，确认后把 `AncientResult` 交给
`AdventureSeat`。如果先古遗物需要删牌、变化或升级初始牌，界面会继续显示初始牌列表让玩家选择；
旧书页、精装手册、无字书等会显示正式卡牌三选一，跳过规则按正式内容处理。
如果先古组合被正式规则拒绝，界面退回该角色的默认正式开局。

## 4. 战斗

`BattleScene` 在进入时通过 `GameSession::BeginBattle` 启动当前房间的正式战斗。
快照由 `BattleFacadeAdapter` 转为 `BattleViewState`，手牌、血条、能量、状态和意图
都从快照读取。命令仍通过 `IBattleClient::submit` 提交，事件按顺序播放。

结束回合、出牌、中途选牌/选目标分别使用 `EndTurnCommand`、`PlayCardCommand`、
`ChooseCardsCommand` 和 `ChooseTargetCommand`。战斗胜利后先调用
`AdventureBattleClient::finish`，再进入奖励界面。

## 5. 地图与房间

地图节点、层数、列和连线来自正式 `StageMap`，当前进度来自 `AdventureRun`。

- 火堆：休息、升级、删除，全部调用 `AdventureRun::Camp`；升级/删除按正式可升级/可删除规则筛选并分页。
- 宝箱：显示 `OpenRelics` 的候选，选择或放弃后关闭。
- 商店：展示角色牌、无色牌、遗物、药水与删牌服务，全部调用 `AdventureRun::Stock/BuyCard/BuyPotion/ChooseRelic/RemoveAtShop`。
- 事件：显示正式事件名称与选项，选项通过 `Vote` / `SettleEvent` 结算；需要牌或遗物目标时由玩家逐项选择，再以 `SettleEventWithTargets` 提交；事件产生的卡牌三选一通过 `EventOffer` / `ChooseEventCard` 展示。
- 阶段首领：选牌后显示 `OpenBossRelics`，星盘/空鸟笼/仿制印章由玩家选择目标牌，确认后 `AdvanceStage` 生成下一阶段地图。
- 最终地图：第二层为巨龙，胜利后直接进入通关结算。
- 地图顶栏「存档」与回到地图时的自动存档写入 `cts_save.dat`，主菜单「继续游戏」读档回到地图。

## 6. 已知限制

- 药水系统只保留数据，不提供使用界面；事件奖励的药水请求暂不弹窗。
- 双人联机、房间列表和 Ready 尚未接入界面。
- 战斗历史为可滚动的最近记录面板（最多 400 条），不是独立的历史场景。
- 卡牌说明由正式效果数据生成，动态规则只显示条件与公式，不复制一套战斗计算。
- 无音效与美术资源，界面仍以 `DrawNode` 程序化绘制为主。

## 7. 构建

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A Win32 `
      -DCOCOS2DX_ROOT_PATH="D:/Programming Paradigms/cocos2d-x-4.0"
cmake --build build --config Debug --parallel 8
```

产物：`build/bin/CocosTheSpire/Debug/CocosTheSpire.exe`。
