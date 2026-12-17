# P4.8C1 开发日志：中途选择的规则与请求生命周期

## 1. 目标、实际范围与前置阶段

P4.8B 解决了某些效果必须读取前序行为执行后的真实状态，P4.8.6 则要解决某些行为必须等待玩家输入。举例：打出一张 1 费牌，抽两张牌，再从当前手牌选择一张消耗，最后获得五点格挡。抽牌后的候选不能在出牌前就计算；当玩家作出选择时，不能重新扣费、重新抽牌或提前将当前使用的牌移入弃牌堆。

本次完成选择规则与会话基础（P4.8C1）：ChoiceRequestId、实时合法候选、唯一待选请求、回应归属和内容校验、一次性消费、房间中止清理、选牌批量移动规则及回归测试。这些组件可独立接入实际 Core。尚未修改 GameAction、ActionExecutor、PlayCardSystem、TurnManager、RuntimeEffectSystem 的挂起恢复逻辑，因此当前普通出牌仍不能触发真正的选择等待。RequestChoiceSpec 和 MoveChosenCardsSpec 仍不可直接作为可执行卡牌效果使用。不会假装本阶段完成全部 P4.8.6。

原因：2026-12-17 尝试通过 GitHub 读取 `lizhuohuang0611-debug/Cocosthespire` 和 `Ramsey-L/Cocosthespire` 的 `feature/a-core` 分支 ActionExecutor.cpp 均返回 404；后者可见分支也没有 A 分支。上一阶段的参考工程中 ActionExecutor 是重建替身，真实 P0.3 的 `current_`、FIFO、计划栈与异常处理不能据此覆盖。当前使用 P48B 的实际交付参考工程运行新测试，不宣称真实仓库全量回归。P4.8C2 的明确接入方案另见 `core-p48c2-integration-plan.md`。

## 2. 对照已有架构契约

依据项目 `core-api.md` 的目标域、ChoiceRequestId、ChoiceView、ChooseTargetCommand、ChooseCardsCommand；`action-system.md` 的 WaitForChoice、ValidatedChoice、ResumeInput 及等待处理；`action-flow.md` 第 3 节和 `module-contracts.md` 的等待恢复与旧战斗隔离规则：

- 选择是执行器状态，不是 BattlePhase 新枚举。真实阶段仍保持原值。
- 请求绑定本场、归属玩家、选择类型、数量和合法选项；编号不能在本场重新使用。
- 双方普通命令在正式等待期间均应收到等待反馈；指定玩家才可回应。
- 错误回应保留当前等待，合法回应最多消费一次。网络命令 ID 去重、回执重发和房主身份认证属于 P5，不由规则层伪造。
- 不满足选择约束时，不应发布一个无法完成的等待；具体空结果由内容效果定义决定。

本次新增内部 `PendingChoice`、`ChoiceSelection`（不替换现有公共 ChoiceView 或未来 ValidatedChoice）。其数据与公共协议可直接转换；未来 ActionExecutor 必须将等待与当前行为绑定。`ChoiceSession` 自身不依赖 Cocos、网络或全局静态变量。

## 3. 文件与职责

| 文件 | 职责 |
|---|---|
| Classes/Common/Ids.h | 自动补充或复用 ChoiceRequestId，保留强类型 ID |
| Classes/Battle/Systems/ChoiceSystem.h | 声明会话、请求/回应结果与选牌规则 |
| Classes/Battle/Systems/ChoiceSystem.cpp | 候选生成、归属/数量/有效性校验、一次性消费、批量选牌 |
| tests/core/ChoiceTests.cpp | 32 项新检查 |
| Classes/Core/CMakeLists.txt | 自动注册新源文件 |
| tests/core/CMakeLists.txt、TestMain.cpp | 自动注册并独立执行新测试 |
| docs/development/core-p48c2-integration-plan.md | 后续真实执行器接入设计与验收要求 |

正式新增 C++ 文件使用中文文件头、结构化类型及函数注释、Google C++ Style 的基本结构、C++17。保留既有命名。没有引入新的外部库。

