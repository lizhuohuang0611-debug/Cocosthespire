# CocosTheSpire · 战斗核心与规则结算

**唐习之** · `feature/a-core` · [分支提交记录](https://github.com/lizhuohuang0611-debug/Cocosthespire/commits/feature/a-core/)

负责战斗状态、回合推进、出牌校验和效果结算，为单机与联机提供统一的战斗接口。

## 一次出牌如何结算

1. [BattleSystem.cpp](Classes/Battle/Systems/BattleSystem.cpp)　接收命令，检查玩家、回合阶段和出牌条件，返回回执与战斗更新。
2. [ActionExecutor.cpp](Classes/Battle/Actions/ActionExecutor.cpp)　按顺序推进行为。需要玩家选牌时保留执行进度，收到选择后继续处理后续效果。
3. [Model](Classes/Model)　记录玩家、敌人和卡牌实例的状态，供伤害、格挡、抽牌及状态效果结算使用。

## 验证与阅读

可从[战斗系统测试](tests/core/BattleSystemTests.cpp)查看命令受理流程，再对照[选择恢复测试](tests/core/ChoiceResumeTests.cpp)检查选牌后是否重复执行前序效果。详见[核心设计](docs/architecture/core-design.md)。

## 代表提交

- [`865d04a`](https://github.com/lizhuohuang0611-debug/Cocosthespire/commit/865d04a3a1ba80e649ef5041a6954e2f91a19f87) feat(core): support authoritative card play conditions
- [`d26e55b`](https://github.com/lizhuohuang0611-debug/Cocosthespire/commit/d26e55b5df18cff183e651982605c757dbb40f9a) feat(core): support battle card generation copy and transformation

[项目首页与运行说明](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/main) · [团队集成分支](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/develop)
