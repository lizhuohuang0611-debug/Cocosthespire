# P4.8A Pull Request 文案

base: `develop`  
compare: `feature/a-core`

标题：`feat(core): integrate content providers and enemy planning`

## 本次完成的功能

- 按现有 core-api 契约补齐或复用 ContentRegistry、IEnemyPolicy、EnemyPlan 与 EnemyIntent 等公共类型。
- 实现 ContentAssembly，从可信角色、遗物、卡牌、敌人及策略定义组装回合配置，自动登记角色与遗物 Hook。
- 实现敌人只读决策视图、独立决策随机流以及 Fixed、RandomLiving、LowestHp、Specified 四种目标策略。
- 支持敌人普通攻击、自身格挡、目标/自身状态的有序组合效果。
- 在轮初、合法出牌及其触发结算之后、敌人毒伤结束后的实际行动起点检查计划及目标。
- 目标仍合法时保留既有意图，死亡目标失效时重新规划，死亡敌人跳过普通行动。
- 保留原有固定攻击原型兼容路径；新增 26 项内容与敌人计划检查。

## 涉及模块

- Classes/Core/Contracts、Classes/Model、Classes/Battle/Systems
- Classes/Core/CMakeLists.txt、tests/core、docs/development

未修改 UI、网络、Cocos2d-x、B 的正式内容库或根 CMakeLists。`ContentProvider.h` 汇总已有公共类型，不盲覆盖 ContentTypes.h。

## 测试情况

- GCC/C++17 严格警告与 UBSan 参考环境：30 项旧 P4 检查 + 26 项新增检查通过。旧 P0—P3 依赖包含重建替身，并非实际仓库回归。
- 本地 MSVC Core 构建及 CTest：[填写实际测试结果]
- 完整 Cocos2d-x 构建：[填写实际测试结果]
- B 正式内容注册表联调：[填写实际结果；未验证时注明]

## 对其他成员的影响

B 可提供实现 ContentRegistry 和 IEnemyPolicy 的内容对象；策略只能读取 EnemyDecisionView 与受控随机接口、返回 EnemyPlan，由 A 核心执行。角色/遗物 Hook 按原有时序自动登记。策略地址必须在战斗生命周期内有效。请核对四种目标策略、基础预览含义和公共状态 ID。

C/D：EnemyIntent 已在内部模型中维护，尚未通过 BattleSnapshot 或 EnemyIntentChangedEvent 发布。正式协议字段与发布逻辑仍由后续阶段完成，不要求现在读取内部 BattleState。

## 尚未完成

P4.8.5 自定义效果、复杂选择和可暂停触发尚未执行；正式 BattleSystem 开战建堆、内容装配调用点、公开事件/快照、联机命令和胜利复活属于 P5。当前 EnemyPlanning 与玩家 EffectResolver 的规格分派仍为两处，需要后续统一。

## 后续计划

先完成本地真实回归与 B 的契约核对，再统一运行时效果上下文并进入 P5 公共入口与联机集成。

若 P4 状态与触发尚未合入 develop，可将标题改为 `feat(core): implement status hooks and content-driven enemy planning`，同时补充 P4 的四种状态、毒伤、四种 Hook 时机和 30 项新增参考检查，实际测试结果仍以本地验收为准。
