# P5B Pull Request

base: develop
compare: feature/a-core

标题：`feat(core): publish battle events and integrate local adventure`

## 实现内容

- 新增 BattleEventDispatcher，在真实规则生效点记录已有公共事件，保留逐次伤害、抽牌、洗牌、移牌、状态、意图、Ready、阶段、等待、死亡、复活及终局顺序。
- 在公开边界统一分配 BattleVersion 与 EventSequence，填充 BattleFrame.events 和 snapshot.lastEvent；拒绝、重发和技术中止不重复产生事件。
- 保证选择批量移牌的事件与牌区同时提交，内部故障丢弃未公开事件。
- 实现单人 LocalBattleClient，复用正式房主 BattleSystem 和 IBattleClient，自动维护命令信封、连续序号、快照与更新队列。
- 实现最小 GameState 内存冒险接口：开战入场、可信终局一次性写回、保留永久牌组、单次选卡/跳过奖励及中止不提交。
- 保持原 BattleProtocol 字段和事件 variant 类型；新增本地/冒险接口需 C/D 核对。

## 测试情况

- 上传真实 P4.8C1 Core：255 项旧检查 + 16 项事件检查，实际 271 项 PASS，CTest 1/1。
- 基于已读取真实源码及上阶段修改重建的 P5A 生产逻辑验证副本：34 项新增检查实际 PASS（包含前述 16 项，不重复累计）。
- 当前完整远程分支全部旧测试尚未在此环境重新跑完；本地 MSVC Core：[填实际结果]。
- 完整 Cocos2d-x 游戏构建：[填实际结果]。
- B/C/D 模块联调：[填实际结果]。

## 对其他成员的影响

C 可引用 `Core/Contracts/LocalBattleClient.h`（单机）及 `GameState.h`（可信应用冒险状态）；通过 `pollUpdates()` 消费一次事件帧。D 继续实现远程适配器、认证、序列化和同一房主的双席位路由。B 保持注册表和内容定义整场有效。

## 实现边界

当前没有新增独立格挡/能量变化事件，相关最终数值仍由快照表达。GameState 是内存级建议接口，不包含地图、磁盘存档和奖励抽样；实际冒险与双端重连仍需集成。C/D 应共同核对新接口和事件消费。未更改 Cocos2d-x、网络或 B 的内容文件。
