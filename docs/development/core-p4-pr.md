# P4 状态与基础触发 — PR 文案

合并方向：`feature/a-core` → `develop`

标题：`feat(core): implement status effects and basic battle hooks`

## 本次完成的功能

- 添加实体独立的 StatusEffect 记录与状态 ID 公共约定，支持查询、叠加、衰减、零层清理及溢出保护。
- 实现 ApplyStatusAction、StatusDamageAction、PoisonTickAction 与持续型状态衰减；普通攻击按实时状态计算，复用原 DamageAction 处理格挡、HP、死亡与终局。
- 接入玩家轮初和敌人行动起点的中毒结算；中毒致死后跳过该实体，非终局时保留其他实体的行动链。
- 接入 BattleStarted、TurnStarting、TurnEnding 和 CardResolved 基础 Actor 钩子；按优先级、席位、注册顺序确定执行顺序。
- 自动接入模型、解析器、P3 回合、CMake、TestMain；新增 30 项状态和回合时序检查。

## 涉及模块

`Classes/Core/Contracts`、`Classes/Model`、`Classes/Battle/Actions`、`Classes/Battle/Systems`、`tests/core`。未重写原 DamageAction、ActionExecutor、UI、网络及根构建配置。

## 测试情况

- 重建 P0—P3 依赖的参考环境：30 项新增 P4 检查实际通过，C++17 严格警告及 UBSan（非真实仓库回归）。
- 真实 Windows/MSVC Core 构建与全量 CTest：[合并前填写实际结果]。
- 完整 Cocos2d-x 游戏构建：[合并前填写实际结果]。

## 对其他成员的影响

B 可使用公共 `StatusIds.h` 与 `ApplyStatusSpec` 定义状态卡，通过 HookSpec 提供基础 Actor 效果；需在合并前确认四个状态 ID、力量/虚弱/易伤数值及持续时机。当前 TurnConfig.hooks 仍由可信装配者登记，不替代正式 ContentRegistry。C/D 的公开快照和事件还没有接入新状态，不应提前假定它们已发布。

## 尚未完成

P4.8 的正式角色/遗物内容装配、自定义规则、敌人 AI/意图及独立决策随机流；复杂目标和选择等待；CardResolved 与 P1 同根链预算；状态事件与公开快照、胜利复活及其他 P5 公共集成。当前固定敌人攻击仍为原型，不能按完整 P4 宣布。
