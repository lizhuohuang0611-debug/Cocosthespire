# 游戏内容与冒险流程

本模块负责角色、卡牌、敌人和地图内容，管理玩家从选择角色、规划路线到挑战最终巨龙的整局冒险。

## 模块流程

```mermaid
flowchart TD
    subgraph Setup["冒险初始化"]
        Character["角色与初始牌组"] --> Ancient["选择先古遗物"]
        Ancient --> Stage["生成章节路线与房间"]
    end
    subgraph Rooms["房间处理 · AdventureRun"]
        Node{"进入哪类房间？"}
        Node -->|"战斗"| Encounter["选择敌人阵容，装配牌组与遗物"]
        Encounter --> Fight{"战斗结果"}
        Fight -->|"获胜并继续"| Loot["选牌、领取或跳过奖励"]
        Node -->|"商店与火堆"| Service["购买、删牌、升级或恢复生命"]
        Node -->|"事件与宝箱"| Event["结算选项代价和收益"]
    end
    subgraph Progress["跨战斗进度"]
        Save["写回生命、金币、永久牌组与遗物"] --> Advance{"是否击败阶段首领？"}
    end
    Stage --> Node
    Loot --> Save
    Service --> Save
    Event --> Save
    Advance -->|"否，选择下一节点"| Node
    Advance -->|"是，进入下一章"| Stage
    Fight -->|"战败或击败最终巨龙"| Finish["结束冒险并记录战报"]
```

源码入口：[AdventureRun.cpp](Classes/Content/AdventureRun.cpp) · [CardCatalog.cpp](Classes/Content/CardCatalog.cpp) · [FullRunTests.cpp](Classes/Content/Tests/FullRunTests.cpp)

## 角色与卡组构筑

战士、猎手和浪人拥有不同的起始牌组与卡牌选择。玩家可以通过战斗奖励、商店和事件获得新卡，也可以跳过奖励、升级或移除卡牌，调整后续战斗的抽牌组合。

遗物在满足条件时自动触发，药水由玩家选择使用时机和目标。卡牌图鉴与战斗界面使用同一套卡牌定义，展示费用、效果和升级变化。

## 地图与房间

- **路线生成**：三张常规地图和一张最终地图组成冒险路线。地图先确定节点类型，玩家进入战斗节点时再选择具体遭遇。
- **资源管理**：商店提供购卡、购买遗物和药水、移除卡牌等服务。火堆提供休息和牌组调整，宝箱与事件带来额外奖励或选择。
- **冒险进度**：房间结束后更新生命、金币、牌组和遗物。下一场战斗根据这些数据生成入场状态。

## 敌人与首领

普通敌人、精英和首领各有行动规则。敌人根据战场状态选择招式和目标，并向玩家展示行动意图。双人模式按章节调整敌人的生命和防御数值。