## 4. 为什么先建立独立 ChoiceSession？

ActionExecutor 应负责调度、当前行为生命周期、累计步数和等待恢复，而不应将所有合法候选枚举、回应数量检查、重复 ID 检查都堆进自己的推进循环。ChoiceSession 专门解决“当前是否存在尚未完成的选择，如何验证并消费它”。将来由每场唯一的执行器持有一个会话，不能给每张牌或每名玩家独立创建会话，否则会导致请求编号冲突以及多个并发等待。

核心字段：

```cpp
BattleId battle_;
std::uint64_t last_request_ = 0;
bool aborted_ = false;
std::optional<PendingChoice> pending_;
```

`optional` 代表可能没有任何等待，而不是使用一个特殊空指针。`ChoiceSession` 不可复制，避免两个对象从同一编号继续签发请求。编号从 1 开始；`last_request_` 不在回应成功后清零，跨场通过 BattleId 隔离。溢出时停止签发并报告故障，不回绕到旧编号。Abort 清除当前请求并永久关闭会话；新战斗建立新会话。所有方法假定在房主 Core 线程串行执行，不使用 mutex 或异步回调。

`pending()` 返回值副本，未来可转换为 ChoiceView；调用者即使修改其 options，也不会改变会话的候选。它不是已经发布的公共快照；事件/快照发布仍待 P5。

## 5. ChoiceOption：为什么使用 variant？

```cpp
using ChoiceOption = std::variant<EntityId, CardInstanceId>;
```

选择实体和选择卡牌是不同的操作。假设实体 ID 和卡牌 ID 都是 101，`variant` 不只比较数字，也比较当前持有的类型。玩家不能拿 EntityId{101} 冒充 CardInstanceId{101}。`std::holds_alternative<CardInstanceId>` 用来检查类型，确认后通过 `std::get<CardInstanceId>` 得到值。仍然使用团队既有强类型 ID，不引入字符串或裸整数作为内部身份。

## 6. Open：什么时候创建等待？

`ChoiceSession::Open(state, owner, rule)` 不改变 HP、能量、手牌、阶段、随机数。先检查战斗是否关闭或已中止、BattleId 是否相符、是否已有等待，再检查目标规则。`minCount <= maxCount`；None 只允许 0/0，Self 最多 1。每场同一时刻只允许一个等待，不能被第二个请求覆盖。

根据 TargetDomain，从最新真实状态构造选项：

| 目标域 | 候选内容和顺序 |
|---|---|
| None | 无 |
| Self | 存活归属玩家的实体 |
| LivingPlayers | 固定席位顺序的存活玩家 |
| LivingEnemies | 固定站位顺序的存活敌人 |
| OwnHand | 归属玩家手牌顺序的 CardInstanceId |

OwnHand 明确排除队友手牌、抽牌堆、弃牌堆、消耗堆和正在结算的牌。每个候选必须在实例表唯一存在、owner 匹配，且在全部玩家的五个牌区中恰好出现一次。相关数据损坏时返回 InternalFault，而不是悄悄过滤掉非法牌。实体 ID 跨所有参战实体唯一；玩家 ID 也须唯一。死亡归属席位不可打开请求；Ready 并不是候选过滤条件，因为未来 TurnEnding 触发可能在 Ready 已提交后需要选择。

返回值：Opened=建立等待；Empty=零最大值或可选空列表；Unavailable=候选不足最小值/归属已死；Busy=已有等待；Closed=战斗已关闭；InvalidRule=非法约束；InternalFault=身份或数据不变量损坏。只有 Opened 分配非零 ID。即使只有一个候选也不自动替玩家选择，这是本次原型规则。不会擅自降低 minCount；P4.8C2 的最小卡牌选牌路径拟采用“不可满足时跳过该选择及其依赖移动，继续独立效果”的空结果约定，须由 B 核对。该行为本次尚未执行。

## 7. Submit：为什么错误回应不能先清空等待？

例如当前等待 `Battle 7, Request 3, Owner A, OwnHand 1~2`，候选是卡 11/12。先把 pending 清空再验证，会使 B 的错误回应或旧数据包意外中断合法玩家的操作。正确顺序：

