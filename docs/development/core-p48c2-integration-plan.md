# P4.8C2 实际执行器挂起与选择恢复接入计划（未执行）

本文件是针对下一阶段真实源码的设计与验收清单，不是已完成实现。当前 ChoiceSystem 已实现规则层。请在读取实际 ActionExecutor、ActionTypes、ActionContext、PlayCardSystem、PlayCardAction、TurnManager、RuntimeEffectSystem、HookSystem 和全部相关测试之后完成修改，保留现有接口及正常同步执行路径。不要把参考工程中的替身复制到正式仓库。

## 1. ActionTypes 与 ChoiceSession

按 action-system.md 复用既有 `ChoiceValue = std::variant<EntityId, CardInstanceId>`（如果没有则补齐或别名到 ChoiceOption）；新增或补齐 `ValidatedChoice {ChoiceRequestId request; std::vector<ChoiceValue> values;}` 和 `WaitForChoice {PlayerId owner; TargetRule rule; std::vector<ChoiceValue> options;}`。ResumeInput 保留 monostate 和既有类型，再加入 ValidatedChoice；StepResult 保留 StepCompleted、StepCancelChain、ActionFault，再加入 WaitForChoice。若原公共契约已有 HostSignal 类型则保留，宿主信号实际恢复另行实现。ChoiceRequestId 是 P4.8C1 补齐的公共强类型 ID。

应由每场 ActionExecutor 拥有一个 ChoiceSession，以当前 BattleId 初始化。WaitForChoice 发出时通过 ChoiceSession.Open 重建并验证候选；如果 Action 已返回 options，比较一致性，不接受不匹配候选。也可以让行为先使用独立只读候选查询辅助（将 Candidates 提取为规则接口），避免在候选不足时进入 Wait。不能由行为和执行器各创建一个会话或重复签发 ID。Action 的 Empty/Unavailable 分支必须事先定义，不创建无法满足的等待。

## 2. 保留原执行器结构

现有 FIFO 只存可执行行为，plans_ 管理依赖，current_ 持有当次行为。不要用一个新 while 重新设计全部调度。新增等待分支时遵守：

- 调用 advance 首次只传 monostate；StepCompleted 按原流程提交 follow_ups、释放 current_、推进；StepCancelChain 按原语义处理；ActionFault 按原故障机制清理。
- 返回 WaitForChoice 后验证没有本次未提交的派生动作（本阶段约定先完成前置子步骤再等待），保留 current_、queue_、plans_、active_、累计步数；设置等待状态。不得 reset current_，也不得推进兄弟行为。
- 普通 `runUntilBlocked()` 在 pending 存在时立即返回 WaitingForChoice，不再次调用 advance。`canBegin()` 在等待期间为 false。根链累计步数在 begin 时初始化，不能在 resume 时重置。
- `resume` 应由可信入口在串行执行线程调用，传入已认证 PlayerId、BattleId、ChoiceRequestId 和选择值，先经过 ChoiceSession.Submit；任何拒绝返回等待状态及明确拒绝结果，不进入执行循环。Accepted 后只向同一个 current_ 传递一次 ValidatedChoice；下一普通行为再次使用 monostate。
- 消费后如果行为再次返回 WaitForChoice，应获得不同 request ID。终局/故障/房间中止时清理会话、current_、队列和 plans_，不继续恢复。Abort 永久关闭只用于本场中止/终局，不用于正常根链结束。
- `ChoiceSession` 不替代网络命令去重；P5 将 command ID、seq、BattleId 认证和原始命令回执一起处理。

## 3. RequestChoiceAction 与 MoveChosenCardsAction

