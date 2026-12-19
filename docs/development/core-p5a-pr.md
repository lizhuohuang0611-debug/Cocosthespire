# P5A Pull Request

base: develop
compare: feature/a-core

标题：`feat(core): expose authoritative battle API and command receipts`

## 开发目标

将 P0—P4 的真实战斗核心封装为 A–C–D 公共房主入口，使团队能够使用统一开场数据、命令、快照和回执进行集成。

## 实现内容

- 按 core-api.md 定义 BattleProtocol、BattleSystem 和 IBattleClient 公共接口。
- 实现可信 BattleSetup 校验、实体与卡牌实例分配、独立初始洗牌、入场基准和首轮准备。
- 统一受理出牌、Ready、撤销和选择回应，复用真实内部规则。
- 实现认证身份检查、同轮旧版本校验、旧轮次拒绝、每席位 ClientSequence、全场 HostOrder、完整信封去重及最新回执缓存。
- 发布权威 BattleSnapshot，包含双方可见属性、手牌、牌堆数量、意图、等待选择、版本和终局；不公开 RNG 或隐藏牌堆顺序。
- 支持原出牌与选择回应的双回执、连续等待、技术中止和终局锁定。
- 完成战斗内胜利复活：死亡队友恢复 1 HP 与入场最大 HP，不重建战斗牌堆；保留永久牌组入场记录。
- 新增 53 项公共入口测试。

## 验证

- 真实 P4.8C2 基线 277 项旧检查 + 53 项新增检查，Linux GCC/C++17 实际 330 项 PASS，CTest 1/1 通过。
- 额外 UBSan 编译因工具超时未完成。
- Windows/MSVC Core：待填实际结果。
- 完整 Cocos2d-x 构建：待填实际结果。
- B/C/D 正式联调：待填实际结果。

## 对其他成员的影响

C、D 可引用 `Core/Contracts/BattleSystem.h` 和 `Core/Contracts/BattleProtocol.h`，不直接访问 BattleState。D 负责从认证连接传入 PlayerId，在房主线程串行调用；B 继续提供稳定 ContentRegistry、角色、卡牌、遗物与敌人策略。未修改引擎、UI、网络或 B 的正式实现。

## 实现边界

事件值类型已声明，但 P5A 暂不产生逐行为事件，events 为空、lastEvent 为 0；P5B 将从真实行为生效点发布事件。IBattleClient 具体本地/远程适配器、网络序列化与断线重连、冒险状态写回及奖励、完整团队验收尚待完成。战斗内复活不等于持久存档已更新。

