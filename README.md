# 场景、界面与游戏交互

本模块负责玩家在主菜单、角色选择、地图、战斗和结算之间的操作流程，将游戏状态转换为画面、动画和音频反馈。

## 模块流程

```mermaid
flowchart TD
    subgraph Flow["场景导航 · SceneRouter"]
        Menu["主菜单"] --> Solo["单机角色选择"]
        Menu --> Lobby["联机大厅"]
        Solo --> Map["冒险地图"]
        Lobby --> Map
        Map -->|"非战斗房间"| Panel["商店、火堆与事件面板"]
        Panel -->|"确认选择，刷新资源"| Map
    end
    subgraph BattleUI["战斗交互 · BattleScene"]
        Board["展示手牌、能量与敌人意图"] --> Input["选择卡牌与目标，或结束行动"]
        Input --> Send["提交操作"]
        Send --> Reply{"收到什么更新？"}
        Reply -->|"拒绝"| Tip["显示原因，恢复交互"]
        Tip --> Board
        Reply -->|"等待选择"| Select["打开选牌面板"]
        Select -->|"确认选择"| Send
        Reply -->|"战斗更新"| Render["按事件播放动画与日志<br/>按快照刷新数值和牌区"]
        Render -->|"继续战斗"| Board
    end
    Map -->|"战斗房间"| Board
    Render -->|"战后奖励"| Rewards["查看牌组，选牌或跳过"]
    Rewards --> Map
    Render -->|"冒险结束"| Summary["胜负结算与战报"]
```

源码入口：[SceneRouter.cpp](Classes/Common/SceneRouter.cpp) · [MapScene.cpp](Classes/Scenes/MapScene.cpp) · [BattleScene.cpp](Classes/Scenes/BattleScene.cpp)

## 地图与场景导航

地图展示当前位置、可选路线和房间类型。鼠标悬停在图例上时，对应类型的节点会高亮，方便玩家比较路线。进入奖励界面后，玩家仍可查看地图和牌组，再决定是否选牌。

## 战斗交互

- 展示双方生命、格挡、状态、手牌、能量和敌人意图，帮助玩家判断出牌顺序。
- 处理卡牌选择、拖动、目标指定、药水使用和结束回合。遇到额外选牌时，显示候选卡牌并支持滚动浏览。
- 根据战斗结果更新数值和牌区，通过动画与战斗日志呈现伤害、抽牌和状态变化。

## 奖励与辅助界面

战后展示候选卡牌、遗物和跳过入口。商店、火堆和事件界面根据当前资源提供可用操作。新手教程引导玩家完成首次战斗，图鉴用于比较卡牌升级前后的效果。音频模块管理主菜单和游戏场景的背景音乐。