先实现卡牌 OwnHand→Discard/Exhaust 的最小端到端路径。两动作共享一个仅属于本次出牌效果组的值上下文（选择结果 optional、明确状态 Unset/Empty/Unavailable/Selected/Consumed，不能让下一张牌读取上次结果）。RequestChoiceAction 初次 advance 根据实时手牌查询候选，足够时返回 WaitForChoice 并设置私有步骤 Waiting；恢复 advance 只接受合法匹配的 ValidatedChoice，保存已验证选择并返回 StepCompleted，不重新生成请求或重复抽牌。Empty/Unavailable 直接完成并标记跳过依赖移动，继续其他独立效果。暂定 RequestChoiceSpec 的 targets 为 Actor，MoveChosenCardsSpec 的 targets 为 ChoiceTargets，静态预检成对、顺序及合法 destination；与 B 核对约定。MoveChosenCardsAction 执行前取同一上下文，Selected 时调用 MoveSelectedHandCards，成功标为 Consumed；Empty/Unavailable 正常跳过；Unset 或已消费再次执行属于内容故障。多个请求必须分别绑定上下文；不能通过全局变量保存选择。

Entity 选择的数据校验已有规则层支持，实际 ChoiceTargets 绑定派生伤害/施加状态须独立扩展；禁止在当前子阶段默默接受未支持效果。Hook 与 CustomRule 返回选择仍应拒绝，直到跨钩子生命周期及局部取消范围明确。

## 4. 完整出牌根链与 TurnManager

P1 原始出牌链已经安排扣费、Hand→Resolving、效果以及 FinishPlayCardAction。静态准备阶段将配对 Request/Move 转成两个动作，不提前读取手牌，不提前调用 evaluate。`PlayCardSystem::TryPlay` 调用 runUntilBlocked 后必须显式检查 WaitingForChoice，返回新的 WaitingForInput（保留现有 enum 旧值）；保存原出牌身份与必要收尾信息用于恢复，不能将等待视为 Resolved，也不能在此时执行终局整理。完成恢复后根据原链结算状态统一处理施放者死亡、终局与正常收尾；胜利锁定的卡牌终局整理不得遗漏。要核对真实 P1 是否已把收尾封装成根链内部行为。

`CardResolved` 在 P4 是独立的同步根行为链。应让它成为原始出牌链收尾后的依赖行为，或明确由同一个命令级 continuation 状态统一等待恢复、收尾、触发和意图刷新；不能在 Waiting 时触发，也不能在最终恢复后重复触发。不要增加第二个 begin 以绕过正在等待的执行器。Ready 门槛与敌人意图刷新只能在全部出牌和钩子完成后执行。所有普通 TryPlay、EndTurn、CancelEndTurn 在等待时应返回明确等待反馈，而不是继续执行。

## 5. 验收测试（必须运行真实 Core）

| 场景 | 验收 |
|---|---|
| 一个多步骤 Action | 首次 advance 保存步骤，合法恢复同一对象，析构只发生一次 |
| 多兄弟/多层后续计划 | 暂停前已执行动作不重复；后续兄弟直到恢复后才运行 |
| 重复 runUntilBlocked | 仍 Waiting，无额外 advance 或随机数变化 |
| 非归属、错误 ID、重复选项、无效数量 | 保持等待与状态，正确回应仍可接受 |
| 两次顺序请求 | ID 单调、旧回应不能恢复新请求 |
| 步数上限 | 暂停前后累计，超限停止并清理 |
| 房间中止 | 当前对象/队列/计划释放，旧回应无效 |
| 先抽2再选择消耗1再格挡5 | 扣费一次、抽牌一次、Resolving 保留、后置格挡未提前执行 |
| 不满足最小候选 | 不发布不可能请求，依赖移动按明确空结果规则跳过 |
| 收尾/触发 | 卡牌先进入目标区，再 CardResolved，最后意图刷新/Ready 检查 |
| 双人 | 等待期双方普通操作拒绝，只有归属玩家可恢复 |
| 同步旧路径 | 原 P0—P4.8B 全量测试通过，无选择时行为不变 |

本次不实现网络回执、ChoiceRequestedEvent、快照、宿主信号真正恢复、UI 或永久牌组结算。这些随 P5 或后续明确需求处理。当前最关键的是依据实际代码保留真实执行器生命周期，不能使用重建旧依赖声称完成正式集成。
