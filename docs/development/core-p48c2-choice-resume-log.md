# P4.8C2 开发日志：真实执行器的等待、恢复及选牌结算

## 1. 本阶段的基线和验收结论

这次终于不必使用之前的重建依赖。用户上传的 `P48C2-core-context.zip` 含真实 Core、原 P0—P4.8C1 测试和构建配置。GitHub 插件已成功读取公开仓库 `lizhuohuang0611-debug/Cocosthespire` 的信息及 develop 分支 `Classes/Battle/Actions/ActionExecutor.cpp`。该文件的 Git blob SHA 为 `a71988acfd490abf4cfbde143030cd76e41c03ff`，与上传 ZIP 内对应文件完全一致。不能据此推断其他所有远程文件都与本地相同，所以本阶段以用户上传的完整 Core 为准。没有向远程仓库写入内容、提交或创建 PR。

在 Linux 上使用 GCC 14.2.0、CMake 3.31.6，把上传的 `Classes/Core/CMakeLists.txt` 和 `tests/core/CMakeLists.txt` 挂到仅供验证的独立顶层 CMake 中。游戏顶层要求 Windows/VS，故不使用该顶层构建游戏，也不把 Linux 顶层文件发给用户。修改前测试实际打印 255 项 PASS；修改后实际打印 277 项 PASS，其中新增 22 项。所有测试使用上传的真正 ActionExecutor、DamageResolver、PlayCardSystem、TurnManager 和其他 Core 依赖，没有任何测试替身替换这些实现。CTest 1/1 通过。Windows/MSVC 以及完整游戏仍要用户本地测试。编译日志和测试输出位于交付包 verification/。

## 2. 为什么 P4.8C1 还不够？

C1 已经知道一场战斗是否有合法选择请求，以及一次选择能否被接受。可是仅有 ChoiceSession，不会让一条正在执行的出牌停下来。原 ActionExecutor 的每一步都从 FIFO 取出行为，然后根据结果销毁 current_。如果等待期间把它销毁，回来时只能重做整张牌、跳过它或重新构造一个并不知道先前发生过什么的行为。三者均不正确。

这次扩展已有的 variant、current_、queue_ 和 plans_，而不是新建线程、协程或替换调度器。核心仍单线程，由未来房主入口串行受理命令。等待不是 `BattlePhase` 的新增值，处于 PlayerAction 也可以同时处于 ExecutorState::WaitingForChoice。玩家阶段描述整体游戏流程，执行器状态描述当前行为链能否继续。

## 3. 本次文件与职责

| 文件 | 修改的工作 |
|---|---|
| ActionTypes.h | 新增 WaitForChoice、ChoiceSkipped、ChoiceSelection 恢复输入、WaitingForChoice 返回状态 |
| ActionExecutor.h/.cpp | 真实 current_ 保留、唯一会话、提交回应、累计步数、故障清理、出牌续接值数据 |
| ChoiceSystem.h | 添加不复制候选的 hasPending 查询 |
| ChoiceActions.h/.cpp | 新 RequestChoiceAction 和内部 MoveChosenCardsAction |
| RuntimeEffectSystem.h/.cpp | 静态验证紧邻的 RequestChoice/MoveChosenCards 配对；仅可信卡牌入口可开启 |
| ContentAssembly.cpp | 正式卡牌装配允许预检上述配对 |
| PlayCardAction.h/.cpp | 结算区移牌后登记可选 CardResolved 尾行为 |
| PlayCardSystem.h/.cpp | WaitingForChoice、Resume、Finish 统一执行结果，跨等待保存出牌身份和收尾区 |
| TurnManager.h/.cpp | ResumePlay 和 AfterPlay；CardResolved 改入原根链；只有最终结算才刷新意图、Ready 检查 |
| ContentTypes.h | 更新已有选择规格说明，未改字段布局 |
| Core CMakeLists、测试 CMakeLists | 注册新源文件 |
| ChoiceResumeTests.cpp | 真实出牌和执行器新增 22 项集成检查 |
| TestMain.cpp | 加入新检查，并修复原退出码漏掉四组测试结果的缺陷 |