1. 检查终局、中止及权威 BattleId。
2. 检查是否存在等待、请求 ID 匹配。
3. 检查已认证 PlayerId 等于请求 owner（这里的 owner 参数须由将来的可信房主入口提供，不能直接采用网络包声称的身份）。
4. 检查选择数量在 min/max 内。
5. 检查每个值的类型/ID 在原候选，拒绝重复值。
6. 重新从当前状态生成候选并核对，确认归属仍存活且完整有序候选列表与原等待相同。
7. 构造 ChoiceSelection，最后清除 pending。

所有拒绝均不消费请求。合法回应保留玩家声明的选择顺序，例如 [12,11] 不自动排序成 [11,12]。再次提交相同请求时，如果无等待返回 NoPending，如果已经打开新请求返回 WrongRequest。与网络去重的区别：网络重传相同 CommandId 应由 P5 返回原回执，不应再次进入 Submit。

候选变化返回 StaleOptions，保持原等待；这是一种诊断防御，不意味着正常等待时允许其他普通命令修改状态。未来正式执行器必须保证等待期不会发生此类变更；若发生权威状态不变量破坏，应停止本场或明确处理，而不是让 UI 无限重试旧候选。终局后 Submit 拒绝，真正的执行器必须同时调用 Abort 清理等待。

## 8. MoveSelectedHandCards：选完牌为什么不直接移动？

Submit 只验证并消费输入。真正的状态变化应由恢复后的 MoveChosenCardsAction 执行，而不是网络入口直接修改牌区。本次提供规则层 `MoveSelectedHandCards`，未来由该 Action 调用。

它重新核对 BattleId、非零请求、OwnHand 域、数量、本人存活、值类型与唯一归属。仅允许 Hand→Discard 或 Hand→Exhaust；空的合法回应是正常 no-op，不允许移动正在结算的牌。按选择声明顺序移动，保留未选牌顺序、原弃牌/消耗堆顺序、实例表及队友状态。

为了避免第一张牌移动成功而第二张失败，先在 `BattleState staged = state` 副本中调用既有 `CardPileSystem::Move`，全部成功才交换对应玩家的 CardPiles。由于当前 Move 的职责仅改变牌区，且状态是值模型，此策略不改变其他数据，包括随机流。复制整份战斗有一定开销，但每场两人且手牌最多十张，目前可接受。这是本次自行选定的原型批量提交策略；若实际 CardPileSystem 后续承担事件或额外状态变更，应在正式规则层重构成受检的批量移动接口，不能继续只交换牌区而遗漏副作用。不能把整个战斗的其他已执行效果当作事务回滚；复制或分配异常由将来 ActionExecutor 的异常保护处理。

ChoiceSelection 是内部值数据，不是不可伪造令牌。它只能由可信入口在 Accepted 后交给当前等待行为。Move 函数防止已经离开手牌的同一牌被重复移动，但不负责所有跨时间重放；真实执行器必须只把一次接受的值交给当前挂起步骤一次。

## 9. 完整示例与实际实现边界

假设正在结算的卡 99 抽了两张牌，A 当前手牌 [11,12]，B 有 [21]。初始 3 能量，已由旧出牌根行为扣至 2。以下是未来整链正确时序：

| 时刻 | 手牌 A | Resolving A | 格挡 | 选择状态 |
|---|---|---|---|---|
| 扣费及抽牌完成 | [11,12] | [99] | 0 | 无 |
| RequestChoiceAction | [11,12] | [99] | 0 | owner A、request 1、选 1 张 |
| B 尝试选 21 | 不变 | 不变 | 0 | WrongOwner，仍等 A |
| A 合法回应 12 | 不变 | 不变 | 0 | Accepted，输入消费 |
| MoveChosenCardsAction | [11] | [99] | 0 | 无，12 进入 Exhaust |
| GainBlockAction(5) | [11] | [99] | 5 | 无 |
| FinishPlayCardAction | [11] | [] | 5 | 无，99 进入 Discard |
| CardResolved | 依钩子 | [] | 依钩子 | 无或后续新等待 |

