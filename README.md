# CocosTheSpire · 游戏内容与冒险流程

**李卓桓** · `feature/b-content` · [分支提交记录](https://github.com/lizhuohuang0611-debug/Cocosthespire/commits/feature/b-content/)

负责角色、卡牌、遗物、药水、敌人和地图内容，以及战斗之间的奖励、牌组和冒险进度。

## 从地图节点到下一场战斗

1. [地图生成系统设计.md](Classes/Content/地图生成系统设计.md)　说明路线、房间类型和遭遇选择。地图节点确定房间类型，进入节点时再选择具体遭遇。
2. [CardCatalog.cpp](Classes/Content/CardCatalog.cpp)　管理卡牌定义与查询，为战斗和界面提供统一的卡牌信息。
3. [AdventureRun.cpp](Classes/Content/AdventureRun.cpp)　组织战斗入场、结算与奖励选择，将获得的卡牌写入永久牌组，供下一场战斗使用。

## 验证与阅读

从[整局冒险测试](Classes/Content/Tests/FullRunTests.cpp)查看固定种子下的路线推进。双人平衡调整重点包括不同章节的敌方生命、防御数值和攻击目标。

## 代表提交

- [`7333d25`](https://github.com/lizhuohuang0611-debug/Cocosthespire/commit/7333d257010169d09993f0a3769d2ecd656c0225) feat: 统一联机敌方攻击目标并更新巨龙机制
- [`b9f488d`](https://github.com/lizhuohuang0611-debug/Cocosthespire/commit/b9f488d71af3b5ba40b1892c4ca4603ec2f4f13b) feat: 按章节调整双人敌方生命与防御数值

[项目首页与运行说明](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/main) · [团队集成分支](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/develop)