所有 20 个新增/修改源码与构建文件均为完整文件，而非需要手工粘贴的代码片段。自动工具利用上传基线的规范化 SHA-256 校验每个已有文件；只允许基线或已安装版本。若用户或组员修改过同名文件，整体停止，不盲目覆盖。新建文件、旧文件和文档共 22 个待写文件。对已有文件保留 BOM 和换行习惯。

## 4. P4.8C2.1：如何表达等待及恢复？

原 StepResult 是 `variant<StepCompleted, ActionFault, StepCancelChain>`。新增加 `WaitForChoice`，其中保存所属 PlayerId 和 TargetRule。候选在真正执行到选择时由 C1 的 ChoiceSession::Open 从权威状态生成；行为不能自行伪造请求编号或合法选项。旧行为仍然返回原来的三个类型。

ResumeInput 从只有 monostate 扩充为 `variant<monostate, ChoiceSelection, ChoiceSkipped>`。monostate 是首次执行；ChoiceSelection 是 C1 校验后的一次性结果；ChoiceSkipped 是候选不足或没有实际可选内容时由执行器产生的内部跳过标记。ChoiceSkipped 不是网络回应，不能作为客户端可提交的值。

## 5. P4.8C2.2：执行器如何停下来？

原执行器每一轮都 PromoteNext 并 popFront。本次改为只有 current_ 为空才展开计划和取下一项。一个具体行为返回 WaitForChoice 时：先确认该次 advance 没有同时登记子行为；创建或复用一场战斗唯一的 ChoiceSession；Open 成功则把 running_ 设为 false 并返回 WaitingForChoice。active_ 保持 true，current_ 保持原对象，queue_ 和 plans_ 保持原样。步骤计数 steps_ 也不重置。

再次调用 runUntilBlocked 时，只要会话仍 pending，就立即返回 WaitingForChoice，不再调用 advance。这一点保证无论 UI 每秒刷新 30 次还是 144 次，执行的游戏规则都一样。两个玩家的普通出牌与 Ready/撤销通过既有 canBegin 检查被拒绝为 Busy。P5 可以进一步映射成专门的等待回执。

合法回应通过 `submitChoice` 写入 resume_input_，会话消费当前请求；下一次推进不重新取 FIFO，而是调用保存的 current_ 的 advance。输入移动到局部变量并立即恢复空值，保证只送一次。若返回 StepCompleted，则销毁当前对象，登记其子计划，按此前的深度优先依赖规则执行下一步。错误回应仍保留等待，不消耗步骤预算。每次真正调用 advance 才增加 steps_，一次根链多次选择也不会重置。stopForFault 清理当前对象、计划、队列、会话和出牌元数据；当前仍使用 Stopped/内部故障表示停机，P5 需要另行定义房间中止回执。

`submitChoice` 是底层核心接口，普通出牌必须使用 `TurnManager::ResumePlay`（或不需要回合收尾的内部测试使用 `PlayCardSystem::Resume`），不要直接在 UI 内自行调用 submitChoice 和 runUntilBlocked，否则会绕过出牌终局收尾及回合检查。权威状态也不得在等待期间从外部改动。

## 6. P4.8C2.3 与 .4：请求行为与移动行为

本次选择实现限定在玩家卡牌中 `Actor + RequestChoiceSpec(OwnHand)` 紧接 `ChoiceTargets + MoveChosenCardsSpec(Discard/Exhaust)`。RuntimeEffectSystem 在扣费前识别并预检这一对规格，将两个数据规格转换为一个 RequestChoiceAction。请求构造时仅保存 actor、rule 和 destination。advance 首次执行以 EntityId 查询 PlayerState，记住所属 PlayerId，返回 WaitForChoice；恢复时检验输入身份与规则，若有合法非空选牌，登记一个内部 MoveChosenCardsAction。MoveChosenCardsAction 按值保存 ChoiceSelection，通过 C1 的 MoveSelectedHandCards 统一执行批量移动。不共享一个可以被后续选择误用的全局选择变量，也没有把两次选择混用。

为什么配对而非让所有后续动作读取公共“最近一次选择”？因为同一张牌可能有两次选择，或者在两次选择之间有动态效果。如果用全局最后一次选择，生命周期和消费规则会非常复杂。本阶段限制为紧邻的选牌移动对，便能安全表达当前课程项目需要的消耗或弃牌。后续若需选目标后伤害、跨多个规格引用同一次选择、在钩子或规则展开中暂停，应扩展显式选择作用域和恢复接口，而不是把这里的限制直接删掉。

