# P4.8B PR 文案

base: `develop` / compare: `feature/a-core`

标题：`feat(core): evaluate custom content rules at runtime`

## 实现内容

- 实现 RuntimeEffectSystem，复用现有 EffectResolver，支持 CustomEffectSpec 的延迟求值。
- 通过 EffectReadView 提供实时战斗标记、实体属性、状态、命令目标和施放者自身手牌的只读值数据。
- 在运行时调用 IContentRule，预检全部返回的基础规格并按既有行为依赖顺序执行。
- 接入玩家出牌及角色、遗物 Hook 的可信内容库；保持基础效果调用方式不变。
- 保持安全钩子白名单，处理未知规则、非法输出、异常及展开数量上限。
- 新增 17 项检查。

## 测试情况

- C++17 参考环境：56 项旧 P4/P4.8A 检查及 17 项新增检查通过（部分旧依赖为重建替身）。
- 本地 MSVC Core 编译：[填写实际结果]
- 本地 CTest：[填写实际结果]
- 完整 Cocos2d-x 构建：[填写实际结果]
- B 正式自定义规则联调：[填写实际结果]

## 影响范围与限制

涉及 Classes/Battle、Classes/Core、必要时 Classes/Common、tests/core、开发文档。B 负责分配规则 ID、实现 IContentRule 和维持内容对象生命周期；Core 负责校验及结算。不修改 UI、网络或 B 的正式内容实现。当前仅接入玩家卡牌及安全钩子；敌人自定义计划、选择/暂停恢复、群体绑定、公共快照和事件仍未实现。CardResolved 保持 P4 同步第二根链方式。

## 后续计划

实现 P4.8.6 选择和暂停恢复，再进入 P5 公共入口与联机集成。
