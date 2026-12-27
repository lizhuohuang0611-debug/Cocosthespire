# P8.2 G：战斗内生成、复制与原位变化

基线：`feature/a-core@aa129c0`（P8-M2），`develop@0153d2e`（PR #31 回退 C 的改动）。两条远端分支目前分叉；先合并 develop，不能用 reset 或强制推送抹去 P7/P8.1。核对 A 分支实际源码后编写本增量。C++ 与 CTest 尚须本地执行，不将测试代码存在视为测试通过。

## 1. 需求来源及范围

B 的 `docs/development/content-card-handoff-a.md` 中 G 缺口要求可信定义预检、唯一实例、所有权、升级形态、满手分流与不计抽牌。它服务于猎手小刀、战士愤怒、无色随机造牌、之后的巨龙金币等，而不是为每张牌新增一个执行器。本次实现固定生成、随机池生成、复制当前结算牌/已选择牌、指定形态原位变化。B 负责候选目录与具体数值；敌方造牌、钩子造牌、跨战永久变化、临时改费、真正重放尚未接入。

## 2. 为什么之前仅增加 CardInstance 不够

开战时 `BattleSystem::start` 创建实例；`ContentAssembly::Build` 只将开战已有定义拷贝到 `TurnConfig.cards`。`BattleSystem::Session` 还保留初始定义副本用于快照。若只 push 新实例，初始牌组从未包含的小刀会导致快照、`ValidConfig`、回合末清手或下一次出牌无法找到定义，造成内部故障。不能让 UI 直接写牌区，也不能绕过装配校验。

因此新增 `BattleState.generatedCardDefinitions`，只在实际生成或变化时登记可信静态定义；`FindBattleCard` 统一查询初始副本与本场登记。`TurnConfig` 仍不可变。初始定义和登记可能重合，初始可信副本优先；注册表约定战斗内不变。快照、回合校验、清手、正式出牌都走统一查找。规则只读视图和事件仍使用既有可信 `ContentRegistry`，不接受客户端传定义 ID。

## 3. 数据、行为与执行路径

`PrimitiveEffect` 追加三个值类型。`RuntimeEffectSystem::Resolve` 负责合法绑定、数量、显式定义身份和升级标记检查，不执行效果或推进随机流；创建 `CardMutationAction`。执行时 `CardMutationSystem` 读取实时状态并检查完整候选定义形态，再原子提交这一批修改。没有另建执行队列或公开命令。

`ContentAssembly::ValidateCardDefinition` 复用原有 `ValidForm`，校验普通形态和存在的升级形态。为了允许愤怒一类自引用复制及可能互相生成的定义，预检不会递归展开所有潜在生成链；如果生成目标的完整形态在实际执行时校验失败，当前批次不生效，沿用既有内部故障策略，不承诺回滚已经合法执行的更早出牌步骤。B 必须保证所发布候选都是真正可执行内容。

### 3.1 造牌

```cpp
GenerateCardsSpec spec;
spec.pool = {{knownDefinitionId, false}};
spec.count = 3;
spec.destination = CardZone::Hand;
```

`pool` 只含一个可信形态时固定生成；多个不同的 `(definition, upgraded)` 组合等概率有放回生成。空池、重复形态、未知定义、不存在的升级形态拒绝。B 决定池归属、品质、角色和特殊牌过滤；Core 不维护第二份目录。不支持直接造入 Exhaust 或 Resolving。Hand 满后逐张放弃牌区；Draw 采用现有末端为堆顶规则，按生成顺序入堆。`TargetBinding::Actor` 只给本人；`AllLivingPlayers` 给所有存活席位各 count 张。暂不支持 `CommandPlayer`、敌方来源或自动按角色取池。

`BattleState.nextCardInstanceId` 开局后从下一未使用编号开始。全场递增，不因死亡删除、消耗或洗牌而重新分配；复制生成独立 ID。临时上限：每批最多 128 张（全队合计），每场同时存在实例最多 16384 张，随机池最多 4096 个形态；全队生成每人最多 64 张。超限整批失败，不截断。固定或零数量不推进随机流；多候选沿用每席位 `effectRandom` 的无偏采样，独立于洗牌与敌方 AI。

### 3.2 复制与变化

```cpp
CopyCardsSpec selfCopy{CardCopySource::Resolving, 1, CardZone::Discard};
CopyCardsSpec selectedCopy{CardCopySource::LastSelection, 1, CardZone::Hand};
TransformSelectedCardsSpec transform{{knownDefinitionId, true}};
```