候选不足时采用前一阶段提出的暂定方案：跳过本对请求和移动，独立后续效果仍执行，不自动降低 minCount 或替玩家选牌。对“必须支付弃牌作为费用才能获得收益”一类牌，这个规则不一定合适，B 不应在未增加条件规格前把普通后续奖励当作成功支付的奖励。minCount=0 且有候选时允许玩家主动返回空选择。Unknown/非法规格在扣费前拒绝；运行时不变量错误仍会停止而非回滚整个出牌。

## 7. P4.8C2.5：为什么 CardResolved 必须移入同一根链？

P4 的 TurnManager::TryPlay 先调用 PlayCardSystem，得到 Resolved 后另起一条根行为执行 CardResolved。如果选择暂停时立即返回 Resolved，遗物就会在玩家未完成选择之前执行；如果恢复后忘记调用这段逻辑，又会漏掉遗物。本次把 HookDispatchAction 作为 PlayCardAction 的可选 after_finish 参数，顺序在 FinishPlayCardAction 之后。无钩子则不追加行为。正常出牌根链的结构如下：

```text
PlayCardAction  (Hand→Resolving，扣费)
├─ DrawCardsAction(2)
│  └─ DrawCardsAction(1)
├─ RequestChoiceAction  [WaitForChoice]
│  └─ 恢复后 MoveChosenCardsAction
├─ GainBlockAction(5)
├─ FinishPlayCardAction  (Resolving→Discard/Exhaust)
└─ HookDispatchAction(CardResolved)
   └─ 角色/遗物的完整派生行为
```

由于钩子属于同一根链，扣费、抽牌、等待、恢复、收尾及钩子共用同一份步数预算。原胜利取消语义保持：杀死最后一个敌人会取消普通剩余步骤与 CardResolved；PlayCardSystem::Finish 在最终 Idle 后使用保存的出牌身份和去向启动原终局整理。施放者死亡则不重复移动已被清理的实例。当前钩子仍限定非致死的安全自身效果，因此不引入复杂的局部取消问题。

出牌期间的 player/card/destination 过去是 TryPlay 栈变量。函数返回等待后，这些变量就不存在了。为避免悬空，本次在 ActionExecutor 中保存私有 `optional<PlayContinuation>`，仅 PlayCardSystem 可访问（friend）。这是本阶段采用的最小兼容设计，不是公共网络契约。Finish 在最终结束时取出并清除；Fail 同时清除。后续 BattleSystem 可接管完整命令上下文与回执。TurnManager::AfterPlay 统一由初次出牌和合法恢复调用；WaitingForChoice、非法操作直接返回，不进入稳定结算点。只有 Resolved 或 ActorDied 时才刷新敌人意图和检查 Ready。这样 B 已 Ready、A 在恢复后自伤死亡的场景仍然自动推进。

## 8. 实际调用示例

B 定义测试卡（正式卡牌与数值由 B 独立实现）：

```cpp
card.base.energyCost = 1;
card.base.effects = {
    PrimitiveEffectSpec{TargetBinding::Actor, DrawCardsSpec{2}},
    PrimitiveEffectSpec{TargetBinding::Actor,
                        RequestChoiceSpec{{TargetDomain::OwnHand, 1, 1}}},
    PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                        MoveChosenCardsSpec{CardZone::Exhaust}},
    PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{5}}};
```

可信核心入口：`turns.TryPlay(player, card_id, {})`。若返回 WaitingForChoice，读取 `executor.pendingChoice()` 得到快照副本。用户选择后由房主传递真实 BattleId、request、已认证的 PlayerId、选项列表：`turns.ResumePlay(battle_id, request_id, player, {CardInstanceId{12}})`。检查 `result.reply`；只在 Accepted 时检查 `result.play`（可能为 WaitingForChoice、Resolved、ActorDied、VictoryLocked、Defeat 或 InternalFault）。错误回应没有 play 结果，不改变等待。暂时不是给 C/D 的最终公共命令接口，也没有完成网络身份认证与命令去重。

