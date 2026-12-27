# P6-I3 PR 文案

base: develop  
compare: feature/a-core

标题：`feat(integration): bridge adventure run to local battle client`

## 开发目标

统一正式单机冒险和 BattleScene 的公共战斗客户端，避免 LocalBattleClient 与 AdventureRun 各自创建独立权威核心。保留 Core 和网络协议的既有边界。

## 实现

- 新增 AdventureBattleClient，实现 IBattleClient；借用 B 的唯一 AdventureRun，不持有第二份 BattleSystem 或永久 GameState。
- 通过真实冒险入口完成开战、命令序号、回执、快照与事件队列。
- 支持真实终局的一次性写回、原有奖励门槛及下一战的客户端重置。
- AdventureRun / AdventureContent 的取消接口支持可选 BattleUpdate 输出；保留实际停止帧及中断回执，不伪造终局。
- 新增 cts_adventure_client_tests，覆盖正式战士首领战、战后奖励继承、旧场命令拒绝、猎手生存者选择与取消、失败及单席位限制。
- 保留 LocalBattleClient 作为独立战斗模式；不修改生产网络代码、v5 协议或战斗规则。

## 测试情况

- 上轮 P6-I2：25/25 CTest 及完整 Win32 构建通过（用户实际日志）。
- 本阶段：GitHub 基线和补丁结果哈希校验、GCC 声明级语法检查、隔离适配器转发测试通过。
- 最新完整 MSVC 测试：[填实际 CTest 结果]
- 完整 Win32 游戏构建：[填实际结果]

## 后续

C 可接入统一单机冒险；D 与 B 继续完成房主 AdventureRun 网络适配、完整检查点、局外操作及访客奖励。此次未完成正式内容双人冒险、跨机实测、G5–G7 或 UI 场景。
