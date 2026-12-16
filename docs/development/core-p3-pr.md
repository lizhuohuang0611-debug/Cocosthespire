# P3 里程碑 PR 文案

base: `develop`  
compare: `feature/a-core`

标题：`feat(core): implement round flow and ready gate`

---

## 本次完成的功能

- 实现 GainBlockAction 并接入 Actor 格挡效果，复用现有出牌及伤害框架。
- 实现 TurnManager、结束行动和撤销机制；仅所有存活席位 Ready 后提交统一回合结束。
- 统一处理非保留手牌弃置、升级形态保留规则、死亡席位跳过。
- 按敌人站位逐个执行固定攻击原型，每个敌人行动时重新选择存活目标；全灭后停止普通后续行为。
- 支持首轮准备及下一轮，独立恢复基础能量、清除普通格挡、复用 P2 抽牌洗牌。
- 新增回合检查 29 项及真实出牌衔接检查 4 项；更新原 P1 未支持格挡的旧测试以保持其预检查语义。

## 影响范围

`Classes/Battle/Actions`、`Classes/Battle/Systems`、`Classes/Core` 构建注册、`tests/core` 和开发文档。现有公共 CardDefinition / EffectSpec 字段不变，未改动 UI、网络和根构建配置。B 可组合 Actor 格挡与已有基础效果；TurnManager 是 Core 内部同步原型，C/D 仍使用既定公共接口契约。

## 测试情况

- 参考环境 GCC/C++17 + 严格警告 + UBSan：P2 22 项、P3 29 项检查通过（旧依赖为重建测试替身）。
- 真实出牌衔接 4 项：已完成语法检查，需实际仓库测试。
- 本地 MSVC Core 构建及 CTest：[提交 PR 前填写实际通过情况及检查数量]
- 完整 Cocos2d-x 游戏构建：[提交 PR 前填写实际结果；失败时注明原因]

## 尚未完成

正式开战建堆、敌人 AI/意图与随机策略、状态与触发、临时保留/格挡保留、事件和快照、网络命令认证去重、胜利复活及冒险数据结算。当前固定敌人攻击和 TurnConfig 是原型配置，并不替代 B 的正式内容库。

## 后续计划

进入 P4，补齐状态系统、触发机制、真实敌人计划和内容接入。继续保留 `feature/a-core` 长期分支。

---

如果 P2 还没有合入 develop，可将标题改为 `feat(core): implement card cycling and round flow`，并在“本次完成的功能”前补充：

- 实现普通抽牌、按需洗牌、满手控制及剩余请求续接；每位玩家使用独立的确定性随机流。
- 扩展 Actor 抽牌规格，确保 Resolving 和 Exhaust 不进入普通洗牌，卡牌效果链完成后才进行出牌收尾。

测试仍需填写实际仓库结果，不以参考验证替代。