例：A 3 能量，Hand=[99]、Draw=[11,12]，一个出牌后 +7 格挡的钩子。打出 99 后能量 2、Hand=[12,11]、Resolving=[99]、Block=0。队友提交回应被拒绝；A 合法选 12 后，Hand=[11]、Exhaust=[12]、Discard=[99]、Resolving=[]、Block=12、能量仍为 2。不是 1，说明没有重新扣费；不是 19，说明钩子没有执行两次。第二个选择请求在同一根链中会获得新 ID，并按最新手牌生成候选。

## 9. 测试发现与修复

上传的真实 TestMain 中此前自动接入 P3 时形成的 `p3_previous_exit` 只汇总 smoke/model/queue/executor/damage，遗漏了 `card_foundation_passed`、`play_card_passed`、`draw_passed`、`draw_play_passed`。这意味着四组测试虽然执行并打印失败，但可能无法令 CTest 整体失败。本次将四组加入原判断，并独立执行新组后统一汇总。这是一次真实测试基础设施缺陷修复，而非删除失败用例。

实际新增 22 项：选择前抽牌、等待状态、扣费与移牌时序、双方忙碌拒绝、非法回应保持、合法恢复、普通钩子一次、重复回应、连续两个选择、新请求 ID、旧请求拒绝、双选择一次扣费、候选不足跳过、不完整配对预检、有限预算到达等待、跨等待累计预算、恢复后胜利、恢复后施放者死亡与 Ready、停机清理、错误 BattleId、可选空回应、非法绑定预检。完整执行输出在 `verification/core-test.txt`。修改前 255 项、修改后 277 项均 PASS。真实 Core 已通过 Linux 构建和测试，不等同于本地 MSVC / Cocos2d-x 游戏已通过。

## 10. 本阶段 C++ 与软件工程知识

- variant：类型安全表达首次推进、合法选择、跳过以及动作结果。
- unique_ptr：等待期间不 reset current_；合法完成后再释放所有权。
- optional：只在选择存在时保存会话，只在出牌存在时保存收尾数据。
- friend：限定对执行器私有出牌续接字段的访问，避免公开可变引用。
- std::move：将一次性恢复值从执行器移动到当前 advance 的局部输入。
- 状态机与生命周期：active_（链存在）与 running_（调用栈正在执行）不是一回事。
- 组合与依赖计划：把移牌作为请求动作的子行为，CardResolved 作为收尾的后继兄弟；保留原执行器设计。

建议阅读顺序：ActionTypes.h → ActionExecutor.cpp 中等待分支及 submitChoice → ChoiceActions.cpp → RuntimeEffectSystem.cpp 配对验证 → PlayCardAction.cpp 的 after_finish → PlayCardSystem::Finish/Resume → TurnManager::AfterPlay → ChoiceResumeTests.cpp。

## 11. 本地接入与验收

在 feature/a-core 上保存现有变更后，解压本包到仓库外，从解压目录执行：

```powershell
python apply_p48c2.py --repo "E:\work\Cocosthespire" --test
```

脚本使用全文件替换，不再通过固定字符串锚点修改旧文件。若远端同步导致某些文件发生额外变动，脚本会列出冲突，不进行部分写入。此前 P4.8C1 已经接入是前提。若需要只查看变更，改用 `--dry-run`。完整游戏验证在仓库根目录运行：

```powershell
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
```

检查 `git status -sb`、`git diff --stat`、`git diff`，只暂存本阶段相关文件。通过后提交 `feat(core): suspend and resume card selection chains` 并 push。P4.8C1 与 C2 可以在一条里程碑 PR 中合并，base develop、compare feature/a-core。PR 文案另附；真实 Windows 结果按本地填写。没有直接修改远程仓库，也没有替用户提交或创建 PR。

## 12. 剩余边界与 P5

本阶段完成最小真实选牌暂停恢复。暂不支持选实体后作用效果、非紧邻消费、选择型遗物/自定义规则/敌人效果、宿主信号等待、复杂动态条件、房间中止与完整事件发布。候选不足规则需与 B 核对；ContentRegistry/TurnManager 生命周期仍由可信装配者保持。当前 BattleId/ChoiceRequestId 的校验不等于 CommandId 去重，也不等于网络身份验证。P5 优先正式 BattleSystem、开战建堆、命令和稳定点快照及事件；然后完成联机去重和胜利复活。不要在 P5 前继续无限拆分 P4。独立实现机制，勿复制专有游戏源码或未经许可的开源实现。