本次代码实现并测试的是打开候选、非法/合法回应、移动规则，不是这张卡实际挂起/恢复。最后几个步骤必须在真实执行器中保持同一根链，不能用手动重复出牌或另开一个根链来模拟。详细连接计划另见 P4.8C2 文档。

## 10. 测试及证据

本次用上一次 P48B 参考工程实际接入新增文件与 CMake/TestMain。GCC 14.2.0、CMake 3.31.6、C++17，严格编译警告及 UBSan。真实运行 CTest 1/1 通过，旧 P4/P4.8A/P4.8B 共 73 项检查，新 ChoiceTests 共 32 项检查，总计 105 项 PASS。旧依赖仍为重建替身，真实 MSVC 回归需本地执行。成功的增量构建和 CTest 输出在 ZIP 的 verification/reference-test.txt；另一次从全新参考工程并行构建因工具超时中止，日志单独保留在 fresh-build-interrupted.txt。成功运行的参考工程源码已核对与最终包一致。

新增检查覆盖：本人手牌和固定顺序、阻止第二请求、非归属回应、不同战斗、错误编号、过少/过多、重复、错误 variant 类型、结算区/消耗堆/队友牌隔离、非法回应保留状态、合法回应按顺序消费、消费后重放、非法目标牌区、后项非法整批不移动、顺序弃置及实例/RNG 守恒、新编号、Abort、候选不足、空结果及非法规则、可选空回应、死亡敌人、候选过时、死亡玩家、终局拒绝、跨席位重复归属、消耗、已移走牌不可再次移动、Self、候选副本独立、权威战斗 ID 不符、死亡或未知归属。

测试没有将参考执行器冒充真正支持挂起的执行器。P4.8C2 必须补真实根行为挂起、相同对象恢复、跨暂停累计步数、普通命令阻塞、选择后的后续效果与 CardResolved 顺序等测试。

## 11. 本地接入与 Git 工作流

确保 P4.8B 已保存并通过基本构建；继续 `feature/a-core`。解压本包至仓库外，在解压目录运行：

```powershell
python apply_p48c1.py --repo "E:\work\Cocosthespire" --test
```

所有新增源文件及改动逻辑均在 ZIP，脚本自动补 ID、更新 CMakeLists/TestMain，原文件备份在系统临时目录；预检冲突时不写入。`--dry-run` 可预览，默认 `--build-dir build/core-vs2026`。不修改 Git 历史，不直接覆盖旧执行器或旧测试。若本地 `ChoiceRequestId` 已在 Ids.h 按契约声明则复用；若位于其他公共头或同名结构不同，预检停止，以防重复定义。正常成功后可再运行游戏构建（不是选择 UI 演示）：

```powershell
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
```

检查 `git status -sb`、`git diff --stat`，暂存本次实际修改，然后提交 `feat(core): add choice request validation and card selection rules` 并 push。P4.8C1 可以单独 commit，建议等 P4.8C2 真正完成挂起恢复和完整出牌集成后再作为一个里程碑 PR；若需要提前共享选择 ID 或规则层，可使用包内 PR 文案并如实说明未接入。不要把未完成的等待功能当成对 C/D 的可用公共接口。

## 12. 下一步：获取真实源码以完成 P4.8C2

本包附 `export_p48c2_context.py`，可一次性导出真实 Core/Battle/Model 及测试源码，排除 Git、构建目录、游戏资源、配置密钥和其他成员模块。运行：

```powershell
python export_p48c2_context.py --repo "E:\work\Cocosthespire"
```

在当前解压目录生成 `P48C2-core-context.zip`，可先检查内容再上传。此脚本只读仓库，不需要网络或修改任何源码。它按目录和扩展名白名单筛选，不检查源码中可能硬编码的秘密，请先检查 ZIP 内容再上传。这样下一阶段可以基于真实代码生成可接入的完整增量，而不再次猜测 ActionExecutor 的私有字段及结构。