复制来源为当前正在结算的自身或最近一组实际选择，复制当前实例的定义和升级状态；每个源复制 count 张。没有选择结果时空操作，不从上张牌继承。不是重放，不重新执行复制牌的效果，不支付复制牌费用。原位变化要求先通过 M2 选出实际实例，替换定义及升级标记，保留实例 ID、所有权和牌区顺序；不改变 Resolving 中的牌。变牌后旧 `lastSelection`、`lastDrawnCards` 保留发生时的卡面，真实手牌/抽牌堆读取新卡面，避免历史被后来变牌篡改。后续复制按实例当前形态处理。

### 3.3 原子性与事件

生成、复制、变化先在 BattleState 值副本执行，任何非法候选或批量中途 ID 上限失败均不提交实例、牌区或 RNG。成功后仅交换有关字段，保留其他玩家容器地址，HP、计数、公开事件和终局状态不变。这里的原子性限于本批，不是整张卡回滚。`CardInstanceId` 仅属于当前战斗；不会写入 `PlayerSetup.permanentDeck`，不修改 `AdventureResources` 或 `GameState` 奖励记录。

生成不是抽牌、检索、弃牌、消耗或正常出牌；不伪造 `CardDrawnEvent` / `CardMovedEvent`，也不改变这些历史计数。现有协议 v5 的 `CardView` 已能同步新 ID、定义、升级形态和费用，原有权威快照同步本次结果。本次不新增 `CardCreatedEvent` / `CardTransformedEvent`；C 若需要精确动画、D 若需要逐动作日志，需后续与 A 共同新增事件并更新编解码与版本。双方必须使用包含相同正式定义的内容库。C 还需验收同实例 ID 变牌后牌面刷新，不只依据 ID 复用旧视图。

## 4. 变更文件和调用边界

- `Classes/Core/Contracts/ContentTypes.h`：三种规格。
- `Classes/Model/BattleState.h`：实例编号、动态定义登记；`PlayerState.h`：历史值冻结字段。
- `Classes/Battle/Systems/CardMutationSystem.h/.cpp`：统一规则及可信定义查询。
- `ContentAssembly.h/.cpp`：抽取共享定义校验。
- `BattleSystem.cpp`、`TurnManager.cpp`：动态定义查询接线与实例编号初始化；轮次清理历史。
- `RuntimeEffectSystem.cpp`：新行为与规格路由、动态规则可返回基础造牌规格、历史只读视图。
- `DrawCardsAction.cpp`、`PlayCardAction.cpp`、`BattleLifecycle.cpp`：复位对应历史字段。
- Core 与 tests/core CMake：生产库与独立测试注册。
- `tests/core/P8CardMutationTests.cpp`：真实公开入口、原子批次、协议往返。

## 5. 本地验收

先确认 A 的 M2 和最新 develop 已合并、工作区干净，运行 `python apply_p8_g.py --repo "E:\work\Cocosthespire"`，预检无写入；增加 `--apply --test` 正式接入。测试目标 `cts_p8_g_tests` 链接真实 Core / Network / Protocol。应覆盖：10 手牌打出造牌卡后生成 3 张，1 张入手、2 张溢出弃牌；新定义实际可出牌、经过回合末与洗牌；升级复制且 ID 不同；选牌原位变化；同种子全队独立生成；命令重发；不存在的显式定义拒绝开场；批量失败原子性与历史值冻结；协议 v5 字节往返；终局不生成。随后执行全量 CTest 和游戏目标构建。实际结果由本机记录填入，本文不声明 C++ 通过。

## 6. B/C/D 交接与剩余事项

B 可优先接 #104/#112/#113/#401 猎手小刀及 #101 战士愤怒等；具体费用、数值、升级效果及是否有其他前置缺口仍由 B 校验。无色的随机生成先由 B 提供可执行候选池；随机展示若干再选择、临时免费、特殊牌原位按各牌区遍历、动态升级或附魔、敌方金币/灼伤生成不在本次完整范围。浪人佯攻等仍可能需要 K2 虚无。D 不新增 v5 消息，但必须验收含新实例的帧、重传幂等和房间恢复。C 需验收同 ID 变牌刷新以及满手溢出结果。下一步 P8.3 能力牌归宿，之后动态触发、复杂关键词和费用。
