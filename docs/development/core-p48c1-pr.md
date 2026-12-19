# P4.8C1 选择规则层 PR 文案（如需提前共享）

base: `develop`  
compare: `feature/a-core`

标题：`feat(core): add choice request validation and card selection rules`

## 实现内容

- 复用或补齐 ChoiceRequestId 强类型标识。
- 实现 ChoiceSession，支持本场唯一待选请求、递增 ID、合法候选及归属校验。
- 支持本人手牌、自己、存活玩家、存活敌人候选；错误回应保留等待，合法回应一次性消费。
- 实现选牌弃置与消耗规则，整批预检并保留牌区顺序、实例归属及随机流。
- 新增 32 项选择规则检查并保留旧测试。

## 影响范围

Classes/Common、Classes/Battle/Systems、Classes/Core 构建注册、tests/core、开发文档。未改变现有 ActionExecutor、PlayCardSystem、TurnManager、B 内容库、UI 或网络逻辑。

## 测试

- C++17 参考工程：73 项旧检查和 32 项新检查通过（旧依赖存在重建替身）。
- 本地 MSVC Core：[填写实际结果]
- 本地 CTest：[填写实际结果]
- 完整游戏构建：[填写实际结果]

## 实现边界

本 PR 仅为选择规则与请求生命周期基础；真正的等待/恢复、RequestChoiceAction、MoveChosenCardsAction、CardResolved 统一根链及网络命令发布尚未接入。C/D 暂不可将其当作已完成的公共选择接口。

## 后续

基于实际 P0.3/P1 源码完成 P4.8C2，验证真实执行器挂起恢复后再进行完整 P4.8.6 里程碑 PR。若没有提前共享的需要，本阶段仅独立 commit，不必立即 PR。
