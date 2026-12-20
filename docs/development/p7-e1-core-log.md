# P7-E1：出牌前置条件

基线：`develop@041858a274a58e6f0fd2410c08d142e8a58b363b`，B 的 `docs/development/content-card-handoff-a.md`。

## 为什么先做

猎手正式稀有奖励目前只有谋杀、肾上腺素两种。B 提议先补「本人抽牌堆为空」的前置条件，之后由 B 登记华丽收场（0 费无目标群攻 60/75），即可满足普通三选一。额外奖励位需要第四张，不能用跨品质补齐掩盖短缺。

## 核心执行链

1. `CardForm` 末尾追加 `PlayCondition playCondition`，默认 `None`，不改变旧聚合初始化行为。普通/升级形态可独立设置。
2. `ContentAssembly::ValidForm` 校验条件枚举是否受支持，不在装配时判断运行中的牌堆。
3. `PlayCardSystem::TryPlay` 原有身份、归属、手牌、费用、目标校验后，读取本人实际抽牌堆；非空直接返回 `ConditionNotMet`，不创建动作链，不扣费、不离手、不增加实际出牌史、不执行 RNG。空抽牌堆即使有弃牌也不主动洗牌。
4. `BattleSystem::MapPlay` 将正常规则拒绝映射到协议 v5 既有 `InvalidChoice`。只在出牌命令上下文中解释为条件失败；这是本批为避免跨模块协议版本变化作出的暂定决策，需 A/D 确认。错误目标仍返回 `InvalidTarget`，无效枚举仍是无效内容。拒绝遵循现有命令序号和重发规则，不发布新帧。
5. C 的 `IBattleFacade` 与 `BattleFacadeAdapter` 增加本地提示映射，避免将条件不满足显示为战斗结束。没有改变网络值类型或协议版本。C 仍需实现提前禁用和条件提示；D 需核对客户端回执展示，若使用专用线上枚举则另行协商并同步升级。

## B 如何接入

在 `Silent.cpp` 中完成 #302 的普通和升级形态，按实际定义结构为两个 `CardForm` 都设置 `playCondition = cts::battle::PlayCondition::OwnDrawEmpty`，保留 0 费、无目标和 `HitAll(60/75)`。注册和目录状态、牌面描述、奖励池与 B 的真实内容测试由 B 更新。A 不直接改正式卡牌注册表，防止覆盖 B 的分支。

## 验收

独立目标 `cts_p7_e1_tests`：真实双人房主、本人非空/队友空、零费拒绝、拒绝和重发不发新帧且版本不变；单人两敌、本人抽牌堆为空、错误目标拒绝、普通和升级形态均可正常出牌，弃牌堆非空仍不洗牌，能量一次扣除、每名敌人独立伤害及一次出牌事件。既有核心和内容测试验证默认行为。

```powershell
cmake --build build/core-vs2026 --config Debug --target cts_p7_e1_tests --parallel 8
ctest --test-dir build/core-vs2026 -C Debug -R '^cts_p7_e1_tests$' --output-on-failure --no-tests=error
cmake --build build/core-vs2026 --config Debug --parallel 8
ctest --test-dir build/core-vs2026 -C Debug --output-on-failure --no-tests=error
```

交付时仅核对远端源代码与制作增量，未编译或运行实际仓库。专项对 RNG 内部状态、历史计数没有直接观测断言，保证依赖拒绝点位于执行器启动之前；后续可补内部状态对照测试。请补录本机实际结果，并单独构建 Win32 游戏，验收提示与 C/D 接线。不得把本文件当作测试已通过的记录。

## 不在本阶段范围

K1 固有、M1/R1 实际选择结果、V1 离手位置、动态费用、生成/变化、能力、药水、敌人轮内触发、浪人规则改版和巨龙剩余机制均尚未补齐。本阶段不自行修改 B 的内容、D 的协议或奖励逻辑。
